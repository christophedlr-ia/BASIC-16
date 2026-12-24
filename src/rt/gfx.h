/*
 * BASIC-16 runtime: graphics (gfx.c: modes, points, lines, circles,
 * colors; gfxmem.c: PAINT, GET, PUT, DRAW; pixel.c: the video memory).
 */
#ifndef B16_GFX_H
#define B16_GFX_H

#include "screen.h"

/* a graphics mode */
typedef struct Mode {
    uchar mode;                     /* SCREEN */
    uchar bios;
    ushort w, h;
    uchar kind;                     /* M_xxx */
    uchar planes, bpp;              /* of GET and PUT (planes x bpp) */
    uchar max;                      /* the last color */
    uchar pages;
    uchar rows, rows2;              /* text lines (the other choice) */
    ushort seg, psize;              /* video memory, page size in paras */
    ushort fix;                     /* pixel aspect x 65536 (0: 1) */
    uchar pal;                      /* PALETTE: colors, 0: 262144 */
} Mode;
enum { M_CGA4, M_CGA2, M_PLANE, M_BYTE };
extern const Mode *gm;              /* the current one, 0: text */

extern int vx0, vy0, vx1, vy1;      /* the viewport, on the screen */
extern int cur_x, cur_y;            /* the last point, on the screen */
extern uchar atr;                   /* the last color used, for DRAW */
extern int draw_scale, draw_angle;
extern ushort gseg;                 /* a DOS block: */
#define G_ROW   0                   /* two lines of pixels */
#define G_ROW2  640
#define G_PAL   1280                /* the saved palette: 17 + 768 */
#define G_STACK 2080
#define G_SIZE  10240

#define GB(o) (*(uchar __far *)MK_FP(gseg, o))
#define GW(o) (*(ushort __far *)MK_FP(gseg, o))

void need_gfx(void);                /* error 5 in text modes */
uchar color_of(ushort c, uchar def);
void cur_moved(void);               /* cur_x and cur_y were set */
void gfx_line(long x1, long y1, long x2, long y2, uchar c, ushort style);
void gfx_paint(uchar c, uchar border);
unsigned long arr_left(const AD *d, ushort seg, ushort off);

/* the point given with N1 / S1, N2 / S2 */
extern int p2_x, p2_y;
int gfx_up(void);                   /* WINDOW: y goes up */
void take_p2(void);                 /* it becomes the last point */

/* pixel.c: colors 0 to max; coordinates inside the screen */
uchar px_get(int x, int y);
void px_put(int x, int y, uchar c);
void px_hline(int x1, int x2, int y, uchar c);
void px_read(int x, int y, ushort n, ushort off);   /* into gseg:off */
void px_write(int x, int y, ushort n, ushort off);
void px_end(void);                  /* the registers as the BIOS wants */
void px_copy(int from, int to);     /* pages */

/* gfxfp.asm */
long __far g_map(const float *w, const float *base, const double *s, int neg);
#pragma aux g_map "*" parm [si] [di] [bx] [ax] value [dx ax]
void __far g_inv(int p, const double *inv, const float *base, int neg,
                 float *out);
#pragma aux g_inv "*" parm [ax] [bx] [di] [cx] [si] modify [ax]
void __far g_scale(const float *a, const float *b, int n, double *s,
                   double *inv);
#pragma aux g_scale "*" parm [si] [di] [ax] [bx] [cx] modify [ax bx]
int __far g_cmp(const float *a, const float *b);
#pragma aux g_cmp "*" parm [si] [di] value [ax]
/* a / b x n: the quotient as a 16.16 number, the result rounded */
long __far g_slope(long a, long b, int n);
#pragma aux (bcproc) g_slope "*"
long __far g_round(const float *a);
#pragma aux g_round "*" parm [si] value [dx ax]
void __far g_add(float *a, const float *b);
#pragma aux g_add "*" parm [si] [di]
void __far g_float(int n, float *a);
#pragma aux g_float "*" parm [ax] [si]
long __far g_fix(const float *a, int recip);
#pragma aux g_fix "*" parm [si] [ax] value [dx ax]
int __far g_oct(const float *t, int r, int *m);
#pragma aux g_oct "*" parm [si] [ax] [di] value [ax] modify [dx]
void __far g_rot(int deg, int *xy, const unsigned long *fix);
#pragma aux g_rot "*" parm [ax] [si] [bx] modify [ax]
#endif
