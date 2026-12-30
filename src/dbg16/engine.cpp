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

static b16::Engine *current;

extern "C" void __cdecl t_arm(void)
{
    current->armAll();
}

namespace b16 {

Engine::Engine()
    : catchErrors(false), f_(0), lastBreak_(0), fresh_(false),
      atStmt_(false), retOn_(false)
{
    path_[0] = '\0';
    memset(points_, 0, sizeof points_);
    memset(breaks_, 0, sizeof breaks_);
    memset(breakOrig_, BP_OPCODE, sizeof breakOrig_);
    memset(&stop_, 0, sizeof stop_);
    current = this;
}

void Engine::end()
{
    kill();
    target_.end();
}

const char *Engine::open(const char *path)
{
    kill();
    if (f_)
        fclose(f_);
    f_ = 0;
    map_.clear();
    memset(points_, 0, sizeof points_);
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
            else if (i > 8 && own)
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

/* The breakpoints, and the places of the runtime that matter */
void Engine::armPoints()
{
    int i;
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

const char *Engine::call(const char *name, const U16 *args, int n, U16 below)
{
    static char msg[80];
    U16 seg, off;
    if (!atStmt())
        return "The program is not stopped at a statement";
    if (!publicAt(name, seg, off))
        return "The program does not have the routine of the runtime for this";
    TRegs save = t_regs;
    const char *err = 0;

    /* it returns to where the program is stopped, where an INT 3 waits */
    U8 orig = BP_OPCODE;
    arm(rel(save.cs), save.ip, orig);
    for (int i = 0; i <= PT_TRAP; ++i)
        if (points_[i].known)
            arm(points_[i].seg, points_[i].off, points_[i].orig);
    if (below)
        t_regs.sp = below;
    U16 sp = t_regs.sp;
    for (int k = 0; k < n + 2; ++k) {
        U16 w = k < n ? args[k] : k == n ? save.cs : save.ip;
        t_regs.sp -= 2;
        Target::poke(t_regs.ss, t_regs.sp, (U8)w);
        Target::poke(t_regs.ss, (U16)(t_regs.sp + 1), (U8)(w >> 8));
    }
    t_regs.cs = abs(seg);
    t_regs.ip = off;
    t_regs.ds = t_regs.es = dgroup();
    t_brk = 0;
    t_armed = 1;                        /* Ctrl+Break does not arm all */
    target_.enter();
    for (;;) {
        int ev = target_.go(false);
        if (ev == EV_EXIT) {
            ended();
            return "The program has ended";
        }
        if (ev != EV_INT3)
            continue;
        U16 s = rel(t_regs.cs), o = (U16)(t_regs.ip - 1);
        if (t_regs.cs == save.cs && o == save.ip) {
            if (t_regs.sp >= sp)
                break;
            /* the same statement, deeper: a FINALIZE. Goes past it */
            t_regs.ip = o;
            disarm(s, o, orig);
            target_.go(true);
            arm(s, o, orig);
            continue;
        }
        if ((points_[PT_FATAL].known && s == points_[PT_FATAL].seg &&
             o == points_[PT_FATAL].off) ||
            (points_[PT_TRAP].known && s == points_[PT_TRAP].seg &&
             o == points_[PT_TRAP].off)) {
            int code = t_regs.ax;
            char text[50];
            errorText(code, text, sizeof text);
            sprintf(msg, "Error %d%s%s%s", code, text[0] ? " (" : "", text,
                    text[0] ? ")" : "");
            err = msg;
            break;
        }
    }
    target_.leave();
    disarm(rel(save.cs), save.ip, orig);
    disarmAll();
    t_regs = save;
    t_brk = t_armed = 0;
    return err;
}

/* ------------------------------------------------------------------ */

bool Engine::canFinish() const
{
    return loaded() && atStmt_ &&
           map_.procAt(rel(t_regs.cs), t_regs.ip) != 0;
}

void Engine::go(GoMode mode, long count)
{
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
    armPoints();
    if (mode != GO_RUN)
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
            if (ev == EV_INT1)
                continue;
        } else {
            ev = target_.go(false);
            if (ev == EV_RETRY || ev == EV_INT1)
                continue;
        }

        if (ev == EV_EXIT) {
            ended();
            return;
        }

        /* INT 3 */
        seg = rel(t_regs.cs);
        off = (U16)(t_regs.ip - 1);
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
        for (i = 0; i < MAX_BREAKS; ++i)
            if (breaks_[i].number && breaks_[i].enabled &&
                breaks_[i].seg == seg && breaks_[i].off == off)
                break;
        Place p;
        bool stmt = map_.exact(seg, off, p);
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
        if (!isEnd && findReturn(minSp) &&
            !(seg == retSeg_ && off == retOff_)) {
            disarm(seg, off, *o);
            skip = false;
        }
    }

    target_.leave();
    disarmAll();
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
    t_brk = t_armed = t_detached = 0;
    stop_.reason = SR_NONE;
    atStmt_ = false;
}

} // namespace b16
