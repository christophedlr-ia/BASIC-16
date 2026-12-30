/*
 * BASIC-16 runtime: start, end and fatal run-time errors.
 */
#include "rt.h"

void __far rt_restore(void);
#pragma aux rt_restore "*" modify [ax dx]

extern ushort b_seg;                /* DEF SEG */
#pragma aux b_seg "b$seg"

void (*files_close)(void);
void (*scr_wait)(void);

/* what events, sound, the screen and B_OnExit undo at the end */
#define NEXIT 6
static void (*exits[NEXIT])(void);

void rt_on_exit(void (*f)(void))
{
    int i;
    for (i = 0; i < NEXIT; ++i) {
        if (exits[i] == f)
            return;
        if (!exits[i]) {
            exits[i] = f;
            return;
        }
    }
}

void rt_run_exits(void)
{
    int i;
    for (i = 0; i < NEXIT; ++i) {
        void (*f)(void) = exits[i];
        exits[i] = 0;
        if (f)
            f();
    }
}

#pragma aux (bcproc) rt_init "*"
void __far rt_init(char *lo, char *hi)
{
    str_init(lo, hi);
    b_seg = rt_ds;
    out_dev = &scr_dev;
    out_hook = 0;
    out_end = 0;
    scr_dev.col = 0;
    rt_vec_on();
}

static void dos_exit(uchar code);
#pragma aux dos_exit = "mov ah,4Ch" "int 21h" parm [al] aborts

void __far rt_exit(int code)
{
    void (*p)(void) = files_close;
    files_close = 0;                /* (an error there ends here) */
    if (p)
        p();
    rt_run_exits();
    rt_vec_off();
    rt_restore();
    dos_exit((uchar)code);
}

/* The messages, in the code segment (DGROUP is the string space): a
   code byte, the text, a 0 byte; a 0 code ends the list */
#define CODESEG __based(__segname("B16_TEXT"))
static const char CODESEG messages[] =
    "\002Syntax error\0"
    "\003RETURN without GOSUB\0"
    "\004Out of DATA\0"
    "\005Illegal function call\0"
    "\006Overflow\0"
    "\007Out of memory\0"
    "\011Subscript out of range\0"
    "\012Duplicate definition\0"
    "\013Division by zero\0"
    "\015Type mismatch\0"
    "\016Out of string space\0"
    "\020String formula too complex\0"
    "\023No RESUME\0"
    "\024RESUME without error\0"
    "\030Device timeout\0"
    "\031Device fault\0"
    "\033Out of paper\0"
    "\034Out of stack space\0"
    "\050Variable required\0"
    "\062FIELD overflow\0"
    "\063Internal error\0"
    "\064Bad file name or number\0"
    "\065File not found\0"
    "\066Bad file mode\0"
    "\067File already open\0"
    "\070FIELD statement active\0"
    "\071Device I/O error\0"
    "\072File already exists\0"
    "\073Bad record length\0"
    "\075Disk full\0"
    "\076Input past end of file\0"
    "\077Bad record number\0"
    "\100Bad file name\0"
    "\103Too many files\0"
    "\104Device unavailable\0"
    "\105Communication-buffer overflow\0"
    "\106Permission denied\0"
    "\107Disk not ready\0"
    "\110Disk-media error\0"
    "\111Feature unavailable\0"
    "\112Rename across disks\0"
    "\113Path/File access error\0"
    "\114Path not found\0"
    "\120Feature removed\0"
    "\121Invalid name\0"
    "\122Table not found\0"
    "\123Index not found\0"
    "\124Invalid column\0"
    "\125No current record\0"
    "\126Duplicate value for unique index\0"
    "\127Invalid operation on NULL index\0"
    "\130Database needs repair\0"
    "\131Insufficient ISAM buffers\0"
    "\133Object variable not set\0";

static void out_text(const char *s)
{
    ushort n = 0;
    while (s[n])
        ++n;
    out_bytes(s, n);
}

static void out_hex4(ushort v)
{
    char buf[4];
    int i;
    for (i = 3; i >= 0; --i) {
        buf[i] = "0123456789ABCDEF"[v & 15];
        v >>= 4;
    }
    out_bytes(buf, 4);
}

/* ------------------------------------------------------------------ */
/* Error trapping (modules compiled with /E or /X)
 *
 * A procedure frame (see crt0.asm) keeps, below the saved registers, the
 * number of its GOSUBs at [bp-0Ah] and its local error handler (ON LOCAL
 * ERROR) at [bp-0Ch]: 0 none, FFFEh RESUME NEXT, else the offset of the
 * handler. At the start of a statement, SP is the frame's base, below
 * the GOSUB return addresses. A module's statement table (header 0Ah)
 * gives the code offset of each statement (/X) or line number (/E). */

#define MH_TABLE  0x0A
#define MH_FLAGS  0x2E
#define MF_E      0x40
#define MF_X      0x20
#define MF_D      0x01

#define FW(f, o) (((ushort *)(f))[-(o) / 2])
#define F_PREV  2
#define F_LOCALS 8
#define F_GOSUB 0x0A
#define F_HANDLER 0x0C
#define F_EVSP 0x0E
#define F_EVGOS 0x10

extern ushort rt_frame;
#pragma aux rt_frame "*"

unsigned long __far rt_caller_at(void);
#pragma aux rt_caller_at "rt_caller" value [dx ax] modify [bx cx]

void __far rt_jump(ushort bp, ushort sp, ushort ip, ushort cs);
#pragma aux rt_jump "*" parm [ax] [bx] [cx] [dx] aborts

static ushort err_num;              /* ERR */
static long err_line;               /* ERL */
static uchar in_handler;
/* the statement of the error, where RESUME goes on */
static ushort x_bp, x_cs, x_stmt, x_next, x_gos;
/* the frame of the handler */
static ushort h_bp, h_gos;

/* module-level handlers (ON ERROR GOTO), by code segment */
#define NHANDLER 16
static struct {
    ushort cs, ip;                  /* ip FFFEh: RESUME NEXT */
} handlers[NHANDLER];

static ushort mod_word(ushort cs, ushort off)
{
    return *(const ushort __far *)MK_FP(cs, off);
}

/* The statement of code offset k in module cs (the last one starting
   before k), the next one and its line: 0 without a statement table */
static int stmt_at(ushort cs, ushort k, ushort *stmt, ushort *next,
                   ushort *line)
{
    const ushort __far *t;
    ushort best = 0, nx = 0xFFFF, bl = 0;
    ushort off = mod_word(cs, MH_TABLE);
    if (!(mod_word(cs, MH_FLAGS) & (MF_E | MF_D)) || !off)
        return 0;
    for (t = (const ushort __far *)MK_FP(cs, off); t[0]; t += 2) {
        if (t[0] < k) {
            if (t[0] >= best) {
                best = t[0];
                bl = t[1];
            }
        } else if (t[0] < nx) {
            nx = t[0];
        }
    }
    *stmt = best;
    *next = nx;
    *line = bl;
    return 1;
}

static ushort stmt_sp(ushort f, ushort gos)
{
    if (FW(f, F_EVSP))              /* in an event handler (evrun.asm) */
        return FW(f, F_EVSP) - 2 * (gos - FW(f, F_EVGOS));
    return f - 0x12 - FW(f, F_LOCALS) - 2 * gos;
}

static ushort bottom_frame(ushort f)
{
    while (FW(f, F_PREV))
        f = FW(f, F_PREV);
    return f;
}

static int handler_of(ushort cs)
{
    int i;
    for (i = 0; i < NHANDLER; ++i)
        if (handlers[i].cs == cs && handlers[i].ip)
            return i;
    return -1;
}

static void fatal(int code, ushort cs, ushort ip, int fault);

/* CLEAR: no handlers, no error */
void err_reset(void)
{
    int i;
    for (i = 0; i < NHANDLER; ++i)
        handlers[i].cs = handlers[i].ip = 0;
    in_handler = 0;
    err_num = 0;
    err_line = 0;
}

/*
 * An error at cs:ip (k: the code offset to look up). The handler is the
 * local handler of the innermost procedure that has one (the error is
 * then the statement of that procedure that was running), else the
 * module-level handler of the module (the error stays where it was).
 */
static void trap(int code, ushort cs, ushort k)
{
    ushort f = rt_frame, c = cs, ip = k;
    ushort stmt, next, line, hcs, hip;
    int h;

    if (in_handler || !f)
        return;
    /* a local handler */
    while (FW(f, F_PREV)) {
        if (FW(f, F_HANDLER)) {
            hcs = c;
            hip = FW(f, F_HANDLER);
            h_bp = f;
            goto found;
        }
        ip = ((ushort *)f)[1];
        c = ((ushort *)f)[2];
        f = FW(f, F_PREV);
    }
    /* the module-level handler of the innermost module with a table */
    f = rt_frame;
    c = cs;
    ip = k;
    for (;;) {
        if (stmt_at(c, ip, &stmt, &next, &line))
            break;
        if (!FW(f, F_PREV))
            return;
        ip = ((ushort *)f)[1];
        c = ((ushort *)f)[2];
        f = FW(f, F_PREV);
    }
    h = handler_of(c);
    if (h < 0)
        return;
    hcs = handlers[h].cs;
    hip = handlers[h].ip;
    h_bp = bottom_frame(f);
found:
    if (!stmt_at(c, ip, &stmt, &next, &line))
        return;
    err_num = (ushort)code;
    err_line = line;
    x_bp = f;
    x_cs = c;
    x_stmt = stmt;
    x_next = next;
    x_gos = FW(f, F_GOSUB);
    if (hip == 0xFFFE)
        rt_jump(f, stmt_sp(f, x_gos), next, c);
    h_gos = FW(h_bp, F_GOSUB);
    in_handler = 1;
    rt_jump(h_bp, stmt_sp(f, x_gos), hip, hcs);
}

/*
 * A run-time error: to the error handler if one is active, else fatal,
 * as BC 7.1's runtime prints it: a new line, then "<message> in module
 * <name> at address <segment>:<offset>" (with the line number in a
 * module compiled with /E or /X); the exit code is 255.
 */
void __far rt_error(int code)
{
    unsigned long at = rt_caller_at();
    ushort cs = (ushort)at, ip = (ushort)(at >> 16);
    extern ushort rt_errcs;
    /* a division fault gives the address of the instruction; INTO
       (Overflow) the one after it, as a call does */
    int fault = rt_errcs != 0 && code != E_OVERFLOW;
#pragma aux rt_errcs "*"
    input_end();
    out_screen();
    trap(code, cs, fault ? ip + 1 : ip);
    fatal(code, cs, ip, fault);
}

static void fatal(int code, ushort cs, ushort ip, int fault)
{
    const char __far *text = 0, __far *m;
    const char __far *name;
    ushort stmt, next, line;
    char buf[12];
    int i;

    for (m = messages; *m; ) {
        if ((uchar)*m == code) {
            text = m + 1;
            break;
        }
        while (*m++)
            ;
    }
    out_newline();
    if (!code)
        out_text("\nSTOP");
    else if (text)
        while (*text)
            out_char(*text++);
    else
        out_text("Unprintable error");
    if (stmt_at(cs, fault ? ip + 1 : ip, &stmt, &next, &line)) {
        out_text(" in line ");
        if (line || (mod_word(cs, MH_FLAGS) & MF_X)) {
            i = fmt_long(buf, line);
            out_bytes(buf + 1, i - 1);      /* without the sign's blank */
            out_text(" of");
        } else {
            out_text("No line number in");
        }
        out_text(" module ");
    } else {
        out_text(" in module ");
    }
    name = (const char __far *)MK_FP(cs, 2);
    for (i = 0; i < 8; ++i)
        out_char(name[i]);
    out_text(" at address ");
    out_hex4(cs);
    out_char(':');
    out_hex4(ip);
    out_newline();
    if (scr_wait)
        scr_wait();
    rt_exit(code ? 255 : 0);
}

#pragma aux (bcproc) B_STOP "B$STOP"
void __far B_STOP(void)
{
    unsigned long at = rt_caller_at();
    fatal(0, (ushort)at, (ushort)(at >> 16), 0);
}

/* ERR = n */
#pragma aux (bcproc) B_ERRS "B$ERRS"
void __far B_ERRS(ushort n)
{
    if (n > 255)
        rt_error(E_FUNC);
    err_num = n;
}

/* ON ERROR GOTO label (far address), 0 (FFFFh), RESUME NEXT (FFFEh) */
#pragma aux (bcproc) B_OEGA "B$OEGA"
void __far B_OEGA(ushort cs, ushort ip)
{
    int i, h = -1;
    for (i = 0; i < NHANDLER; ++i)
        if (handlers[i].cs == cs) {
            h = i;
            break;
        }
    if (ip == 0xFFFF) {
        if (h >= 0)
            handlers[h].ip = 0;
        if (in_handler) {
            /* ON ERROR GOTO 0 in a handler: the error is fatal */
            unsigned long at = rt_caller_at();
            in_handler = 0;
            fatal(err_num, (ushort)at, (ushort)(at >> 16), 0);
        }
        return;
    }
    if (h < 0)
        for (i = 0; i < NHANDLER; ++i)
            if (!handlers[i].cs) {
                h = i;
                break;
            }
    if (h < 0)
        rt_error(7);
    handlers[h].cs = cs;
    handlers[h].ip = ip;
}

/* ON LOCAL ERROR GOTO label (offset), 0, RESUME NEXT */
#pragma aux (bcproc) B_OEGP "B$OEGP"
void __far B_OEGP(ushort ip)
{
    ushort f = rt_frame;
    if (!FW(f, F_PREV)) {
        B_OEGA(rt_caller(), ip);
        return;
    }
    FW(f, F_HANDLER) = ip == 0xFFFF ? 0 : ip;
    if (ip == 0xFFFF && in_handler && h_bp == f) {
        unsigned long at = rt_caller_at();
        in_handler = 0;
        fatal(err_num, (ushort)at, (ushort)(at >> 16), 0);
    }
}

static void resume_check(void)
{
    if (!in_handler)
        rt_error(20);               /* RESUME without error */
    in_handler = 0;
    err_num = 0;
    err_line = 0;
    FW(h_bp, F_GOSUB) = h_gos;
    FW(x_bp, F_GOSUB) = x_gos;
}

/* RESUME, RESUME 0 */
#pragma aux (bcproc) B_RES0 "B$RES0"
void __far B_RES0(void)
{
    resume_check();
    rt_jump(x_bp, stmt_sp(x_bp, x_gos), x_stmt, x_cs);
}

#pragma aux (bcproc) B_RESN "B$RESN"
void __far B_RESN(void)
{
    resume_check();
    rt_jump(x_bp, stmt_sp(x_bp, x_gos), x_next, x_cs);
}

/* RESUME label: AX = the label, in the handler's code */
#pragma aux (bcproc) B_RESA "B$RESA" parm [ax]
void __far B_RESA(ushort label)
{
    ushort cs = rt_caller();
    resume_check();
    rt_jump(h_bp, stmt_sp(h_bp, h_gos), label, cs);
}

/* ERROR n */
#pragma aux (bcproc) B_SERR "B$SERR"
void __far B_SERR(ushort n)
{
    rt_error(n >= 1 && n <= 255 ? n : 5);
}

#pragma aux (bcproc) B_FERR "B$FERR"
ushort __far B_FERR(void)
{
    return err_num;
}

#pragma aux (bcproc) B_FERL "B$FERL"
long __far B_FERL(void)
{
    return err_line;
}

/* ERDEV, ERDEV$: no device error is recorded yet */
#pragma aux (bcproc) B_ERDV "B$ERDV"
ushort __far B_ERDV(void)
{
    return 0;
}

#pragma aux (bcproc) B_ERDS "B$ERDS"
SD *__far B_ERDS(void)
{
    return str_temp(0);
}

/* EXIT SUB, FUNCTION, DEF: the procedure's GOSUBs are left, and so is
   its error handler */
#pragma aux (bcproc) B_EXTS "B$EXTS"
void __far B_EXTS(void)
{
    FW(rt_frame, F_GOSUB) = 0;
    if (in_handler && h_bp == rt_frame)
        in_handler = 0;
}

/* the end of the module level (B$CENP) inside a handler */
#pragma aux (bcproc) rt_end_check "*"
void __far rt_end_check(void)
{
    if (in_handler)
        rt_error(19);               /* No RESUME */
}
