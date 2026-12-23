/*
 * BASIC-16 runtime: screen statements (CLS, LOCATE, COLOR, BEEP).
 *
 * The screen is reached through the BIOS only when standard output is
 * the console; redirected output only sees the column change.
 */
#include "rt.h"

static uchar attr = 7;

static void bios_cursor(uchar row, uchar col);
#pragma aux bios_cursor = "mov ah,2" "xor bh,bh" "int 10h" \
    parm [dh] [dl] modify [ax bx]
static void bios_clear(uchar attr);
#pragma aux bios_clear = "mov ax,0600h" "xor cx,cx" "mov dx,184Fh" \
    "int 10h" parm [bh] modify [ax cx dx]
static void bios_beep(void);
#pragma aux bios_beep = "mov ax,0E07h" "xor bx,bx" "int 10h" modify [ax bx]

/* CLS [n] (-1 when omitted) */
#pragma aux (bcproc) B_SCLS "B$SCLS"
void __far B_SCLS(int n)
{
    if (n < -1 || n > 2)
        rt_error(E_FUNC);
    if (con_out()) {
        bios_clear(attr);
        bios_cursor(0, 0);
    }
    out_col = 0;
}

#pragma aux (bcproc) B_BEEP "B$BEEP"
void __far B_BEEP(void)
{
    bios_beep();
}

/*
 * B$LOCT / B$COLR (through crt0.asm): args[0] is the count of words,
 * above it each argument from the last one: its value then 1, or 0.
 * Fills given[] and v[] in source order.
 */
static int get_args(const ushort *args, int max, int *given, int *v)
{
    int count = args[0], i = count, n = 0;
    while (i > 0 && n < max) {
        given[n] = args[i--] != 0;
        v[n] = given[n] ? (int)args[i--] : 0;
        ++n;
    }
    return n;
}

#pragma aux (bcproc) scr_args "*"
void __far scr_args(ushort *args, int which)
{
    int given[5], v[5], n;
    n = get_args(args, 5, given, v);
    if (which == 0) {
        /* LOCATE row, col, cursor, start, stop */
        if (n > 0 && given[0] && (v[0] < 1 || v[0] > 25))
            rt_error(E_FUNC);
        if (n > 1 && given[1] && (v[1] < 1 || v[1] > 80))
            rt_error(E_FUNC);
        if (n > 1 && given[1])
            out_col = (ushort)(v[1] - 1);
        if (con_out() && n > 0 && (given[0] || (n > 1 && given[1])))
            bios_cursor((uchar)(given[0] ? v[0] - 1 : 0),
                        (uchar)out_col);
    } else {
        /* COLOR fore, back, border */
        if (n > 0 && given[0]) {
            if (v[0] < 0 || v[0] > 31)
                rt_error(E_FUNC);
            attr = (uchar)((attr & 0x70) | (v[0] & 15) | ((v[0] & 16) << 3));
        }
        if (n > 1 && given[1]) {
            if (v[1] < 0 || v[1] > 15)
                rt_error(E_FUNC);
            attr = (uchar)((attr & 0x8F) | ((v[1] & 7) << 4));
        }
    }
}
