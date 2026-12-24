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

#define ZONE  14

static int con_state = -1;

static void scr_write(Dev *d, const char *p, ushort n)
{
    (void)d;
    if (con_out())
        con_write(p, n);
    else
        dos_write(1, p, n);
}

Dev scr_dev = { scr_write, 0, 80 };
Dev *out_dev = &scr_dev;
void (*out_hook)(int kind, void *v, char sep);
void (*out_end)(void);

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

/* the end of a statement: back to the screen */
void out_screen(void)
{
    if (out_end)
        out_end();
    out_dev = &scr_dev;
    out_hook = 0;
    out_end = 0;
}

void out_bytes(const char *p, ushort n)
{
    Dev *d = out_dev;
    ushort i, start = 0;
    if (d == &scr_dev && con_out()) {
        con_write(p, n);            /* keeps the column itself */
        return;
    }
    for (i = 0; i < n; ++i) {
        char c = p[i];
        if (c == '\r' && d != &scr_dev) {
            d->col = 0;             /* (written as it is to a file) */
        } else if (c == '\r') {
            if (i > start)
                d->write(d, p + start, i - start);
            d->write(d, "\r\n", 2);
            start = i + 1;
            d->col = 0;
        } else if (c == '\n') {
            if (d == &scr_dev)
                d->col = 0;
        } else if (c == '\b') {
            if (d->col)
                --d->col;
        } else {
            d->col = (d->col + 1) & 0xFF;   /* a byte, as in QBX */
        }
    }
    if (n > start)
        d->write(d, p + start, n - start);
}

void out_char(char c)
{
    out_bytes(&c, 1);
}

void out_newline(void)
{
    out_dev->write(out_dev, "\r\n", 2);
    if (out_dev != &scr_dev || !con_out())
        out_dev->col = 0;
}

void out_spaces(ushort n)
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
    Dev *d = out_dev;
    int limit = d->width != 255;
    if (limit && d->col && d->col + n > d->width)
        out_newline();
    out_bytes(p, n);
    if (sep == ',') {
        ushort next = (d->col / ZONE + 1) * ZONE;
        if (limit && next + ZONE > d->width)
            out_newline();
        else
            out_spaces(next - d->col);
    } else if (sep == 'E') {
        out_newline();
        out_screen();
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

/* a number of any kind (2: a long) */
void num_item(int kind, void *v, char sep)
{
    char buf[40];
    int n;
    if (out_hook) {
        out_hook(kind, v, sep);
        return;
    }
    n = kind == 2 ? fmt_long(buf, *(long *)v)
      : kind == 0x18 ? fmt_cy(buf, (const ushort *)v)
      : fmt_float(buf, kind, v);
    print_num(buf, n, sep);
}

static void number(long v, char sep)
{
    char buf[14];
    if (out_hook)
        out_hook(2, &v, sep);
    else
        print_num(buf, fmt_long(buf, v), sep);
}

static void string(SD *s, char sep)
{
    if (out_hook) {
        out_hook(3, s, sep);
        str_done(s);
        return;
    }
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
    out_screen();
}

/* TAB(n) */
#pragma aux (bcproc) B_FTAB "B$FTAB"
void __far B_FTAB(int n)
{
    if (n < 1)
        n = 1;
    n = (n - 1) % out_dev->width;
    if (out_dev->col > (ushort)n)
        out_newline();
    out_spaces(n - out_dev->col);
}

/* SPC(n) */
#pragma aux (bcproc) B_FSPC "B$FSPC"
void __far B_FSPC(int n)
{
    if (n < 0)
        n = 0;
    out_spaces(n % out_dev->width);
}
