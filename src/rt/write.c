/*
 * BASIC-16 runtime: WRITE [#n,]: items separated by commas, strings in
 * quotes, numbers without blanks. The width of the file does not matter.
 */
#include "file.h"

static uchar started;

static void put(const char *p, ushort n)
{
    out_bytes(p, n);
}

static void write_item(int kind, void *v, char sep)
{
    char buf[40];
    SD *s = (SD *)v;
    int n, from;
    if (kind == 3) {
        /* WRITE alone: B$PESD("") */
        if (started || s->len || sep != 'E') {
            put("\"", 1);
            put(s->p, s->len);
            put("\"", 1);
        }
    } else {
        n = kind == 2 ? fmt_long(buf, *(long *)v)
          : kind == 0x18 ? fmt_cy(buf, (const ushort *)v)
          : fmt_float(buf, kind, v);
        from = buf[0] == ' ';
        put(buf + from, n - from);
    }
    started = 1;
    if (sep != 'E') {
        put(",", 1);
        return;
    }
    if (out_dev->write == rec_write) {
        /* a RANDOM file: spaces up to the end of line in the last two
           bytes of the record */
        File *f = (File *)out_dev;
        while (f->bi + 2 < f->reclen)
            put(" ", 1);
    }
    out_newline();
    out_screen();
}

#pragma aux (bcproc) B_WRIT "B$WRIT"
void __far B_WRIT(void)
{
    out_hook = write_item;
    started = 0;
}
