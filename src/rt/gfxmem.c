/*
 * BASIC-16 runtime: PAINT, GET and PUT (graphics), DRAW.
 */
#include "gfx.h"

/* ------------------------------------------------------------------ */
/* PAINT: from the run of pixels around the point, line by line up and
   down, until the border. As with BC 7.1, a run that already has the
   paint's pixels stops the filling (unless it is the background tile). */

static const char *tile;            /* 0: a solid color */
static ushort tile_len, tile_rows, tile_step;
static uchar want[8];               /* the tile's 8 pixels of a line */
static uchar back[8];               /* the background tile */
static uchar has_back;
static uchar solid;

/* the 8 pixels of a line of a tile, from tile_step bytes */
static void expand(const char *p, ushort n, ushort at, uchar *out)
{
    ushort i, k;
    uchar b[4];
    for (i = 0; i < tile_step; ++i)
        b[i] = at + i < n ? p[at + i] : 0;
    for (i = 0; i < 8; ++i) {
        if (gm->kind == M_BYTE) {
            out[i] = b[0];
        } else if (gm->kind == M_CGA4) {
            out[i] = (b[0] >> ((3 - (i & 3)) * 2)) & 3;
        } else {
            uchar c = 0;
            for (k = 0; k < tile_step; ++k)
                if (b[k] & (0x80 >> i))
                    c |= 1 << k;
            out[i] = c;
        }
    }
}

static ushort sp;                   /* the runs to look at, in gseg */

static void push_run(int x1, int x2, int y, int up)
{
    if (y < vy0 || y > vy1 || x1 > x2)
        return;
    if (sp + 6 > G_SIZE)
        rt_error(E_MEMORY);
    GW(sp) = x1;
    GW(sp + 2) = x2;
    GW(sp + 4) = (y << 1) | up;
    sp += 6;
}

/* paints x1 to x2 of line y, which is in G_ROW; 1 if something changed
   (or the pixels are the background's) */
static int fill_run(int x1, int x2, int y)
{
    int x, changed = 0, same = has_back;
    for (x = x1; x <= x2; ++x) {
        uchar old = GB(G_ROW + x), c = tile ? want[x & 7] : solid;
        if (old != c)
            changed = 1;
        if (same && old != back[x & 7])
            same = 0;
        GB(G_ROW + x) = c;
    }
    if (changed) {
        if (tile)
            px_write(x1, y, x2 - x1 + 1, G_ROW + x1);
        else
            px_hline(x1, x2, y, solid);
    }
    return changed || same;
}

static void paint(uchar border)
{
    int x, y = cur_y, row = -1;
    if (cur_x < vx0 || cur_x > vx1 || y < vy0 || y > vy1)
        return;
    sp = G_STACK;
    push_run(cur_x, cur_x, y, 0);
    while (sp > G_STACK) {
        int x1, x2, up, first = sp == G_STACK + 6 && row < 0;
        sp -= 6;
        x1 = GW(sp);
        x2 = GW(sp + 2);
        up = GW(sp + 4) & 1;
        y = GW(sp + 4) >> 1;
        if (y != row) {
            px_read(vx0, y, vx1 - vx0 + 1, G_ROW + vx0);
            row = y;
            if (tile)
                expand(tile, tile_len, y % tile_rows * tile_step, want);
        }
        for (x = x1; x <= x2; ++x) {
            int a, b;
            if (GB(G_ROW + x) == border)
                continue;
            a = b = x;
            if (x == x1)
                while (a > vx0 && GB(G_ROW + a - 1) != border)
                    --a;
            while (b < vx1 && GB(G_ROW + b + 1) != border)
                ++b;
            x = b + 1;
            if (!fill_run(a, b, y) && !first)
                continue;
            if (first) {
                push_run(a, b, y - 1, 1);
                push_run(a, b, y + 1, 0);
            } else {
                int d = up ? -1 : 1;
                push_run(a, b, y + d, up);
                push_run(a, x1 - 2, y - d, !up);
                push_run(x2 + 2, b, y - d, !up);
            }
        }
    }
    px_end();
}

void gfx_paint(uchar c, uchar border)
{
    tile = 0;
    has_back = 0;
    solid = c;
    paint(border);
}

#pragma aux (bcproc) B_PAIN "B$PAIN"
void __far B_PAIN(ushort c, ushort border)
{
    need_gfx();
    atr = color_of(c, con.attr);
    gfx_paint(atr, color_of(border, atr));
}

#pragma aux (bcproc) B_PNTC "B$PNTC"
void __far B_PNTC(SD *t, ushort border, SD *bg)
{
    ushort i, k;
    int differs = 0;
    need_gfx();
    if (!t->len || t->len > 64)
        rt_error(E_FUNC);
    tile = t->p;
    tile_len = t->len;
    tile_step = gm->kind == M_PLANE ? gm->planes : 1;
    tile_rows = (tile_len + tile_step - 1) / tile_step;
    has_back = (ushort)bg != 0xFFFF;
    if (has_back) {
        if (!bg->len)
            rt_error(E_FUNC);
        expand(bg->p, bg->len, 0, back);
        for (i = 0; i < tile_rows; ++i) {
            expand(tile, tile_len, i * tile_step, want);
            for (k = 0; k < 8; ++k)
                if (want[k] != back[k])
                    differs = 1;
        }
        if (!differs)
            rt_error(E_FUNC);
    }
    paint(color_of(border, con.attr));
    if (has_back)
        str_done(bg);
    str_done(t);
}

/* ------------------------------------------------------------------ */
/* GET and PUT: the width in bits, the height, then the lines, each one a
   plane after the other */

static ushort a_seg, a_off;

static uchar __far *next_line(ushort bytes)
{
    uchar __far *p;
    a_seg += a_off >> 4;
    a_off &= 15;
    p = MK_FP(a_seg, a_off);
    a_off += bytes;
    return p;
}

static ushort bpp_of(void)
{
    return gm->kind == M_CGA4 ? 2 : gm->kind == M_BYTE ? 8 : 1;
}

#pragma aux (bcproc) B_GGET "B$GGET"
void __far B_GGET(ushort seg, ushort off, const AD *d)
{
    int x1, y1, x2, y2, t, y;
    ushort bits, w, h, bytes, i;
    uchar p, bpp;
    need_gfx();
    x1 = cur_x;
    y1 = cur_y;
    x2 = p2_x;
    y2 = p2_y;
    if (x1 > x2) {
        t = x1;
        x1 = x2;
        x2 = t;
    }
    if (y1 > y2) {
        t = y1;
        y1 = y2;
        y2 = t;
    }
    if (x1 < vx0 || x2 > vx1 || y1 < vy0 || y2 > vy1)
        rt_error(E_FUNC);
    bpp = (uchar)bpp_of();
    w = x2 - x1 + 1;
    h = y2 - y1 + 1;
    bits = w * bpp;
    bytes = (bits + 7) >> 3;
    if (4 + (unsigned long)bytes * gm->planes * h > arr_left(d, seg, off))
        rt_error(E_FUNC);
    a_seg = seg;
    a_off = off;
    {
        ushort __far *head = (ushort __far *)next_line(4);
        head[0] = bits;
        head[1] = h;
    }
    for (y = y1; y <= y2; ++y) {
        px_read(x1, y, w, G_ROW);
        for (p = 0; p < gm->planes; ++p) {
            uchar __far *o = next_line(bytes);
            if (bpp == 8) {
                far_copy(a_seg, a_off - bytes, gseg, G_ROW, w);
                continue;
            }
            far_set(a_seg, a_off - bytes, 0, bytes);
            for (i = 0; i < w; ++i) {
                uchar c = GB(G_ROW + i);
                if (bpp == 2)
                    o[i >> 2] |= c << ((3 - (i & 3)) * 2);
                else if (c & (1 << p))
                    o[i >> 3] |= 0x80 >> (i & 7);
            }
        }
    }
    px_end();
    take_p2();
}

#pragma aux (bcproc) B_GPUT "B$GPUT"
void __far B_GPUT(ushort seg, ushort off, const AD *d, int action)
{
    ushort bits, w, h, bytes, i;
    uchar p, bpp;
    int y;
    long top;
    (void)d;
    need_gfx();
    bpp = (uchar)bpp_of();
    a_seg = seg;
    a_off = off;
    {
        ushort __far *head = (ushort __far *)next_line(4);
        bits = head[0];
        h = head[1];
    }
    w = bits / bpp;
    top = cur_y;
    if (gfx_up())
        top -= (long)h - 1;         /* the point is the lower corner */
    if (!w || !h || cur_x < vx0 || top < vy0 ||
        (long)cur_x + w - 1 > vx1 || top + h - 1 > vy1)
        rt_error(E_FUNC);
    bytes = (bits + 7) >> 3;
    for (y = (int)top; h; --h, ++y) {
        far_set(gseg, G_ROW, 0, w);
        for (p = 0; p < gm->planes; ++p) {
            uchar __far *o = next_line(bytes);
            if (bpp == 8) {
                far_copy(gseg, G_ROW, a_seg, a_off - bytes, w);
                continue;
            }
            for (i = 0; i < w; ++i) {
                if (bpp == 2)
                    GB(G_ROW + i) = (o[i >> 2] >> ((3 - (i & 3)) * 2)) & 3;
                else if (o[i >> 3] & (0x80 >> (i & 7)))
                    GB(G_ROW + i) |= 1 << p;
            }
        }
        if (action != 3) {
            if (action != 2)
                px_read(cur_x, y, w, G_ROW2);
            for (i = 0; i < w; ++i) {
                uchar c = GB(G_ROW + i), s = GB(G_ROW2 + i);
                GB(G_ROW + i) = action == 0 ? c | s : action == 1 ? c & s
                              : action == 2 ? ~c & gm->max : c ^ s;
            }
        }
        px_write(cur_x, y, w, G_ROW);
    }
    px_end();
}

/* ------------------------------------------------------------------ */
/* DRAW */

static const char *p, *end;
static uchar signed_num;            /* the number had a sign */

static char next_char(void)
{
    char c;
    while (p < end && *p == ' ')
        ++p;
    if (p >= end)
        return 0;
    c = *p;
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

/* a number, or "=" and VARPTR$(variable); def if there is none */
static int number(int need, int def)
{
    char c = next_char();
    long v = 0;
    int neg = 0, digits = 0;
    signed_num = 0;
    if (c == '=') {
        const int *x;
        uchar type;
        if (end - p < 4)
            rt_error(E_FUNC);
        type = p[1];
        x = *(const int **)(p + 2);
        p += 4;
        if (type == 2)
            return *x;
        if (type != 4)
            rt_error(type == 8 ? E_OVERFLOW : E_FUNC);
        v = g_round((const float *)x);
        if (v < -32768L || v > 32767)
            rt_error(E_OVERFLOW);
        return (int)v;
    }
    if (c == '+' || c == '-') {
        signed_num = 1;
        neg = c == '-';
        ++p;
    }
    for (;; ++p) {
        while (p < end && *p == ' ')
            ++p;
        if (p >= end || *p < '0' || *p > '9')
            break;
        digits = 1;
        v = v * 10 + (*p - '0');
        if (v > 32767)
            rt_error(E_FUNC);
    }
    if (!digits && (need || signed_num))
        rt_error(E_FUNC);
    if (p < end && *p == ';')       /* (one, and not after a variable) */
        ++p;
    if (!digits)
        return def;
    return neg ? -(int)v : (int)v;
}

static int scaled(int n)
{
    return (int)((long)n * draw_scale / 4);
}

static void go(long x, long y, int hide, int back_again)
{
    if (x < -32768L || x > 32767 || y < -32768L || y > 32767)
        rt_error(E_OVERFLOW);
    if (!hide)
        gfx_line(cur_x, cur_y, x, y, atr, 0xFFFF);
    if (!back_again) {
        cur_x = (int)x;
        cur_y = (int)y;
        cur_moved();
    }
}

/* a relative move, scaled and turned */
static void move(int dx, int dy, int hide, int back_again)
{
    int v[2];
    v[0] = scaled(dx);
    v[1] = scaled(dy);
    if (draw_angle) {
        /* (cut, not rounded, for the 640-pixel modes) */
        unsigned long fix = gm->fix ? gm->fix - (gm->w == 640) : 65536UL;
        g_rot(draw_angle, v, &fix);
    }
    go((long)cur_x + v[0], (long)cur_y + v[1], hide, back_again);
}

static void draw(const char *s, ushort len, int depth)
{
    const char *save_p = p, *save_end = end;
    int hide = 0, again = 0;
    if (depth > 8)
        rt_error(E_FUNC);
    p = s;
    end = s + len;
    for (;;) {
        char c = next_char();
        int n, m, dx = 0, dy = 0;
        if (!c)
            break;
        ++p;
        switch (c) {
        case 'B':
            hide = 1;
            continue;
        case 'N':
            again = 1;
            continue;
        case 'U': dy = -1; break;
        case 'D': dy = 1; break;
        case 'L': dx = -1; break;
        case 'R': dx = 1; break;
        case 'E': dx = 1; dy = -1; break;
        case 'F': dx = 1; dy = 1; break;
        case 'G': dx = -1; dy = 1; break;
        case 'H': dx = -1; dy = -1; break;
        case 'M': {
            uchar rel;
            n = number(1, 0);
            rel = signed_num;
            if (next_char() != ',')
                rt_error(E_FUNC);
            ++p;
            m = number(1, 0);
            if (rel)
                move(n, m, hide, again);
            else
                go(n, m, hide, again);
            break;
        }
        case 'A':
            n = number(1, 0);
            if (n < 0 || n > 3)
                rt_error(E_FUNC);
            draw_angle = n * 90;
            break;
        case 'T':
            if (next_char() != 'A')
                rt_error(E_FUNC);
            ++p;
            n = number(1, 0);
            if (n < -360 || n > 360)
                rt_error(E_FUNC);
            draw_angle = n;
            break;
        case 'S':
            n = number(1, 0);
            if (n < 1 || n > 255)
                rt_error(E_FUNC);
            draw_scale = n;
            break;
        case 'C':
            atr = color_of(number(1, 0), con.attr);
            break;
        case 'P':
            n = number(1, 0);
            if (next_char() != ',')
                rt_error(E_FUNC);
            ++p;
            m = number(1, 0);
            gfx_paint(color_of(n, 0), color_of(m, 0));
            break;
        case 'X': {
            const SD *x;
            if (end - p < 3 || *p != 3)
                rt_error(E_FUNC);
            x = *(const SD **)(p + 1);
            p += 3;
            draw(x->p, x->len, depth + 1);
            break;
        }
        default:
            rt_error(E_FUNC);
        }
        if (dx || dy) {
            n = number(0, 1);
            move(dx * n, dy * n, hide, again);
        }
        hide = again = 0;
    }
    p = save_p;
    end = save_end;
}

#pragma aux (bcproc) B_DRAW "B$DRAW"
void __far B_DRAW(SD *s)
{
    need_gfx();
    draw(s->p, s->len, 0);
    px_end();
    str_done(s);
}
