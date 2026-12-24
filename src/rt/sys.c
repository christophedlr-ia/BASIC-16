/*
 * BASIC-16 runtime: CLEAR, STACK, RUN, memory functions, DEF SEG, the
 * environment, the date and the time.
 */
#include "rt.h"

extern ushort b_seg;
#pragma aux b_seg "b$seg"
extern ushort rt_top, rt_frame;
#pragma aux rt_top "*"
#pragma aux rt_frame "*"
extern ushort ev_level;             /* crt0.asm */
#pragma aux ev_level "*"
extern ushort sa_first[2], sa_last;     /* the BC_SA list (crt0.asm) */
#pragma aux sa_first "sa_begin"
#pragma aux sa_last "sa_end"
void __far fp_init(void);
#pragma aux fp_init "*" modify [ax bx cx dx es]
void __far rt_restore(void);
#pragma aux rt_restore "*" modify [ax dx]

void err_reset(void);
void data_reset(void);
ushort str_free_space(void);
int str_shift(char *lo, char *st);
char *str_limit(void);
void (*ev_reset)(void);             /* event.c: every event off */

#define STACK_MIN 3072

static ushort mod_word(ushort cs, ushort off)
{
    return *(const ushort __far *)MK_FP(cs, off);
}

/* gives DOS back every memory block of the program but the program and
   its environment (dynamic arrays) */
static void free_far(void)
{
    Regs r;
    ushort seg, env = *(ushort __far *)MK_FP(rt_psp, 0x2C);
    r.ax = 0x5200;
    r.bx = 0;
    r.ds = r.es = rt_ds;
    r.bp = 0;
    rt_intr(0x21, &r);
    seg = *(ushort __far *)MK_FP(r.es, r.bx - 2);
    for (;;) {
        uchar __far *m = (uchar __far *)MK_FP(seg, 0);
        ushort size = *(ushort __far *)(m + 3);
        uchar kind = m[0];
        if (kind != 'M' && kind != 'Z')
            break;
        if (*(ushort __far *)(m + 1) == rt_psp && seg + 1 != rt_psp &&
            seg + 1 != env)
            dos_free(seg + 1);
        if (kind == 'Z')
            break;
        seg += size + 1;
    }
}

static void stop_all(void)
{
    if (ev_reset)
        ev_reset();
    if (files_close)
        files_close();
    out_screen();
    input_end();
    free_far();
}

/* CLEAR: every variable is 0 or empty (BC_DATA, up to BC_FT, and blank
   COMMON); given: a stack of size bytes */
#pragma aux (bcproc) sys_clear "*"
void __far sys_clear(ushort size, int given)
{
    ushort *sa;
    ushort lo = 0xFFFF, hi = 0;
    if (((ushort *)rt_frame)[-1] || ev_level)
        rt_error(E_FUNC);           /* in a procedure */
    stop_all();
    for (sa = sa_first; sa < &sa_last; sa += 2) {
        ushort cs = sa[1], n = mod_word(cs, 0x1A);
        if (mod_word(cs, 0x0E) < lo)
            lo = mod_word(cs, 0x0E);
        if (!hi || mod_word(cs, 0x10) < hi)
            hi = mod_word(cs, 0x10);
        if (n)
            far_set(rt_ds, mod_word(cs, 0x18), 0, n);
    }
    if (hi > lo)
        far_set(rt_ds, lo, 0, hi - lo);
    err_reset();
    data_reset();
    if (given) {
        ushort begin = (ushort)&stack_begin;
        if (size < STACK_MIN)
            size = STACK_MIN;
        if ((unsigned long)begin + size + 1024 > (ushort)str_limit())
            rt_error(E_MEMORY);
        rt_top = (begin + size) & ~1u;
    }
    str_init((char *)rt_top, str_limit());
}

/* STACK n: the distance the stack must move by */
#pragma aux (bcproc) sys_stack "*"
int __far sys_stack(long size)
{
    ushort begin = (ushort)&stack_begin, top;
    int delta;
    if (size < 0 || ((ushort *)rt_frame)[-1])
        rt_error(E_FUNC);
    if (size < STACK_MIN)
        size = STACK_MIN;
    if (size > 0x7000)
        size = 0x7000;
    top = (begin + (ushort)size) & ~1u;
    delta = top - rt_top;
    if (!delta || !str_shift((char *)top, (char *)begin))
        return 0;
    rt_top = top;
    return delta;
}

#pragma aux (bcproc) sys_restart "*"
void __far sys_restart(void)
{
    stop_all();
    rt_run_exits();
    rt_vec_off();
    rt_restore();
}

/* ------------------------------------------------------------------ */
/* Memory */

static ushort far_free(void)        /* paragraphs */
{
    Regs r;
    r.ax = 0x4800;
    r.bx = 0xFFFF;
    dos_call(&r);
    return r.bx;
}

static long far_kept;               /* given away with SETMEM */

/* FRE(s$): the string space */
#pragma aux (bcproc) B_FRSD "B$FRSD"
long __far B_FRSD(SD *s)
{
    str_done(s);
    return str_free_space();
}

static ushort get_sp(void);
#pragma aux get_sp = "mov ax,sp" value [ax]

/* FRE(-1): far memory, FRE(-2): the stack, FRE(-3): expanded memory */
#pragma aux (bcproc) B_FRI2 "B$FRI2"
long __far B_FRI2(int n)
{
    if (n == -1)
        return (long)far_free() * 16 - far_kept;
    if (n == -2)
        return get_sp() - (ushort)&stack_begin;
    if (n == -3)
        rt_error(73);               /* Feature unavailable */
    return str_free_space();
}

/* SETMEM(n): changes the size of the far heap; its new size. The runtime
   takes its far memory from DOS when it needs it, so that the memory a
   program gives away is already free */
#pragma aux (bcproc) B_SETM "B$SETM"
long __far B_SETM(long n)
{
    far_kept -= n;
    if (far_kept < 0)
        far_kept = 0;
    return (long)far_free() * 16 - far_kept;
}

/* STACK: the largest stack there is room for */
#pragma aux (bcproc) B_FSTK "B$FSTK"
long __far B_FSTK(void)
{
    return (long)str_free_space() + (rt_top - (ushort)&stack_begin);
}

#pragma aux (bcproc) B_DSEG "B$DSEG"
void __far B_DSEG(ushort s) { b_seg = s; }
#pragma aux (bcproc) B_DSG0 "B$DSG0"
void __far B_DSG0(void) { b_seg = rt_ds; }

/* SADD (AX) and SSEGADD (DX:AX) */
#pragma aux (bcproc) B_SADD "B$SADD"
void __far *__far B_SADD(SD *s) { return MK_FP(rt_ds, s->p); }
#pragma aux (bcproc) B_SSEG "B$SSEG"
ushort __far B_SSEG(SD *s) { s = s; return rt_ds; }

/* VARPTR$: the type code and the address */
#pragma aux (bcproc) B_VARP "B$VARP"
SD *__far B_VARP(ushort off, int type)
{
    char b[3];
    b[0] = (char)type;
    b[1] = (char)off;
    b[2] = (char)(off >> 8);
    return str_make(b, 3);
}

/* ------------------------------------------------------------------ */
/* The environment and the command line */

static char __far *env_start(void)
{
    return (char __far *)MK_FP(*(ushort __far *)MK_FP(rt_psp, 0x2C), 0);
}

static SD *far_str(const char __far *p)
{
    ushort n = 0;
    SD *t;
    while (p[n])
        ++n;
    t = str_temp(n);
    while (n--)
        t->p[n] = p[n];
    return t;
}

/* the variable whose name is name[0..n), or 0 */
static char __far *env_find(const char *name, ushort n)
{
    char __far *p;
    ushort i;
    for (p = env_start(); *p; ++p) {
        for (i = 0; i < n && p[i] == name[i]; ++i)
            ;
        if (i == n && p[i] == '=')
            return p;
        while (*p)
            ++p;
    }
    return 0;
}

#pragma aux (bcproc) B_FEVS "B$FEVS"
SD *__far B_FEVS(SD *s)
{
    char __far *p;
    ushort n = s->len;
    if (!n)
        rt_error(E_FUNC);
    p = env_find(s->p, n);
    str_done(s);
    return p ? far_str(p + n + 1) : str_temp(0);
}

#pragma aux (bcproc) B_FEVI "B$FEVI"
SD *__far B_FEVI(int n)
{
    char __far *p = env_start();
    if (n < 1 || n > 255)
        rt_error(E_FUNC);
    while (--n && *p) {
        while (*p)
            ++p;
        ++p;
    }
    return far_str(p);
}

/* ENVIRON "NAME=value" (or a space); an empty value or ";" removes it */
#pragma aux (bcproc) B_SENV "B$SENV"
void __far B_SENV(SD *s)
{
    ushort n = 0, v, vn, i, size, end;
    char __far *env = env_start(), __far *p;
    while (n < s->len && s->p[n] != '=' && s->p[n] != ' ')
        ++n;
    if (!n || n >= s->len)
        rt_error(E_FUNC);
    v = n + 1;
    vn = s->len - v;
    if (vn == 1 && s->p[v] == ';')
        vn = 0;
    size = *(ushort __far *)MK_FP((ushort)((unsigned long)env >> 16) - 1, 3)
           << 4;
    p = env_find(s->p, n);
    end = 0;
    while (env[end] || env[end + 1])
        ++end;
    ++end;                          /* the last 0 */
    if (!env[0])
        end = 0;
    if (p) {
        ushort at = (ushort)(unsigned long)p, k = at;
        while (env[k])
            ++k;
        ++k;
        for (i = k; i <= end; ++i)
            env[at + i - k] = env[i];
        end -= k - at;
    }
    if (vn) {
        if (end + n + 1 + vn + 2 > size) {
            env[end] = 0;
            rt_error(E_MEMORY);
        }
        for (i = 0; i < n; ++i)
            env[end++] = s->p[i];
        env[end++] = '=';
        for (i = 0; i < vn; ++i)
            env[end++] = s->p[v + i];
        env[end++] = 0;
    }
    env[end] = 0;
    str_done(s);
}

/* COMMAND$: in upper case, without the blanks before it */
#pragma aux (bcproc) B_FCMD "B$FCMD"
SD *__far B_FCMD(void)
{
    const char __far *p = (const char __far *)MK_FP(rt_psp, 0x80);
    ushort n = (uchar)*p++, i;
    SD *t;
    while (n && (*p == ' ' || *p == '\t')) {
        ++p;
        --n;
    }
    while (n && p[n - 1] == ' ')
        --n;
    t = str_temp(n);
    for (i = 0; i < n; ++i) {
        char c = p[i];
        if (c >= 'a' && c <= 'z')
            c -= 32;
        t->p[i] = c;
    }
    return t;
}

/* ------------------------------------------------------------------ */
/* DATE$, TIME$, SLEEP */

static void two(char *p, ushort v)
{
    p[0] = (char)('0' + v / 10 % 10);
    p[1] = (char)('0' + v % 10);
}

#pragma aux (bcproc) B_FDAT "B$FDAT"
SD *__far B_FDAT(void)
{
    char b[10];
    Regs r;
    r.ax = 0x2A00;
    dos_call(&r);
    two(b, r.dx >> 8);
    b[2] = '-';
    two(b + 3, r.dx & 0xFF);
    b[5] = '-';
    two(b + 6, r.cx / 100);
    two(b + 8, r.cx % 100);
    return str_make(b, 10);
}

#pragma aux (bcproc) B_FTIM "B$FTIM"
SD *__far B_FTIM(void)
{
    char b[8];
    Regs r;
    r.ax = 0x2C00;
    dos_call(&r);
    two(b, r.cx >> 8);
    b[2] = ':';
    two(b + 3, r.cx & 0xFF);
    b[5] = ':';
    two(b + 6, r.dx >> 8);
    return str_make(b, 8);
}

/* up to three numbers between separators; their count, 0 if bad */
static int numbers(SD *s, char sep1, char sep2, ushort *v)
{
    ushort i = 0;
    int n = 0;
    for (;;) {
        ushort digits = 0, x = 0;
        while (i < s->len && s->p[i] >= '0' && s->p[i] <= '9' && digits < 4) {
            x = x * 10 + (s->p[i++] - '0');
            ++digits;
        }
        if (!digits)
            return 0;
        v[n++] = x;
        if (i >= s->len)
            break;
        if ((s->p[i] != sep1 && s->p[i] != sep2) || n == 3)
            return 0;
        ++i;
    }
    str_done(s);
    return n;
}

#pragma aux (bcproc) B_SDAT "B$SDAT"
void __far B_SDAT(SD *s)
{
    ushort v[3];
    Regs r;
    if (numbers(s, '-', '/', v) != 3)
        rt_error(E_FUNC);
    if (v[2] < 100)
        v[2] += 1900;
    r.ax = 0x2B00;
    r.cx = v[2];
    r.dx = (v[0] << 8) | v[1];
    if (v[0] > 12 || v[1] > 31 || v[2] < 1980 || v[2] > 2099)
        rt_error(E_FUNC);
    dos_call(&r);
    if (r.ax & 0xFF)
        rt_error(E_FUNC);
}

#pragma aux (bcproc) B_STIM "B$STIM"
void __far B_STIM(SD *s)
{
    ushort v[3];
    Regs r;
    v[1] = v[2] = 0;
    if (!numbers(s, ':', '.', v) || v[0] > 23 || v[1] > 59 || v[2] > 59)
        rt_error(E_FUNC);
    r.ax = 0x2D00;
    r.cx = (v[0] << 8) | v[1];
    r.dx = v[2] << 8;
    dos_call(&r);
    if (r.ax & 0xFF)
        rt_error(E_FUNC);
}

#define TICKS (*(volatile unsigned long __far *)MK_FP(0x40, 0x6C))
static ushort bios_key(ushort ax);
#pragma aux bios_key = "int 16h" "jnz have" "xor ax,ax" "have:" \
    parm [ax] value [ax]
extern volatile ushort b_evtflg;
#pragma aux b_evtflg "b$EVTFLG"

/* SLEEP n: seconds, 0: until a key or an event */
#pragma aux (bcproc) B_SLEP "B$SLEP"
void __far B_SLEP(long n)
{
    unsigned long last = TICKS, left;
    if (n < 0)
        rt_error(E_FUNC);
    left = n > 86400L ? 1572480UL : (unsigned long)n * 182 / 10;
    while (!bios_key(0x0100) && !b_evtflg) {
        unsigned long t = TICKS;
        Regs r;
        if (t != last) {
            last = t;
            if (n && !left--)
                break;
        }
        r.ax = 0x0B00;              /* Ctrl+C */
        dos_call(&r);
    }
}
