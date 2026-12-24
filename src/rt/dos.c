/*
 * BASIC-16 runtime: DOS calls and names.
 */
#include "rt.h"

extern ushort rt_crit;
#pragma aux rt_crit "*"

/* a DOS error as a BASIC error */
int dos_err(int e)
{
    if (rt_crit != 0xFFFF) {
        /* INT 24h was called: the device error */
        ushort c = rt_crit;
        rt_crit = 0xFFFF;
        return c == 0 ? 70 : c == 2 ? 71 : c == 9 ? 27 : c == 1 ? 68 : 57;
    }
    switch (e) {
    case 2: case 18:
        return 53;
    case 3:
        return 76;
    case 4:
        return 67;
    case 8:
        return E_MEMORY;
    case 15:
        return 68;
    case 17:
        return 74;
    case 19: case 32: case 33: case 1:
        return 70;
    case 21:
        return 71;
    case 80:
        return 58;
    }
    return e == 5 || e == 16 || e == 6 ? 75 : 57;
}

int dos_call(Regs *r)
{
    r->ds = r->es = rt_ds;
    r->bp = 0;
    rt_crit = 0xFFFF;
    return rt_intr(0x21, r) ? r->ax : 0;
}

/* a file name as a C string, in a static buffer; the string is consumed */
char *path_z(SD *s)
{
    static char path[130];
    ushort n = s->len, i;
    if (n > 127)
        rt_error(64);
    for (i = 0; i < n; ++i)
        path[i] = s->p[i];
    while (i && path[i - 1] == ' ')
        --i;
    path[i] = 0;
    str_done(s);
    return path;
}
