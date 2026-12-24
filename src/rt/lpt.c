/*
 * BASIC-16 runtime: the printer: LPRINT, LPOS, WIDTH LPRINT / "LPTn:".
 */
#include "file.h"

static void lpt_out(Dev *d, const char *p, ushort n)
{
    (void)d;
    raw_write(4, p, n);             /* DOS's printer handle */
}

static Dev lpt_dev = { lpt_out, 0, 80 };

#pragma aux (bcproc) B_LPRT "B$LPRT"
void __far B_LPRT(void)
{
    out_dev = &lpt_dev;
}

#pragma aux (bcproc) B_LPOS "B$LPOS"
int __far B_LPOS(int n)
{
    if (n < 0 || n > 3)
        rt_error(E_FUNC);
    return lpt_dev.col + 1;
}

#pragma aux (bcproc) B_LWID "B$LWID"
void __far B_LWID(int w)
{
    if (w < 1 || w > 255)
        rt_error(E_FUNC);
    lpt_dev.width = w;
}

/* WIDTH d$, w: the width of the next OPENs of the device; here LPT1:'s */
#pragma aux (bcproc) B_DWID "B$DWID"
void __far B_DWID(SD *s, int w)
{
    static const char names[] = "LPTCOMSCRCON";
    char c[3];
    ushort i, k, found = 99;
    for (i = 0; i < 3; ++i) {
        c[i] = i < s->len ? s->p[i] : 0;
        if (c[i] >= 'a' && c[i] <= 'z')
            c[i] -= 32;
    }
    for (k = 0; k < 4; ++k)
        if (c[0] == names[k * 3] && c[1] == names[k * 3 + 1] &&
            c[2] == names[k * 3 + 2])
            found = k;
    if (found == 99 || s->len < 5 || s->p[4] != ':' || w < 1 || w > 255)
        rt_error(E_FUNC);
    str_done(s);
    if (!found)
        lpt_dev.width = w;
}
