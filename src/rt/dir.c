/*
 * BASIC-16 runtime: directories: KILL, NAME, MKDIR, RMDIR, CHDIR, CHDRIVE,
 * FILES, DIR$, CURDIR$.
 */
#include "file.h"

typedef struct Dta {
    char res[21];
    uchar attr;
    ushort time, date;
    long size;
    char name[13];
} Dta;

static Dta dta;                     /* KILL, FILES */
static Dta dir_dta;                 /* DIR$ */
static uchar dir_on;

static int find(Dta *d, const char *path, ushort attr)
{
    Regs r;
    r.ax = 0x1A00;
    r.dx = (ushort)d;
    dos_call(&r);
    r.ax = path ? 0x4E00 : 0x4F00;
    r.cx = attr;
    r.dx = (ushort)path;
    return dos_call(&r);
}

static ushort z_len(const char *p)
{
    ushort n = 0;
    while (p[n])
        ++n;
    return n;
}

static void path_call(ushort ax, char *path)
{
    Regs r;
    int e;
    r.ax = ax;
    r.dx = (ushort)path;
    r.cx = 0;
    e = dos_call(&r);
    if (e)
        rt_error(dos_err(e));
}

static int is_open(const char *path)
{
    ushort h[2];
    File *f;
    full_name(path, h);
    for (f = files; f; f = f->next)
        if (f->kind == K_DISK && f->mode != M_ISAM && f->name == h[0] &&
            f->name2 == h[1])
            return 1;
    return 0;
}

#pragma aux (bcproc) B_KILL "B$KILL"
void __far B_KILL(SD *name)
{
    char *path = path_z(name);
    char full[142];
    ushort base = 0, i, k;
    int e = find(&dta, path, 0);
    if (e)
        rt_error(dos_err(e));
    for (i = 0; path[i]; ++i) {
        full[i] = path[i];
        if (path[i] == '\\' || path[i] == '/' || path[i] == ':')
            base = i + 1;
    }
    do {
        k = 0;
        do
            full[base + k] = dta.name[k];
        while (dta.name[k++]);
        if (is_open(full))
            rt_error(55);
        path_call(0x4100, full);
    } while (!find(&dta, 0, 0));
}

#pragma aux (bcproc) B_NAME "B$NAME"
void __far B_NAME(SD *from, SD *to)
{
    char old[130];
    char *p = path_z(from);
    Regs r;
    ushort i = 0;
    int e;
    do
        old[i] = p[i];
    while (p[i++]);
    p = path_z(to);
    e = find(&dta, old, 0x10);
    if (e)
        rt_error(dos_err(e));
    if (is_open(old))
        rt_error(55);
    if (!find(&dta, p, 0x10))
        rt_error(58);               /* File already exists */
    r.ax = 0x5600;
    r.dx = (ushort)old;
    r.di = (ushort)p;
    e = dos_call(&r);
    if (e)
        rt_error(dos_err(e));
}

#pragma aux (bcproc) B_MDIR "B$MDIR"
void __far B_MDIR(SD *s) { path_call(0x3900, path_z(s)); }
#pragma aux (bcproc) B_RDIR "B$RDIR"
void __far B_RDIR(SD *s) { path_call(0x3A00, path_z(s)); }
#pragma aux (bcproc) B_CDIR "B$CDIR"
void __far B_CDIR(SD *s) { path_call(0x3B00, path_z(s)); }

static int drive_of(const char *p)
{
    char c = *p;
    if (c >= 'a' && c <= 'z')
        c -= 32;
    if (c < 'A' || c > 'Z')
        rt_error(68);
    return c - 'A';
}

static int cur_drive(void)
{
    Regs r;
    r.ax = 0x1900;
    dos_call(&r);
    return r.ax & 0xFF;
}

#pragma aux (bcproc) B_CHDR "B$CHDR"
void __far B_CHDR(SD *s)
{
    char *p = path_z(s);
    Regs r;
    int d;
    if (!*p)
        return;
    d = drive_of(p);
    r.ax = 0x0E00;
    r.dx = d;
    dos_call(&r);
    if (cur_drive() != d)
        rt_error(68);               /* Device unavailable */
}

/* "C:\DIR" of drive d (0: A) */
static SD *cur_dir(int d)
{
    char buf[70];
    Regs r;
    int e;
    buf[0] = (char)('A' + d);
    buf[1] = ':';
    buf[2] = '\\';
    buf[3] = 0;
    r.ax = 0x4700;
    r.dx = d + 1;
    r.si = (ushort)(buf + 3);
    e = dos_call(&r);
    if (e)
        rt_error(e == 15 ? 68 : dos_err(e));
    return str_make(buf, z_len(buf));
}

#pragma aux (bcproc) B_FCD0 "B$FCD0"
SD *__far B_FCD0(void)
{
    return cur_dir(cur_drive());
}

#pragma aux (bcproc) B_FCD1 "B$FCD1"
SD *__far B_FCD1(SD *s)
{
    char *p = path_z(s);
    return cur_dir(*p ? drive_of(p) : cur_drive());
}

#pragma aux (bcproc) B_FDR1 "B$FDR1"
SD *__far B_FDR1(SD *s)
{
    char *p = path_z(s);
    dir_on = 0;
    if (find(&dir_dta, p, 0))
        return str_temp(0);
    dir_on = 1;
    return str_make(dir_dta.name, z_len(dir_dta.name));
}

/* DIR$: the next name; "" at the end, then an error */
#pragma aux (bcproc) B_FDR0 "B$FDR0"
SD *__far B_FDR0(void)
{
    if (!dir_on)
        rt_error(E_FUNC);
    if (find(&dir_dta, 0, 0)) {
        dir_on = 0;
        return str_temp(0);
    }
    return str_make(dir_dta.name, z_len(dir_dta.name));
}

/* one entry of FILES: 18 characters */
static void file_entry(const Dta *d)
{
    const char *p = d->name;
    ushort k = 0;
    for (; *p && *p != '.'; ++p, ++k)
        out_char(*p);
    out_spaces(8 - k);
    k = 0;
    if (*p) {
        for (; *p; ++p, ++k)
            out_char(*p);
    }
    out_spaces(k < 4 ? 4 - k : 0);
    out_bytes((d->attr & 0x10) ? "<DIR> " : "      ", 6);
}

#pragma aux (bcproc) B_FILS "B$FILS"
void __far B_FILS(SD *s)
{
    char *p = path_z(s);
    int d = cur_drive(), e, n = 0;
    SD *cd;
    Regs r;
    if (!*p) {
        p[0] = '*';
        p[1] = '.';
        p[2] = '*';
        p[3] = 0;
    }
    if (p[1] == ':')
        d = drive_of(p);
    cd = cur_dir(d);
    out_bytes(cd->p, cd->len);
    out_newline();
    str_done(cd);
    e = find(&dta, p, 0x10);
    if (e)
        rt_error(dos_err(e));
    do {
        if (n && n * 18 + 18 > (int)scr_dev.width) {
            out_newline();
            n = 0;
        }
        file_entry(&dta);
        ++n;
    } while (!find(&dta, 0, 0));
    out_newline();
    r.ax = 0x3600;
    r.dx = d + 1;
    dos_call(&r);
    {
        char buf[14];
        unsigned long v = (unsigned long)r.ax * r.cx * r.bx;
        n = fmt_long(buf, (long)v);
        out_bytes(buf, n);
    }
    out_bytes(" Bytes free", 11);
    out_newline();
}
