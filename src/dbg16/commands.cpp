/*
 * DBG16 - the commands (see commands.h).
 */
#include "commands.h"

#include <conio.h>
#include <ctype.h>
#include <direct.h>
#include <dos.h>
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "../common/platform.h"

namespace b16 {

static const char PROMPT[] = "(dbg16) ";

Commands::Commands(Engine &e, FILE *out)
    : e_(e), vars_(e), eval_(e, vars_), watcher_(e, vars_, eval_),
      lastDisplay_(0), level_(0), out_(out), proc_(0), file_(0),
      listFile_(0), listLine_(0)
{
    value_ = (Var *)malloc(sizeof(Var));
    memset(displays_, 0, sizeof displays_);
    args_[0] = last_[0] = dir_[0] = '\0';
    if (!getcwd(start_, sizeof start_))
        start_[0] = '\0';
}

void Commands::setArgs(const char *args)
{
    strncpy(args_, args, sizeof args_ - 1);
    args_[sizeof args_ - 1] = '\0';
}

void Commands::say(const char *format, ...)
{
    va_list a;
    va_start(a, format);
    vfprintf(out_, format, a);
    va_end(a);
}

void Commands::put(const char *text)
{
    fputs(text, out_);
}

/* ------------------------------------------------------------------ */
/* Sources. The program may have changed the current directory, and its
   files are counted by DOS too: no file stays open. */

static bool absolute(const char *name)
{
    return name[0] == '\\' || name[0] == '/' || (name[0] && name[1] == ':');
}

static int openIn(const char *dir, const char *name)
{
    char path[200];
    size_t n = strlen(dir);
    if (n + strlen(name) + 2 > sizeof path)
        return -1;
    strcpy(path, dir);
    if (n && !strchr("\\/:", path[n - 1]))
        strcat(path, "\\");
    strcat(path, name);
    return sopen(path, O_RDONLY | O_BINARY | O_NOINHERIT, SH_DENYNO);
}

/* Its name as BC16 got it; then in the directories "directory" gave, of
   the program, and of the start */
int Commands::openSource(const char *name)
{
    int h = openIn(absolute(name) ? "" : start_, name);
    const char *base = baseName(name);
    if (h < 0 && dir_[0])
        h = openIn(dir_, base);
    if (h < 0) {
        char d[128];
        size_t n = (size_t)(baseName(e_.path()) - e_.path());
        memcpy(d, e_.path(), n);
        d[n] = '\0';
        if (absolute(d) || !n) {
            h = openIn(n ? d : start_, base);
        } else {
            char t[200];
            strcpy(t, d);
            strcat(t, base);
            h = strlen(d) + strlen(base) < sizeof t ? openIn(start_, t) : -1;
        }
    }
    return h;
}

/* Lines from to to, with their numbers; mark: the statement to show in its
   line. False: no such file */
bool Commands::showLines(const SrcFile *f, unsigned from, unsigned to,
                         const Place *mark)
{
    static char buf[512], text[256];
    int h = openSource(f->name);
    if (h < 0)
        return false;
    unsigned line = 1, len = 0;
    bool cr = false, end = false, any = false;
    while (!end && line <= to) {
        int n = ::read(h, buf, sizeof buf);
        if (n <= 0) {
            end = true;
            n = 1;
            buf[0] = '\n';              /* a last line without its end */
            if (!any)
                break;
        }
        for (int i = 0; i < n && line <= to; ++i) {
            char c = buf[i];
            if (c == '\n' && cr) {
                cr = false;
                continue;
            }
            cr = c == '\r';
            if (c == 0x1A) {
                end = true;
                c = '\n';
                if (!any)
                    break;
            }
            if (c != '\r' && c != '\n') {
                any = true;
                if (line >= from && len < sizeof text - 1)
                    text[len++] = c;
                continue;
            }
            if (line >= from) {
                text[len] = '\0';
                say("%u\t%s\n", line, text);
                if (mark && mark->stmt().line == line && mark->stmt().col) {
                    unsigned col = mark->stmt().col - 1;
                    for (unsigned k = 0; k < len && k < col; ++k)
                        if (text[k] != '\t')
                            text[k] = ' ';
                    if (col <= len) {
                        text[col] = '\0';
                        say("\t%s^\n", text);
                    }
                }
            }
            len = 0;
            any = false;
            ++line;
            if (c == '\n' && buf[i] == 0x1A)
                break;
        }
    }
    close(h);
    return true;
}

/* ------------------------------------------------------------------ */
/* Where the program is */

static const char *kindName(const Proc *q)
{
    return q->kind == DPK_SUB ? "SUB"
         : q->kind == DPK_FUNCTION ? "FUNCTION" : "DEF";
}

void Commands::showPlace(const Place &p)
{
    unsigned line = p.stmt().line;
    if (!showLines(p.run->file, line, line, e_.map().notFirst(p) ? &p : 0))
        say("%u\t(%s not found)\n", line, p.run->file->name);
    listFile_ = p.run->file;
    listLine_ = line > 5 ? line - 5 : 1;
}

/* "FILE:LINE" or an address */
void Commands::place(char *buf, U16 seg, U16 off, const Place &p)
{
    if (p.run)
        sprintf(buf, "%.80s:%u", p.run->file->name, p.stmt().line);
    else
        sprintf(buf, "%04X:%04X", seg, off);
}

void Commands::where()
{
    const Stop &s = e_.stop();
    char buf[100];
    if (!running())
        return;
    const Proc *q = e_.map().procAt(s.seg, s.off);
    place(buf, s.seg, s.off, s.at);
    if (q)
        say("%s %s ", kindName(q), q->name);
    say("at %s\n", buf);
    if (s.at.run)
        showPlace(s.at);
}

/* The program may have left the cursor in the middle of a line */
static void freshLine(FILE *out)
{
    union REGS r;
    if (!isatty(fileno(out)))
        return;
    r.h.ah = 0x0F;                      /* BH = the page */
    int386(0x10, &r, &r);
    r.h.ah = 3;
    int386(0x10, &r, &r);
    if (r.h.dl)
        fputc('\n', out);
}

void Commands::showStop()
{
    const Stop &s = e_.stop();
    char text[60];
    freshLine(out_);
    showWatches();
    if (s.reason == SR_END) {
        if (s.chained)
            say("(another program took its place, without the debugger)\n");
        if (s.kind == 1)
            say("[Program ended by Ctrl+C]\n");
        else if (s.kind == 2)
            say("[Program ended by a device error]\n");
        else if (s.kind == 3)
            say("[Program ended, but it stays resident]\n");
        else
            say("[Program ended with code %d]\n", s.code);
        proc_ = 0;
        file_ = 0;
        here_.run = 0;
        return;
    }
    const Proc *q = e_.map().procAt(s.seg, s.off);
    const SrcFile *f = s.at.run ? s.at.run->file : 0;
    bool head = s.reason != SR_STEP || q != proc_ || f != file_ || !f;
    switch (s.reason) {
    case SR_BREAK:
        say("%s %d, ", s.temporary ? "Temporary breakpoint" : "Breakpoint",
            s.number);
        if (watcher_.condition(s.number) && watcher_.trouble())
            say("whose condition is wrong (%s), ", watcher_.trouble());
        break;
    case SR_CTRLBREAK:
        say("Ctrl+Break, ");
        break;
    case SR_STOP:
        say("STOP, ");
        break;
    case SR_INT3:
        say("INT 3 of the program, ");
        break;
    case SR_ERROR:
    case SR_CATCH:
        e_.errorText(s.code, text, sizeof text);
        say("%s %d%s%s%s, ",
            s.reason == SR_ERROR ? "Error not trapped:" : "Error", s.code,
            text[0] ? " (" : "", text, text[0] ? ")" : "");
        break;
    default:
        break;
    }
    if (head) {
        char buf[100];
        place(buf, s.seg, s.off, s.at);
        if (q)
            say("%s %s at %s\n", kindName(q), q->name, buf);
        else
            say("at %s\n", buf);
    }
    if (s.at.run)
        showPlace(s.at);
    proc_ = q;
    file_ = f;
    here_ = s.at;
    level_ = 0;
    e_.frame(frame_);
    showDisplays();
}

/* ------------------------------------------------------------------ */
/* Variables and calls */

bool Commands::running()
{
    if (e_.loaded() && e_.stop().reason != SR_NONE)
        return true;
    say("The program is not running\n");
    return false;
}

/* The name or expression as it was typed, but in upper case out of the
   strings */
static void typed(char *buf, int size, const char *from, const char *to)
{
    int n = 0;
    bool text = false;
    while (from < to && n < size - 1) {
        text = text != (*from == '"');
        buf[n++] = text ? *from : (char)toupper((unsigned char)*from);
        ++from;
    }
    while (n && buf[n - 1] == ' ')
        --n;
    buf[n] = '\0';
}

/* "EXPRESSION = value". False: the program has ended */
bool Commands::showValue(const char *text)
{
    char name[120];
    bool alone;
    const char *end = text + strlen(text);
    fflush(stdout);                     /* (the program may write) */
    fflush(out_);
    const char *err = value_ ? eval_.run(text, frame_, result_, value_,
                                         &alone) : "Out of memory";
    if (err && !e_.loaded())
        return false;
    if (err) {
        say("%s\n", err);
    } else if (alone) {
        /* the limits of an array take the place of () */
        while (end > text && end[-1] == ' ')
            --end;
        if (value_->array && end[-1] == ')')
            while (*end != '(')
                --end;
        typed(name, sizeof name, text, end);
        vars_.line(*value_, name, *this);
        say("\n");
    } else {
        typed(name, sizeof name, text, end);
        say("%s = ", name);
        vars_.show(result_, *this);
        say("\n");
    }
    eval_.release();
    return true;
}

void Commands::print(const char *arg)
{
    if (!running())
        return;
    if (!*arg)
        say("print EXPRESSION\n");
    else if (!showValue(arg))
        showStop();
}

/* set [var] X = value */
void Commands::set(const char *arg)
{
    char name[120];
    if (!running())
        return;
    if (strnicmp(arg, "var ", 4) == 0 && arg[4 + strspn(arg + 4, " ")] != '=')
        arg += 4 + strspn(arg + 4, " ");
    const char *end = arg;
    bool done = false;
    fflush(stdout);
    fflush(out_);
    const char *err = !*arg ? "set VARIABLE = EXPRESSION"
                    : value_ ? eval_.assignment(arg, frame_, *value_, result_,
                                                done, end)
                             : "Out of memory";
    if (!err && !done)
        err = vars_.assign(*value_, result_);
    if (e_.loaded())
        eval_.release();                /* (a FINALIZE may write) */
    if (!e_.loaded()) {
        showStop();
        return;
    }
    if (err) {
        say("%s\n", err);
        return;
    }
    if (done)
        return;                         /* a property */
    typed(name, sizeof name, arg, end);
    vars_.line(*value_, name, *this);
    say("\n");
}

/* call NAME [arguments] */
void Commands::call(const char *arg)
{
    if (!running())
        return;
    if (!*arg) {
        say("call PROCEDURE [ARGUMENTS]\n");
        return;
    }
    fflush(stdout);
    fflush(out_);
    const char *err = eval_.call(arg, frame_, result_);
    if (!e_.loaded()) {
        showStop();
        return;
    }
    freshLine(out_);
    if (err) {
        say("%s\n", err);
    } else if (result_.base != TB_NONE) {
        say("Result: ");
        vars_.show(result_, *this);
        say("\n");
    }
    eval_.release();
}

/* The condition after "if", outside of strings; its start then ends the
   rest. "": none */
static char *cutIf(char *arg)
{
    bool text = false;
    for (char *p = arg; *p; ++p) {
        if (*p == '"')
            text = !text;
        if (text || strnicmp(p, "if", 2) != 0 ||
            (p > arg && p[-1] != ' ' && p[-1] != '\t') ||
            (p[2] != ' ' && p[2] != '\t' && p[2] != '('))
            continue;
        char *c = p + 2;
        while (*c == ' ' || *c == '\t')
            ++c;
        while (p > arg && (p[-1] == ' ' || p[-1] == '\t'))
            --p;
        *p = '\0';
        return c;
    }
    return arg + strlen(arg);
}

void Commands::watch(char *arg)
{
    char name[EXPR_TEXT];
    if (!running())
        return;
    const char *c = cutIf(arg);
    Watch *w;
    const char *err = watcher_.add(arg, c, frame_, w);
    if (err) {
        say("%s\n", err);
        return;
    }
    typed(name, sizeof name, arg, arg + strlen(arg));
    strcpy(w->text, name);
    say("Watch %d: %s = %s\n", w->number, name, w->shown);
}

/* The watched values that have changed */
void Commands::showWatches()
{
    for (int i = 0; watcher_.watch(0) && i < Watcher::WATCHES; ++i) {
        Watch &w = *watcher_.watch(i);
        if (!w.number || !w.hit)
            continue;
        w.hit = false;
        if (w.gone) {
            say("Watch %d ended: the procedure of %s has returned\n",
                w.number, w.text);
            w.number = 0;
        } else {
            say("Watch %d: %s\n  Old value: %s\n  New value: %s\n",
                w.number, w.text, w.old, w.shown);
        }
    }
}

void Commands::showDisplays()
{
    for (int i = 0; i < DISPLAYS; ++i)
        if (displays_[i].number && e_.loaded()) {
            say("%d: ", displays_[i].number);
            if (!showValue(displays_[i].text)) {
                displays_[i].number = 0;        /* it ends the program */
                showStop();
                return;
            }
        }
}

void Commands::display(const char *arg)
{
    if (!*arg) {
        if (running())
            showDisplays();
        return;
    }
    if (strlen(arg) >= EXPR_TEXT) {
        say("The expression is too long\n");
        return;
    }
    for (int i = 0; i < DISPLAYS; ++i)
        if (!displays_[i].number) {
            displays_[i].number = ++lastDisplay_;
            strcpy(displays_[i].text, arg);
            say("%d: ", lastDisplay_);
            if (!e_.loaded() || e_.stop().reason == SR_NONE)
                say("%s\n", arg);
            else if (!showValue(arg))
                showStop();
            return;
        }
    say("Too many expressions\n");
}

void Commands::undisplay(const char *arg)
{
    char *end;
    if (!*arg)
        for (int i = 0; i < DISPLAYS; ++i)
            displays_[i].number = 0;
    while (*arg) {
        long n = strtol(arg, &end, 10);
        bool found = false;
        if (end == arg || (*end && *end != ' ')) {
            say("Not a number: %s\n", arg);
            return;
        }
        for (int i = 0; i < DISPLAYS; ++i)
            if (n && displays_[i].number == n) {
                displays_[i].number = 0;
                found = true;
            }
        if (!found)
            say("No displayed expression %ld\n", n);
        for (arg = end; *arg == ' '; ++arg)
            ;
    }
}

/* "#1  SUB SHOW (N% = 3) at FILE:LINE" */
void Commands::showFrame(bool source)
{
    char buf[100];
    const Proc *q = frame_.proc;
    say("#%-2d ", level_);
    if (q) {
        say("%s %s", kindName(q), q->name);
        vars_.params(frame_, *this);
        say(" ");
    }
    place(buf, frame_.seg, frame_.off, frame_.at);
    say("at %s\n", buf);
    if (source && frame_.at.run)
        showPlace(frame_.at);
}

void Commands::calls()
{
    enum { MAX = 50 };
    if (!running())
        return;
    Frame was = frame_;
    int level = level_;
    e_.frame(frame_);
    level_ = 0;
    do {
        if (level_ == MAX) {
            say("...\n");
            break;
        }
        showFrame(false);
        ++level_;
    } while (e_.caller(frame_));
    frame_ = was;
    level_ = level;
}

void Commands::moveFrame(int n)
{
    if (!running())
        return;
    Frame f;
    int i = 0;
    e_.frame(f);
    while (i < n && e_.caller(f))
        ++i;
    if (n < 0 || i < n) {
        say(n < 0 ? "This is the innermost call\n"
                  : "There is no call above\n");
        return;
    }
    frame_ = f;
    level_ = n;
    here_ = f.at;
    showFrame(true);
}

/* Text kept for later */
struct Kept : public Sink {
    char buf[300];
    unsigned n;
    Kept() : n(0) { buf[0] = '\0'; }
    virtual void put(const char *text)
    {
        size_t k = strlen(text);
        if (n + k + 4 > sizeof buf) {
            strcpy(buf + n, "...");
            n = sizeof buf;
        } else if (n < sizeof buf) {
            strcpy(buf + n, text);
            n += k;
        }
    }
};

/* Leaves the procedure, and shows its result. value: "return value", which
   goes to its END at once ("": with the result it has); 0: "finish" */
void Commands::finish(const char *value)
{
    static Kept kept;
    if (!running())
        return;
    if (!e_.canFinish()) {
        say("Not in a procedure\n");
        return;
    }
    kept.n = 0;
    kept.buf[0] = '\0';
    Frame f;
    e_.frame(f);
    bool has = value_ && vars_.result(f, *value_);
    fflush(stdout);
    fflush(out_);
    if (value) {
        if (*value) {
            const char *err = has ? eval_.run(value, f, result_)
                                  : "It has no result that can be set";
            if (!err)
                err = vars_.assign(*value_, result_);
            if (e_.loaded())
                eval_.release();
            if (!e_.loaded()) {
                showStop();
                return;
            }
            if (err) {
                say("%s\n", err);
                return;
            }
            /* (the value may have looked at another variable) */
            has = vars_.result(f, *value_);
        }
        if (!e_.leaveProc()) {
            say("This procedure has no END to go to\n");
            return;
        }
    }
    if (has && !e_.atEnd()) {
        e_.go(GO_RESULT, 1);
        if (e_.stop().reason != SR_STEP || !e_.atEnd() ||
            !e_.frame(frame_) || frame_.bp != f.bp) {
            showStop();
            return;
        }
    }
    if (has) {
        e_.frame(f);
        if (vars_.result(f, *value_) &&
            vars_.load(*value_, result_) == 0)
            vars_.show(result_, kept);
    }
    e_.go(GO_FINISH, 1);
    showStop();
    if (has && e_.stop().reason == SR_STEP)
        say("Result: %s\n", kept.buf);
}

/* ------------------------------------------------------------------ */
/* Running */

void Commands::run(const char *args, bool first)
{
    if (!e_.path()[0]) {
        say("No program\n");
        return;
    }
    if (first && !e_.hasInfo()) {
        say("The program has no debugging information\n");
        return;
    }
    if (*args)
        setArgs(args);
    fflush(stdout);
    fflush(out_);
    const char *err = e_.load(args_);
    if (err) {
        say("%s: %s\n", e_.path(), err);
        return;
    }
    proc_ = 0;
    file_ = 0;
    watcher_.restart();
    go(first ? GO_STEP : GO_RUN, "");
}

void Commands::go(GoMode mode, const char *arg)
{
    long n = 1;
    if (*arg) {
        char *end;
        n = strtol(arg, &end, 10);
        if (*end || n < 1) {
            say("Not a number: %s\n", arg);
            return;
        }
    }
    if (!e_.loaded()) {
        /* (not again after its end: one step too many is common) */
        if (e_.stop().reason == SR_NONE && mode != GO_RUN)
            run("", true);
        else
            say("The program is not running\n");
        return;
    }
    fflush(stdout);
    fflush(out_);
    e_.go(mode, n);
    showStop();
}

/* ------------------------------------------------------------------ */
/* Breakpoints */

bool Commands::location(const char *text, U16 &seg, U16 &off, Place &p)
{
    char buf[120];
    const SrcMap &m = e_.map();
    p.run = 0;
    if (!*text) {
        if (!running())
            return false;
        seg = frame_.seg;
        off = frame_.off;
        p = frame_.at;
        if (p.run)
            off = p.stmt().off;
        return true;
    }
    if (strlen(text) >= sizeof buf) {
        say("Too long\n");
        return false;
    }
    strcpy(buf, text);
    const SrcFile *f = here_.run ? here_.run->file
                     : m.runs() ? m.runs()->file : 0;
    /* (the module level of the first module, not an $INCLUDE file) */
    if (!here_.run && m.files())
        f = m.files();
    char *num = buf;
    char *colon = strrchr(buf, ':');
    if (colon) {
        *colon = '\0';
        num = colon + 1;
        f = m.file(buf);
        if (!f) {
            say("No file %s in the program\n", buf);
            return false;
        }
    }
    if (isdigit((unsigned char)*num)) {
        char *end;
        unsigned long line = strtoul(num, &end, 10), col = 0;
        if (*end == '.')
            col = strtoul(end + 1, &end, 10);
        if (*end) {
            say("Not a line number: %s\n", num);
            return false;
        }
        if (!f || line > 0xFFFFUL || col > 256 ||
            !m.line(f, (unsigned)line, (unsigned)col, p)) {
            say("No statement at line %lu or after it\n", line);
            return false;
        }
        seg = p.run->seg;
        off = p.stmt().off;
        return true;
    }
    if (!colon) {
        const Proc *q = m.proc(buf);
        if (q && m.first(q, p)) {
            seg = p.run->seg;
            off = p.stmt().off;
            return true;
        }
        if (e_.publicAt(buf, seg, off))
            return true;
    }
    say("No procedure %s in the program\n", num);
    return false;
}

void Commands::setBreak(char *arg, bool temporary)
{
    const char *c = cutIf(arg);
    U16 seg, off;
    Place p;
    char buf[100];
    if (!location(arg, seg, off, p))
        return;
    int n = e_.addBreak(seg, off, temporary);
    if (!n) {
        say("Too many breakpoints\n");
        return;
    }
    if (*c) {
        const char *err = watcher_.setCondition(*e_.findBreak(n), c);
        if (err) {
            e_.findBreak(n)->number = 0;
            say("%s\n", err);
            return;
        }
    }
    place(buf, seg, off, p);
    say("%s %d at %s%s%s\n", temporary ? "Temporary breakpoint"
                                       : "Breakpoint",
        n, buf, *c ? " if " : "", c);
}

/* condition N [EXPRESSION] */
void Commands::condition(const char *arg)
{
    char *end;
    long n = strtol(arg, &end, 10);
    Breakpoint *b = n > 0 && n < 32767 ? e_.findBreak((int)n) : 0;
    if (end == arg || (*end && *end != ' ')) {
        say("condition NUMBER [EXPRESSION]\n");
        return;
    }
    while (*end == ' ')
        ++end;
    if (!b) {
        Watch *w = watcher_.find((int)n);
        if (!w)
            say("No breakpoint %ld\n", n);
        else if (strlen(end) >= EXPR_TEXT)
            say("The condition is too long\n");
        else
            strcpy(w->condition, end);
        return;
    }
    const char *err = watcher_.setCondition(*b, end);
    if (err)
        say("%s\n", err);
}

/* ignore N COUNT */
void Commands::ignore(const char *arg)
{
    char *end, *last;
    long n = strtol(arg, &end, 10), count = strtol(end, &last, 10);
    Breakpoint *b = n > 0 && n < 32767 ? e_.findBreak((int)n) : 0;
    if (end == arg || last == end || *last || count < 0)
        say("ignore NUMBER COUNT\n");
    else if (!b)
        say("No breakpoint %ld\n", n);
    else
        b->ignore = count;
}

static void changeWatch(Watch *w, int what)
{
    if (what == 0)
        w->number = 0;
    else if (what == 1)
        w->enabled = false;
    else if (!w->enabled)
        w->enabled = w->fresh = true;   /* from the value it has now */
}

/* delete (0), disable (1), enable (2): numbers, or none for all */
void Commands::change(const char *arg, int what)
{
    int i;
    if (!*arg) {
        const Breakpoint *b = e_.breaks();
        for (i = 0; i < Engine::MAX_BREAKS; ++i) {
            Breakpoint *q = e_.findBreak(b[i].number);
            if (!q)
                continue;
            if (what == 0)
                q->number = 0;
            else
                q->enabled = what == 2;
        }
        for (i = 0; watcher_.watch(0) && i < Watcher::WATCHES; ++i)
            changeWatch(watcher_.watch(i), what);
        watcher_.update();
        return;
    }
    while (*arg) {
        char *end;
        long n = strtol(arg, &end, 10);
        Breakpoint *q = n > 0 && n < 32767 ? e_.findBreak((int)n) : 0;
        if (end == arg || (*end && *end != ' ')) {
            say("Not a number: %s\n", arg);
            return;
        }
        Watch *w = q || n <= 0 || n > 32767 ? 0 : watcher_.find((int)n);
        if (w) {
            changeWatch(w, what);
            watcher_.update();
        } else if (!q)
            say("No breakpoint %ld\n", n);
        else if (what == 0)
            q->number = 0;
        else
            q->enabled = what == 2;
        for (arg = end; *arg == ' '; ++arg)
            ;
    }
}

/* ------------------------------------------------------------------ */

/* arg is at least min characters of word, and nothing else */
static bool isWord(const char *arg, const char *word, int min)
{
    int n = (int)strlen(arg);
    return n >= min && n <= (int)strlen(word) && strnicmp(arg, word, n) == 0;
}

void Commands::info(const char *arg)
{
    const SrcMap &m = e_.map();
    if (isWord(arg, "screen", 1)) {
        if (e_.screens().on())
            say("The program's screen was shown %ld time%s\n",
                e_.screens().shown(), e_.screens().shown() == 1 ? "" : "s");
        else
            say("The debugger and the program have the same screen (/SWAP)\n");
        return;
    }
    if (isWord(arg, "breakpoints", 1)) {
        bool any = false;
        /* in the order of their numbers */
        int last = 0;
        for (;;) {
            const Breakpoint *b = 0;
            for (int i = 0; i < Engine::MAX_BREAKS; ++i) {
                const Breakpoint *q = &e_.breaks()[i];
                if (q->number > last && (!b || q->number < b->number))
                    b = q;
            }
            if (!b)
                break;
            last = b->number;
            Place p;
            char buf[100];
            m.exact(b->seg, b->off, p);
            place(buf, b->seg, b->off, p);
            const Proc *q = m.procAt(b->seg, b->off);
            say("%-3d %s%s%s%s%s", b->number, buf, q ? " in " : "",
                q ? q->name : "", b->temporary ? ", temporary" : "",
                b->enabled ? "" : ", disabled");
            if (b->conditional)
                say(", if %s", watcher_.condition(b->number));
            if (b->hits)
                say(", met %ld time%s", b->hits, b->hits > 1 ? "s" : "");
            if (b->ignore)
                say(", the next %ld ignored", b->ignore);
            say("\n");
            any = true;
        }
        for (int i = 0; watcher_.watch(0) && i < Watcher::WATCHES; ++i) {
            const Watch *w = watcher_.watch(i);
            if (!w->number)
                continue;
            say("%-3d watch %s%s%s%s\n", w->number, w->text,
                w->condition[0] ? ", if " : "", w->condition,
                w->enabled ? "" : ", disabled");
            any = true;
        }
        if (!any)
            say("No breakpoints\n");
        if (e_.catchErrors)
            say("All errors stop the program\n");
    } else if (isWord(arg, "display", 1)) {
        for (int i = 0; i < DISPLAYS; ++i)
            if (displays_[i].number)
                say("%-3d %s\n", displays_[i].number, displays_[i].text);
    } else if (isWord(arg, "files", 1)) {
        for (const SrcFile *f = m.files(); f; f = f->next)
            say("%s\n", f->name);
    } else if (isWord(arg, "procedures", 1)) {
        for (const Proc *q = m.procs(); q; q = q->next) {
            Place p;
            char buf[100];
            m.first(q, p);
            place(buf, q->seg, q->off, p);
            say("%s %s at %s\n", kindName(q), q->name, buf);
        }
    } else if (isWord(arg, "locals", 1) || isWord(arg, "variables", 1)) {
        if (running())
            vars_.list(frame_, isWord(arg, "variables", 1), *this);
    } else {
        say("info locals, variables, breakpoints, display, files or "
            "procedures\n");
    }
}

void Commands::list(const char *arg)
{
    enum { COUNT = 10 };
    if (*arg) {
        U16 seg, off;
        Place p;
        const char *num = strrchr(arg, ':');
        num = num ? num + 1 : arg;
        if (!location(arg, seg, off, p))
            return;
        if (!p.run) {
            say("No source for %s\n", arg);
            return;
        }
        unsigned line = isdigit((unsigned char)*num)
                      ? (unsigned)strtoul(num, 0, 10) : p.stmt().line;
        listFile_ = p.run->file;
        listLine_ = line > 5 ? line - 5 : 1;
    }
    if (!listFile_) {
        listFile_ = e_.map().files();
        listLine_ = 1;
    }
    if (!listFile_) {
        say("No source\n");
        return;
    }
    if (!showLines(listFile_, listLine_, listLine_ + COUNT - 1, 0))
        say("%s not found (see \"directory\")\n", listFile_->name);
    listLine_ += COUNT;
}

void Commands::help()
{
    say("run [ARGS]        start the program (again), with a command line\n"
        "start             the same, up to its first statement\n"
        "continue          go on up to a breakpoint, an error or the end\n"
        "step [N]          N statements, into procedures\n"
        "next [N]          N statements, over procedures and GOSUB\n"
        "finish            up to the return of the procedure, with its result\n"
        "return [VALUE]    leave the procedure now, with this result\n"
        "print EXPRESSION  as in BASIC: X, A(I + 1), LEFT$(S$, 3), FACT(5)...;\n"
        "                  A() is all of an array; ::X is a variable of the\n"
        "                  module level\n"
        "display [EXPR]    show it at each stop\n"
        "undisplay [N...]  no longer\n"
        "set VARIABLE = EXPRESSION\n"
        "call NAME [ARGS]  run a procedure of the program\n"
        "info locals       the variables of the procedure\n"
        "info variables    those of the module level\n"
        "backtrace         the calls, the last one first\n"
        "up, down, frame N look at another call of this list\n"
        "break [PLACE] [if CONDITION]   a breakpoint; PLACE is\n"
        "                  [FILE:]LINE[.COLUMN] or a procedure; without it,\n"
        "                  the current statement\n"
        "tbreak [PLACE]    the same for one stop\n");
    say("watch EXPR [if CONDITION]   stop when its value changes\n"
        "condition N [CONDITION]     another one, or none\n"
        "ignore N COUNT    pass over the next stops of a breakpoint\n"
        "delete [N...]     remove breakpoints and watches (all without N)\n"
        "disable, enable   [N...]\n"
        "catch [off]       stop at every error, also those trapped\n"
        "where             the current statement\n"
        "list [PLACE]      10 lines of the source\n"
        "directory DIR     where to look for the sources\n"
        "screen            the program's screen, up to a key (/SWAP)\n"
        "info breakpoints, info display, info files, info procedures,\n"
        "info screen\n"
        "kill              end the program\n"
        "quit              leave the debugger\n"
        "Commands may be shortened (r, c, s, n, b...); an empty line repeats\n"
        "step, next or list. Ctrl+Break stops the program at its next\n"
        "statement.\n");
}

/* ------------------------------------------------------------------ */

enum CmdId {
    C_BACKTRACE, C_BREAK, C_CALL, C_CATCH, C_CONDITION, C_CONTINUE, 
    C_DELETE, C_DIRECTORY, C_DISABLE, C_DISPLAY, C_DOWN, C_ENABLE, C_FINISH, C_FRAME, C_HELP, C_IGNORE,
    C_INFO, C_KILL, C_LIST,
    C_NEXT, C_PRINT, C_QUIT, C_RETURN, C_RUN, C_SCREEN, C_SET, C_START, C_STEP,
    C_TBREAK, C_UNDISPLAY, C_UP, C_WATCH, C_WHERE
};

/* min: the shortest form */
static const struct {
    const char *name;
    int min;
    CmdId id;
} commands[] = {
    { "break", 1, C_BREAK }, { "catch", 2, C_CATCH },
    { "continue", 1, C_CONTINUE }, { "delete", 1, C_DELETE },
    { "directory", 3, C_DIRECTORY }, { "disable", 3, C_DISABLE },
    { "enable", 2, C_ENABLE }, { "finish", 3, C_FINISH },
    { "help", 1, C_HELP }, { "info", 1, C_INFO }, { "kill", 1, C_KILL },
    { "list", 1, C_LIST }, { "next", 1, C_NEXT }, { "quit", 1, C_QUIT },
    { "exit", 2, C_QUIT }, { "run", 1, C_RUN }, { "start", 3, C_START },
    { "step", 1, C_STEP }, { "tbreak", 2, C_TBREAK },
    { "where", 1, C_WHERE },
    { "backtrace", 2, C_BACKTRACE }, { "bt", 2, C_BACKTRACE },
    { "down", 2, C_DOWN }, { "frame", 1, C_FRAME }, { "print", 1, C_PRINT },
    { "return", 3, C_RETURN }, { "screen", 2, C_SCREEN }, { "set", 3, C_SET }, { "up", 2, C_UP },
    { "call", 3, C_CALL }, { "condition", 4, C_CONDITION },
    { "display", 4, C_DISPLAY }, { "ignore", 2, C_IGNORE },
    { "undisplay", 3, C_UNDISPLAY }, { "watch", 2, C_WATCH }
};

bool Commands::execute(char *line)
{
    char word[16];
    int n = 0;
    while (*line == ' ' || *line == '\t')
        ++line;
    char *end = line + strlen(line);
    while (end > line && isspace((unsigned char)end[-1]))
        *--end = '\0';
    while (*line && *line != ' ' && *line != '\t' && n < 15)
        word[n++] = *line++;
    word[n] = '\0';
    while (*line == ' ' || *line == '\t')
        ++line;
    if (!n || word[0] == '#' || word[0] == '\'')
        return true;
    int i;
    for (i = 0; i < sizeof commands / sizeof commands[0]; ++i)
        if (isWord(word, commands[i].name, commands[i].min))
            break;
    last_[0] = '\0';
    if (i == sizeof commands / sizeof commands[0]) {
        say("Unknown command: %s (see \"help\")\n", word);
        return true;
    }
    switch (commands[i].id) {
    case C_BREAK:
        setBreak(line, false);
        break;
    case C_TBREAK:
        setBreak(line, true);
        break;
    case C_CATCH:
        if (!e_.canCatch())
            say("Only with the BASIC-16 runtime and debugging information\n");
        else if (*line && !isWord(line, "off", 3) && !isWord(line, "on", 2))
            say("catch, or catch off\n");
        else
            e_.catchErrors = !isWord(line, "off", 3);
        break;
    case C_CALL:
        call(line);
        break;
    case C_CONDITION:
        condition(line);
        break;
    case C_IGNORE:
        ignore(line);
        break;
    case C_DISPLAY:
        display(line);
        break;
    case C_UNDISPLAY:
        undisplay(line);
        break;
    case C_WATCH:
        watch(line);
        break;
    case C_CONTINUE:
        go(GO_RUN, line);
        break;
    case C_DELETE:
        change(line, 0);
        break;
    case C_DISABLE:
        change(line, 1);
        break;
    case C_ENABLE:
        change(line, 2);
        break;
    case C_DIRECTORY:
        if (strlen(line) >= sizeof dir_)
            say("Too long\n");
        else
            strcpy(dir_, line);
        break;
    case C_FINISH:
        finish(0);
        break;
    case C_RETURN:
        finish(line);
        break;
    case C_PRINT:
        print(line);
        break;
    case C_SET:
        set(line);
        break;
    case C_BACKTRACE:
        calls();
        break;
    case C_UP:
        moveFrame(level_ + 1);
        break;
    case C_DOWN:
        moveFrame(level_ - 1);
        break;
    case C_FRAME:
        moveFrame(isdigit((unsigned char)*line) ? atoi(line) : level_);
        break;
    case C_HELP:
        help();
        break;
    case C_INFO:
        info(line);
        break;
    case C_KILL:
        if (!e_.loaded())
            say("The program is not running\n");
        else {
            fflush(stdout);
            fflush(out_);
            e_.kill();
        }
        here_.run = 0;
        break;
    case C_LIST:
        list(line);
        strcpy(last_, "list");
        break;
    case C_NEXT:
        go(GO_NEXT, line);
        strcpy(last_, "next");
        break;
    case C_QUIT:
        return false;
    case C_RUN:
        run(line, false);
        break;
    case C_START:
        run(line, true);
        break;
    case C_STEP:
        go(GO_STEP, line);
        strcpy(last_, "step");
        break;
    case C_SCREEN:
        if (!e_.screens().on()) {
            info("screen");
            break;
        }
        fflush(out_);
        e_.screens().toProgram();
        if (asked_ && getch() == 0)
            getch();
        e_.screens().toDebugger();
        break;
    case C_WHERE:
        where();
        break;
    }
    return true;
}

bool Commands::read(FILE *in, bool ask)
{
    static char line[256];
    asked_ = ask;
    for (;;) {
        if (ask) {
            fflush(out_);
            printf("%s", PROMPT);
            fflush(stdout);
        }
        if (!fgets(line, sizeof line, in))
            return true;
        if (!ask) {
            size_t n = strcspn(line, "\r\n\x1A");
            line[n] = '\0';
            if (!n)
                continue;
            say("%s%s\n", PROMPT, line);
        } else if (line[strspn(line, " \t\r\n")] == '\0') {
            strcpy(line, last_);
        }
        if (!execute(line))
            return false;
    }
}

} // namespace b16
