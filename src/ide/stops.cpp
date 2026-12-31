/*
 * IDE16 - debugging: breakpoints, steps, watches, variables, calls. Debug
 * (debug.h) has the program; here is what the user sees of it.
 */
#include "../common/platform.h"
#include "app.h"
#include "theme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

static bool sameFile(const char *a, const char *b)
{
#ifdef B16_HOST_UNIX
    return strcmp(a, b) == 0;
#else
    return stricmp_a(a, b) == 0;
#endif
}

/* ------------------------------------------------------------------ */
/* The lists */

int BreakItems::find(const char *file, int line) const
{
    for (int i = 0; i < n; ++i)
        if (at[i].line == line && sameFile(at[i].file, file))
            return i;
    return -1;
}

bool BreakItems::add(const char *file, int line)
{
    if (n == MAX)
        return false;
    Break &b = at[n++];
    strcpy(b.file, file);
    b.line = line;
    b.condition[0] = '\0';
    b.on = true;
    b.trouble = 0;
    return true;
}

void BreakItems::remove(int i)
{
    memmove(at + i, at + i + 1, (n - i - 1) * sizeof at[0]);
    --n;
}

void BreakItems::item(int i, char *buf, int)
{
    const Break &b = at[i];
    const char *name = b.file[0] == '?' ? "UNTITLED.BAS" : fileName(b.file);
    char place[48];
    sprintf(place, "%.30s:%d", name, b.line + 1);
    sprintf(buf, "%c %-22s %s%.45s%s%.30s", b.on ? 0x07 : 0x09, place,
            b.condition[0] ? "if " : "", b.condition,
            b.trouble ? "   - " : "", b.trouble ? b.trouble : "");
}

WatchItem *WatchItems::add(const char *text, bool stops)
{
    if (n == MAX)
        return 0;
    WatchItem &w = at[n++];
    sprintf(w.text, "%.79s", text);
    w.stops = stops;
    w.number = 0;
    w.value[0] = '\0';
    return &w;
}

void WatchItems::remove(int i)
{
    memmove(at + i, at + i + 1, (n - i - 1) * sizeof at[0]);
    --n;
}

void WatchItems::item(int i, char *buf, int size)
{
    const WatchItem &w = at[i];
    int k = sprintf(buf, "%c %-28s  ", w.stops ? 0x07 : ' ', w.text);
    sprintf(buf + k, "%.*s", size - 1 - k > 0 ? size - 1 - k : 0, w.value);
}

/* ------------------------------------------------------------------ */
/* Lines that move */

/* The name of its marks: the path, or one of its own as long as it was
   never saved */
void App::fileKey(const Editor &e, char *out) const
{
    if (e.path[0])
        strcpy(out, e.path);
    else
        sprintf(out, "?%p", (void *)&e);
}

void App::renamed(const char *was, const char *now)
{
    if (sameFile(was, now))
        return;
    unmarked(now);                      /* it was replaced */
    for (int i = 0; i < breaks_.n; ++i)
        if (sameFile(breaks_.at[i].file, was))
            strcpy(breaks_.at[i].file, now);
}

void App::unmarked(const char *file)
{
    for (int i = breaks_.n - 1; i >= 0; --i)
        if (sameFile(breaks_.at[i].file, file))
            breaks_.remove(i);
}

MovedFile *App::movedFile(const char *file, bool make)
{
    MovedFile *m = moved_;
    while (m && !sameFile(m->file, file))
        m = m->next;
    if (!m && make && (m = new MovedFile) != 0) {
        strcpy(m->file, file);
        m->next = moved_;
        moved_ = m;
    }
    return m;
}

void App::moved(Editor &e, const LineMove &m)
{
    char key[PATH_SIZE];
    fileKey(e, key);
    for (int i = breaks_.n - 1; i >= 0; --i) {
        Break &b = breaks_.at[i];
        if (!sameFile(b.file, key))
            continue;
        b.line = lineAfter(m, b.line);
        if (b.line < 0 || breaks_.find(key, b.line) != i)
            breaks_.remove(i);
    }
    if (!debug_.on())
        return;
    MovedFile *f = movedFile(key, true);
    if (f)
        f->log.add(m);
    if (stopAt_.line >= 0 && sameFile(stopAt_.file, key))
        stopAt_.line = lineAfter(m, stopAt_.line);
    if (frameAt_.line >= 0 && sameFile(frameAt_.file, key))
        frameAt_.line = lineAfter(m, frameAt_.line);
}

int App::marks(LineMark *m) const
{
    char key[PATH_SIZE];
    int n = 0;
    fileKey(*docList_[doc_], key);
    for (int i = 0; i < breaks_.n; ++i) {
        const Break &b = breaks_.at[i];
        if (!sameFile(b.file, key))
            continue;
        m[n].line = b.line;
        m[n].col = 0;
        m[n++].kinds = b.on ? MK_BREAK : MK_OFF;
    }
    if (stopAt_.line >= 0 && sameFile(stopAt_.file, key)) {
        m[n].line = stopAt_.line;
        m[n].col = stopAt_.col;
        m[n++].kinds = MK_STOP | (frame_ ? 0 : MK_HERE);
    }
    if (frame_ && frameAt_.line >= 0 && sameFile(frameAt_.file, key)) {
        m[n].line = frameAt_.line;
        m[n].col = frameAt_.col;
        m[n++].kinds = MK_CALL | MK_HERE;
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* Running */

/* Builds the program, and loads it if it can be debugged (begun). False: it
   was built without debugging information, or cannot be debugged on this
   system: it may be run alone */
bool App::startDebug(bool &begun)
{
    char exe[PRJ_NAME], path[PATH_SIZE];
    int i;
    begun = false;
    endDebug(0);
    if (!build(C_MAKE))
        return true;
    Project &p = hasPrj_ ? prj_ : alone_;
    const char *src = hasPrj_ ? prjPath_ : docList_[doc_]->path;
    if (!Debug::here() || !p.debug)
        return false;
    if (!p.exeName(fileName(src), exe, sizeof exe) ||
        !fullPath(buildDir_, exe, path))
        return true;
    /* a module that is not BASIC may write to the screen by itself */
    bool other = false;
    for (i = 0; hasPrj_ && i < prj_.count(); ++i)
        other = other || prj_.at(i).kind() == FK_OBJECT ||
                prj_.at(i).kind() == FK_LIBRARY;
    const char *err = debug_.start(path, start_, buildDir_, runArgs_, other,
                                   !script.on(), d_, &s_);
    if (err) {
        ask("Start", err, "&OK");
        return true;
    }
    for (i = 0; i < watches_.n; ++i)
        watches_.at[i].number = 0;
    begun = fresh_ = true;
    return true;
}

/* toCursor: DG_RUN, up to the line of the cursor */
void App::debugGo(DebugGo how, bool toCursor)
{
    int i, line;
    char key[PATH_SIZE];
    MovedFile *f;
    bool first = fresh_, stops = false;
    if (!debug_.on())
        return;
    fresh_ = false;
    note_[0] = '\0';
    debug_.clearBreaks();
    if (toCursor) {
        const Editor *e = docList_[doc_];
        fileKey(*e, key);
        f = movedFile(key, false);
        line = (f ? f->log.then(e->cur.line) : e->cur.line) + 1;
        const char *err = line ? debug_.addBreak(key, line, "", true)
                          : "This line is not in the program: it is new";
        if (err) {
            if (first)
                endDebug(0);
            ask("Run to Cursor", err, "&OK");
            return;
        }
    }
    for (i = 0; i < breaks_.n; ++i) {
        Break &b = breaks_.at[i];
        b.trouble = 0;
        if (!b.on)
            continue;
        f = movedFile(b.file, false);
        line = (f ? f->log.then(b.line) : b.line) + 1;
        b.trouble = line ? debug_.addBreak(b.file, line, b.condition, false)
                         : "This line is new";
        if (b.trouble)
            continue;
        /* the next line that has a statement */
        line = f ? f->log.now(line - 1) : line - 1;
        if (line != b.line && breaks_.find(b.file, line) >= 0)
            breaks_.remove(i--);
        else
            b.line = line;
    }
    debug_.catchErrors(catch_);
    /* a value can only be watched once the program has begun */
    for (i = 0; i < watches_.n; ++i)
        stops = stops || watches_.at[i].stops;
    if (first && stops && how == DG_RUN) {
        debug_.go(DG_STEP);
        if (debug_.on() && debug_.stop.step) {
            for (i = 0; i < watches_.n; ++i)
                if (watches_.at[i].stops)
                    debug_.watch(watches_.at[i].text, watches_.at[i].number);
            debug_.go(how);
        }
    } else {
        debug_.go(how);
    }
    stopped(first);
}

/* After debug_.go() */
void App::stopped(bool first)
{
    note(debug_.stop.text);
    if (!debug_.on()) {
        ended();
        return;
    }
    if (first && tab_ >= T_BUILD)
        tab_ = watches_.n ? T_WATCHES : T_LOCALS;
    /* the first call that has a source */
    char text[40];
    DebugPlace p;
    int i = 0;
    while (debug_.frame(i, text, sizeof text, p) && !p.line)
        ++i;
    if (!p.line)
        i = 0;
    stopAt_.line = -1;
    if (debug_.frame(i, text, sizeof text, p) && p.line) {
        MovedFile *f = movedFile(p.file, false);
        strcpy(stopAt_.file, p.file);
        stopAt_.line = f ? f->log.now(p.line - 1) : p.line - 1;
        stopAt_.col = p.col ? p.col - 1 : 0;
    }
    showFrame(i, true);
    refresh();
    if (debug_.stop.error) {
        char line[sizeof debug_.stop.text];
        strcpy(line, debug_.stop.text);
        ask("Run-Time Error", line, "&OK", true);
    }
}

/* Looks at the call i; go: shows its statement */
void App::showFrame(int i, bool go)
{
    char text[40], line[80];
    DebugPlace p;
    if (!debug_.frame(i, text, sizeof text, p))
        return;
    debug_.select(i);
    frame_ = i;
    callList_.sel = i;
    frameAt_.line = -1;
    if (!p.line)
        return;
    MovedFile *f = movedFile(p.file, false);
    strcpy(frameAt_.file, p.file);
    frameAt_.line = f ? f->log.now(p.line - 1) : p.line - 1;
    frameAt_.col = p.col ? p.col - 1 : 0;
    /* what stops where the program is: no other mark */
    if (stopAt_.line == frameAt_.line && stopAt_.col == frameAt_.col &&
        sameFile(stopAt_.file, frameAt_.file))
        frame_ = 0;
    if (!go)
        return;
    int panel = panel_;
    bool in = inPanel_;
    if (!fileExists(p.file)) {
        sprintf(line, "%.40s is not found", fileName(p.file));
        note(line);
        return;
    }
    if (!openFile(p.file))
        return;
    Pos at;
    at.set(frameAt_.line, frameAt_.col);
    docList_[doc_]->select(at, at);
    if (panel == P_BOTTOM && !zoomed_) {        /* it keeps the focus */
        panel_ = panel;
        inPanel_ = in;
    }
}

/* The values: after a stop, a change, or for another call */
void App::refresh()
{
    int i, keep = localList_.sel, call = callList_.sel;
    char text[100], line[180];
    DebugPlace p;
    for (i = 0; i < watches_.n && debug_.on(); ++i) {
        WatchItem &w = watches_.at[i];
        if (w.stops && !debug_.watched(w.number))
            debug_.watch(w.text, w.number);     /* (it may not exist yet) */
        char *v = w.value;
        if (!debug_.value(w.text, v + 1, sizeof w.value - 2, false)) {
            v[0] = '(';                 /* an error */
            strcat(v, ")");
        } else {
            memmove(v, v + 1, strlen(v + 1) + 1);
        }
    }
    if (!debug_.on()) {                 /* a FUNCTION has ended it */
        note(debug_.stop.text[0] && debug_.stop.ended ? debug_.stop.text
                                     : "The program has ended");
        ended();
        return;
    }
    debug_.locals(locals_);
    localList_.select(keep);
    calls_.clear();
    for (i = 0; i < 50 && debug_.frame(i, text, sizeof text, p); ++i) {
        int k = sprintf(line, "%-40s", text);
        if (p.line) {
            MovedFile *f = movedFile(p.file, false);
            sprintf(line + k, "  %.30s:%d", fileName(p.file),
                    f ? f->log.now(p.line - 1) + 1 : p.line);
        }
        calls_.add(line);
    }
    callList_.select(call);
}

/* The program is no more */
void App::ended()
{
    while (moved_) {
        MovedFile *n = moved_->next;
        delete moved_;
        moved_ = n;
    }
    stopAt_.line = frameAt_.line = -1;
    frame_ = 0;
    locals_.clear();
    calls_.clear();
    for (int i = 0; i < watches_.n; ++i)
        watches_.at[i].value[0] = '\0';
}

bool App::endDebug(const char *title)
{
    if (!debug_.on())
        return true;
    if (title && ask(title, "The program is stopped. End it?",
                     "&Yes|&No") != 1)
        return false;
    debug_.end();
    ended();
    return true;
}

/* ------------------------------------------------------------------ */
/* Breakpoints */

void App::toggleBreak()
{
    char key[PATH_SIZE];
    const Editor *e = docList_[doc_];
    fileKey(*e, key);
    int i = breaks_.find(key, e->cur.line);
    if (i >= 0)
        breaks_.remove(i);
    else if (!breaks_.add(key, e->cur.line))
        note("Too many breakpoints");
}

/* Of the selected line of the list, or of the line of the cursor */
void App::conditionDialog()
{
    char key[PATH_SIZE], text[80];
    int i, line = -1;
    if (inPanel_ && panel_ == P_BOTTOM && tab_ == T_BREAKS && breaks_.n) {
        i = breakList_.sel;
    } else {
        fileKey(*docList_[doc_], key);
        line = docList_[doc_]->cur.line;
        i = breaks_.find(key, line);
    }
    strcpy(text, i >= 0 ? breaks_.at[i].condition : "");
    Dialog d("Breakpoint Condition", 60, 9);
    d.input(17, 1, 38, "Stop &Only If:", text, sizeof text);
    int on = d.check(3, 3, "&Active", i < 0 || breaks_.at[i].on);
    d.button(16, 5, "OK", 1);
    d.button(30, 5, "Cancel", 0);
    d.center(s_.cols(), s_.rows());
    if (!exec(d))
        return;
    if (i < 0) {
        if (!breaks_.add(key, line)) {
            note("Too many breakpoints");
            return;
        }
        i = breaks_.n - 1;
    }
    strcpy(breaks_.at[i].condition, text);
    breaks_.at[i].on = d.at(on).value != 0;
}

/* ------------------------------------------------------------------ */
/* Values */

/* The expression of the text, or of the selected line of a list */
void App::askExpression(char *buf, int size)
{
    buf[0] = '\0';
    if (inPanel_ && panel_ == P_BOTTOM) {
        if (tab_ == T_WATCHES && watches_.n)
            sprintf(buf, "%.*s", size - 1, watches_.at[watchList_.sel].text);
        if (tab_ == T_LOCALS && locals_.count()) {
            const char *s = locals_.at(localList_.sel), *e = strstr(s, " = ");
            const char *q = strchr(s, '(');
            if (e && q && q < e)
                e = q;                  /* the limits of an array */
            if (e && e - s < size)
                sprintf(buf, "%.*s", (int)(e - s), s);
        }
    } else if (docs_ && !docList_[doc_]->expression(buf, size)) {
        buf[0] = '\0';
    }
}

void App::watchDialog(int i)
{
    char text[80];
    if (i < 0)
        askExpression(text, sizeof text);
    else
        strcpy(text, watches_.at[i].text);
    Dialog d(i < 0 ? "Add Watch" : "Watch", 60, 9);
    d.input(16, 1, 39, "&Expression:", text, sizeof text);
    int stop = d.check(3, 3, "&Stop when its value changes",
                       i >= 0 && watches_.at[i].stops);
    d.button(16, 5, "OK", 1);
    d.button(30, 5, "Cancel", 0);
    d.center(s_.cols(), s_.rows());
    if (!exec(d) || !text[strspn(text, " ")])
        return;
    bool stops = d.at(stop).value != 0;
    int others = 0;
    for (int k = 0; k < watches_.n; ++k)
        others += k != i && watches_.at[k].stops;
    if (stops && others >= WatchItems::STOPS) {
        ask("Watch", "Only 6 expressions can stop the program", "&OK");
        stops = false;
    }
    if (i < 0) {
        if (!watches_.add(text, stops)) {
            ask("Watch", "Too many watches", "&OK");
            return;
        }
        i = watches_.n - 1;
    } else {
        debug_.unwatch(watches_.at[i].number);
        watches_.at[i].number = 0;
        strcpy(watches_.at[i].text, text);
        watches_.at[i].stops = stops;
    }
    watchList_.sel = i;
    tab_ = T_WATCHES;
    layout_.show(P_BOTTOM, true);
    if (debug_.on())
        refresh();
}

void App::evaluate()
{
    static char value[1500];
    char text[120];
    askExpression(text, sizeof text);
    if (!text[0]) {
        Dialog d("Evaluate", 60, 7);
        d.input(16, 1, 39, "&Expression:", text, sizeof text);
        d.button(16, 3, "OK", 1);
        d.button(30, 3, "Cancel", 0);
        d.center(s_.cols(), s_.rows());
        if (!exec(d) || !text[0])
            return;
    }
    if (!debug_.value(text, value, sizeof value, true)) {
        char err[200];
        sprintf(err, "%.119s: %.70s", text, value);
        strcpy(value, err);
    }
    int len = strlen(value), w = s_.cols() - 10;
    if (w > 90)
        w = 90;
    int rows = (len + w - 1) / w;
    if (rows == 1 && len < w)
        w = len < 30 ? 30 : len;
    TextWindow t("Evaluate", w + 5, (rows < 15 ? rows : 15) + 4);
    char line[100];
    t.add("");
    for (int i = 0; i < len; i += w) {
        sprintf(line, " %.*s", w, value + i);
        t.add(line);
    }
    t.light = true;
    t.center(s_.cols(), s_.rows());
    t.r.y = s_.rows() - 3 - t.r.h > t.r.y ? t.r.y + 4 : t.r.y;
    if (t.r.bottom() > s_.rows() - 1)
        t.r.y = s_.rows() - 1 - t.r.h;
    exec(t);
    if (debug_.on())
        refresh();                      /* a FUNCTION may change things */
    else
        ended();
}

void App::setDialog()
{
    char name[80], value[120];
    askExpression(name, sizeof name);
    value[0] = '\0';
    if (name[0] && !debug_.value(name, value, sizeof value, false))
        value[0] = '\0';
    if (!debug_.on()) {
        ended();
        return;
    }
    for (;;) {
        Dialog d("Set Value", 60, 9);
        d.input(14, 1, 41, "&Variable:", name, sizeof name);
        d.input(14, 3, 41, "V&alue:", value, sizeof value);
        d.button(16, 5, "OK", 1);
        d.button(30, 5, "Cancel", 0);
        d.setFocus(name[0] ? 1 : 0);
        d.center(s_.cols(), s_.rows());
        if (!exec(d) || !name[0])
            return;
        const char *err = debug_.set(name, value);
        if (!err || !debug_.on()) {
            if (err)
                note(err);
            break;
        }
        ask("Set Value", err, "&OK");
    }
    if (debug_.on())
        refresh();
    else
        ended();
}

/* ------------------------------------------------------------------ */

/* A key in the bottom panel, for the current tab; true: done */
bool App::bottomKey(Key k)
{
    int i;
    switch (tab_) {
    case T_WATCHES:
        i = watchList_.sel;
        if (k == KEY_INS) {
            watchDialog(-1);
            return true;
        }
        if (i >= watches_.n)
            return false;
        if (k == KEY_ENTER) {
            watchDialog(i);
        } else if (k == KEY_DEL) {
            debug_.unwatch(watches_.at[i].number);
            watches_.remove(i);
            watchList_.select(i);
        } else if (k == ' ') {
            WatchItem &w = watches_.at[i];
            int n = 0;
            for (int j = 0; j < watches_.n; ++j)
                n += watches_.at[j].stops;
            if (!w.stops && n >= WatchItems::STOPS) {
                note("Only 6 expressions can stop the program");
                return true;
            }
            w.stops = !w.stops;
            debug_.unwatch(w.number);
            w.number = 0;
            if (debug_.on())
                refresh();
        } else {
            return false;
        }
        return true;
    case T_LOCALS:
        if (k != KEY_ENTER || !locals_.count())
            return false;
        setDialog();
        return true;
    case T_CALLS:
        if (k != KEY_ENTER || !calls_.count())
            return false;
        i = callList_.sel;
        showFrame(i, true);
        refresh();
        callList_.select(i);
        return true;
    case T_BREAKS:
        i = breakList_.sel;
        if (i >= breaks_.n)
            return false;
        if (k == KEY_ENTER) {
            Break &b = breaks_.at[i];
            char key[PATH_SIZE];
            for (int j = 0; j < docs_; ++j) {
                fileKey(*docList_[j], key);
                if (sameFile(key, b.file)) {
                    openAt(j);
                    docList_[j]->go(b.line);
                    return true;
                }
            }
            if (openFile(b.file))
                docList_[doc_]->go(b.line);
        } else if (k == KEY_DEL) {
            breaks_.remove(i);
            breakList_.select(i);
        } else if (k == ' ') {
            breaks_.at[i].on = !breaks_.at[i].on;
        } else {
            return false;
        }
        return true;
    }
    return false;
}

bool App::debugEnabled(int c) const
{
    switch (c) {
    case C_STEP: case C_NEXT: return buildEnabled(C_START);
    case C_TOCURSOR: return docs_ > 0;
    case C_BREAK: return editing();
    case C_CONDITION:
        return editing() || (inPanel_ && panel_ == P_BOTTOM &&
                             tab_ == T_BREAKS && breaks_.n);
    case C_CLEARBP: return breaks_.n > 0;
    case C_CATCH: case C_WATCH: return true;
    }
    return debug_.on();
}

void App::debugCommand(int c)
{
    bool begun = debug_.on();
    switch (c) {
    case C_STEP: case C_NEXT: case C_TOCURSOR:
        if (!begun) {
            if (!startDebug(begun)) {
                if (Debug::here())
                    ask("Debug", "Debugging Information is off: Options, "
                        "Compiler and Linker", "&OK");
                else
                    note("Programs are debugged under DOS");
                return;
            }
            if (!begun)
                return;
            if (c == C_NEXT)
                c = C_STEP;             /* the first statement */
        }
        debugGo(c == C_STEP ? DG_STEP : c == C_NEXT ? DG_NEXT : DG_RUN,
                c == C_TOCURSOR);
        break;
    case C_STEPOUT: debugGo(DG_OUT, false); break;
    case C_ENDPROG:
        endDebug(0);
        note("The program was ended");
        break;
    case C_BREAK: toggleBreak(); break;
    case C_CONDITION: conditionDialog(); break;
    case C_CLEARBP:
        if (ask("Breakpoints", "Remove all breakpoints?", "&Yes|&No") == 1)
            breaks_.n = 0;
        break;
    case C_CATCH: catch_ = !catch_; break;
    case C_WATCH: watchDialog(-1); break;
    case C_EVAL: evaluate(); break;
    case C_SETVALUE: setDialog(); break;
    case C_WHERE:
        showFrame(0, true);
        refresh();
        focusPanel(P_EDIT);
        break;
    }
}

/* ------------------------------------------------------------------ */
/* In the session of the project */

void App::saveMarks(FILE *f) const
{
    char file[PATH_SIZE];
    int i;
    for (i = 0; i < breaks_.n; ++i) {
        const Break &b = breaks_.at[i];
        if (b.file[0] == '?' || !fromProject(b.file, file, sizeof file))
            continue;
        fprintf(f, "break = %d %d %s\n", b.line + 1, b.on ? 1 : 0, file);
        if (b.condition[0])
            fprintf(f, "if = %s\n", b.condition);
    }
    for (i = 0; i < watches_.n; ++i)
        fprintf(f, "%s = %s\n", watches_.at[i].stops ? "stop" : "watch",
                watches_.at[i].text);
}

bool App::loadMark(const char *line)
{
    char path[PATH_SIZE];
    int l, on, n = 0;
    if (strncmp(line, "watch = ", 8) == 0) {
        watches_.add(line + 8, false);
    } else if (strncmp(line, "stop = ", 7) == 0) {
        int stops = 0;
        for (n = 0; n < watches_.n; ++n)
            stops += watches_.at[n].stops;
        watches_.add(line + 7, stops < WatchItems::STOPS);
    } else if (strncmp(line, "if = ", 5) == 0) {
        if (breaks_.n)
            sprintf(breaks_.at[breaks_.n - 1].condition, "%.79s", line + 5);
    } else if (strncmp(line, "break = ", 8) == 0) {
        if (sscanf(line + 8, "%d %d %n", &l, &on, &n) >= 2 && n && l > 0 &&
            fullPath(prjDir_, line + 8 + n, path) &&
            breaks_.find(path, l - 1) < 0 && breaks_.add(path, l - 1))
            breaks_.at[breaks_.n - 1].on = on != 0;
    } else {
        return false;
    }
    return true;
}

} // namespace b16
