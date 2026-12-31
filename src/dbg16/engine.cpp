/*
 * DBG16 - breakpoints, steps, errors (see engine.h).
 */
#include "engine.h"

#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <stdio.h>
#include <string.h>

#include "../common/platform.h"

/* The coprocessor's own state is the program's: these are the only
   instructions of the debugger for it (a 387 is there with our runtime) */
static void fpuLoad(const unsigned char *x);
#pragma aux fpuLoad = 0xDB 0x2B 0x9B parm [ebx]         /* fld tbyte [ebx] */
static void fpuStore(unsigned char *x);
#pragma aux fpuStore = 0xDB 0x3B 0x9B parm [ebx]        /* fstp the same */
static void fpuInit();
#pragma aux fpuInit = 0xDB 0xE3                         /* fninit */

namespace b16 {

Engine::Engine()
    : judge(0), catchErrors(false), f_(0), lastBreak_(0), fresh_(false),
      atStmt_(false), inside_(false), touched_(false), retOn_(false)
{
    path_[0] = '\0';
    memset(points_, 0, sizeof points_);
    memset(pixels_, 0, sizeof pixels_);
    memset(&defSeg_, 0, sizeof defSeg_);
    memset(breaks_, 0, sizeof breaks_);
    memset(breakOrig_, BP_OPCODE, sizeof breakOrig_);
    memset(&stop_, 0, sizeof stop_);
}

void Engine::end()
{
    kill();
    target_.end();
}

void Engine::close()
{
    kill();
    if (f_)
        fclose(f_);
    f_ = 0;
    map_.clear();
}

const char *Engine::open(const char *path)
{
    close();
    memset(points_, 0, sizeof points_);
    memset(pixels_, 0, sizeof pixels_);
    memset(&defSeg_, 0, sizeof defSeg_);
    memset(breaks_, 0, sizeof breaks_);
    if (strlen(path) >= sizeof path_)
        return "File name too long";
    strcpy(path_, path);
    /* the program must not inherit this file */
    int h = sopen(path, O_RDONLY | O_BINARY | O_NOINHERIT, SH_DENYNO);
    f_ = h < 0 ? 0 : fdopen(h, "rb");
    if (!f_) {
        path_[0] = '\0';
        return "File not found";
    }
    if (!dbg_.open(f_))
        return 0;                       /* hasInfo() is false */
    if (!map_.load(dbg_))
        return "Out of memory";

    static const struct {
        const char *name;
        U8 point;
    } names[] = {
        { "rt_fatal", PT_FATAL }, { "rt_trap", PT_TRAP },
        { "rt_int23", PT_INT23 }, { "chain_exec", PT_CHAIN },
        { "B$STOP", PT_STOP }, { "B$CEND", PT_END },
        { "rt_messages", PT_MESSAGES },
        { "rt_frame", PT_FRAME }, { "stack_begin", PT_STACK },
        { "rt_barrier", PT_BARRIER }, { "rt_leave", PT_LEAVE },
        /* QBX's runtime */
        { "B$SCHN", PT_CHAIN }, { "B$SRUN", PT_CHAIN2 }
    };
    char name[64];
    unsigned seg, off;
    bool own = false;
    dbg_.rewindPublics();
    while (dbg_.nextPublic(seg, off, name, sizeof name))
        for (int i = 0; i < sizeof names / sizeof names[0]; ++i) {
            if (stricmp_a(name, names[i].name) != 0)
                continue;
            if (i == 3)
                own = true;
            else if (i > 10 && own)
                continue;
            Point &p = points_[names[i].point];
            p.known = true;
            p.seg = (U16)seg;
            p.off = (U16)off;
            p.orig = BP_OPCODE;
        }
    if (own) {
        /* our runtime: chain_exec only, wherever it was in the list */
        U16 s, o;
        points_[PT_CHAIN2].known = false;
        if (publicAt("chain_exec", s, o)) {
            points_[PT_CHAIN].seg = s;
            points_[PT_CHAIN].off = o;
        }
    }
    if (points_[PT_BARRIER].known) {
        /* our runtime: the only routines that use the video memory without
           the BIOS; DEF SEG comes before PEEK and POKE */
        static const char *const px[PIXELS] = {
            "px_get", "px_put", "px_hline", "px_read", "px_write", "px_copy",
            "B$DSEG", "B$BLOD"
        };
        for (int i = 0; i < PIXELS; ++i) {
            Point &p = pixels_[i];
            p.known = publicAt(px[i], p.seg, p.off);
            p.orig = BP_OPCODE;
        }
        defSeg_.known = publicAt("b$seg", defSeg_.seg, defSeg_.off);
    }
    return 0;
}

bool Engine::publicAt(const char *name, U16 &seg, U16 &off)
{
    char n[64];
    unsigned s, o;
    if (!f_ || !dbg_.publics())
        return false;
    dbg_.rewindPublics();
    while (dbg_.nextPublic(s, o, n, sizeof n)) {
        const char *p = n;
        size_t len = strlen(name);
        /* C puts '_' before or after its names */
        if (*p == '_' && *name != '_')
            ++p;
        if (stricmp_a(p, name) != 0 &&
            !(strlen(p) == len + 1 && p[len] == '_' &&
              strnicmp(p, name, len) == 0))
            continue;
        seg = (U16)s;
        off = (U16)o;
        return true;
    }
    return false;
}

void Engine::errorText(int code, char *buf, int size) const
{
    const Point &m = points_[PT_MESSAGES];
    buf[0] = '\0';
    if (!m.known || !loaded())
        return;
    U16 seg = abs(m.seg), off = m.off;
    U8 c;
    while ((c = Target::byteAt(seg, off++)) != 0) {
        int n = 0;
        U8 t;
        while ((t = Target::byteAt(seg, off++)) != 0)
            if (n < size - 1)
                buf[n++] = (char)t;
        buf[n] = '\0';
        if (c == code)
            return;
    }
    buf[0] = '\0';
}

/* ------------------------------------------------------------------ */
/* INT 3: orig is BP_OPCODE when it is not there. The byte is read each
   time, since the runtime rewrites the floating-point instructions, and it
   is put back only if the INT 3 is still there. */

bool Engine::arm(U16 seg, U16 off, U8 &orig)
{
    if (orig != BP_OPCODE)
        return true;
    orig = Target::byteAt(abs(seg), off);
    if (orig == BP_OPCODE)
        return false;
    Target::poke(abs(seg), off, BP_OPCODE);
    return true;
}

bool Engine::disarm(U16 seg, U16 off, U8 &orig)
{
    if (orig == BP_OPCODE)
        return false;
    if (Target::byteAt(abs(seg), off) == BP_OPCODE)
        Target::poke(abs(seg), off, orig);
    orig = BP_OPCODE;
    return true;
}

void Engine::armStmt(const Place &p)
{
    arm(p.run->seg, p.stmt().off, p.stmt().orig);
}

/* All statements (also called by INT 1Bh) */
void Engine::armAll()
{
    for (StmtRun *u = map_.runs(); u; u = u->next)
        for (unsigned i = 0; i < u->count; ++i)
            arm(u->seg, u->s[i].off, u->s[i].orig);
}

/* Nothing would tell that the program uses its screen: QBX's runtime,
   modules in C, or PEEK and POKE in the video memory */
bool Engine::needsScreen() const
{
    if (target_.screens.always() || !points_[PT_BARRIER].known)
        return true;
    if (!defSeg_.known)
        return false;
    U16 s = Target::wordAt(abs(defSeg_.seg), defSeg_.off);
    return s >= 0x9001 && s < 0xC000;
}

void Engine::armPixels()
{
    if (screens().on() && !screens().program())
        for (int i = 0; i < PIXELS; ++i)
            if (pixels_[i].known)
                arm(pixels_[i].seg, pixels_[i].off, pixels_[i].orig);
}

/* The program is at a routine of pixels_: it gets its screen */
bool Engine::pixels(U16 seg, U16 off)
{
    int i;
    for (i = 0; i < PIXELS; ++i)
        if (pixels_[i].orig != BP_OPCODE && pixels_[i].seg == seg &&
            pixels_[i].off == off)
            break;
    if (i == PIXELS)
        return false;
    for (i = 0; i < PIXELS; ++i)
        disarm(pixels_[i].seg, pixels_[i].off, pixels_[i].orig);
    t_regs.ip = off;
    target_.screens.toProgram();
    return true;
}

/* The breakpoints, and the places of the runtime that matter */
void Engine::armPoints()
{
    int i;
    armPixels();
    for (i = 0; i <= PT_STOP; ++i)
        if (points_[i].known && (i != PT_TRAP || catchErrors))
            arm(points_[i].seg, points_[i].off, points_[i].orig);
    for (i = 0; i < MAX_BREAKS; ++i) {
        const Breakpoint &b = breaks_[i];
        if (!b.number || !b.enabled)
            continue;
        U8 *o = origAt(b.seg, b.off);
        arm(b.seg, b.off, o ? *o : breakOrig_[i]);
    }
}

void Engine::disarmAll()
{
    int i;
    if (retOn_)
        disarm(retSeg_, retOff_, retOrig_);
    retOn_ = false;
    for (i = 0; i < PIXELS; ++i)
        disarm(pixels_[i].seg, pixels_[i].off, pixels_[i].orig);
    for (i = 0; i < MAX_BREAKS; ++i)
        disarm(breaks_[i].seg, breaks_[i].off, breakOrig_[i]);
    for (i = 0; i <= PT_STOP; ++i)
        disarm(points_[i].seg, points_[i].off, points_[i].orig);
    for (StmtRun *u = map_.runs(); u; u = u->next)
        for (unsigned k = 0; k < u->count; ++k)
            disarm(u->seg, u->s[k].off, u->s[k].orig);
}

/* Where the byte under an INT 3 at this address is kept: there is only one
   place for an address. 0: nowhere yet */
U8 *Engine::origAt(U16 seg, U16 off)
{
    Place p;
    int i;
    if (map_.exact(seg, off, p))
        return &p.stmt().orig;
    for (i = 0; i <= PT_STOP; ++i)
        if (points_[i].known && points_[i].seg == seg && points_[i].off == off)
            return &points_[i].orig;
    for (i = 0; i < MAX_BREAKS; ++i)
        if (breaks_[i].number && breaks_[i].seg == seg &&
            breaks_[i].off == off)
            return &breakOrig_[i];
    if (retOn_ && retSeg_ == seg && retOff_ == off)
        return &retOrig_;
    return 0;
}

/* Is there a far call just before seg:off? */
bool Engine::afterCall(U16 seg, U16 off)
{
    if (off < 5)
        return false;
    bool call = Target::byteAt(seg, (U16)(off - 5)) == 0x9A;
    for (int k = 2; k <= 4 && !call; ++k)
        call = Target::byteAt(seg, (U16)(off - k)) == 0xFF &&
               (Target::byteAt(seg, (U16)(off - k + 1)) & 0x38) == 0x18;
    return call;
}

/* The program is in a procedure (or deeper) called from the level that
   minSp describes: sets an INT 3 where that procedure returns to. False if
   the chain of frames does not tell. */
bool Engine::findReturn(unsigned long minSp)
{
    U16 ss = t_regs.ss, f = t_regs.bp;
    if (retOn_)
        return true;
    if (f >= minSp)
        return false;                   /* a GOSUB */
    for (;;) {
        U16 up = (U16)(Target::wordAt(ss, f) & ~1);
        if (up <= f)
            return false;
        if (up >= minSp)
            break;
        f = up;
    }
    U16 off = Target::wordAt(ss, (U16)(f + 2));
    U16 seg = Target::wordAt(ss, (U16)(f + 4));
    if (seg < target_.base() || !afterCall(seg, off))
        return false;
    retSeg_ = rel(seg);
    retOff_ = off;
    retFrame_ = f;
    retOrig_ = BP_OPCODE;
    U8 *o = origAt(retSeg_, retOff_);
    if (!arm(retSeg_, retOff_, o ? *o : retOrig_))
        return false;
    retOn_ = true;
    return true;
}

/* ------------------------------------------------------------------ */

int Engine::addBreak(U16 seg, U16 off, bool temporary)
{
    for (int i = 0; i < MAX_BREAKS; ++i) {
        Breakpoint &b = breaks_[i];
        if (b.number)
            continue;
        b.number = ++lastBreak_;
        b.enabled = true;
        b.temporary = temporary;
        b.conditional = false;
        b.hits = b.ignore = 0;
        b.seg = seg;
        b.off = off;
        return b.number;
    }
    return 0;
}

Breakpoint *Engine::findBreak(int number)
{
    for (int i = 0; number && i < MAX_BREAKS; ++i)
        if (breaks_[i].number == number)
            return &breaks_[i];
    return 0;
}

const char *Engine::load(const char *args)
{
    kill();
    int err = target_.load(path_, args);
    if (err)
        return err == 2 || err == 3 ? "File not found"
             : err == 8 ? "Not enough memory for the program"
             : err == 11 ? "Not a program" : "The program cannot be loaded";
    t_brk = t_armed = t_detached = 0;
    fresh_ = true;
    atStmt_ = false;
    memset(&stop_, 0, sizeof stop_);
    return 0;
}

void Engine::setStop(StopReason r, U16 seg, U16 off, bool after)
{
    stop_.reason = r;
    stop_.seg = seg;
    stop_.off = off;
    if (!map_.at(seg, off, after, stop_.at))
        stop_.at.run = 0;
}

/* After EV_EXIT */
void Engine::ended()
{
    stop_.chained = t_detached != 0;
    stop_.reason = SR_END;
    stop_.code = target_.ended(&stop_.kind);
    /* its memory is free: only our notes change */
    retOn_ = false;
    retOrig_ = BP_OPCODE;
    memset(breakOrig_, BP_OPCODE, sizeof breakOrig_);
    for (int i = 0; i < PT_COUNT; ++i)
        points_[i].orig = BP_OPCODE;
    for (int k = 0; k < PIXELS; ++k)
        pixels_[k].orig = BP_OPCODE;
    screens().ended();
    screens().toDebugger();
    for (StmtRun *u = map_.runs(); u; u = u->next)
        for (unsigned k = 0; k < u->count; ++k)
            u->s[k].orig = BP_OPCODE;
    t_brk = t_armed = t_detached = 0;
    atStmt_ = false;
}

/* ------------------------------------------------------------------ */
/* The calls. Each procedure has a BP frame: the BP of its caller (odd in
   the runtime's own frames), then its return address. */

bool Engine::frame(Frame &f) const
{
    if (!loaded() || stop_.reason == SR_NONE)
        return false;
    f.seg = stop_.seg;
    f.off = stop_.off;
    f.at = stop_.at;
    f.proc = map_.procAt(f.seg, f.off);
    f.module = map_.moduleAt(f.seg, f.off);
    /* inside the runtime, BP is not that of the BASIC code */
    const Point &p = points_[PT_FRAME];
    f.bp = atStmt_ ? t_regs.bp
         : p.known ? Target::wordAt(abs(p.seg), p.off) : 0;
    return true;
}

bool Engine::caller(Frame &f) const
{
    U16 ss = t_regs.ss, bp = f.bp;
    if (!bp || (f.module && !f.proc))
        return false;
    for (;;) {
        U16 up = (U16)(Target::wordAt(ss, bp) & ~1);
        U16 off = Target::wordAt(ss, (U16)(bp + 2));
        U16 seg = Target::wordAt(ss, (U16)(bp + 4));
        if (up <= bp || up > 0xFFF8)
            return false;
        if (off && map_.moduleAt(rel(seg), (U16)(off - 1)) &&
            afterCall(seg, off)) {
            f.seg = rel(seg);
            f.off = off;
            if (!map_.at(f.seg, off, true, f.at))
                f.at.run = 0;
            f.proc = map_.procAt(f.seg, (U16)(off - 1));
            f.module = map_.moduleAt(f.seg, (U16)(off - 1));
            f.bp = up;
            return true;
        }
        bp = up;                        /* a routine of the runtime, or C */
    }
}

bool Engine::atEnd() const
{
    const Proc *q = atStmt() ? map_.procAt(stop_.seg, stop_.off) : 0;
    Place a, b;
    return q && map_.last(q, a) && a.stmt().off == stop_.off &&
           (q->kind != DPK_DEFFN ||
            (map_.first(q, b) && b.stmt().off != stop_.off));
}

bool Engine::leaveProc()
{
    const Proc *q = canFinish() ? map_.procAt(stop_.seg, stop_.off) : 0;
    Place a, b;
    if (!q || !map_.last(q, a) || !map_.first(q, b) ||
        (q->kind == DPK_DEFFN && a.stmt().off == b.stmt().off))
        return false;
    t_regs.ip = a.stmt().off;
    setStop(SR_STEP, q->seg, t_regs.ip, false);
    return true;
}

U16 Engine::scratch(unsigned n) const
{
    enum { MARGIN = 600 };              /* for the routine called */
    const Point &p = points_[PT_STACK];
    U16 low = p.known ? p.off : 0;
    n = (n + 1) & ~1u;
    if (t_regs.sp < low || t_regs.sp - low < MARGIN + n)
        return 0;
    return (U16)(t_regs.sp - n);
}

const char *Engine::call(const char *name, const U16 *args, int n, U16 below,
                         Fpu *fpu)
{
    U16 seg, off;
    if (!atStmt())
        return "The program is not stopped at a statement";
    if (!publicAt(name, seg, off))
        return "The program does not have the routine of the runtime for this";
    return callAt(seg, off, args, n, below, false, fpu);
}

const char *Engine::callProc(const Proc *q, const U16 *args, int n, U16 below,
                             Fpu *fpu)
{
    if (!atStmt())
        return "The program is not stopped at a statement";
    if (!canCall())
        return "Only with the BASIC-16 runtime";
    return callAt(q->seg, q->off, args, n, below, true, fpu);
}

/* The registers for a far call that returns to cs:ip */
void Engine::pushCall(U16 seg, U16 off, const U16 *args, int n, U16 cs, U16 ip)
{
    for (int k = 0; k < n + 2; ++k) {
        U16 w = k < n ? args[k] : k == n ? cs : ip;
        t_regs.sp -= 2;
        Target::poke(t_regs.ss, t_regs.sp, (U8)w);
        Target::poke(t_regs.ss, (U16)(t_regs.sp + 1), (U8)(w >> 8));
    }
    t_regs.cs = abs(seg);
    t_regs.ip = off;
    t_regs.ds = t_regs.es = dgroup();
    t_regs.fl = 0x0202;
}

const char *Engine::callAt(U16 seg, U16 off, const U16 *args, int n,
                           U16 below, bool guard, Fpu *fpu)
{
    static char msg[80];
    TRegs save = t_regs;
    const char *err = 0;
    bool left = false;
    U16 brk = t_brk, armed = t_armed;
    U16 frame = 0, low = 0;

    if (inside_) {
        touched_ = true;
        disarmAll();
    }
    /* it returns to where the program is stopped, where an INT 3 waits */
    U8 orig = BP_OPCODE;
    U8 *o = origAt(rel(save.cs), save.ip);
    if (!o)
        o = &orig;
    arm(rel(save.cs), save.ip, *o);
    for (int i = 0; i <= PT_CHAIN2; ++i)
        if (points_[i].known &&
            (i == PT_FATAL || (guard ? i >= PT_CHAIN : i == PT_TRAP)))
            arm(points_[i].seg, points_[i].off, points_[i].orig);
    if (needsScreen())
        screens().toProgram();
    armPixels();
    if (guard) {
        const Point &b = points_[PT_BARRIER], &r = points_[PT_FRAME];
        frame = Target::wordAt(abs(r.seg), r.off);
        Target::poke(abs(b.seg), b.off, (U8)frame);
        Target::poke(abs(b.seg), (U16)(b.off + 1), (U8)(frame >> 8));
    }
    if (below)
        t_regs.sp = below;
    U16 sp = t_regs.sp;
    pushCall(seg, off, args, n, save.cs, save.ip);
    if (fpu)
        for (int k = 0; k < fpu->in; ++k)
            fpuLoad(fpu->x[k]);
    t_brk = 0;
    t_armed = !guard;                   /* 1: Ctrl+Break does not arm all */
    target_.enter();
    for (;;) {
        if (t_brk && !t_armed) {
            t_armed = 1;
            armAll();
        }
        int ev = target_.go(false);
        if (ev == EV_EXIT) {
            ended();
            return "The program has ended";
        }
        if (ev != EV_INT3)
            continue;
        U16 s = rel(t_regs.cs), at = (U16)(t_regs.ip - 1);
        if (pixels(s, at))
            continue;
        bool home = t_regs.cs == save.cs && at == save.ip;
        if (home && (t_regs.sp >= sp || (left && t_regs.sp >= low)))
            break;
        U8 *w = origAt(s, at);
        if (home && !w)
            w = o;
        if (!w || *w == BP_OPCODE)
            continue;                   /* an INT 3 of the program */
        int code = -1;
        U16 k = 0;
        Place p;
        for (int pt = 0; pt <= PT_CHAIN2; ++pt) {
            const Point &q = points_[pt];
            if (!q.known || q.seg != s || q.off != at)
                continue;
            if (pt == PT_FATAL || pt == PT_TRAP) {
                code = t_regs.ax;
                k = (U16)(t_regs.bx + (t_regs.cx != 0));
                s = t_regs.dx;
            } else if (pt != PT_INT23) {
                t_regs.ip = at;         /* another program takes its place */
                disarmAll();
                t_detached = 1;
                code = -2;
            }
            break;
        }
        if (code == -2)
            continue;
        if (code < 0 && t_brk && !left && map_.exact(s, at, p)) {
            err = "Ctrl+Break: the procedure was left";
            k = (U16)(at + 1);
            s = abs(s);
        } else if (code < 0) {
            /* a statement, deeper: goes past it */
            t_regs.ip = at;
            disarm(s, at, *w);
            ev = target_.go(true);
            if (ev == EV_EXIT) {
                ended();
                return "The program has ended";
            }
            arm(s, at, *w);
            continue;
        }
        if (!err) {
            char text[50];
            errorText(code, text, sizeof text);
            sprintf(msg, "Error %d%s%s%s", code, text[0] ? " (" : "", text,
                    text[0] ? ")" : "");
            err = code ? msg : "STOP: the procedure was left";
        }
        if (!guard || left)
            break;
        /* its variables are released, then those of its callers, up to here */
        left = true;
        low = t_regs.sp;
        U16 a[3];
        a[0] = frame;
        a[1] = s;
        a[2] = k;
        pushCall(points_[PT_LEAVE].seg, points_[PT_LEAVE].off, a, 3, save.cs,
                 save.ip);
    }
    after_ = t_regs;
    target_.leave();
    if (guard) {
        const Point &b = points_[PT_BARRIER];
        Target::poke(abs(b.seg), b.off, 0);
        Target::poke(abs(b.seg), (U16)(b.off + 1), 0);
    }
    if (err && (guard || fpu))
        fpuInit();
    else if (fpu && fpu->out)
        fpuStore(fpu->x[0]);
    disarm(rel(save.cs), save.ip, *o);
    disarmAll();
    if (!inside_)
        screens().toDebugger();
    t_regs = save;
    t_brk = (U16)(inside_ ? brk : 0);
    t_armed = (U16)(inside_ ? armed : 0);
    return err;
}

/* ------------------------------------------------------------------ */

bool Engine::canFinish() const
{
    return loaded() && atStmt_ &&
           map_.procAt(rel(t_regs.cs), t_regs.ip) != 0;
}

/* Within go(), at a statement or a breakpoint: the judge's answer, on the
   condition of a breakpoint or (0) on the watched values */
Engine::Verdict Engine::ask(int number, U16 seg, U16 off, bool stmt,
                            GoMode mode)
{
    target_.leave();
    setStop(SR_STEP, seg, off, false);
    atStmt_ = stmt;
    inside_ = true;
    touched_ = false;
    /* (what they show, if they call the program, stays on its screen) */
    bool yes = number ? judge->holds(number) : judge->changed();
    inside_ = false;
    if (!loaded())
        return V_GONE;
    atStmt_ = false;
    memset(&stop_, 0, sizeof stop_);
    target_.enter();
    if (touched_) {
        /* all INT 3 were taken away */
        armPoints();
        if (mode != GO_RUN || t_armed || judge->watching)
            armAll();
    }
    return yes ? V_YES : V_NO;
}

void Engine::go(GoMode mode, long count)
{
    bool watching = judge && judge->watching;
    /* a stop at a statement counts when SP is not below this */
    unsigned long minSp = mode == GO_STEP ? 0
                        : mode == GO_NEXT ? t_regs.sp
                        : mode == GO_RUN ? 0x10000UL : t_regs.bp + 1UL;
    U16 frame = t_regs.bp;
    Place end;                          /* GO_RESULT */
    bool skip = !fresh_;
    U16 seg, off;

    if (mode == GO_RESULT)
        map_.last(map_.procAt(rel(t_regs.cs), t_regs.ip), end);
    fresh_ = false;
    atStmt_ = false;
    memset(&stop_, 0, sizeof stop_);
    t_armed = 0;
    /* a step may well not need the screen; a program that runs, or that
       writes to it without the BIOS, gets it at once */
    if (mode == GO_RUN || needsScreen())
        screens().toProgram();
    armPoints();
    if (mode != GO_RUN || watching)
        armAll();
    target_.enter();

    for (;;) {
        if (t_brk && !t_armed) {
            t_armed = 1;
            armAll();
        }
        int ev;
        U8 *o = 0;
        if (skip) {
            seg = rel(t_regs.cs);
            off = t_regs.ip;
            o = origAt(seg, off);
        }
        skip = false;
        if (o && *o != BP_OPCODE) {
            /* past the INT 3 here: one instruction without it */
            disarm(seg, off, *o);
            ev = target_.go(true);
            if (ev == EV_RETRY) {
                skip = true;
                continue;
            }
            if (ev != EV_EXIT && !t_detached)
                arm(seg, off, *o);
            if (ev == EV_INT1 || ev == EV_BREAK)
                continue;
        } else {
            ev = target_.go(false);
            if (ev != EV_EXIT && ev != EV_INT3)
                continue;
        }

        if (ev == EV_EXIT) {
            ended();
            return;
        }

        /* INT 3 */
        seg = rel(t_regs.cs);
        off = (U16)(t_regs.ip - 1);
        if (pixels(seg, off))
            continue;
        o = origAt(seg, off);
        if (!o || *o == BP_OPCODE) {
            /* not ours; the program goes on after it */
            setStop(SR_INT3, seg, off, false);
            fresh_ = true;
            break;
        }
        t_regs.ip = off;
        skip = true;

        if (retOn_ && seg == retSeg_ && off == retOff_ &&
            t_regs.sp > retFrame_) {
            /* back from the procedure: its statements count again */
            retOn_ = false;
            disarm(seg, off, retOrig_);
            armAll();
        }

        int pt;
        for (pt = 0; pt <= PT_STOP; ++pt)
            if (points_[pt].known && points_[pt].seg == seg &&
                points_[pt].off == off)
                break;
        if (pt == PT_FATAL || pt == PT_TRAP) {
            if (pt == PT_TRAP && !catchErrors)
                continue;
            stop_.code = t_regs.ax;
            setStop(pt == PT_FATAL ? SR_ERROR : SR_CATCH, rel(t_regs.dx),
                    t_regs.bx, pt == PT_TRAP || !t_regs.cx);
            break;
        }
        if (pt == PT_STOP) {
            /* STOP is not executed: "continue" goes on after it */
            t_regs.ip = Target::wordAt(t_regs.ss, t_regs.sp);
            t_regs.cs = Target::wordAt(t_regs.ss, t_regs.sp + 2);
            t_regs.sp += 4;
            setStop(SR_STOP, rel(t_regs.cs), t_regs.ip, true);
            atStmt_ = true;
            fresh_ = true;
            break;
        }
        if (pt == PT_INT23) {
            /* Ctrl+C read by DOS, which goes on with its call */
            t_regs.ip = Target::wordAt(t_regs.ss, t_regs.sp);
            t_regs.cs = Target::wordAt(t_regs.ss, t_regs.sp + 2);
            t_regs.fl = Target::wordAt(t_regs.ss, t_regs.sp + 4) & ~1;
            t_regs.sp += 6;
            skip = false;
            t_brk = 1;
            continue;
        }
        if (pt == PT_CHAIN || pt == PT_CHAIN2) {
            /* another program takes its place */
            disarmAll();
            t_detached = 1;
            continue;
        }

        int i;
        Place p;
        bool stmt = map_.exact(seg, off, p);
        bool changed = false;
        if (watching && stmt && judge->look()) {
            Verdict v = ask(0, seg, off, true, mode);
            if (v == V_GONE)
                return;
            changed = v == V_YES;
        }
        for (i = 0; i < MAX_BREAKS; ++i) {
            Breakpoint &b = breaks_[i];
            if (!b.number || !b.enabled || b.seg != seg || b.off != off)
                continue;
            if (b.conditional) {
                Verdict v = ask(b.number, seg, off, stmt, mode);
                if (v == V_GONE)
                    return;
                if (v == V_NO)
                    continue;
            }
            ++b.hits;
            if (b.ignore) {
                --b.ignore;
                continue;
            }
            break;
        }
        if (i < MAX_BREAKS) {
            setStop(SR_BREAK, seg, off, false);
            stop_.number = breaks_[i].number;
            stop_.temporary = breaks_[i].temporary;
            if (breaks_[i].temporary) {
                disarm(seg, off, breakOrig_[i]);
                breaks_[i].number = 0;
            }
            atStmt_ = stmt;
            break;
        }
        if (changed) {
            setStop(SR_WATCH, seg, off, false);
            atStmt_ = true;
            break;
        }
        if (!stmt)
            continue;                   /* a return that is not the one */
        if (t_brk) {
            setStop(SR_CTRLBREAK, seg, off, false);
            atStmt_ = true;
            break;
        }
        if (mode == GO_RUN)
            continue;
        bool isEnd = end.run && p.run == end.run && p.i == end.i;
        if (t_regs.sp >= minSp || (isEnd && t_regs.bp == frame)) {
            if (--count > 0) {
                if (mode == GO_NEXT)
                    minSp = t_regs.sp;
                continue;
            }
            setStop(SR_STEP, seg, off, false);
            atStmt_ = true;
            break;
        }
        /* below the level of the step */
        if (!isEnd && !watching && findReturn(minSp) &&
            !(seg == retSeg_ && off == retOff_)) {
            disarm(seg, off, *o);
            skip = false;
        }
    }

    target_.leave();
    disarmAll();
    screens().toDebugger();
    t_brk = t_armed = 0;
}

void Engine::kill()
{
    if (!loaded())
        return;
    const Point &e = points_[PT_END];
    if (e.known && stop_.reason != SR_NONE) {
        /* END: closes the files, puts the interrupts and the screen back */
        t_regs.cs = abs(e.seg);
        t_regs.ip = e.off;
        t_regs.ds = t_regs.es = t_regs.ss = abs((U16)dbg_.dgroup());
        t_regs.fl = 0x0202;
    } else {
        target_.abandon();
    }
    t_brk = t_armed = 0;
    t_detached = 1;
    target_.enter();
    while (target_.go(false) != EV_EXIT)
        ;
    int kind;
    target_.ended(&kind);
    screens().toDebugger();
    t_brk = t_armed = t_detached = 0;
    stop_.reason = SR_NONE;
    atStmt_ = false;
}

} // namespace b16
