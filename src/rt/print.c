/*
 * BASIC-16 runtime: PRINT to the screen (standard output).
 *
 * As BC 7.1's runtime does: an item that does not fit in the rest of the
 * line (80 columns) starts a new line, unless it is at column 1; a comma
 * goes to the next 14-column zone, or to a new line when that zone is
 * the last one; TAB and SPC count modulo the width. A carriage return in
 * the text is written as CR LF.
 */
#include "rt.h"

#define WIDTH 80
#define ZONE  14

ushort out_col;
static int con_state = -1;

static ushort ioctl_info(ushort h);
#pragma aux ioctl_info = "mov ax,4400h" "int 21h" "sbb ax,ax" "not ax" \
    "and ax,dx" parm [bx] value [ax] modify [dx]

int con_out(void)
{
    if (con_state < 0) {
        ushort info = ioctl_info(1);
        con_state = (info & 0x82) == 0x82;
    }
    return con_state;
}

void out_bytes(const char *p, ushort n)
{
    ushort i, start = 0;
    for (i = 0; i < n; ++i) {
        char c = p[i];
        if (c == '\r') {
            if (i > start)
                dos_write(1, p + start, i - start);
            dos_write(1, "\r\n", 2);
            start = i + 1;
            out_col = 0;
        } else if (c == '\n') {
            out_col = 0;
        } else if (c == '\b') {
            if (out_col)
                --out_col;
        } else {
            ++out_col;
        }
    }
    if (n > start)
        dos_write(1, p + start, n - start);
}

void out_char(char c)
{
    out_bytes(&c, 1);
}

void out_newline(void)
{
    dos_write(1, "\r\n", 2);
    out_col = 0;
}

static void spaces(ushort n)
{
    static const char sp[16] = "                ";
    while (n > 16) {
        out_bytes(sp, 16);
        n -= 16;
    }
    out_bytes(sp, n);
}

/* an item of n characters, then the separator: ';', ',' or 'E' (end) */
static void item(const char *p, ushort n, char sep)
{
    if (out_col && out_col + n > WIDTH)
        out_newline();
    out_bytes(p, n);
    if (sep == ',') {
        ushort next = (out_col / ZONE + 1) * ZONE;
        if (next + ZONE > WIDTH)
            out_newline();
        else
            spaces(next - out_col);
    } else if (sep == 'E') {
        out_newline();
    }
}

/* " 12" or "-12" */
int fmt_long(char *buf, long v)
{
    char tmp[12];
    unsigned long u;
    int n = 0, len = 0;
    buf[len++] = v < 0 ? '-' : ' ';
    u = v < 0 ? 0 - (unsigned long)v : (unsigned long)v;
    do {
        tmp[n++] = (char)('0' + (ushort)(u % 10));
        u /= 10;
    } while (u);
    while (n)
        buf[len++] = tmp[--n];
    return len;
}

/* a number of n characters in buf (which has room for one more): then
   a space */
void print_num(char *buf, int n, char sep)
{
    buf[n++] = ' ';
    item(buf, n, sep);
}

static void number(long v, char sep)
{
    char buf[14];
    print_num(buf, fmt_long(buf, v), sep);
}

static void string(SD *s, char sep)
{
    item(s->p, s->len, sep);
    str_done(s);
}

#pragma aux (bcproc) B_PSI2 "B$PSI2"
void __far B_PSI2(int v) { number(v, ';'); }
#pragma aux (bcproc) B_PCI2 "B$PCI2"
void __far B_PCI2(int v) { number(v, ','); }
#pragma aux (bcproc) B_PEI2 "B$PEI2"
void __far B_PEI2(int v) { number(v, 'E'); }
#pragma aux (bcproc) B_PSI4 "B$PSI4"
void __far B_PSI4(long v) { number(v, ';'); }
#pragma aux (bcproc) B_PCI4 "B$PCI4"
void __far B_PCI4(long v) { number(v, ','); }
#pragma aux (bcproc) B_PEI4 "B$PEI4"
void __far B_PEI4(long v) { number(v, 'E'); }
#pragma aux (bcproc) B_PSSD "B$PSSD"
void __far B_PSSD(SD *s) { string(s, ';'); }
#pragma aux (bcproc) B_PCSD "B$PCSD"
void __far B_PCSD(SD *s) { string(s, ','); }
#pragma aux (bcproc) B_PESD "B$PESD"
void __far B_PESD(SD *s) { string(s, 'E'); }

/* end of a PRINT (LPRINT, INPUT) statement that did not end the line */
#pragma aux (bcproc) B_PEOS "B$PEOS"
void __far B_PEOS(void)
{
    input_end();
}

/* TAB(n) */
#pragma aux (bcproc) B_FTAB "B$FTAB"
void __far B_FTAB(int n)
{
    if (n < 1)
        n = 1;
    n = (n - 1) % WIDTH;
    if (out_col > (ushort)n)
        out_newline();
    spaces(n - out_col);
}

/* SPC(n) */
#pragma aux (bcproc) B_FSPC "B$FSPC"
void __far B_FSPC(int n)
{
    if (n < 0)
        n = 0;
    spaces(n % WIDTH);
}
