/*
 * BASIC-16 runtime: STICK, STRIG and PEN, through the BIOS.
 */
#include "rt.h"

/* the buttons: bit 0 stick A lower, 1 B lower, 2 A upper, 3 B upper
   (STRIG(0), (2), (4), (6)); 1: pressed */
ushort joy_buttons(void)
{
    Regs r;
    ushort b;
    r.ax = 0x8400;
    r.dx = 0;
    r.bx = r.cx = r.bp = 0;
    r.ds = r.es = rt_ds;
    if (rt_intr(0x15, &r))
        return 0;
    b = ~(r.ax >> 4) & 15;
    return (b & 9) | ((b & 2) << 1) | ((b & 4) >> 1);
}

/* STICK(n): 0 reads all four coordinates, and gives the first one */
#pragma aux (bcproc) B_STIK "B$STIK"
int __far B_STIK(int n)
{
    static ushort v[4];
    if (n < 0 || n > 3)
        rt_error(E_FUNC);
    if (!n) {
        Regs r;
        r.ax = 0x8400;
        r.dx = 1;
        r.bx = r.cx = r.bp = 0;
        r.ds = r.es = rt_ds;
        if (rt_intr(0x15, &r))
            r.ax = r.bx = r.cx = r.dx = 0;
        v[0] = r.ax;
        v[1] = r.bx;
        v[2] = r.cx;
        v[3] = r.dx;
    }
    return v[n];
}

/* STRIG(n): even: pressed since the last STRIG(n); odd: pressed now */
#pragma aux (bcproc) B_FSTG "B$FSTG"
int __far B_FSTG(int n)
{
    static ushort seen;
    ushort now;
    int r;
    if (n < 0 || n > 7)
        rt_error(E_FUNC);
    now = joy_buttons();
    seen |= now;
    if (n & 1)
        return (now >> (n / 2)) & 1 ? -1 : 0;
    r = (seen >> (n / 2)) & 1 ? -1 : 0;
    seen &= ~(1 << (n / 2));
    return r;
}

static ushort pen[10];
static uchar pen_was;

static int pen_read(void)
{
    Regs r;
    r.ax = 0x0400;
    r.bx = r.cx = r.dx = r.bp = 0;
    r.ds = r.es = rt_ds;
    rt_intr(0x10, &r);
    if (!(r.ax >> 8)) {
        pen[3] = 0;
        return 0;
    }
    pen[4] = r.bx;                  /* the last position */
    pen[5] = r.cx & 0xFF ? r.cx : r.cx >> 8;
    pen[6] = (r.dx >> 8) + 1;
    pen[7] = (r.dx & 0xFF) + 1;
    if (!pen[3]) {
        pen[0] = 1;                 /* pressed since the last PEN(0) */
        pen[1] = pen[4];
        pen[2] = pen[5];
        pen[8] = pen[6];
        pen[9] = pen[7];
    }
    pen[3] = 1;
    return 1;
}

int pen_hit(void)
{
    uchar now = (uchar)pen_read(), hit = now && !pen_was;
    pen_was = now;
    return hit;
}

#pragma aux (bcproc) B_FPEN "B$FPEN"
int __far B_FPEN(int n)
{
    static const uchar from[10] = { 0, 1, 2, 3, 4, 5, 8, 9, 6, 7 };
    int v;
    if (n < 0 || n > 9)
        rt_error(E_FUNC);
    pen_read();
    v = pen[from[n]];
    if (!n)
        pen[0] = 0;
    return !n || n == 3 ? -v : v;
}
