/*
 * BASIC-16 runtime: SHELL, RUN f$, CHAIN, BSAVE, BLOAD, IOCTL.
 */
#include "file.h"

extern ushort b_seg;
#pragma aux b_seg "b$seg"
void __far fp_init(void);
#pragma aux fp_init "*" modify [ax bx cx dx es]
void __far fp_term(void);
#pragma aux fp_term "*" modify [ax bx cx dx es]
void __far sys_restart(void);
#pragma aux (bcproc) sys_restart "*"
void __far chain_exec(const char *path);
#pragma aux chain_exec "*" parm [si] aborts
void (*ev_pause)(int on);           /* event.c */

static struct {
    ushort env;
    ushort tail[2], fcb1[2], fcb2[2];
} block;

#pragma aux (bcproc) B_SSHL "B$SSHL"
void __far B_SSHL(SD *s)
{
    static char tail[130];
    static const char fcb[2] = "";
    char path[80];
    const char __far *e = (const char __far *)
        MK_FP(*(ushort __far *)MK_FP(rt_psp, 0x2C), 0);
    ushort n = 0, i;
    Regs r;
    int err;
    if (s->len > 122)
        rt_error(E_FUNC);
    if (s->len) {
        tail[n++] = 0;
        tail[n++] = ' ';
        tail[n++] = '/';
        tail[n++] = 'C';
        tail[n++] = ' ';
        for (i = 0; i < s->len; ++i)
            tail[n++] = s->p[i];
        tail[0] = (char)(n - 1);
    } else {
        tail[n++] = 0;
    }
    tail[n] = 13;
    str_done(s);
    path[0] = 0;
    while (*e) {
        static const char name[] = "COMSPEC=";
        for (i = 0; i < 8 && e[i] == name[i]; ++i)
            ;
        if (i == 8) {
            for (i = 0; i < 79 && e[8 + i]; ++i)
                path[i] = e[8 + i];
            path[i] = 0;
            break;
        }
        while (*e++)
            ;
    }
    if (!path[0])
        rt_error(53);
    block.env = 0;
    block.tail[0] = (ushort)tail;
    block.tail[1] = block.fcb1[1] = block.fcb2[1] = rt_ds;
    block.fcb1[0] = block.fcb2[0] = (ushort)fcb;
    if (ev_pause)
        ev_pause(1);
    rt_vec_off();
    fp_term();
    r.ax = 0x4B00;
    r.bx = (ushort)&block;
    r.dx = (ushort)path;
    err = dos_call(&r);
    fp_init();
    rt_vec_on();
    if (ev_pause)
        ev_pause(0);
    if (err)
        rt_error(dos_err(err));
}

static ushort z_len(const char *p)
{
    ushort n = 0;
    while (p[n])
        ++n;
    return n;
}

/* adds an extension to a name without one */
static char *with_ext(char *path, const char *ext)
{
    ushort i, n = z_len(path);
    for (i = n; i; --i) {
        if (path[i - 1] == '.')
            return path;
        if (path[i - 1] == '\\' || path[i - 1] == '/' || path[i - 1] == ':')
            break;
    }
    for (i = 0; i < 5; ++i)
        path[n + i] = ext[i];
    return path;
}

static void run_file(SD *s)
{
    char *p = with_ext(path_z(s), ".EXE");
    Regs r;
    int e;
    r.ax = 0x3D00;
    r.dx = (ushort)p;
    e = dos_call(&r);
    if (e)
        rt_error(dos_err(e));
    r.bx = r.ax;
    r.ax = 0x3E00;
    dos_call(&r);
    sys_restart();
    chain_exec(p);
}

#pragma aux (bcproc) B_SRUN "B$SRUN"
void __far B_SRUN(SD *s) { run_file(s); }
#pragma aux (bcproc) B_SCHN "B$SCHN"
void __far B_SCHN(SD *s) { run_file(s); }

/* ------------------------------------------------------------------ */
/* BSAVE f$, o, l and BLOAD f$ [, o]: FDh, segment, offset, length, then
   the bytes; the default extension is .BAS */

static ushort open_z(char *p, ushort ax)
{
    Regs r;
    int e;
    r.ax = ax;
    r.cx = 0;
    r.dx = (ushort)p;
    e = dos_call(&r);
    if (e)
        rt_error(dos_err(e));
    return r.ax;
}

static void close_h(ushort h)
{
    Regs r;
    r.ax = 0x3E00;
    r.bx = h;
    dos_call(&r);
}

#pragma pack(1)
typedef struct Head {
    uchar id;
    ushort seg, off, len;
} Head;
#pragma pack()

#pragma aux (bcproc) B_BSAV "B$BSAV"
void __far B_BSAV(SD *f, ushort off, ushort len)
{
    Head hd;
    ushort h = open_z(with_ext(path_z(f), ".BAS"), 0x3C00);
    hd.id = 0xFD;
    hd.seg = b_seg;
    hd.off = off;
    hd.len = len;
    raw_write(h, &hd, sizeof hd);
    raw_write(h, MK_FP(b_seg, off), len);
    close_h(h);
}

#pragma aux (bcproc) B_BLOD "B$BLOD"
void __far B_BLOD(SD *f, ushort off, int given)
{
    Head hd;
    ushort h = open_z(with_ext(path_z(f), ".BAS"), 0x3D00);
    if (raw_read(h, &hd, sizeof hd) < sizeof hd || hd.id != 0xFD) {
        close_h(h);
        rt_error(54);
    }
    raw_read(h, given ? MK_FP(b_seg, off) : MK_FP(hd.seg, hd.off), hd.len);
    close_h(h);
}

/* ------------------------------------------------------------------ */

static ushort ioctl(int num, ushort ax, char *p, ushort n)
{
    File *f = file_get(num);
    Regs r;
    r.ax = 0x4400;
    r.bx = f->h;
    if (f->kind == K_COM || dos_call(&r) || !(r.dx & 0x4000))
        rt_error(E_FUNC);
    r.ax = ax;
    r.bx = f->h;
    r.cx = n;
    r.dx = (ushort)p;
    if (dos_call(&r))
        rt_error(E_FUNC);
    return r.ax;
}

#pragma aux (bcproc) B_SICT "B$SICT"
void __far B_SICT(int num, SD *s)
{
    ioctl(num, 0x4403, s->p, s->len);
    str_done(s);
}

#pragma aux (bcproc) B_FICT "B$FICT"
SD *__far B_FICT(int num)
{
    char buf[128];
    ushort n = ioctl(num, 0x4402, buf, sizeof buf);
    return str_make(buf, n);
}
