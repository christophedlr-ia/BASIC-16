/*
 * BASIC-16 runtime: the screen (screen.c, gfx.c).
 */
#ifndef B16_SCREEN_H
#define B16_SCREEN_H

#include "rt.h"

typedef struct Con {
    uchar attr;                     /* text: attribute; graphics: color */
    uchar gfx;                      /* a graphics mode is on (not text) */
    uchar page;                     /* the active page */
    uchar cols, rows;
    uchar top, bot;                 /* the text window, from 0 */
    uchar view;                     /* VIEW PRINT was given */
    uchar wrapped;                  /* the last line was filled: a new
                                       line that follows does nothing */
    uchar keys;                     /* KEY ON */
    uchar cursor;                   /* LOCATE ,,1 */
    uchar init;
} Con;
extern Con con;
extern void (*gfx_cls)(int n);      /* CLS in graphics modes */
extern void (*gfx_color)(int n, const int *given, const int *v);
extern int (*gfx_width)(int cols, int rows);

void con_init(void);
void con_getpos(void);              /* the cursor into con_row, con_col */
extern uchar con_row, con_col;
void con_setpos(uchar row, uchar col);
void con_clear(uchar top, uchar bot);
void con_col0(void);
void con_reset(void);               /* after a mode change */
int con_key(int wait);              /* -1: none; 256 + scan: extended */
void key_line(void);                /* draws the soft keys */
ushort bios(ushort ax, ushort bx, ushort cx, ushort dx);
int con_in(void);
extern uchar soft_keys[12][16];     /* length, then 15 characters */

/* the arguments of SCREEN, COLOR, LOCATE, KEY... (dosvar.asm) */
int get_args(const ushort *args, int max, int *given, int *v);
#endif
