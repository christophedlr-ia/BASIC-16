/*
 * BASIC-16 runtime: pixels in the video memory, for every graphics mode.
 */
#include "gfx.h"

void outb(ushort port, uchar v);
#pragma aux outb = "out dx,al" parm [dx] [al] modify []
void outw(ushort port, ushort v);
#pragma aux outw = "out dx,ax" parm [dx] [ax] modify []

/* one byte through the latches: the bits outside the mask are kept */
void latch(volatile uchar __far *a, uchar v);
#pragma aux latch = "mov ah,es:[di]" "mov es:[di],al" parm [es di] [al] \
    modify [ah]

#define GC 0x3CE
#define SC 0x3C4

static ushort page_seg(void)
{
    return gm->seg + con.page * gm->psize;
}

static uchar __far *cga(int x, int y)
{
    ushort o = (y >> 1) * 80;
    if (y & 1)
        o += 0x2000;
    return MK_FP(gm->seg, o + (x >> (gm->kind == M_CGA4 ? 2 : 3)));
}

static uchar __far *planar(int x, int y)
{
    return MK_FP(page_seg(), y * (gm->w >> 3) + (x >> 3));
}

/* the bits of the planes for a color: SCREEN 10 uses planes 0 and 2 */
static uchar bits_of(uchar c)
{
    return gm->planes == 2 ? (c & 1) | ((c & 2) << 1) : c;
}

static uchar plane_no(uchar p)
{
    return gm->planes == 2 ? p * 2 : p;
}

void px_end(void)
{
    if (gm && gm->kind == M_PLANE) {
        outw(GC, 0x0000);
        outw(GC, 0x0001);
        outw(GC, 0x0003);
        outw(GC, 0x0004);
        outw(GC, 0x0005);
        outw(GC, 0xFF08);
        outw(SC, 0x0F02);
    }
}

uchar px_get(int x, int y)
{
    if (gm->kind == M_BYTE) {
        return *(uchar __far *)MK_FP(gm->seg, y * 320 + x);
    } else if (gm->kind == M_CGA4) {
        return (*cga(x, y) >> ((3 - (x & 3)) * 2)) & 3;
    } else if (gm->kind == M_CGA2) {
        return (*cga(x, y) >> (7 - (x & 7))) & 1;
    } else {
        volatile uchar __far *a = planar(x, y);
        uchar p, c = 0, m = 0x80 >> (x & 7);
        for (p = 0; p < gm->planes; ++p) {
            outw(GC, (plane_no(p) << 8) | 4);
            if (*a & m)
                c |= 1 << p;
        }
        outw(GC, 0x0004);
        return c;
    }
}

void px_hline(int x1, int x2, int y, uchar c)
{
    if (gm->kind == M_BYTE) {
        far_set(gm->seg, y * 320 + x1, c, x2 - x1 + 1);
    } else if (gm->kind == M_PLANE) {
        volatile uchar __far *a = planar(x1, y);
        int n = (x2 >> 3) - (x1 >> 3);
        uchar m1 = 0xFF >> (x1 & 7), m2 = (uchar)(0xFF00 >> ((x2 & 7) + 1));
        outw(GC, bits_of(c) << 8);
        outw(GC, 0x0F01);
        if (!n)
            m1 &= m2;
        outw(GC, (m1 << 8) | 8);
        latch(a, 0);
        if (!n)
            return;
        ++a;
        if (n > 1) {
            outw(GC, 0xFF08);
            far_set((ushort)((unsigned long)a >> 16), (ushort)a, 0, n - 1);
            a += n - 1;
        }
        outw(GC, (m2 << 8) | 8);
        latch(a, 0);
    } else {
        uchar __far *a = cga(x1, y);
        uchar four = gm->kind == M_CGA4, m1, m2, v;
        int n;
        if (four) {
            n = (x2 >> 2) - (x1 >> 2);
            m1 = 0xFF >> ((x1 & 3) * 2);
            m2 = (uchar)(0xFF00 >> (((x2 & 3) + 1) * 2));
            v = (c & 3) * 0x55;
        } else {
            n = (x2 >> 3) - (x1 >> 3);
            m1 = 0xFF >> (x1 & 7);
            m2 = (uchar)(0xFF00 >> ((x2 & 7) + 1));
            v = c & 1 ? 0xFF : 0;
        }
        if (!n)
            m1 &= m2;
        *a = (*a & ~m1) | (v & m1);
        if (!n)
            return;
        while (--n)
            *++a = v;
        ++a;
        *a = (*a & ~m2) | (v & m2);
    }
}

void px_put(int x, int y, uchar c)
{
    if (gm->kind == M_BYTE)
        *(uchar __far *)MK_FP(gm->seg, y * 320 + x) = c;
    else
        px_hline(x, x, y, c);
}

void px_read(int x, int y, ushort n, ushort off)
{
    uchar __far *o = MK_FP(gseg, off);
    if (gm->kind == M_BYTE) {
        far_copy(gseg, off, gm->seg, y * 320 + x, n);
    } else if (gm->kind == M_PLANE) {
        uchar p;
        far_set(gseg, off, 0, n);
        for (p = 0; p < gm->planes; ++p) {
            uchar __far *a = planar(x, y);
            uchar m = 0x80 >> (x & 7), b, v = 1 << p;
            ushort i;
            outw(GC, (plane_no(p) << 8) | 4);
            b = *a;
            for (i = 0; i < n; ++i) {
                if (b & m)
                    o[i] |= v;
                m >>= 1;
                if (!m) {
                    m = 0x80;
                    b = *++a;
                }
            }
        }
        outw(GC, 0x0004);
    } else {
        while (n--)
            *o++ = px_get(x++, y);
    }
}

void px_write(int x, int y, ushort n, ushort off)
{
    uchar __far *o = MK_FP(gseg, off);
    if (gm->kind == M_BYTE) {
        far_copy(gm->seg, y * 320 + x, gseg, off, n);
    } else if (gm->kind == M_PLANE) {
        uchar p;
        outw(GC, 0x0000);
        outw(GC, 0x0001);
        for (p = 0; p < gm->planes; ++p) {
            volatile uchar __far *a = planar(x, y);
            uchar m = 0x80 >> (x & 7), b = 0, mask = 0, v = 1 << p;
            ushort i;
            /* (SCREEN 11 has the same bit in every plane) */
            outw(SC, (gm->planes == 1 ? 0x0F00 : 0x100 << plane_no(p)) | 2);
            for (i = 0; i < n; ++i) {
                mask |= m;
                if (o[i] & v)
                    b |= m;
                m >>= 1;
                if (!m || i == n - 1) {
                    outw(GC, (mask << 8) | 8);
                    latch(a++, b);
                    m = 0x80;
                    b = mask = 0;
                }
            }
        }
        outw(SC, 0x0F02);
    } else {
        while (n--)
            px_put(x++, y, *o++);
    }
}

static void words(ushort dseg, ushort sseg, ushort n);
#pragma aux words = "push ds" "mov ds,dx" "xor si,si" "xor di,di" \
    "rep movsw" "pop ds" parm [es] [dx] [cx] modify [si di cx]
static void bytes(ushort dseg, ushort sseg, ushort n);
#pragma aux bytes = "push ds" "mov ds,dx" "xor si,si" "xor di,di" \
    "rep movsb" "pop ds" parm [es] [dx] [cx] modify [si di cx]

void px_copy(int from, int to)
{
    if (gm) {
        outw(GC, 0x0105);           /* write mode 1: the four planes */
        outw(GC, 0xFF08);
        bytes(gm->seg + to * gm->psize, gm->seg + from * gm->psize,
              gm->h * (gm->w >> 3));
        px_end();
    } else {
        ushort size = con.cols == 40 ? 0x80 : 0x100;
        words(0xB800 + to * size, 0xB800 + from * size,
              con.cols * con.rows);
    }
}
