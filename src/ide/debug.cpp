/*
 * IDE16 - the program being debugged (see debug.h).
 */
#include "../common/platform.h"
#include "debug.h"

#ifdef B16_HOST_DOS

#include "../common/spawn.h"
#include "../dbg16/watch.h"
#include "theme.h"

#include <i86.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

/* Text in a buffer: what is too long ends with "..." */
struct ToBuffer : public Sink {
    char *buf;
    int n, size;
    ToBuffer(char *b, int s) : buf(b), n(0), size(s) { b[0] = '\0'; }
    virtual void put(const char *t)
    {
        while (*t && n < size - 1)
            buf[n++] = *t++;
        buf[n] = '\0';
        if (*t)
            strcpy(buf + size - 4, "...");
    }
};

/* ... or in lines */
struct ToLines : public Sink {
    Lines &lines;
    char buf[1000];
    int n;
    ToLines(Lines &l) : lines(l), n(0) {}
    virtual void put(const char *t)
    {
        for (; *t; ++t)
            if (*t == '\n') {
                buf[n] = '\0';
                lines.add(buf);
                n = 0;
            } else if (n < sizeof buf - 1) {
                buf[n++] = *t;
            }
    }
};

/* The mouse driver has one state: ours, and the program's */
class MouseState {
public:
    MouseState() : seg_(0), size_(0) {}
    /* Takes DOS memory, before the program does */
    void begin();
    void reset();                       /* the program's: as at the start */
    void toProgram() { swap(0, 1); }
    void toDebugger() { swap(1, 0); }
private:
    void swap(int from, int to);
    void state(int function, int which);
    U16 seg_;
    unsigned size_;                     /* of one, in paragraphs */
};

struct MouseCall {
    unsigned long edi, esi, ebp, zero, ebx, edx, ecx, eax;
    U16 fl, es, ds, fs, gs, ip, cs, sp, ss, pad;
};

/* INT 33h in real mode; es: of its buffer */
static U16 mouse(U16 ax, U16 es, U16 *bx = 0)
{
    MouseCall x;
    union REGS r;
    struct SREGS s;
    memset(&x, 0, sizeof x);
    x.eax = ax;
    x.es = es;
    memset(&r, 0, sizeof r);
    segread(&s);
    s.es = s.ds;
    r.w.ax = 0x300;
    r.w.bx = 0x33;
    r.x.edi = (unsigned)&x;
    int386x(0x31, &r, &r, &s);
    if (bx)
        *bx = (U16)x.ebx;
    return (U16)x.eax;
}

void MouseState::begin()
{
    union REGS r;
    U16 bytes = 0;
    if (seg_ || *(volatile unsigned long *)(0x33 * 4) == 0)
        return;
    mouse(0x15, 0, &bytes);
    if (!bytes || bytes > 8192)
        return;                         /* (an old driver) */
    size_ = (bytes + 15) / 16;
    memset(&r, 0, sizeof r);
    r.w.ax = 0x100;
    r.w.bx = (U16)(2 * size_);
    int386(0x31, &r, &r);
    if (!(r.w.cflag & 1))
        seg_ = r.w.ax;
}

void MouseState::state(int function, int which)
{
    mouse((U16)function, (U16)(seg_ + which * size_));
}

void MouseState::reset()
{
    if (!seg_)
        return;
    state(0x16, 0);
    mouse(0, 0);
    state(0x16, 1);
    state(0x17, 0);
}

void MouseState::swap(int from, int to)
{
    if (!seg_)
        return;
    state(0x16, from);
    state(0x17, to);
}

/* ------------------------------------------------------------------ */

struct Debug::Parts : public ScreenOwner {
    Engine e;
    Vars *vars;
    Eval *eval;
    Watcher *watcher;
    Var *var;
    Val val;
    Frame frame;
    bool begun;                         /* e.begin() */
    bool wait;
    int inside;                         /* enter() */
    char dir[PATH_SIZE], home[PATH_SIZE];
    char its[PATH_SIZE];                /* the program's current directory */
    MouseState mouse;
    Display *d;
    Screen *s;

    Parts() : vars(0), eval(0), watcher(0), begun(false), wait(false),
        inside(0), d(0), s(0)
    {
        var = (Var *)malloc(sizeof(Var));
    }
    ~Parts() { drop(); free(var); }
    void drop();
    bool stopped() const { return e.loaded() && e.stop().reason != SR_NONE; }
    /* Around all that may run the program */
    void enter();
    void leave();
    bool first();
    bool result(ToBuffer &out);
    SrcFile *file(const char *path) const;
    void place(const Place &at, DebugPlace &p) const;

    virtual void back()
    {
        d->resume();
        d->palette(thePalette);
        s->forget();
    }
    virtual void ended()
    {
        if (wait)
            d->pause();
    }
};

void Debug::Parts::drop()
{
    delete watcher;
    delete eval;
    delete vars;
    watcher = 0;
    eval = 0;
    vars = 0;
}

void Debug::Parts::enter()
{
    if (inside++)
        return;
    fflush(stdout);
    changeDirectory(its);
    mouse.toProgram();
}

void Debug::Parts::leave()
{
    if (--inside)
        return;
    mouse.toDebugger();
    currentDirectory(its);
    changeDirectory(home);
}

bool Debug::here()
{
    return true;
}

Debug::Debug() : p_(0), on_(false)
{
    memset(&stop, 0, sizeof stop);
}

Debug::~Debug()
{
    end();
    delete p_;
}

const char *Debug::start(const char *exe, const char *home, const char *dir,
                         const char *args, bool always, bool wait, Display *d,
                         Screen *s)
{
    end();
    if (!p_)
        p_ = new Parts;
    if (!p_ || !p_->var)
        return "Out of memory";
    Parts &p = *p_;
    p.d = d;
    p.s = s;
    p.wait = wait;
    strcpy(p.home, home);
    strcpy(p.dir, dir);
    strcpy(p.its, dir);
    p.mouse.begin();
    const char *err = p.e.open(exe);
    if (!err && !p.e.hasInfo())
        err = "The program has no debugging information";
    if (!err) {
        p.drop();
        p.vars = new Vars(p.e);
        p.eval = p.vars ? new Eval(p.e, *p.vars) : 0;
        p.watcher = p.eval ? new Watcher(p.e, *p.vars, *p.eval) : 0;
        if (!p.watcher || !p.watcher->watch(0) || !p.vars->ready())
            err = "Out of memory";
    }
    if (err) {
        p.e.close();
        return err;
    }
    p.mouse.reset();
    p.enter();
    p.e.begin();
    p.begun = true;
    err = p.e.load(args);
    if (!err && !p.e.screens().begin(always, &p))
        err = "A program is debugged on a VGA card";
    p.leave();
    if (err) {
        end();
        return err;
    }
    on_ = true;
    return 0;
}

void Debug::end()
{
    if (!p_ || !p_->begun)
        return;
    p_->enter();
    p_->e.end();
    p_->leave();
    p_->e.close();
    p_->begun = false;
    on_ = false;
}

/* ------------------------------------------------------------------ */

SrcFile *Debug::Parts::file(const char *path) const
{
    char full[PATH_SIZE];
    for (const SrcFile *f = e.map().files(); f; f = f->next)
        if (fullPath(dir, f->name, full) && stricmp_a(full, path) == 0)
            return (SrcFile *)f;
    return 0;
}

void Debug::Parts::place(const Place &at, DebugPlace &p) const
{
    p.line = p.col = 0;
    p.file[0] = '\0';
    if (!at.run || !fullPath(dir, at.run->file->name, p.file))
        return;
    p.line = at.stmt().line;
    if (e.map().notFirst(at))
        p.col = at.stmt().col;
}

void Debug::clearBreaks()
{
    for (int i = 0; on_ && i < Engine::MAX_BREAKS; ++i) {
        Breakpoint *b = p_->e.findBreak(p_->e.breaks()[i].number);
        if (b) {
            p_->watcher->setCondition(*b, "");
            b->number = 0;
        }
    }
}

const char *Debug::addBreak(const char *file, int &line,
                            const char *condition, bool once)
{
    Place at;
    if (!on_)
        return "The program is not running";
    const SrcFile *f = p_->file(file);
    if (!f)
        return "This file is not in the program";
    if (!p_->e.map().line(f, line, 0, at))
        return "There is no statement here";
    int n = p_->e.addBreak(at.run->seg, at.stmt().off, once);
    if (!n)
        return "Too many breakpoints";
    line = at.stmt().line;
    Breakpoint *b = p_->e.findBreak(n);
    const char *err = condition[0] ? p_->watcher->setCondition(*b, condition)
                                   : 0;
    if (err)
        b->number = 0;
    return err;
}

void Debug::catchErrors(bool on)
{
    if (p_)
        p_->e.catchErrors = on && p_->e.canCatch();
}

/* ------------------------------------------------------------------ */

bool Debug::Parts::first()
{
    return e.frame(frame);
}

/* The result of the procedure, which goes to its END. False: it stopped
   before, or there is none */
bool Debug::Parts::result(ToBuffer &out)
{
    Frame f;
    e.frame(f);
    if (!vars->result(f, *var))
        return false;
    if (!e.atEnd()) {
        U16 bp = f.bp;
        e.go(GO_RESULT, 1);
        if (e.stop().reason != SR_STEP || !e.atEnd() || !e.frame(f) ||
            f.bp != bp)
            return false;
    }
    if (!vars->result(f, *var) || vars->load(*var, val) != 0)
        return false;
    vars->show(val, out);
    return true;
}

void Debug::go(DebugGo how)
{
    char result[60], text[60];
    memset(&stop, 0, sizeof stop);
    if (!on_)
        return;
    Parts &p = *p_;
    ToBuffer res(result, sizeof result);
    bool has = false, more = true;
    if (how == DG_OUT && !p.e.canFinish()) {
        strcpy(stop.text, "The program is not in a procedure");
        return;
    }
    t_brk = 0;                          /* pressed in the IDE */
    p.enter();
    if (how == DG_OUT) {
        Frame f;
        p.e.frame(f);
        bool wants = p.vars->result(f, *p.var);
        has = p.result(res);
        more = has || !wants;
    }
    if (more)
        p.e.go(how == DG_STEP ? GO_STEP : how == DG_NEXT ? GO_NEXT
               : how == DG_OUT ? GO_FINISH : GO_RUN, 1);
    p.leave();

    const Stop &s = p.e.stop();
    char *t = stop.text;
    switch (s.reason) {
    case SR_END:
        stop.ended = true;
        if (s.kind == 1)
            strcpy(t, "The program was ended by Ctrl+C");
        else if (s.kind == 2)
            strcpy(t, "The program was ended by a device error");
        else
            sprintf(t, "%s ended (exit code %d)",
                    s.chained ? "Another program took its place, and"
                              : "The program", s.code);
        break;
    case SR_BREAK:
        if (s.temporary)
            stop.step = true;
        else if (p.watcher->condition(s.number) && p.watcher->trouble())
            sprintf(t, "Breakpoint, whose condition is wrong: %.80s",
                    p.watcher->trouble());
        else
            strcpy(t, "Breakpoint");
        break;
    case SR_CTRLBREAK: strcpy(t, "Ctrl+Break"); break;
    case SR_STOP: strcpy(t, "STOP"); break;
    case SR_INT3: strcpy(t, "INT 3 of the program"); break;
    case SR_ERROR:
    case SR_CATCH:
        stop.error = true;
        p.e.errorText(s.code, text, sizeof text);
        sprintf(t, "Error %d%s%s", s.code, text[0] ? ": " : "", text);
        break;
    default:
        stop.step = true;
        if (has)
            sprintf(t, "Result: %s", result);
    }
    /* the watched values */
    for (int i = 0; i < Watcher::WATCHES; ++i) {
        Watch &w = *p.watcher->watch(i);
        if (!w.number || !w.hit)
            continue;
        w.hit = false;
        if (w.gone) {
            w.number = 0;               /* its procedure has returned */
            p.watcher->update();
        } else if (s.reason == SR_WATCH && !t[0]) {
            stop.step = false;
            sprintf(t, "%.50s was %s, is %s", w.text, w.old, w.shown);
        }
    }
    if (stop.ended) {
        end();
        return;
    }
    p.first();
}

/* ------------------------------------------------------------------ */

const char *Debug::watch(const char *text, int &number)
{
    Watch *w;
    number = 0;
    if (!on_ || !p_->stopped())
        return "The program is not running";
    p_->enter();
    const char *err = p_->watcher->add(text, "", p_->frame, w);
    p_->leave();
    if (!err)
        number = w->number;
    return err;
}

bool Debug::watched(int number)
{
    return on_ && number && p_->watcher->find(number) != 0;
}

void Debug::unwatch(int number)
{
    Watch *w = on_ ? p_->watcher->find(number) : 0;
    if (w) {
        w->number = 0;
        p_->watcher->update();
    }
}

bool Debug::frame(int i, char *text, int size, DebugPlace &pl)
{
    Frame f;
    if (!on_ || !p_->stopped() || !p_->e.frame(f))
        return false;
    while (i--)
        if (!p_->e.caller(f))
            return false;
    ToBuffer out(text, size);
    if (f.proc) {
        out.put(f.proc->kind == DPK_SUB ? "SUB "
                : f.proc->kind == DPK_FUNCTION ? "FUNCTION " : "DEF ");
        out.put(f.proc->name);
        p_->vars->params(f, out);
    } else {
        out.put(f.module ? "Module level" : "Not in BASIC code");
    }
    p_->place(f.at, pl);
    return true;
}

void Debug::select(int i)
{
    Frame f;
    if (!on_ || !p_->stopped())
        return;
    p_->e.frame(f);
    while (i-- && p_->e.caller(f))
        ;
    p_->frame = f;
}

bool Debug::value(const char *text, char *buf, int size, bool named)
{
    char name[120];
    bool alone = false;
    ToBuffer out(buf, size);
    if (!on_ || !p_->stopped()) {
        out.put("The program is not running");
        return false;
    }
    Parts &p = *p_;
    p.enter();
    const char *err = p.eval->run(text, p.frame, p.val, p.var, &alone);
    if (!p.e.loaded()) {
        p.leave();
        end();
        out.put("The program has ended");
        return false;
    }
    if (err) {
        out.put(err);
    } else {
        int n = strlen(text);
        while (n && text[n - 1] == ' ')
            --n;
        /* the limits of an array take the place of () */
        if (alone && p.var->array && n && text[n - 1] == ')')
            while (n && text[n] != '(')
                --n;
        sprintf(name, "%.*s", n < 119 ? n : 119, text);
        if (alone && named) {
            p.vars->line(*p.var, name, out);
        } else {
            if (named) {
                out.put(name);
                out.put(" = ");
            }
            if (alone) {
                p.vars->line(*p.var, "", out);
                if (strncmp(buf, " = ", 3) == 0)
                    memmove(buf, buf + 3, strlen(buf + 3) + 1);
            } else
                p.vars->show(p.val, out);
        }
    }
    p.eval->release();
    p.leave();
    return !err;
}

void Debug::locals(Lines &lines)
{
    lines.clear();
    if (!on_ || !p_->stopped())
        return;
    ToLines to(lines);
    p_->vars->list(p_->frame, false, to);
}

const char *Debug::set(const char *name, const char *value)
{
    char text[260];
    static char msg[100];
    bool done = false;
    const char *end;
    if (!on_ || !p_->stopped())
        return "The program is not running";
    if (strlen(name) + strlen(value) + 4 > sizeof text)
        return "The expression is too long";
    sprintf(text, "%s = %s", name, value);
    Parts &p = *p_;
    p.enter();
    const char *err = p.eval->assignment(text, p.frame, *p.var, p.val, done,
                                         end);
    if (!err && !done)
        err = p.vars->assign(*p.var, p.val);
    if (err) {
        sprintf(msg, "%.99s", err);
        err = msg;
    }
    if (p.e.loaded())
        p.eval->release();              /* (a FINALIZE may run) */
    p.leave();
    if (!p.e.loaded()) {
        this->end();
        return "The program has ended";
    }
    return err;
}

/* ------------------------------------------------------------------ */

bool Debug::hasScreen() const
{
    return p_ && p_->e.screens().known();
}

static void waitKey(void *arg)
{
    FILE *f = (FILE *)arg;
    if (!f) {
        union REGS r;
        /* not a key pressed before */
        *(volatile U16 *)0x41A = *(volatile U16 *)0x41C;
        memset(&r, 0, sizeof r);
        int386(0x16, &r, &r);
        return;
    }
    int mode = *(U8 *)0x449, cols = *(U16 *)0x44A;
    fprintf(f, "== output: mode %d\n", mode);
    for (int y = 0; mode <= 3 && y < 25; ++y) {
        const U8 *row = (const U8 *)0xB8000 + y * cols * 2;
        int n = cols;
        while (n && (row[2 * n - 2] == ' ' || !row[2 * n - 2]))
            --n;
        if (!n)
            continue;
        fprintf(f, "%2d ", y + 1);
        for (int x = 0; x < n; ++x)
            putc(row[2 * x], f);
        putc('\n', f);
    }
}

void Debug::output(FILE *out)
{
    if (hasScreen())
        p_->e.screens().look(waitKey, out);
}

} // namespace b16

#else

namespace b16 {

struct Debug::Parts { int none; };

Debug::Debug() : p_(0), on_(false) { stop.ended = false; }
Debug::~Debug() {}
bool Debug::here() { return false; }
const char *Debug::start(const char *, const char *, const char *,
                         const char *, bool, bool, Display *, Screen *)
{
    return "Programs are debugged under DOS";
}
void Debug::end() {}
void Debug::go(DebugGo) {}
void Debug::clearBreaks() {}
const char *Debug::addBreak(const char *, int &, const char *, bool)
{
    return "";
}
void Debug::catchErrors(bool) {}
const char *Debug::watch(const char *, int &) { return ""; }
bool Debug::watched(int) { return false; }
void Debug::unwatch(int) {}
bool Debug::frame(int, char *, int, DebugPlace &) { return false; }
void Debug::select(int) {}
bool Debug::value(const char *, char *buf, int, bool)
{
    buf[0] = '\0';
    return false;
}
void Debug::locals(Lines &lines) { lines.clear(); }
const char *Debug::set(const char *, const char *) { return ""; }
bool Debug::hasScreen() const { return false; }
void Debug::output(FILE *) {}

} // namespace b16
#endif
