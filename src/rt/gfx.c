/*
 * BASIC-16 runtime: graphics modes, points, LINE, CIRCLE, VIEW, WINDOW,
 * PALETTE. The pixels are those BC 7.1's runtime draws (observed): how a
 * line starts its error term, how it is clipped, where arcs end, how
 * coordinates are rounded.
 */
#include "gfx.h"

static const Mode modes[] = {
    { 1, 0x04, 320, 200, M_CGA4, 1, 2, 3, 1, 25, 25, 0xB800, 0, 54613, 16 },
    { 2, 0x06, 640, 200, M_CGA2, 1, 1, 1, 1, 25, 25, 0xB800, 0, 27307, 16 },
    { 7, 0x0D, 320, 200, M_PLANE, 4, 1, 15, 8, 25, 25, 0xA000, 0x200, 54613,
      16 },
    { 8, 0x0E, 640, 200, M_PLANE, 4, 1, 15, 4, 25, 25, 0xA000, 0x400, 27307,
      16 },
    { 9, 0x10, 640, 350, M_PLANE, 4, 1, 15, 2, 25, 43, 0xA000, 0x800, 47787,
      64 },
    { 10, 0x0F, 640, 350, M_PLANE, 2, 1, 3, 2, 25, 43, 0xA000, 0x800, 47787,
      9 },
    { 11, 0x11, 640, 480, M_PLANE, 1, 1, 1, 1, 30, 60, 0xA000, 0, 0, 0 },
    { 12, 0x12, 640, 480, M_PLANE, 4, 1, 15, 1, 30, 60, 0xA000, 0, 0, 0 },
    { 13, 0x13, 320, 200, M_BYTE, 1, 8, 255, 1, 25, 25, 0xA000, 0, 54613, 0 }
};
#define NMODES (sizeof(modes) / sizeof(modes[0]))

const Mode *gm;
int vx0, vy0, vx1, vy1;
static uchar view_on, view_abs;     /* VIEW; VIEW SCREEN */
static uchar win_on, win_abs;       /* WINDOW; WINDOW SCREEN */
static float wx0, wy0, wx1, wy1;
static double win_sx, win_sy, win_ix, win_iy;
int cur_x, cur_y, p2_x, p2_y;
int gfx_up(void) { return win_on && !win_abs; }
static float cur_wx, cur_wy, p2_wx, p2_wy;  /* in WINDOW's coordinates */
static uchar cur_w;                 /* cur_wx, cur_wy are right */
uchar atr;
int draw_scale = 4, draw_angle;
ushort gseg;
static uchar pal_saved;

void need_gfx(void)
{
    if (!gm)
        rt_error(E_FUNC);
}

uchar color_of(ushort c, uchar def)
{
    if (c == 0xFFFF)
        return def;
    if (gm->max == 255)
        return (uchar)c;
    return c > gm->max ? gm->max : (uchar)c;
}

void cur_moved(void)
{
    cur_w = 0;
}

static void draw_reset(void)
{
    draw_scale = 4;
    draw_angle = 0;
    atr = con.attr;
}

/* the last point goes to the center of the viewport */
static void center(void)
{
    cur_x = vx0 + ((vx1 - vx0 + 1) >> 1);
    cur_y = vy0 + ((vy1 - vy0 + 1) >> 1);
    cur_w = 0;
}

static void set_window(void)
{
    if (win_on) {
        g_scale(&wx0, &wx1, vx1 - vx0, &win_sx, &win_ix);
        g_scale(&wy0, &wy1, vy1 - vy0, &win_sy, &win_iy);
    }
}

static void full_view(void)
{
    view_on = view_abs = 0;
    vx0 = vy0 = 0;
    vx1 = gm->w - 1;
    vy1 = gm->h - 1;
}

/* ------------------------------------------------------------------ */
/* SCREEN */

static void set_mode(const Mode *m, uchar rows)
{
    if (!gseg && m) {
        gseg = dos_alloc(G_SIZE / 16);
        if (!gseg)
            rt_error(E_MEMORY);
    }
    gm = m;
    con.gfx = m != 0;
    con.page = 0;
    pal_saved = 0;
    if (m) {
        bios(m->bios, 0, 0, 0);
        if (rows != m->rows)
            bios(0x1123, 0, 0, rows);   /* 8 x 8 letters */
        con.attr = m->mode == 13 ? 15 : m->max;
    } else {
        bios(con.cols == 40 ? 1 : 3, 0, 0, 0);
        con.attr = 7;
        if (!con.cursor)
            bios(0x0100, 0, 0x2707, 0);
    }
    con_reset();
    con_setpos(0, 0);
    if (m) {
        win_on = 0;
        full_view();
        draw_reset();
        center();
    }
    if (con.keys)
        key_line();
}

static void rect(int x1, int y1, int x2, int y2, uchar c)
{
    int y;
    for (y = y1; y <= y2; ++y)
        px_hline(x1, x2, y, c);
    px_end();
}

static void cls(int n)
{
    if (n == 2) {
        con_clear(con.top, con.bot);
        con_setpos(con.top, 0);
        con_col0();
        return;
    }
    if (n == 0 || !view_on)
        rect(0, 0, gm->w - 1, gm->h - 1, 0);
    else
        rect(vx0, vy0, vx1, vy1, 0);
    draw_reset();
    center();
    if (n != 1) {
        if (con.keys)
            key_line();
        con_setpos(con.top, 0);
        con_col0();
    }
}

static const Mode *mode_no(int n)
{
    int i;
    for (i = 0; i < NMODES; ++i)
        if (modes[i].mode == n)
            return &modes[i];
    rt_error(E_FUNC);
    return 0;
}

/* WIDTH in graphics modes: another mode, or smaller letters */
static int width(int cols, int rows)
{
    const Mode *m = gm;
    if (cols == -1)
        cols = con.cols;
    if (cols != 40 && cols != 80)
        rt_error(E_FUNC);
    if (cols != con.cols) {
        if (cols == 80 && m->mode == 13)
            rt_error(E_FUNC);
        if (cols == 40 && m->mode > 9)
            rt_error(E_FUNC);
        m = mode_no(m->mode == 1 ? 2 : m->mode == 2 ? 1
                                 : m->mode == 7 ? 8 : 7);
        if (rows == -1)
            rows = 25;
    }
    if (rows == -1)
        rows = con.rows;
    if (rows != m->rows && rows != m->rows2)
        rt_error(E_FUNC);
    if (m != gm || rows != con.rows)
        set_mode(m, (uchar)rows);
    return 1;
}

static void pal_save(void);
static void set_reg(uchar attr, uchar v);

/* a color 0-15 for the palette registers of a 200-line mode */
static uchar rgbi(uchar c)
{
    return (c & 7) | ((c & 8) << 1);
}

static void range(int v, int max)
{
    if (v < 0 || v > max)
        rt_error(E_FUNC);
}

/* COLOR in graphics modes */
static void color(int n, const int *given, const int *v)
{
    uchar m = gm->mode;
    if (!n)
        return;
    if (m == 2 || m == 11)
        rt_error(E_FUNC);
    if (m == 1) {                   /* background, palette */
        if (given[0])
            range(v[0], 255);
        if (given[1])
            range(v[1], 255);
        if (given[0])
            bios(0x0B00, v[0] & 15, 0, 0);
        if (given[1])
            bios(0x0B00, 0x100 | (v[1] & 1), 0, 0);
        return;
    }
    if (given[2] || (given[1] && m > 10))
        rt_error(E_FUNC);
    if (given[0])
        range(v[0], gm->max);
    if (given[1]) {
        range(v[1], gm->pal - 1);
        pal_save();
        set_reg(0, m == 9 ? (uchar)v[1] : m == 10
                       ? (v[1] > 5 ? 0x18 : v[1] > 2 ? 8 : 0)
                       : rgbi((uchar)v[1]));
    }
    if (given[0])
        con.attr = (uchar)v[0];
}

#pragma aux (bcproc) scr_mode "*"
void __far scr_mode(ushort *args)
{
    int given[4], v[4], pages;
    const Mode *m;
    get_args(args, 4, given, v);
    con_init();
    m = given[0] ? (v[0] ? mode_no(v[0]) : 0) : gm;
    if (given[1])
        range(v[1], 255);
    pages = m ? m->pages : 8;
    if (given[2])
        range(v[2], pages - 1);
    if (given[3])
        range(v[3], pages - 1);
    gfx_cls = cls;
    gfx_color = color;
    gfx_width = width;
    if (m != gm)
        set_mode(m, m ? m->rows : 25);
    if (given[2] || given[3]) {
        if (given[2])
            con.page = (uchar)v[2];
        if (pages > 1)
            bios(0x0500 | (given[3] ? v[3] : con.page), 0, 0, 0);
        con.wrapped = 0;
    }
}

#pragma aux (bcproc) B_PCPY "B$PCPY"
void __far B_PCPY(int from, int to)
{
    int pages = (gm ? gm->pages : 8) - 1;
    con_init();
    range(from, pages);
    range(to, pages);
    if (from != to)
        px_copy(from, to);
}

/* ------------------------------------------------------------------ */
/* Points */

static int to_int(long v)
{
    if (v < -32768L || v > 32767L)
        rt_error(E_OVERFLOW);
    return (int)v;
}

static int map_x(const float *x)
{
    if (win_on)
        return to_int(vx0 + g_map(x, &wx0, &win_sx, 0));
    return to_int((view_abs ? 0 : vx0) + g_round(x));
}

static int map_y(const float *y)
{
    if (win_on)
        return to_int(vy0 + (win_abs ? g_map(y, &wy0, &win_sy, 0)
                                     : g_map(y, &wy1, &win_sy, 1)));
    return to_int((view_abs ? 0 : vy0) + g_round(y));
}

static void unmap_x(int x, float *w)
{
    g_inv(x - vx0, &win_ix, &wx0, 0, w);
}

static void unmap_y(int y, float *w)
{
    if (win_abs)
        g_inv(y - vy0, &win_iy, &wy0, 0, w);
    else
        g_inv(y - vy0, &win_iy, &wy1, 1, w);
}

static void need_cur_w(void)
{
    if (!cur_w) {
        unmap_x(cur_x, &cur_wx);
        unmap_y(cur_y, &cur_wy);
        cur_w = 1;
    }
}

/* the point (x, y), or that far from the last one */
static void point(float *x, float *y, int step, int second)
{
    int px, py;
    need_gfx();
    if (win_on) {
        if (step) {
            need_cur_w();
            g_add(x, &cur_wx);
            g_add(y, &cur_wy);
        }
        px = map_x(x);
        py = map_y(y);
    } else if (step) {
        px = to_int(cur_x + g_round(x));
        py = to_int(cur_y + g_round(y));
    } else {
        px = map_x(x);
        py = map_y(y);
    }
    if (second) {
        p2_x = px;
        p2_y = py;
        p2_wx = *x;
        p2_wy = *y;
    } else {
        cur_x = px;
        cur_y = py;
        cur_wx = *x;
        cur_wy = *y;
        cur_w = win_on;
    }
}

void take_p2(void)
{
    cur_x = p2_x;
    cur_y = p2_y;
    cur_wx = p2_wx;
    cur_wy = p2_wy;
    cur_w = win_on;
}

static void point_i(int x, int y, int step, int second)
{
    float fx, fy;
    g_float(x, &fx);
    g_float(y, &fy);
    point(&fx, &fy, step, second);
}

#pragma aux (bcproc) B_N1I2 "B$N1I2"
void __far B_N1I2(int x, int y) { point_i(x, y, 0, 0); }
#pragma aux (bcproc) B_N2I2 "B$N2I2"
void __far B_N2I2(int x, int y) { point_i(x, y, 0, 1); }
#pragma aux (bcproc) B_S1I2 "B$S1I2"
void __far B_S1I2(int x, int y) { point_i(x, y, 1, 0); }
#pragma aux (bcproc) B_S2I2 "B$S2I2"
void __far B_S2I2(int x, int y) { point_i(x, y, 1, 1); }
#pragma aux (bcproc) B_N1R4 "B$N1R4"
void __far B_N1R4(long x, long y) { point((float *)&x, (float *)&y, 0, 0); }
#pragma aux (bcproc) B_N2R4 "B$N2R4"
void __far B_N2R4(long x, long y) { point((float *)&x, (float *)&y, 0, 1); }
#pragma aux (bcproc) B_S1R4 "B$S1R4"
void __far B_S1R4(long x, long y) { point((float *)&x, (float *)&y, 1, 0); }
#pragma aux (bcproc) B_S2R4 "B$S2R4"
void __far B_S2R4(long x, long y) { point((float *)&x, (float *)&y, 1, 1); }

static int inside(long x, long y)
{
    return x >= vx0 && x <= vx1 && y >= vy0 && y <= vy1;
}

static void pset(uchar c)
{
    need_gfx();
    atr = c;
    if (inside(cur_x, cur_y)) {
        px_put(cur_x, cur_y, c);
        px_end();
    }
}

#pragma aux (bcproc) B_PSET "B$PSET"
void __far B_PSET(void) { pset(con.attr); }
#pragma aux (bcproc) B_PRST "B$PRST"
void __far B_PRST(void) { pset(0); }
#pragma aux (bcproc) B_PSTC "B$PSTC"
void __far B_PSTC(ushort c)
{
    need_gfx();
    pset(color_of(c, con.attr));
}

/* POINT(x, y) */
static int pixel(const float *x, const float *y)
{
    int px, py;
    need_gfx();
    px = map_x(x);
    py = map_y(y);
    return inside(px, py) ? px_get(px, py) : -1;
}

#pragma aux (bcproc) B_PNI2 "B$PNI2"
int __far B_PNI2(int x, int y)
{
    float fx, fy;
    g_float(x, &fx);
    g_float(y, &fy);
    return pixel(&fx, &fy);
}
#pragma aux (bcproc) B_PNR4 "B$PNR4"
int __far B_PNR4(long x, long y)
{
    return pixel((float *)&x, (float *)&y);
}

/* POINT(n), PMAP(v, n): the address of a SINGLE */
static float result;

#pragma aux (bcproc) B_PNT1 "B$PNT1"
float *__far B_PNT1(int n)
{
    range(n, 3);
    need_gfx();
    if (n >= 2 && win_on) {
        need_cur_w();
        result = n == 2 ? cur_wx : cur_wy;
    } else if (n & 1) {
        g_float(cur_y - (view_abs ? 0 : vy0), &result);
    } else {
        g_float(cur_x - (view_abs ? 0 : vx0), &result);
    }
    return &result;
}

#pragma aux (bcproc) B_PMAP "B$PMAP"
float *__far B_PMAP(long v, int n)
{
    float *f = (float *)&v;
    int cx;
    range(n, 3);
    need_gfx();
    switch (n) {
    case 0:
        g_float(map_x(f) - (view_abs ? 0 : vx0), &result);
        break;
    case 1:
        g_float(map_y(f) - (view_abs ? 0 : vy0), &result);
        break;
    case 2:
        cx = to_int(g_round(f) + (view_abs ? 0 : vx0));
        if (win_on)
            unmap_x(cx, &result);
        else
            g_float(cx - (view_abs ? 0 : vx0), &result);
        break;
    case 3:
        cx = to_int(g_round(f) + (view_abs ? 0 : vy0));
        if (win_on)
            unmap_y(cx, &result);
        else
            g_float(cx - (view_abs ? 0 : vy0), &result);
    }
    return &result;
}

/* ------------------------------------------------------------------ */
/* LINE */

static ushort style_at;             /* the next bit of the style */

static int out_code(long x, long y)
{
    return (x < vx0 ? 1 : x > vx1 ? 2 : 0) | (y < vy0 ? 4 : y > vy1 ? 8 : 0);
}

/*
 * A line goes from the smallest x. It is clipped first, then drawn between
 * the ends that are left; the error starts at a quarter of the length.
 * (The distance to the edge is an INTEGER, as with BC 7.1: a very long line
 * may not be drawn where it should be.)
 */
void gfx_line(long ax, long ay, long bx, long by, uchar c, ushort style)
{
    int i, x, y, dx, dy, sy, big, small, e, flat;
    if (ax > bx) {
        long t = ax;
        ax = bx;
        bx = t;
        t = ay;
        ay = by;
        by = t;
    }
    for (i = 0;; ++i) {
        int oa = out_code(ax, ay), ob = out_code(bx, by), o;
        long nx, ny, fx, fy, tx, ty;
        if (!(oa | ob))
            break;
        if ((oa & ob) || i == 8)
            return;
        o = oa ? oa : ob;
        fx = oa ? ax : bx;
        fy = oa ? ay : by;
        tx = oa ? bx : ax;
        ty = oa ? by : ay;
        if (o & 3) {
            nx = o & 1 ? vx0 : vx1;
            ny = fy + g_slope(ty - fy, tx - fx, (int)(nx - fx));
        } else {
            ny = o & 4 ? vy0 : vy1;
            nx = fx + g_slope(tx - fx, ty - fy, (int)(ny - fy));
        }
        if (oa) {
            ax = nx;
            ay = ny;
        } else {
            bx = nx;
            by = ny;
        }
    }
    x = (int)ax;
    y = (int)ay;
    dx = (int)bx - x;
    dy = (int)by - y;
    if (!dy && style == 0xFFFF) {
        px_hline(x, (int)bx, y, c);
        return;
    }
    sy = 1;
    if (dy < 0) {
        dy = -dy;
        sy = -1;
    }
    flat = dx >= dy;
    big = flat ? dx : dy;
    small = flat ? dy : dx;
    e = big ? (big - 1) >> 2 : 0;
    for (i = 0; i <= big; ++i) {
        if (style & (0x8000 >> style_at))
            px_put(x, y, c);
        style_at = (style_at + 1) & 15;
        e -= small;
        if (flat) {
            ++x;
            if (e < 0) {
                e += big;
                y += sy;
            }
        } else {
            y += sy;
            if (e < 0) {
                e += big;
                ++x;
            }
        }
    }
}

static long clamp(long v, long lo, long hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

#pragma aux (bcproc) B_LINE "B$LINE"
void __far B_LINE(ushort col, ushort style, int box)
{
    uchar c;
    long x1, y1, x2, y2;
    need_gfx();
    c = color_of(col, con.attr);
    atr = c;
    x1 = cur_x;
    y1 = cur_y;
    x2 = p2_x;
    y2 = p2_y;
    style_at = 0;
    if (box == 2) {
        long t;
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
        if (x2 >= vx0 && x1 <= vx1 && y2 >= vy0 && y1 <= vy1)
            rect((int)clamp(x1, vx0, vx1), (int)clamp(y1, vy0, vy1),
                 (int)clamp(x2, vx0, vx1), (int)clamp(y2, vy0, vy1), c);
    } else if (box) {
        /* (the style goes on from one side to the next) */
        gfx_line(x1, y2, x2, y2, c, style);
        gfx_line(x1, y1, x2, y1, c, style);
        gfx_line(x2, y1, x2, y2, c, style);
        gfx_line(x1, y1, x1, y2, c, style);
    } else {
        gfx_line(x1, y1, x2, y2, c, style);
    }
    px_end();
    take_p2();
}

/* ------------------------------------------------------------------ */
/* CIRCLE */

static long c_start, c_end, c_aspect;   /* SINGLEs */
static uchar c_given;               /* 1 start, 2 end, 4 aspect */

#pragma aux (bcproc) B_CSTT "B$CSTT"
void __far B_CSTT(long a) { c_start = a; c_given |= 1; }
#pragma aux (bcproc) B_CSTO "B$CSTO"
void __far B_CSTO(long a) { c_end = a; c_given |= 2; }
#pragma aux (bcproc) B_CASP "B$CASP"
void __far B_CASP(long a) { c_aspect = a; c_given |= 4; }

static unsigned long fix_x, fix_y;  /* x 65536 */
static int last_x, last_y;          /* the last point of an octant */

static long fixed(int v, unsigned long f)
{
    return (long)(((unsigned long)v * f + 32768UL) >> 16);
}

/* the point (x, y), x <= y, of octant o (from 0, counterclockwise), on
   the screen */
static void octant_point(int o, int x, int y, long *px, long *py)
{
    int swap = ((o + 1) >> 1) & 1;  /* 1, 2, 5, 6: x is horizontal */
    long h = fixed(swap ? x : y, fix_x), v = fixed(swap ? y : x, fix_y);
    *px = cur_x + (o >= 2 && o <= 5 ? -h : h);
    *py = cur_y + (o >= 4 ? v : -v);
}

/* places on the circle, in order: odd octants go backwards */
static long place(int o, int x)
{
    return ((long)o << 16) + (o & 1 ? 40000L - x : x);
}

typedef struct End {
    int o, x;                       /* where the arc ends */
    long at;                        /* its place */
    long count;                     /* for the order of the two ends */
    uchar line;                     /* with a line to the center */
} End;

static void arc_end(End *e, const long *t, int r, int per, int is_end)
{
    int o, m, tight = last_y == last_x + 1;
    uchar neg = (((ushort *)t)[1] & 0x8000) != 0;
    o = g_oct((const float *)t, r, &m);
    e->count = o & 1 ? (o + 1L) * per - m : (long)o * per + m;
    e->line = neg;
    if (neg) {
        if (tight && per == last_x && (o & 1) && m == last_x)
            --o;
        if (m > last_x && !(o & 1))
            ++o;
    } else if (!(o & 1) == is_end) {
        /* near the diagonal, the arc goes one point further */
        if (tight && per == last_x && m >= last_x - 1)
            ++m;
        if (m > last_x)
            o += is_end ? 1 : -1;
    }
    if (m > last_x)
        m = last_x;
    e->o = o;
    e->x = m;
    e->at = place(o, m);
}

/* the next point of an octant: y = r, x = 0 first */
static void next_point(int *x, int *y, long *s)
{
    *s += 2L * *x + 1;
    ++*x;
    if (*s >= *y) {
        *s -= 2L * *y - 1;
        --*y;
    }
}

#pragma aux (bcproc) B_CIRC "B$CIRC"
void __far B_CIRC(long radius, ushort col)
{
    static const unsigned long two_pi = 0x40C90FDBUL;
    static const unsigned long half = 0x3F3504F3UL;     /* sqr(1/2) */
    uchar given = c_given, c;
    int r, x, y, o, arc, wrap = 0;
    long s, lo = 0, hi = 0;
    End a, b;
    c_given = 0;
    need_gfx();
    if (radius < 0 && (radius & 0x7FFFFFFFL))
        rt_error(E_FUNC);
    if (win_on) {
        static const float zero = 0;
        r = to_int(g_map((float *)&radius, &zero, &win_sx, 0));
    } else {
        r = to_int(g_round((float *)&radius));
    }
    if (((given & 1) && (c_start & 0x7FFFFFFFL) > two_pi) ||
        ((given & 2) && (c_end & 0x7FFFFFFFL) > two_pi))
        rt_error(E_FUNC);
    fix_x = 65536UL;
    fix_y = gm->fix ? gm->fix : 65536UL;
    if (given & 4) {
        static const float one = 1;
        c_aspect &= 0x7FFFFFFFL;    /* (the sign does not count) */
        if (g_cmp((float *)&c_aspect, &one) > 0) {
            fix_y = 65536UL;
            fix_x = g_fix((float *)&c_aspect, 1);
        } else {
            fix_y = g_fix((float *)&c_aspect, 0);
        }
    }
    c = color_of(col, con.attr);
    atr = c;
    arc = given & 3;
    if (arc) {
        unsigned long h = half;
        double d;
        int per;
        x = 0;
        y = r;
        s = 0;
        while (x <= y) {
            last_x = x;
            last_y = y;
            next_point(&x, &y, &s);
        }
        /* the points of an octant: r / sqr(2) */
        {
            float zero, fr;
            double inv;
            g_float(0, &zero);
            g_float(1, &fr);
            g_scale(&zero, &fr, r, &d, &inv);
            per = (int)g_map((float *)&h, &zero, &d, 0);
        }
        if (!(given & 1))
            c_start = 0;
        if (!(given & 2))
            c_end = (long)two_pi;
        arc_end(&a, &c_start, r, per, 0);
        arc_end(&b, &c_end, r, per, 1);
        wrap = a.count > b.count;
        lo = a.at;
        hi = b.at;
        if (!wrap && lo > hi) {
            lo = b.at;
            hi = a.at;
        }
    }
    x = 0;
    y = r;
    s = 0;
    while (x <= y) {
        for (o = 0; o < 8; ++o) {
            long px, py;
            if (arc) {
                long at = place(o, x);
                if (wrap ? at < lo && at > hi : at < lo || at > hi)
                    continue;
            }
            octant_point(o, x, y, &px, &py);
            if (inside(px, py))
                px_put((int)px, (int)py, c);
            if (arc) {
                if (a.line && o == a.o && x == a.x) {
                    a.line = 0;
                    gfx_line(cur_x, cur_y, px, py, c, 0xFFFF);
                }
                if (b.line && o == b.o && x == b.x) {
                    b.line = 0;
                    gfx_line(cur_x, cur_y, px, py, c, 0xFFFF);
                }
            }
        }
        next_point(&x, &y, &s);
    }
    px_end();
}

/* ------------------------------------------------------------------ */
/* VIEW, WINDOW */

#pragma aux (bcproc) B_VEW0 "B$VEW0"
void __far B_VEW0(void)
{
    need_gfx();
    full_view();
    set_window();
    draw_reset();
    center();
}

#pragma aux (bcproc) B_VIEW "B$VIEW"
void __far B_VIEW(int x1, int y1, int x2, int y2, ushort c, ushort border,
                  int absolute)
{
    int t;
    need_gfx();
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
    if (x1 < 0 || y1 < 0 || x2 >= (int)gm->w || y2 >= (int)gm->h ||
        x1 == x2 || y1 == y2)
        rt_error(E_FUNC);
    if (border != 0xFFFF) {
        /* around the viewport, where the screen has room */
        uchar b = color_of(border, 0);
        full_view();
        style_at = 0;
        gfx_line(x1 - 1, y1 - 1, x2 + 1, y1 - 1, b, 0xFFFF);
        gfx_line(x1 - 1, y2 + 1, x2 + 1, y2 + 1, b, 0xFFFF);
        gfx_line(x1 - 1, y1 - 1, x1 - 1, y2 + 1, b, 0xFFFF);
        gfx_line(x2 + 1, y1 - 1, x2 + 1, y2 + 1, b, 0xFFFF);
    }
    if (c != 0xFFFF)
        rect(x1, y1, x2, y2, color_of(c, 0));
    px_end();
    vx0 = x1;
    vy0 = y1;
    vx1 = x2;
    vy1 = y2;
    view_on = 1;
    view_abs = absolute != 0;
    set_window();
    draw_reset();
    center();
}

#pragma aux (bcproc) B_WIN0 "B$WIN0"
void __far B_WIN0(void)
{
    need_gfx();
    win_on = cur_w = 0;
}

#pragma aux (bcproc) B_WIND "B$WIND"
void __far B_WIND(long x1, long y1, long x2, long y2, int absolute)
{
    int cx, cy;
    need_gfx();
    cx = g_cmp((float *)&x1, (float *)&x2);
    cy = g_cmp((float *)&y1, (float *)&y2);
    if (!cx)
        win_on = cur_w = 0;         /* (only then, with BC 7.1) */
    if (!cx || !cy)
        rt_error(E_FUNC);
    *(long *)&wx0 = cx < 0 ? x1 : x2;
    *(long *)&wx1 = cx < 0 ? x2 : x1;
    *(long *)&wy0 = cy < 0 ? y1 : y2;
    *(long *)&wy1 = cy < 0 ? y2 : y1;
    win_abs = absolute != 0;
    win_on = 1;
    cur_w = 0;
    set_window();
}

/* ------------------------------------------------------------------ */
/* PALETTE */

static void video(ushort ax, ushort bx, ushort cx, ushort dx, ushort es)
{
    Regs r;
    r.ax = ax;
    r.bx = bx;
    r.cx = cx;
    r.dx = dx;
    r.bp = 0;
    r.ds = rt_ds;
    r.es = es;
    rt_intr(0x10, &r);
}

/* the palette before the first change, for PALETTE without arguments */
static void pal_save(void)
{
    if (pal_saved)
        return;
    if (!gseg) {
        gseg = dos_alloc(G_SIZE / 16);
        if (!gseg)
            rt_error(E_MEMORY);
    }
    pal_saved = 1;
    video(0x1009, 0, 0, G_PAL, gseg);
    video(0x1017, 0, 256, G_PAL + 17, gseg);
}

static void set_reg(uchar attr, uchar v)
{
    video(0x1000, (v << 8) | attr, 0, 0, rt_ds);
}

#pragma aux (bcproc) B_PAL0 "B$PAL0"
void __far B_PAL0(void)
{
    if (!pal_saved)
        return;
    video(0x1002, 0, 0, G_PAL, gseg);
    video(0x1012, 0, 256, G_PAL + 17, gseg);
}

static void palette(int a, long c)
{
    int colors = gm ? gm->max + 1 : 16, limit = gm ? gm->pal : 64;
    if (colors != 256 && (a < 0 || a >= colors))
        rt_error(E_FUNC);
    if (c == -1)
        return;
    if (!limit) {
        ushort dac = a & 0xFF;
        if (c & 0xFFC0C0C0UL)
            rt_error(E_FUNC);
        pal_save();
        if (colors == 2) {          /* white is color 15, as with QBX */
            dac = a ? 15 : 0;
            set_reg((uchar)a, (uchar)dac);
        } else if (colors != 256) {
            dac = GB(G_PAL + dac);
        }
        video(0x1010, dac, (ushort)c & 0x3F00 | (ushort)(c >> 16),
              ((ushort)c & 0x3F) << 8, rt_ds);
        return;
    }
    if (c < 0 || c >= limit)
        rt_error(E_FUNC);
    pal_save();
    if (limit == 16)
        c = rgbi((uchar)c);
    else if (limit == 9)
        c = c > 5 ? 0x18 : c > 2 ? 8 : 0;
    set_reg((uchar)a, (uchar)c);
}

#pragma aux (bcproc) B_PAL2 "B$PAL2"
void __far B_PAL2(int a, long c)
{
    palette(a, c);
}

/* the bytes of an array from an element to its end */
unsigned long arr_left(const AD *d, ushort seg, ushort off)
{
    unsigned long n = d->esize, used;
    int i;
    for (i = 0; i < d->ndims; ++i)
        n *= d->dims[i * 2];
    used = (((unsigned long)(ushort)(seg - d->seg)) << 4) +
           (long)off - (long)d->off;
    return used > n ? 0 : n - used;
}

#pragma aux (bcproc) B_PALU "B$PALU"
void __far B_PALU(ushort seg, ushort off, const AD *d)
{
    int colors = gm ? gm->max + 1 : 16, i;
    ushort size = d->esize;
    if ((size != 2 && size != 4) || (size == 2 && gm && !gm->pal) ||
        arr_left(d, seg, off) < (unsigned long)colors * size)
        rt_error(E_FUNC);
    for (i = 0; i < colors; ++i) {
        void __far *p = MK_FP(seg, off);
        palette(i, size == 2 ? *(int __far *)p : *(long __far *)p);
        off += size;
    }
}
