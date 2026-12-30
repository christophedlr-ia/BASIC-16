/*
 * BASIC-16 runtime: the console through the BIOS: PRINT to the screen,
 * CLS, LOCATE, COLOR, WIDTH, VIEW PRINT, CSRLIN, POS, SCREEN(r, c),
 * INKEY$, KEY ON / LIST, BEEP.
 *
 * As BC 7.1's runtime does (observed): the text scrolls in lines 1 to 24
 * (or VIEW PRINT's window), the last line is only reached with LOCATE;
 * filling a line moves the cursor to the next one at once, and a new line
 * printed just after that is ignored.
 */
#include "screen.h"

Con con = { 7, 0, 0, 80, 25, 0, 23, 0, 0, 0, 0, 0 };
uchar con_row, con_col;
void (*gfx_cls)(int n);
uchar soft_keys[12][16];

ushort bios(ushort ax, ushort bx, ushort cx, ushort dx)
{
    Regs r;
    r.ax = ax;
    r.bx = bx;
    r.cx = cx;
    r.dx = dx;
    r.bp = 0;
    r.ds = r.es = rt_ds;
    rt_intr(0x10, &r);
    con_row = (uchar)(r.dx >> 8);
    con_col = (uchar)r.dx;
    return r.ax;
}

#define BDA(o) (*(uchar __far *)MK_FP(0x40, o))

static uchar at_mode, at_rows, started; /* the screen before the program */

static int changed(void)
{
    return BDA(0x49) != at_mode || BDA(0x84) != at_rows;
}

/* The end of the program (observed with QBX): when the mode or the number
   of rows is not the one it started with, that mode is set again, which
   clears the screen; else the screen is left as it is */
static void con_end(void)
{
    started = 0;
    if (!changed())
        return;
    bios(at_mode, 0, 0, 0);
    if (at_rows > 24 && at_mode != 7)
        bios(0x1112, 0, 0, 0);          /* 8 x 8 letters */
}

/* after a fatal error's message, which con_end would clear at once */
static void con_wait(void)
{
    static const char __based(__segname("B16_TEXT")) text[] =
        "Hit any key to return to system";
    const char __far *p = text;
    if (changed() && con_in()) {
        out_newline();
        while (*p)
            out_char(*p++);
        con_key(1);
    }
}

/* what the BIOS says of the screen, at the first use */
void con_init(void)
{
    if (con.init)
        return;
    con.init = 1;
    if (!started) {
        started = 1;
        if (BDA(0x49) > 3 && BDA(0x49) != 7)
            bios(3, 0, 0, 0);           /* left by another program */
        at_mode = BDA(0x49);
        at_rows = BDA(0x84);
        rt_on_exit(con_end);
        scr_wait = con_wait;
    }
    con.cols = BDA(0x4A);
    con.rows = BDA(0x84) >= 24 && BDA(0x84) < 60 ? BDA(0x84) + 1 : 25;
    con.page = BDA(0x62);
    con.bot = con.rows - 2;
}

/* PRINT starts at the first column (a file keeps its own column) */
void con_col0(void)
{
    if (con_out())
        scr_dev.col = 0;
}

void con_reset(void)
{
    con.init = 0;
    con_init();
    con.top = 0;
    con.view = 0;
    con.wrapped = 0;
    scr_dev.width = con.cols;
    con_col0();
}

void con_getpos(void)
{
    con_init();
    bios(0x0300, con.page << 8, 0, 0);
}

void con_setpos(uchar row, uchar col)
{
    con_init();
    bios(0x0200, con.page << 8, 0, (row << 8) | col);
    con.wrapped = 0;
}

static uchar fill(void)
{
    return con.gfx ? 0 : con.attr;
}

void con_clear(uchar top, uchar bot)
{
    bios(0x0600, fill() << 8, top << 8, (bot << 8) | (con.cols - 1));
}

/* the cursor goes to the start of the next line; the window scrolls */
static void next_line(uchar *row, uchar *col)
{
    *col = 0;
    if (*row == con.bot || *row > con.bot) {
        bios(0x0601, fill() << 8, con.top << 8,
             (con.bot << 8) | (con.cols - 1));
        *row = con.bot;
    } else {
        ++*row;
    }
}

void con_write(const char *p, ushort n)
{
    uchar row, col, wrapped;
    ushort i;
    if (!n)
        return;
    con_getpos();
    row = con_row;
    col = con_col;
    wrapped = con.wrapped;
    for (i = 0; i < n; ++i) {
        uchar c = p[i];
        uchar w = wrapped;
        wrapped = 0;
        switch (c) {
        case 13:
            if (i + 1 < n && p[i + 1] == 10)
                ++i;
            /* fall into */
        case 10:
            if (!w)
                next_line(&row, &col);
            continue;
        case 7:
            bios(0x0E07, con.page << 8, 0, 0);
            continue;
        case 9:
            do {
                bios(0x0200, con.page << 8, 0, (row << 8) | col);
                bios(0x0920, (con.page << 8) | con.attr, 1, 0);
                ++col;
            } while ((col & 7) && col < con.cols);
            break;
        case 11:
            row = con.top;
            col = 0;
            continue;
        case 12:
            con_clear(con.top, con.bot);
            row = con.top;
            col = 0;
            continue;
        case 28:
            ++col;
            break;
        case 29:
            if (col)
                --col;
            continue;
        case 30:
            if (row > con.top)
                --row;
            continue;
        case 31:
            if (row < con.bot)
                ++row;
            continue;
        default:
            bios(0x0200, con.page << 8, 0, (row << 8) | col);
            bios(0x0900 | c, (con.page << 8) | con.attr, 1, 0);
            ++col;
        }
        if (col >= con.cols) {
            next_line(&row, &col);
            wrapped = 1;
        }
    }
    con_setpos(row, col);
    con.wrapped = wrapped;
    scr_dev.col = col;
}

/* ------------------------------------------------------------------ */
/* Statements */

/*
 * SCREEN, COLOR, LOCATE: args[0] is the count of words, above it each
 * argument from the last one: its value then 1, or 0. Fills given[] and
 * v[] in source order.
 */
int get_args(const ushort *args, int max, int *given, int *v)
{
    int i = args[0], n = 0;
    while (i > 0 && n < max) {
        given[n] = args[i--] != 0;
        v[n] = given[n] ? (int)args[i--] : 0;
        ++n;
    }
    for (i = n; i < max; ++i)
        given[i] = v[i] = 0;
    return n;
}

/* CLS [n] (-1 when omitted) */
#pragma aux (bcproc) B_SCLS "B$SCLS"
void __far B_SCLS(int n)
{
    if (n < -1 || n > 2)
        rt_error(E_FUNC);
    con_init();
    if (gfx_cls && con.gfx) {
        gfx_cls(n);
        return;
    }
    if (n == 1)
        return;
    if (n == 0 || (n == -1 && !con.view)) {
        con_clear(0, con.rows - 1);
        if (con.keys)
            key_line();
    } else {
        con_clear(con.top, con.bot);
    }
    con_setpos(con.top, 0);
    con_col0();
}

void (*snd_wait)(void);             /* sound.c: until nothing plays */

#pragma aux (bcproc) B_BEEP "B$BEEP"
void __far B_BEEP(void)
{
    if (snd_wait)
        snd_wait();
    bios(0x0E07, 0, 0, 0);
}

static void cursor_shape(ushort cx)
{
    bios(0x0100, 0, cx, 0);
}

static void color_text(const int *given, const int *v)
{
    if (given[0]) {
        if (v[0] < 0 || v[0] > 31)
            rt_error(E_FUNC);
        con.attr = (uchar)((con.attr & 0x70) | (v[0] & 15) |
                           ((v[0] & 16) << 3));
    }
    if (given[1]) {
        if (v[1] < 0 || v[1] > 15)
            rt_error(E_FUNC);
        con.attr = (uchar)((con.attr & 0x8F) | ((v[1] & 7) << 4));
    }
    if (given[2]) {
        if (v[2] < 0 || v[2] > 15)
            rt_error(E_FUNC);
        bios(0x0B00, v[2], 0, 0);
    }
}

void (*gfx_color)(int n, const int *given, const int *v);

#pragma aux (bcproc) scr_args "*"
void __far scr_args(ushort *args, int which)
{
    int given[5], v[5], n;
    n = get_args(args, 5, given, v);
    con_init();
    if (which) {
        if (con.gfx && gfx_color)
            gfx_color(n, given, v);
        else if (!n)
            rt_error(E_FUNC);
        else
            color_text(given, v);
        return;
    }
    /* LOCATE row, col, cursor, start, stop */
    con_getpos();
    if (given[0]) {
        /* in the window, or the last line */
        if (v[0] < 1 || v[0] > con.rows || (v[0] == con.rows && con.keys) ||
            (v[0] != con.rows && (v[0] <= con.top || v[0] - 1 > con.bot)))
            rt_error(E_FUNC);
    } else {
        v[0] = con_row + 1;
    }
    if (given[1]) {
        if (v[1] < 1 || v[1] > con.cols)
            rt_error(E_FUNC);
    } else {
        v[1] = con_col + 1;
    }
    if ((given[2] && (v[2] < 0 || v[2] > 1)) ||
        (given[3] && (v[3] < 0 || v[3] > 31)) ||
        (given[4] && (v[4] < 0 || v[4] > 31)))
        rt_error(E_FUNC);
    if (given[0] || given[1]) {
        if (v[1] > con.cols)
            v[1] = con.cols;
        con_setpos((uchar)(v[0] - 1), (uchar)(v[1] - 1));
        if (con_out())
            scr_dev.col = v[1] - 1;
    }
    if (given[2])
        con.cursor = (uchar)v[2];
    if (given[2] || given[3]) {
        if (!given[3]) {
            v[3] = 6;
            v[4] = 7;
        } else if (!given[4]) {
            v[4] = v[3];
        }
        cursor_shape(con.cursor ? (v[3] << 8) | v[4] : 0x2707);
    }
}

/* VIEW PRINT a TO b; FFFFh, FFFFh without them */
#pragma aux (bcproc) B_VWPT "B$VWPT"
void __far B_VWPT(int a, int b)
{
    con_init();
    if (a == -1 && b == -1) {
        con.top = 0;
        con.bot = con.rows - 2;
        con.view = 0;
    } else {
        if (a < 1 || b < a || b > con.rows)
            rt_error(E_FUNC);
        con.top = (uchar)(a - 1);
        con.bot = (uchar)(b - 1);
        con.view = 1;
    }
    con_setpos(con.top, 0);
    scr_dev.col = 0;
}

#pragma aux (bcproc) B_CSRL "B$CSRL"
int __far B_CSRL(void)
{
    con_getpos();
    return con_row + 1;
}

/* POS(n): the column of the cursor (also when PRINT writes to a file) */
#pragma aux (bcproc) B_FPOS "B$FPOS"
int __far B_FPOS(int n)
{
    (void)n;
    con_getpos();
    return con_col + 1;
}

/* SCREEN(row, col, z): the character, or its attribute */
#pragma aux (bcproc) B_FSCN "B$FSCN"
int __far B_FSCN(int row, int col, int z)
{
    ushort ax;
    uchar r, c, w = con.wrapped;
    con_init();
    if (row < 1 || row > con.rows || col < 1 || col > con.cols)
        rt_error(E_FUNC);
    con_getpos();
    r = con_row;
    c = con_col;
    con_setpos((uchar)(row - 1), (uchar)(col - 1));
    ax = bios(0x0800, con.page << 8, 0, 0);
    con_setpos(r, c);
    con.wrapped = w;
    return z ? ax >> 8 : ax & 0xFF;
}

static int has_vga(void)
{
    Regs r;
    r.ax = 0x1A00;
    r.bx = r.cx = r.dx = r.bp = 0;
    r.ds = r.es = rt_ds;
    rt_intr(0x10, &r);
    return (r.ax & 0xFF) == 0x1A;
}

int (*gfx_width)(int cols, int rows);   /* 1: done */

/* WIDTH [c] [, r]: FFFFh when omitted */
#pragma aux (bcproc) B_WIDT "B$WIDT"
void __far B_WIDT(int cols, int rows)
{
    int font;
    con_init();
    if (con.gfx && gfx_width && gfx_width(cols, rows))
        return;
    if (cols == -1)
        cols = con.cols;
    if (rows == -1)
        rows = con.rows;
    if ((cols != 40 && cols != 80) ||
        (rows != 25 && rows != 43 && rows != 50))
        rt_error(E_FUNC);
    if (cols == con.cols && rows == con.rows)
        return;
    font = rows == 25 ? 0 : 0x1112;
    if (has_vga())
        /* 200, 350 or 400 scan lines */
        bios(rows == 43 ? 0x1201 : 0x1202, 0x30, 0, 0);
    bios(cols == 40 ? 1 : 3, 0, 0, 0);
    if (font)
        bios(font, 0, 0, 0);
    con_reset();
    if (!con.cursor)
        cursor_shape(0x2707);
    con_clear(0, con.rows - 1);
    if (con.keys)
        key_line();
    con_setpos(0, 0);
}

/* ------------------------------------------------------------------ */
/* The keyboard */

static ushort ioctl_info(ushort h);
#pragma aux ioctl_info = "mov ax,4400h" "int 21h" "sbb ax,ax" "not ax" \
    "and ax,dx" parm [bx] value [ax] modify [dx]

int con_in(void)
{
    static int state = -1;
    if (state < 0)
        state = (ioctl_info(0) & 0x81) == 0x81;
    return state;
}

static ushort bios_key(ushort ax);  /* 1: AX = 0 without a key */
#pragma aux bios_key = "int 16h" "jnz have" "xor ax,ax" "have:" \
    parm [ax] value [ax]
static ushort bios_get(ushort ax);
#pragma aux bios_get = "int 16h" parm [ax] value [ax]
static void dos_idle(void);
#pragma aux dos_idle = "int 28h" "mov ah,0Bh" "int 21h" modify [ax]

static uchar pend_key, pend_at;     /* a soft key being typed */

int con_key(int wait)
{
    ushort k, enh = (BDA(0x96) & 0x10) ? 0x1000 : 0;
    uchar c, s;
    for (;;) {
        if (pend_key) {
            uchar *t = soft_keys[pend_key - 1];
            if (pend_at < t[0])
                return t[++pend_at];
            pend_key = 0;
        }
        dos_idle();                 /* (Ctrl+C ends the program) */
        k = bios_key(0x0100 + enh);
        if (!k) {
            if (!wait)
                return -1;
            continue;
        }
        k = bios_get(enh);
        c = (uchar)k;
        s = (uchar)(k >> 8);
        if (c && !(c == 0xE0 && s))
            return c;
        if (s >= 0x3B && s <= 0x44)
            pend_key = s - 0x3B + 1;
        else if (s == 0x85 || s == 0x86)
            pend_key = s - 0x85 + 11;
        if (pend_key && soft_keys[pend_key - 1][0]) {
            pend_at = 0;
            continue;
        }
        pend_key = 0;
        return 256 + s;
    }
}

#pragma aux (bcproc) B_INKY "B$INKY"
SD *__far B_INKY(void)
{
    int k = con_key(0);
    char c[2];
    if (k < 0)
        return str_temp(0);
    c[0] = (char)k;
    if (k < 256)
        return str_make(c, 1);
    c[0] = 0;
    c[1] = (char)k;
    return str_make(c, 2);
}

/* KEY n, s$ for the soft keys: event.c has the user-defined ones */
int (*key_define)(int n, SD *s);

#pragma aux (bcproc) B_KMAP "B$KMAP"
void __far B_KMAP(int n, SD *s)
{
    ushort i, k;
    if (n == 30 || n == 31)
        n -= 19;
    else if (n >= 15 && n <= 26) {
        if (key_define)
            key_define(n, s);
        str_done(s);
        return;
    } else if (n < 1 || n > 10)
        rt_error(E_FUNC);
    k = s->len > 15 ? 15 : s->len;
    soft_keys[n - 1][0] = (uchar)k;
    for (i = 0; i < k; ++i)
        soft_keys[n - 1][i + 1] = s->p[i];
    str_done(s);
    if (con.keys)
        key_line();
}

/* the soft keys on the last line: a digit and 6 characters each */
void key_line(void)
{
    uchar row, col, w = con.wrapped, save = con.attr;
    ushort i, k, n;
    con_getpos();
    row = con_row;
    col = con_col;
    n = con.cols / 8;
    con_clear(con.rows - 1, con.rows - 1);
    for (i = 0; i < n && i < 10; ++i) {
        ushort at = i * 8;
        bios(0x0200, con.page << 8, 0, ((con.rows - 1) << 8) | at++);
        if (i == 9) {
            bios(0x0931, (con.page << 8) | con.attr, 1, 0);
            bios(0x0200, con.page << 8, 0, ((con.rows - 1) << 8) | at++);
            bios(0x0930, (con.page << 8) | con.attr, 1, 0);
        } else {
            bios(0x0931 + i, (con.page << 8) | con.attr, 1, 0);
        }
        for (k = 0; k < soft_keys[i][0] && k < 6; ++k) {
            uchar c = soft_keys[i][k + 1];
            if (c == 13)
                c = 27;             /* an arrow */
            bios(0x0200, con.page << 8, 0, ((con.rows - 1) << 8) | at++);
            bios(0x0900 | c, (con.page << 8) | (con.gfx ? con.attr : 0x70),
                 1, 0);
        }
    }
    con.attr = save;
    con_setpos(row, col);
    con.wrapped = w;
}

/* KEY ON (1), OFF (0), LIST (2) */
#pragma aux (bcproc) B_KFUN "B$KFUN"
void __far B_KFUN(int what)
{
    int i;
    if (what == 2) {
        for (i = 0; i < 12; ++i) {
            char name[4];
            ushort k;
            name[0] = 'F';
            name[1] = (char)(i < 9 ? '1' + i : '1');
            name[2] = (char)(i < 9 ? ' ' : '0' + i - 9);
            name[3] = ' ';
            out_bytes(name, 4);
            for (k = 0; k < soft_keys[i][0]; ++k)
                out_char(soft_keys[i][k + 1] == 13 ? 27
                                                   : soft_keys[i][k + 1]);
            out_newline();
        }
        return;
    }
    con_init();
    con.keys = (uchar)what;
    if (what)
        key_line();
    else
        con_clear(con.rows - 1, con.rows - 1);
}

/* reads a line from the keyboard (INPUT, LINE INPUT) */
ushort con_line(char *buf, ushort max)
{
    ushort n = 0;
    if (!con.cursor)
        cursor_shape(0x0607);
    for (;;) {
        int k = con_key(1);
        char c = (char)k;
        if (k == 13)
            break;
        if (k == 8 || k == 256 + 0x4B) {
            if (n) {
                --n;
                con_getpos();
                if (con_col)
                    --con_col;
                else if (con_row) {
                    --con_row;
                    con_col = con.cols - 1;
                }
                con_setpos(con_row, con_col);
                bios(0x0920, (con.page << 8) | con.attr, 1, 0);
            }
            continue;
        }
        if (k == 27) {
            while (n) {
                --n;
                con_getpos();
                if (con_col)
                    --con_col;
                con_setpos(con_row, con_col);
                bios(0x0920, (con.page << 8) | con.attr, 1, 0);
            }
            continue;
        }
        if (k > 255 || n >= max || k < 32 && k != 9 && k != 10)
            continue;
        buf[n++] = c;
        con_write(&c, 1);
    }
    con_getpos();
    scr_dev.col = con_col;
    if (!con.cursor)
        cursor_shape(0x2707);
    return n;
}
