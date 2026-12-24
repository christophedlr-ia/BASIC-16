/*
 * BASIC-16 runtime: records: GET, PUT and FIELD.
 *
 * In a RANDOM file, a variable-length string is stored with its length (a
 * word) before it. A variable is written with its own size: the rest of
 * the record is left as it is.
 */
#include "file.h"

/* the file, placed at record or byte n (0: the next one) */
static File *place(int num, long n, int given)
{
    File *f = file_get(num);
    if (!(f->mode & (M_RANDOM | M_BINARY)))
        rt_error(54);
    if (given) {
        if (n < 1)
            rt_error(63);
        --n;
        if (f->kind != K_COM)
            f->pos = n;
    }
    if (f->kind == K_DISK)
        raw_seek(f->h, f->mode == M_RANDOM ? f->pos * f->reclen : f->pos, 0);
    return f;
}

static void get_com(File *f, char __far *p, ushort n)
{
    while (n--)
        *p++ = (char)com_getc(f);
}

static void get_put(int put, int num, long rec, int given,
                    char __far *p, ushort size)
{
    File *f = file_get(num);
    SD *s = 0;
    ushort n, len;
    if (!(f->mode & (M_RANDOM | M_BINARY)))
        rt_error(54);
    if (given && rec < 1)
        rt_error(63);
    if (!size) {
        s = (SD *)(ushort)(unsigned long)p;
        size = s->len;
        p = (char __far *)s->p;
    }
    if (f->mode == M_RANDOM && f->kind == K_DISK) {
        if ((put || !s) && (unsigned long)size + (s ? 2 : 0) > f->reclen)
            rt_error(59);           /* Bad record length */
        if (f->fields)
            rt_error(56);           /* FIELD statement active */
    }
    f = place(num, rec, given);
    if (f->kind == K_COM) {
        if (put)
            for (; size; --size, ++p) {
                char c = *p;
                com_write(&f->dev, &c, 1);
            }
        else
            get_com(f, p, size);
        return;
    }
    f->eof = 0;
    f->bi = 0;
    if (put) {
        if (s && f->mode == M_RANDOM) {
            len = size;
            raw_write(f->h, &len, 2);
        }
        raw_write(f->h, p, size);
        n = size;
    } else {
        if (s && f->mode == M_RANDOM) {
            len = 0;
            n = raw_read(f->h, &len, 2);
            if (n < 2) {
                len = 0;
                f->eof = 1;
            }
            if (len > f->reclen - 2)
                rt_error(59);
            {
                SD *t = str_temp(len);
                n = raw_read(f->h, t->p, len);
                str_free(s);
                *s = *t;
                str_owner(s);
                t->len = 0;
                t->p = 0;
                str_done(t);
            }
            ++f->pos;
            return;
        }
        n = raw_read(f->h, p, size);
        if (n < size) {
            f->eof = 1;
            far_set((ushort)((unsigned long)p >> 16),
                    (ushort)(unsigned long)p + n, 0, size - n);
        }
    }
    if (f->mode == M_RANDOM)
        ++f->pos;
    else
        f->pos += n;
}

/* GET / PUT without a variable: the record buffer */
static void rec_io(int put, int num, long rec, int given)
{
    File *f = place(num, rec, given);
    ushort n;
    if (f->mode == M_BINARY)
        rt_error(54);
    f->eof = 0;
    f->bi = 0;
    f->dev.col = 0;
    if (f->kind == K_COM)
        return;
    if (put) {
        raw_write(f->h, f->buf, f->reclen);
    } else {
        n = raw_read(f->h, f->buf, f->reclen);
        if (n < f->reclen) {
            if (!n)
                f->eof = 1;
            for (; n < f->reclen; ++n)
                f->buf[n] = 0;
        }
    }
    ++f->pos;
}

#pragma aux (bcproc) B_GET1 "B$GET1"
void __far B_GET1(int n) { rec_io(0, n, 0, 0); }
#pragma aux (bcproc) B_GET2 "B$GET2"
void __far B_GET2(int n, long r) { rec_io(0, n, r, 1); }
#pragma aux (bcproc) B_GET3 "B$GET3"
void __far B_GET3(int n, char __far *p, ushort s) { get_put(0, n, 0, 0, p, s); }
#pragma aux (bcproc) B_GET4 "B$GET4"
void __far B_GET4(int n, long r, char __far *p, ushort s) { get_put(0, n, r, 1, p, s); }
#pragma aux (bcproc) B_PUT1 "B$PUT1"
void __far B_PUT1(int n) { rec_io(1, n, 0, 0); }
#pragma aux (bcproc) B_PUT2 "B$PUT2"
void __far B_PUT2(int n, long r) { rec_io(1, n, r, 1); }
#pragma aux (bcproc) B_PUT3 "B$PUT3"
void __far B_PUT3(int n, char __far *p, ushort s) { get_put(1, n, 0, 0, p, s); }
#pragma aux (bcproc) B_PUT4 "B$PUT4"
void __far B_PUT4(int n, long r, char __far *p, ushort s) { get_put(1, n, r, 1, p, s); }

/* FIELD #n, w1 AS a$, w2 AS b$: B$FLDP(n), then B$FIEL(w, a$)... */
static File *fld_file;
static ushort fld_at;

#pragma aux (bcproc) B_FLDP "B$FLDP"
void __far B_FLDP(int num)
{
    fld_file = file_get(num);
    if (fld_file->mode != M_RANDOM)
        rt_error(54);
    fld_at = 0;
}

#pragma aux (bcproc) B_FIEL "B$FIEL"
void __far B_FIEL(ushort w, SD *s)
{
    File *f = fld_file;
    Fld *d;
    if ((unsigned long)fld_at + w > f->reclen)
        rt_error(50);               /* FIELD overflow */
    str_free(s);
    for (d = f->fields; d; d = d->next)
        if (d->sd == s)
            break;
    if (!d) {
        d = (Fld *)near_alloc(sizeof(Fld));
        if (!d)
            rt_error(E_MEMORY);
        d->sd = s;
        d->next = f->fields;
        f->fields = d;
    }
    s->len = w;
    s->p = f->buf + fld_at;
    fld_at += w;
}
