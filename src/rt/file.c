/*
 * BASIC-16 runtime: files, as QBX's runtime handles them (observed with
 * BC 7.1, see the wiki page "Runtime").
 *
 * A sequential file has a buffer of LEN bytes (512 by default); a RANDOM
 * file a buffer of one record, for FIELD, PRINT # and GET / PUT without a
 * variable. GET / PUT with a variable and BINARY files go straight to DOS.
 */
#include "file.h"

File *files;
int (*isam_info)(File *f, int what);
long (*isam_count)(File *f);

File *file_find(int num)
{
    File *f;
    for (f = files; f; f = f->next)
        if (f->num == num)
            return f;
    return 0;
}

File *file_get(int num)
{
    File *f = file_find(num);
    if (!f)
        rt_error(52);
    return f;
}

/* ------------------------------------------------------------------ */
/* DOS */

ushort raw_read(ushort h, void __far *p, ushort n)
{
    Regs r;
    int e;
    if (!n)
        return 0;
    r.ax = 0x3F00;
    r.bx = h;
    r.cx = n;
    r.dx = (ushort)(unsigned long)p;
    r.ds = (ushort)((unsigned long)p >> 16);
    r.es = r.ds;
    r.bp = 0;
    e = rt_intr(0x21, &r);
    if (e)
        rt_error(dos_err(r.ax));
    return r.ax;
}

void raw_write(ushort h, const void __far *p, ushort n)
{
    Regs r;
    int e;
    if (!n)
        return;
    r.ax = 0x4000;
    r.bx = h;
    r.cx = n;
    r.dx = (ushort)(unsigned long)p;
    r.ds = (ushort)((unsigned long)p >> 16);
    r.es = r.ds;
    r.bp = 0;
    e = rt_intr(0x21, &r);
    if (e)
        rt_error(dos_err(r.ax));
    if (r.ax < n)
        rt_error(61);               /* Disk full */
}

long raw_seek(ushort h, long pos, uchar whence)
{
    Regs r;
    int e;
    r.ax = 0x4200 | whence;
    r.bx = h;
    r.cx = (ushort)((unsigned long)pos >> 16);
    r.dx = (ushort)pos;
    e = dos_call(&r);
    if (e)
        rt_error(dos_err(e));
    return ((long)r.dx << 16) | r.ax;
}

/* two hashes of the full name of a file: is it open already? */
void full_name(const char *path, ushort *hash)
{
    char out[130];
    Regs r;
    ushort a = 0, b = 7;
    const char *p = path;
    r.ax = 0x6000;
    r.si = (ushort)path;
    r.di = (ushort)out;
    if (!dos_call(&r))
        p = out;
    for (; *p; ++p) {
        char c = *p;
        if (c >= 'a' && c <= 'z')
            c -= 32;
        a = a * 31 + c;
        b = b * 131 + c;
    }
    hash[0] = a;
    hash[1] = b;
}

static int is_char_dev(ushort h)
{
    Regs r;
    r.ax = 0x4400;
    r.bx = h;
    return !dos_call(&r) && (r.dx & 0x80);
}

/* ------------------------------------------------------------------ */
/* Buffers */

void file_flush(File *f)
{
    ushort n = f->bi;
    if (f->kind == K_DISK && f->dirty && n) {
        f->bi = 0;
        f->dirty = 0;
        raw_write(f->h, f->buf, n);
        f->pos += n;
    }
}

void seq_write(Dev *d, const char *p, ushort n)
{
    File *f = (File *)d;
    while (n--) {
        if (f->bi >= f->reclen)
            file_flush(f);
        f->buf[f->bi++] = *p++;
        f->dirty = 1;
    }
}

/* PRINT # to a RANDOM file: the record buffer */
void rec_write(Dev *d, const char *p, ushort n)
{
    File *f = (File *)d;
    while (n--) {
        if (f->bi >= f->reclen)
            rt_error(50);           /* FIELD overflow */
        f->buf[f->bi++] = *p++;
    }
}

static void scrn_write(Dev *d, const char *p, ushort n)
{
    (void)d;
    con_write(p, n);
}

static void lpt_write(Dev *d, const char *p, ushort n)
{
    raw_write(((File *)d)->h, p, n);
}

static void cons_write(Dev *d, const char *p, ushort n)
{
    (void)d;
    raw_write(1, p, n);
}

int file_peek(File *f)
{
    if (f->kind == K_COM)
        return com_avail(f) ? 0 : -1;
    if (f->mode == M_RANDOM)
        return f->bi < f->reclen ? (uchar)f->buf[f->bi] : -1;
    if (f->bi >= f->bn) {
        f->pos += f->bn;
        f->bi = 0;
        f->bn = 0;
        f->bn = raw_read(f->h, f->buf, f->reclen);
        if (!f->bn)
            return -1;
    }
    if (f->buf[f->bi] == 26 && f->kind == K_DISK)
        return -1;                  /* Ctrl+Z */
    return (uchar)f->buf[f->bi];
}

int file_getc(File *f)
{
    int c;
    if (f->kind == K_COM)
        return com_getc(f);
    c = file_peek(f);
    if (c >= 0)
        ++f->bi;
    return c;
}

long file_size(File *f)
{
    long at, n;
    if (f->kind != K_DISK)
        return 0;
    at = raw_seek(f->h, 0, 1);
    n = raw_seek(f->h, 0, 2);
    raw_seek(f->h, at, 0);
    if (f->mode & (M_OUTPUT | M_APPEND))
        n += f->bi;
    return n;
}

/* ------------------------------------------------------------------ */
/* CLOSE */

/* takes f out of the list and frees it */
void file_free(File *f)
{
    File **p;
    Fld *d;
    for (p = &files; *p; p = &(*p)->next)
        if (*p == f) {
            *p = f->next;
            break;
        }
    while ((d = f->fields) != 0) {
        f->fields = d->next;
        if (d->sd->p >= f->buf && d->sd->p <= f->buf + f->reclen) {
            d->sd->len = 0;         /* the field strings become empty */
            d->sd->p = 0;
        }
        near_free(d);
    }
    if (f->buf)
        near_free(f->buf);
    near_free(f);
}

void dos_close(ushort h)
{
    Regs r;
    r.ax = 0x3E00;
    r.bx = h;
    dos_call(&r);
}

void file_close(File *f)
{
    if (f->mode == M_ISAM) {
        isam_info(f, 1);
        return;
    }
    if (f->mode & (M_OUTPUT | M_APPEND))
        file_flush(f);
    if (f->kind == K_COM)
        com_close(f);
    else if (f->h)
        dos_close(f->h);
    file_free(f);
}

static void close_all(void)
{
    while (files)
        file_close(files);
}

/* CLOSE n1, n2, ..., count (dosvar.asm): args points to the count, the
   last number is above it; no number closes all the files */
#pragma aux (bcproc) close_args "*"
void __far close_args(ushort *args)
{
    ushort i, n = args[0];
    if (!n)
        close_all();
    for (i = n; i; --i) {
        File *f = file_find(args[i]);
        if (f)
            file_close(f);
    }
}

#pragma aux (bcproc) B_REST "B$REST"
void __far B_REST(void)
{
    close_all();
}

/* ------------------------------------------------------------------ */
/* OPEN */

File *file_new(int num, ushort bufsize)
{
    File *f = (File *)near_alloc(sizeof(File));
    ushort i;
    if (!f)
        rt_error(E_MEMORY);
    for (i = 0; i < sizeof(File); ++i)
        ((char *)f)[i] = 0;
    if (bufsize) {
        f->buf = (char *)near_alloc(bufsize);
        if (!f->buf) {
            near_free(f);
            rt_error(E_MEMORY);
        }
        for (i = 0; i < bufsize; ++i)
            f->buf[i] = 0;
    }
    f->num = num;
    f->reclen = bufsize;
    f->dev.width = 255;
    f->next = files;
    files = f;
    files_close = close_all;
    return f;
}

/* opens or creates; returns the DOS error, else *h */
int dos_open(const char *path, uchar how, ushort *h)
{
    Regs r;
    int e;
    r.ax = 0x3D00 | how;
    r.dx = (ushort)path;
    e = dos_call(&r);
    *h = r.ax;
    return e;
}

int dos_create(const char *path, ushort *h)
{
    Regs r;
    int e;
    r.ax = 0x3C00;
    r.cx = 0;
    r.dx = (ushort)path;
    e = dos_call(&r);
    *h = r.ax;
    return e;
}

static int same_name(const char *p, const char *name)
{
    while (*name) {
        char c = *p++;
        if (c >= 'a' && c <= 'z')
            c -= 32;
        if (c != *name++)
            return 0;
    }
    return 1;
}

/* "SCRN:", "LPT1:"... : the kind and port of a device, -1 for a file,
   or an error */
static int device(const char *path, int *port)
{
    int i;
    *port = 0;
    for (i = 0; path[i] && path[i] != ':'; ++i)
        ;
    if (!path[i] || i < 2)
        return -1;
    if (i == 4) {
        if (same_name(path, "SCRN"))
            return K_SCRN;
        if (same_name(path, "KYBD"))
            return K_KYBD;
        if (same_name(path, "CONS")) {
            *port = 1;
            return K_SCRN;
        }
        if (same_name(path, "PIPE"))
            rt_error(80);           /* Feature removed */
        *port = path[3] - '0';
        if (same_name(path, "LPT") && *port >= 1 && *port <= 3)
            return K_LPT;
        if (same_name(path, "COM") && (*port == 1 || *port == 2))
            return K_COM;
    }
    rt_error(64);                   /* Bad file name */
    return 0;
}

static void open_file(char *path, int num, int reclen, ushort mode,
                      uchar acc, uchar lock)
{
    File *f, *o;
    int kind, port, e;
    ushort h, hash[2];
    uchar how;

    if (num < 1 || num > 255 || !path[0])
        rt_error(52);
    if (!reclen || (reclen < 0 && reclen != -1))
        rt_error(E_FUNC);
    if (file_find(num))
        rt_error(55);               /* File already open */
    kind = device(path, &port);
    if (kind >= 0) {
        if (kind == K_KYBD ? mode != M_INPUT
                           : mode == M_INPUT && kind != K_COM)
            rt_error(54);
        if (mode == M_RANDOM && kind != K_COM)
            mode = M_OUTPUT;
        if (kind == K_COM) {
            f = file_new(num, 0);
            f->mode = (uchar)mode;
            f->kind = K_COM;
            f->dev.write = com_write;
            com_open(f, path + 5, port);
            return;
        }
        h = 0;
        if (kind == K_LPT) {
            path[4] = 0;
            e = dos_open(path, 1, &h);
            if (e)
                rt_error(dos_err(e));
        }
        f = file_new(num, kind == K_KYBD ? 128 : 0);
        f->mode = (uchar)mode;
        f->kind = (uchar)kind;
        f->h = h;
        if (kind == K_SCRN) {
            f->dev.width = 80;
            f->dev.write = scrn_write;
            if (port) {
                /* CONS: is DOS's standard output */
                f->kind = K_CONS;
                f->dev.write = cons_write;
            }
        } else {
            f->dev.width = 80;
            f->dev.write = lpt_write;
        }
        return;
    }
    full_name(path, hash);
    for (o = files; o; o = o->next)
        if (o->kind == K_DISK && o->name == hash[0] && o->name2 == hash[1] &&
            ((mode | o->mode) & (M_OUTPUT | M_APPEND | M_ISAM)))
            rt_error(55);
    if (reclen == -1)
        reclen = mode == M_RANDOM ? 128 : 512;

    how = acc ? acc - 1 : mode == M_INPUT ? 0 : 2;
    how |= lock << 4;
    if (mode == M_INPUT) {
        e = dos_open(path, how, &h);
    } else if (mode == M_OUTPUT) {
        e = dos_create(path, &h);
        if (!e && (lock || acc)) {
            dos_close(h);
            e = dos_open(path, how, &h);
        }
    } else {
        e = dos_open(path, how, &h);
        if (e == 2) {
            e = dos_create(path, &h);
            if (!e && (lock || acc)) {
                dos_close(h);
                e = dos_open(path, how, &h);
            }
        } else if (e == 5 && !acc && mode != M_APPEND) {
            /* a read-only file */
            e = dos_open(path, lock << 4, &h);
        }
    }
    if (e)
        rt_error(dos_err(e));
    f = file_new(num, mode == M_BINARY ? 0 : reclen);
    f->mode = (uchar)mode;
    f->h = h;
    f->name = hash[0];
    f->name2 = hash[1];
    f->dev.write = mode == M_RANDOM ? rec_write : seq_write;
    if (mode == M_APPEND)
        f->pos = is_char_dev(h) ? 0 : raw_seek(h, 0, 2);
}

/* OPEN f$ FOR ... : B$OPEN(f$, n, record length, mode word) */
#pragma aux (bcproc) B_OPEN "B$OPEN"
void __far B_OPEN(SD *name, int num, int reclen, ushort mode)
{
    static const uchar locks[8] = { 0, 1, 2, 3, 4, 0, 0, 0 };
    open_file(path_z(name), num, reclen, mode & 0xFF,
              (uchar)((mode >> 8) & 15), locks[(mode >> 12) & 7]);
}

/* OPEN m$, n, f$ */
#pragma aux (bcproc) B_OOPN "B$OOPN"
void __far B_OOPN(SD *m, int num, SD *name, int reclen)
{
    ushort mode = 0;
    char c = m->len ? m->p[0] : 0;
    str_done(m);
    switch (c) {
    case 'I': case 'i': mode = M_INPUT; break;
    case 'O': case 'o': mode = M_OUTPUT; break;
    case 'A': case 'a': mode = M_APPEND; break;
    case 'R': case 'r': mode = M_RANDOM; break;
    case 'B': case 'b': mode = M_BINARY; break;
    default:
        str_done(name);
        rt_error(54);
    }
    open_file(path_z(name), num, reclen, mode, 0, 0);
}

/* ------------------------------------------------------------------ */
/* PRINT # / WRITE # and INPUT # */

#pragma aux (bcproc) B_CHOU "B$CHOU"
void __far B_CHOU(int num)
{
    File *f = file_get(num);
    if (f->mode == M_INPUT || f->mode == M_BINARY || f->mode == M_ISAM)
        rt_error(54);               /* Bad file mode */
    out_dev = &f->dev;
}

static File *in_file;

static void eat_eol(int c)
{
    if (c == '\r' && file_peek(in_file) == '\n')
        file_getc(in_file);
}

static int first_char(void)
{
    int c;
    do {
        c = file_getc(in_file);
        if (c < 0)
            rt_error(62);           /* Input past end of file */
    } while (c == ' ');
    return c;
}

/* blanks after an item, then its comma or end of line */
static void after_item(void)
{
    int c;
    while ((c = file_peek(in_file)) == ' ')
        file_getc(in_file);
    if (c == ',' || c == '\r') {
        file_getc(in_file);
        eat_eol(c);
    }
}

static void file_num(int type, void *v)
{
    char buf[64];
    ushort n = 0;
    int c = first_char(), e;
    for (;;) {
        if (c < 0)
            break;
        if (c == ',' || c == '\r') {
            eat_eol(c);
            break;
        }
        if (c == ' ') {
            after_item();
            break;
        }
        if (n < sizeof buf)
            buf[n++] = (char)c;
        c = file_getc(in_file);
    }
    e = num_loose(buf, n, type, v);
    if (e)
        rt_error(e);
}

/* a line or an item, by pieces */
static char piece[64];
static ushort piece_n;
static SD *acc;                     /* a temporary */

static void acc_begin(void)
{
    acc = str_temp(0);
    piece_n = 0;
}

static void acc_put(int c)
{
    if (piece_n == sizeof piece) {
        str_append(acc, piece, piece_n);
        piece_n = 0;
    }
    piece[piece_n++] = (char)c;
}

/* into a string (len 0) or a fixed-length one */
static void acc_store(char __far *p, ushort len)
{
    str_append(acc, piece, piece_n);
    if (!len) {
        SD *d = (SD *)(ushort)(unsigned long)p;
        str_free(d);
        *d = *acc;
        str_owner(d);
        acc->len = 0;
        acc->p = 0;
    } else {
        ushort i;
        for (i = 0; i < len; ++i)
            p[i] = i < acc->len ? acc->p[i] : ' ';
    }
    str_done(acc);
}

static void file_str(char __far *p, ushort len)
{
    int c = first_char();
    ushort total = 0;
    acc_begin();
    if (c == '"') {
        for (;;) {
            c = file_getc(in_file);
            if (c < 0 || c == '"')
                break;
            acc_put(c);
        }
        after_item();
    } else {
        ushort blanks = 0;
        while (c >= 0 && c != ',' && c != '\r') {
            if (c == ' ') {
                ++blanks;           /* (not the ones at the end) */
            } else {
                for (; blanks; --blanks)
                    acc_put(' ');
                acc_put(c);
            }
            if (++total == 255)
                break;
            c = file_getc(in_file);
        }
        if (total < 255)
            eat_eol(c);
    }
    acc_store(p, len);
}

static void file_line(char __far *p, ushort len)
{
    int c = file_getc(in_file);
    if (c < 0)
        rt_error(62);
    acc_begin();
    while (c >= 0 && c != '\r') {
        acc_put(c);
        c = file_getc(in_file);
    }
    eat_eol(c);
    acc_store(p, len);
}

#pragma aux (bcproc) B_DSKI "B$DSKI"
void __far B_DSKI(int num)
{
    File *f = file_get(num);
    if (f->mode == M_BINARY || f->mode == M_ISAM)
        rt_error(54);
    if (f->mode & (M_OUTPUT | M_APPEND) && f->kind != K_COM)
        rt_error(62);               /* as QBX: nothing to read */
    in_file = f;
    in_num = file_num;
    in_str = file_str;
    in_line = file_line;
}

/* INPUT$(count, n), 7FFFh: the keyboard */
#pragma aux (bcproc) B_FINP "B$FINP"
SD *__far B_FINP(int count, int num)
{
    SD *t;
    ushort i;
    if (count < 0)
        rt_error(E_FUNC);
    if (num == 0x7FFF) {
        t = str_temp(count);
        for (i = 0; i < (ushort)count; ++i) {
            char c;
            if (con_in()) {
                c = (char)con_key(1);
            } else if (dos_read(0, &c, 1) != 1) {
                rt_error(62);
            }
            t->p[i] = c;
        }
        return t;
    }
    {
        File *f = file_get(num);
        if (f->mode == M_ISAM)
            rt_error(54);
        if (f->mode & (M_OUTPUT | M_APPEND) && f->kind != K_COM)
            rt_error(62);
        t = str_temp(count);
        if (f->mode == M_BINARY && f->kind == K_DISK) {
            ushort n = raw_read(f->h, t->p, count);
            f->pos += n;
            if (n < (ushort)count)
                rt_error(62);
            return t;
        }
        for (i = 0; i < (ushort)count; ++i) {
            int c = file_getc(f);
            if (c < 0)
                rt_error(62);
            t->p[i] = (char)c;
        }
        return t;
    }
}

/* ------------------------------------------------------------------ */
/* Functions */

#pragma aux (bcproc) B_FREF "B$FREF"
int __far B_FREF(void)
{
    int n;
    for (n = 1; n < 256; ++n)
        if (!file_find(n))
            return n;
    rt_error(67);
    return 0;
}

#pragma aux (bcproc) B_FEOF "B$FEOF"
int __far B_FEOF(int num)
{
    File *f = file_get(num);
    if (f->mode == M_ISAM)
        return isam_info(f, 0);
    if (f->kind == K_COM)
        return com_avail(f) ? 0 : -1;
    if (f->mode & (M_OUTPUT | M_APPEND))
        rt_error(54);
    if (f->mode == M_INPUT)
        return file_peek(f) < 0 ? -1 : 0;
    return f->eof ? -1 : 0;
}

#pragma aux (bcproc) B_FLOF "B$FLOF"
long __far B_FLOF(int num)
{
    File *f = file_get(num);
    if (f->mode == M_ISAM)
        return isam_count(f);
    if (f->kind == K_COM)
        return 512;
    if (f->kind == K_SCRN || f->kind == K_CONS ||
        f->kind == K_KYBD)
        rt_error(E_FUNC);
    if (f->kind == K_LPT || is_char_dev(f->h))
        return 1;
    return file_size(f);
}

/* position of the next byte of a sequential file, from 0 */
static long seq_pos(File *f)
{
    return f->pos + f->bi;
}

#pragma aux (bcproc) B_FLOC "B$FLOC"
long __far B_FLOC(int num)
{
    File *f = file_get(num);
    if (f->mode == M_ISAM)
        rt_error(54);
    if (f->kind == K_COM)
        return com_avail(f);
    if (f->mode & (M_RANDOM | M_BINARY))
        return f->pos;
    if (f->mode == M_INPUT) {
        /* the number of 128-byte blocks read */
        long p = seq_pos(f);
        return p ? (p + 127) >> 7 : 1;
    }
    return seq_pos(f) >> 7;
}

#pragma aux (bcproc) B_FSEK "B$FSEK"
long __far B_FSEK(int num)
{
    File *f = file_get(num);
    if (f->mode == M_ISAM)
        return 0;
    if (f->mode & (M_RANDOM | M_BINARY))
        return f->pos + 1;
    return seq_pos(f) + 1;
}

#pragma aux (bcproc) B_FATR "B$FATR"
long __far B_FATR(int num, int what)
{
    File *f;
    if (what != 1 && what != 2)
        rt_error(E_FUNC);
    f = file_get(num);
    return what == 1 ? f->mode : f->h;
}

/* SEEK n, p */
#pragma aux (bcproc) B_SSEK "B$SSEK"
void __far B_SSEK(int num, long p)
{
    File *f = file_get(num);
    if (f->mode == M_ISAM)
        return;
    if (p < 1)
        rt_error(63);               /* Bad record number */
    --p;
    f->eof = 0;
    if (f->mode == M_RANDOM) {
        f->pos = p;
        f->bi = 0;
        return;
    }
    if (f->mode & (M_OUTPUT | M_APPEND))
        file_flush(f);
    raw_seek(f->h, p, 0);
    f->pos = p;
    f->bn = f->bi = 0;
}

/* WIDTH #n, w */
#pragma aux (bcproc) B_FWID "B$FWID"
void __far B_FWID(int num, int w)
{
    File *f;
    if (w < 1 || w > 255)
        rt_error(E_FUNC);
    f = file_get(num);
    f->dev.width = w;
}

/* LOCK / UNLOCK: flags 1 UNLOCK, 2 a range of records or bytes */
#pragma aux (bcproc) B_LOCK "B$LOCK"
void __far B_LOCK(int num, long a, long b, ushort flags)
{
    File *f = file_get(num);
    long at = 0, len = 0x3FFFFFFFL;
    Regs r;
    int e;
    if (f->mode == M_ISAM)
        rt_error(E_FUNC);
    if ((flags & 2) && (f->mode & (M_RANDOM | M_BINARY))) {
        if (a < 1 || b < a)
            rt_error(63);
        at = a - 1;
        len = b - a + 1;
        if (f->mode == M_RANDOM) {
            at *= f->reclen;
            len *= f->reclen;
        }
    }
    r.ax = 0x5C00 | (flags & 1);
    r.bx = f->h;
    r.cx = (ushort)(at >> 16);
    r.dx = (ushort)at;
    r.si = (ushort)(len >> 16);
    r.di = (ushort)len;
    e = dos_call(&r);
    if (e)
        rt_error(70);               /* Permission denied */
}
