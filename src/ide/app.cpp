/*
 * IDE16 - events, windows, commands (see app.h).
 */
#include "app.h"
#include "theme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

App::App() : d_(0), kind_(DK_AUTO), test_(false), banks_(false),
    panel_(P_EDIT), inPanel_(true), zoomed_(false), tab_(0), docs_(0),
    doc_(0), firstTab_(0), clip_(0), clipSize_(0), numbers_(true),
    format_(true), check_(true), outlined_(0), version_(0), helpWin_(0), hasPrj_(false),
    prjItems_(prj_), errors_(lines_), moved_(0), catch_(false), fresh_(false), frame_(0),
    windows_(0),
    lastWindow_(0), menu_(-1), item_(0), message_(0), dirty_(true), quit_(false),
    mouseX_(-1), mouseY_(-1), drag_(D_NONE), dragX_(0), dragY_(0), border_(-1)
{
    options_[0] = tools_[0] = runArgs_[0] = note_[0] = '\0';
    prjPath_[0] = prjDir_[0] = buildDir_[0] = '\0';
    alone_.debug = true;
    prjList_.items = &prjItems_;
    outlineList_.items = &outline_;
    resetTints();
    buildList_.items = &lines_;
    errorList_.items = &errors_;
    breakList_.items = &breaks_;
    watchList_.items = &watches_;
    localList_.items = &locals_;
    callList_.items = &calls_;
    stopAt_.line = frameAt_.line = -1;
    Editor::watcher = this;
    currentDirectory(start_);
    if (!fullPath(start_, ".", dir_))
        strcpy(dir_, start_);
    strcpy(start_, dir_);
    memset(&finder_, 0, sizeof finder_);
    memset(kept_, 0, sizeof kept_);
}

App::~App()
{
    Editor::watcher = 0;
    ended();
    while (windows_)
        delete win_[--windows_];
    while (docs_)
        delete docList_[--docs_];
    free(clip_);
    delete d_;
}

const char *App::begin(DisplayKind kind, bool test, bool banks,
                       const char *options)
{
    test_ = test;
    banks_ = banks;
    strncpy(options_, options, sizeof options_ - 1);
    options_[sizeof options_ - 1] = '\0';
    load();
    if (kind != DK_AUTO)
        return setDisplay(kind);
    if (kind_ != DK_AUTO && !setDisplay(kind_))
        return 0;
    static const DisplayKind best[] = { DK_TTY, DK_VESA, DK_VGA50, DK_VGA25 };
    const char *err = 0;
    for (int i = 0; i < 4; ++i)
        if ((err = setDisplay(best[i])) == 0)
            return 0;
    return err;
}

void App::tools(const char *program)
{
    char path[PATH_SIZE];
    const char *n = fileName(program);
    if (n > program && fullPath(start_, program, path))
        sprintf(tools_, "%.*s", (int)(fileName(path) - path), path);
}

const char *App::end()
{
    endDebug(0);
    saveSession();
    keepLayout();
    d_->close();
    return save() ? 0 : "Cannot write the options";
}

void App::open(const char *name)
{
    char path[PATH_SIZE];
    if (!fullPath(start_, name, path))
        return;
    if (!strchr(fileName(path), '.') && !fileExists(path) &&
        strlen(path) + 5 < PATH_SIZE)
        strcat(path, ".BAS");
    if (isProjectName(path) && fileExists(path))
        openProject(path);
    else
        openFile(path);
}

void App::run()
{
    Event e;
    while (next(e)) {
        dispatch(e);
        closeDone();
    }
}

/* Shows what has changed, then waits for an event */
bool App::next(Event &e)
{
    bool blink = false;
    if (quit_)
        return false;
    draw();
    s_.flush(mouseX_, mouseY_, false);
    if (script.on()) {
        script.next(e, s_, *d_);
    } else {
        U32 t = d_->clock();
        int locks = d_->locks();
        while (!d_->poll(e)) {
            if (d_->clock() - t >= 330) {       /* the caret */
                t = d_->clock();
                blink = !blink;
                s_.flush(mouseX_, mouseY_, blink);
            }
            if (d_->locks() != locks) {
                locks = d_->locks();
                drawStatus();
                s_.flush(mouseX_, mouseY_, blink);
            }
            d_->idle();
        }
    }
    if (e.type == EV_QUIT) {
        quit_ = true;
        return false;
    }
    if (e.type == EV_RESIZE) {
        keepLayout();
        s_.begin(d_);
        takeLayout();
        fitWindows();
    }
    if (e.type == EV_DOWN || e.type == EV_UP || e.type == EV_MOVE) {
        mouseX_ = e.x;
        mouseY_ = e.y;
    }
    return true;
}

/* ------------------------------------------------------------------ */
/* Windows */

Window *App::current() const
{
    return windows_ && (!inPanel_ || top()->modal) ? top() : 0;
}

void App::push(Window *w)
{
    if (windows_ == WINDOWS) {          /* the lowest one makes room */
        delete win_[0];
        memmove(win_, win_ + 1, sizeof win_ - sizeof win_[0]);
        --windows_;
    }
    win_[windows_++] = w;
    w->number = ++lastWindow_;
    inPanel_ = false;
    drag_ = D_NONE;
}

void App::remove(Window *w)
{
    for (int i = 0; i < windows_; ++i)
        if (win_[i] == w) {
            memmove(win_ + i, win_ + i + 1,
                    (windows_ - i - 1) * sizeof win_[0]);
            --windows_;
            break;
        }
    if (!windows_)
        inPanel_ = true;
    drag_ = D_NONE;
}

void App::raise(int i)
{
    Window *w = win_[i];
    memmove(win_ + i, win_ + i + 1, (windows_ - i - 1) * sizeof win_[0]);
    win_[windows_ - 1] = w;
    inPanel_ = false;
}

void App::closeDone()
{
    for (int i = windows_ - 1; i >= 0; --i)
        if (win_[i]->done && !win_[i]->modal) {
            Window *w = win_[i];
            remove(w);
            delete w;
        }
}

void App::show(Window *w)
{
    push(w);
}

int App::exec(Window &w)
{
    Event e;
    bool was = inPanel_;
    w.modal = true;
    push(&w);
    while (!w.done && next(e))
        dispatch(e);
    remove(&w);
    inPanel_ = was || !windows_;
    return w.done ? w.result : 0;
}

int App::ask(const char *title, const char *text, const char *buttons,
             bool low)
{
    static char names[4][24];
    int n = 0, w = 0, i, k;
    for (const char *p = buttons; n < 4; ++p) {
        for (k = 0; *p && *p != '|'; ++p)
            if (k < 23)
                names[n][k++] = *p;
        names[n][k] = '\0';
        w += labelSize(names[n++]) + 6;
        if (!*p)
            break;
    }
    int width = (int)strlen(text) + 6;
    if (width < w + 4)
        width = w + 4;
    if (width < (int)strlen(title) + 11)
        width = strlen(title) + 11;
    Dialog d(title, width, 7);
    d.label(2, 1, text);
    int x = (width - 2 - w + 2) / 2;
    for (i = 0; i < n; ++i) {
        d.button(x, 3, names[i], i + 1);
        x += labelSize(names[i]) + 6;
    }
    d.center(s_.cols(), s_.rows());
    if (low)                            /* what is asked about stays seen */
        d.r.y = s_.rows() - 2 - d.r.h;
    return exec(d);
}

void App::moveWindow(Window *w, int x, int y)
{
    /* its title stays in reach */
    int x2 = s_.cols() - 8, y2 = s_.rows() - 2;
    w->r.x = x > x2 ? x2 : x < 8 - w->r.w ? 8 - w->r.w : x;
    w->r.y = y > y2 ? y2 : y < 1 ? 1 : y;
}

void App::sizeWindow(Window *w, int cols, int rows)
{
    w->r.w = cols < w->leastW ? w->leastW : cols > s_.cols() ? s_.cols()
                                                             : cols;
    w->r.h = rows < w->leastH ? w->leastH :
             rows > s_.rows() - 2 ? s_.rows() - 2 : rows;
}

/* The screen has another size: all of each window is on it, if it can be */
void App::fitWindows()
{
    for (int i = 0; i < windows_; ++i) {
        Rect &r = win_[i]->r;
        if (r.w > s_.cols())
            r.w = s_.cols();
        if (r.h > s_.rows() - 2)
            r.h = s_.rows() - 2;
        if (r.right() > s_.cols())
            r.x = s_.cols() - r.w;
        if (r.bottom() > s_.rows() - 1)
            r.y = s_.rows() - 1 - r.h;
        if (r.x < 0)
            r.x = 0;
    }
}

/* ------------------------------------------------------------------ */
/* Panels */

void App::focusPanel(int p)
{
    if (zoomed_ && p != panel_)
        zoomed_ = false;
    panel_ = p;
    inPanel_ = true;
}

/* The current panel has just been hidden */
void App::leavePanel()
{
    zoomed_ = false;
    panel_ = P_EDIT;
}

void App::showPanel(int p, bool on)
{
    layout_.show(p, on);
    if (on)
        focusPanel(p);
    else if (panel_ == p)
        leavePanel();
}

void App::zoom(bool on)
{
    zoomed_ = on;
}

/* The panels in order, then the windows, the oldest one first */
void App::step(int by)
{
    int order[P_COUNT + WINDOWS], n = 0, at = 0, i, k;
    for (i = 1; i < P_COUNT; ++i)
        if (layout_.shown(i)) {
            if (inPanel_ && i == panel_)
                at = n;
            order[n++] = i;
        }
    int panels = n;
    for (i = 0; i < windows_; ++i) {
        for (k = n++; k > panels &&
                      win_[order[k - 1]]->number > win_[i]->number; --k)
            order[k] = order[k - 1];
        order[k] = i;
    }
    if (!inPanel_)
        for (i = panels; i < n; ++i)
            if (order[i] == windows_ - 1)
                at = i;
    at = (at + by + n) % n;
    if (at >= panels)
        raise(order[at]);
    else
        focusPanel(order[at]);
}

/* ------------------------------------------------------------------ */
/* Events */

void App::dispatch(const Event &e)
{
    switch (e.type) {
    case EV_KEY:
        key(e.key);
        if (docs_ && !(windows_ && top()->modal))
            settle(doc_, false);
        break;
    case EV_DOWN:
        down(e);
        if (docs_ && !(windows_ && top()->modal))
            settle(doc_, false);
        break;
    case EV_MOVE:
    case EV_UP:
        drag(e);
        break;
    case EV_WHEEL:
        for (int i = windows_ - 1; i >= 0; --i)
            if (win_[i]->r.has(e.x, e.y)) {
                win_[i]->mouse(e);
                return;
            } else if (win_[i]->modal) {
                return;
            }
        if (docs_ && panelShown(P_EDIT) &&
            panelRect(P_EDIT).has(e.x, e.y))
            docList_[doc_]->scroll(e.wheel);
        for (int p = 1; p < P_COUNT; ++p)
            if (panelShown(p) && listOf(p) && listRect(p).has(e.x, e.y))
                listOf(p)->mouse(e, listRect(p));
        break;
    }
}

void App::key(Key k)
{
    Window *w = current();
    int c;
    note_[0] = '\0';
    if (w) {
        if (w == helpWin_ && k && keys.find(k) == C_COPY) {
            copyHelp();
            return;
        }
        if (w->key(k) || w->modal)
            return;
    }
    Editor *doc = editing() ? docList_[doc_] : 0;
    if (doc && doc->pending()) {
        doc->key(k);
        c = doc->wanted;
        doc->wanted = 0;
        run(c);
        checkFull();
        return;
    }
    if (k == KEY_MENU || (k & ~KEY_CODE) == KEY_ALT) {
        for (int i = 0; i < menuCount; ++i)
            if (k == KEY_MENU || labelKey(menus[i].title) == (k & KEY_CODE)) {
                run(menu(i, false));
                return;
            }
    }
    if (inPanel_ && panel_ == P_BOTTOM && (k == KEY_LEFT || k == KEY_RIGHT)) {
        int n = tabCount(P_BOTTOM);
        tab_ = (tab_ + (k == KEY_LEFT ? n - 1 : 1)) % n;
        return;
    }
    if (inPanel_ && panel_ == P_BOTTOM && bottomKey(k))
        return;
    List *l = inPanel_ ? listOf(panel_) : 0;
    if (l && k == KEY_ENTER) {
        choose(panel_);
        return;
    }
    if (l && l->key(k))
        return;
    if (l && panel_ == P_PROJECT && k == KEY_DEL) {
        run(C_PRJDEL);
        return;
    }
    /* a command comes before what the key does in the text */
    c = keys.find(k);
    if (c && enabled(c)) {
        run(c);
    } else if (doc) {
        doc->key(k);
        checkFull();
    }
}

void App::down(const Event &e)
{
    int i;
    drag_ = D_NONE;
    note_[0] = '\0';
    for (i = windows_ - 1; i >= 0; --i) {
        Window *w = win_[i];
        if (!w->r.has(e.x, e.y)) {
            if (w->modal) {
                if (w->light)
                    w->close(0);
                return;
            }
            continue;
        }
        raise(i);
        const Rect &r = w->r;
        if (e.y == r.y) {
            if (e.x >= r.right() - 5 && e.x < r.right() - 2) {
                w->close(0);
            } else {
                drag_ = D_MOVE;
                dragX_ = e.x - r.x;
                dragY_ = 0;
            }
        } else if (w->sizable && e.y == r.bottom() - 1 &&
                   e.x >= r.right() - 2) {
            drag_ = D_SIZE;
            dragX_ = r.right() - e.x;
        } else {
            drag_ = D_WINDOW;
            w->mouse(e);
        }
        return;
    }
    if (e.y == 0) {
        int m = menuAt(e.x);
        if (m >= 0)
            run(menu(m, true));
        return;
    }
    for (i = 1; i < P_COUNT; ++i) {
        if (!panelShown(i))
            continue;
        Rect r = panelRect(i);
        if (!r.has(e.x, e.y))
            continue;
        if (e.y == r.y) {
            if (e.x >= r.right() - 5 && e.x < r.right() - 2 &&
                (i != P_EDIT || docs_)) {
                /* the box of the editor closes the file */
                if (i == P_EDIT)
                    closeDoc(doc_);
                else
                    showPanel(i, false);
                return;
            }
            for (int t = 0; t < tabCount(i); ++t) {
                int end, x = tabAt(i, t, end);
                if (x >= 0 && e.x >= x && e.x < end) {
                    if (i == P_EDIT)
                        doc_ = t;
                    else
                        tab_ = t;
                    focusPanel(i);
                    return;
                }
            }
            if (e.twice) {
                focusPanel(i);
                zoom(!zoomed_);
                return;
            }
        }
        focusPanel(i);
        border_ = zoomed_ ? -1 : layout_.border(e.x, e.y);
        if (border_ >= 0) {
            drag_ = D_BORDER;
        } else if (i == P_EDIT && docs_ && textRect().has(e.x, e.y)) {
            drag_ = D_TEXT;
            docList_[doc_]->mouse(e, textRect(), numbers_);
        } else if (i == P_EDIT && docs_ && e.x == r.right() - 1 &&
                   e.y > r.y && e.y < r.bottom() - 1) {
            drag_ = D_SCROLL;
            docList_[doc_]->scrollBar(e.y - r.y - 1);
        } else if (listOf(i) && e.y > r.y && e.y < r.bottom() - 1) {
            drag_ = D_LIST;
            if (listOf(i)->mouse(e, listRect(i))) {
                drag_ = D_NONE;
                choose(i);
            }
        }
        return;
    }
}

void App::note(const char *text)
{
    sprintf(note_, "%.*s", (int)sizeof note_ - 1, text);
}

List *App::listOf(int p)
{
    List *l = p == P_PROJECT && hasPrj_ ? &prjList_
            : p == P_STRUCT && docs_ ? &outlineList_
            : p != P_BOTTOM ? 0
            : tab_ == T_WATCHES ? &watchList_ : tab_ == T_LOCALS ? &localList_
            : tab_ == T_CALLS ? &callList_ : tab_ == T_BREAKS ? &breakList_
            : tab_ == T_BUILD ? &buildList_ : &errorList_;
    return l && l->items->count() ? l : 0;
}

/* The scroll bar takes the column after it, on the frame */
Rect App::listRect(int p) const
{
    Rect r = panelRect(p);
    r.set(r.x + 1, r.y + 1, r.w - 2, r.h - 2);
    return r;
}

void App::choose(int p)
{
    if (p == P_PROJECT)
        openSelected();
    else if (p == P_STRUCT) {
        version_ = -1;                  /* as it is now */
        outlined_ = 0;
        outline();
        if (!outline_.count())
            return;
        int line = outline_.at(outlineList_.sel).line;
        docList_[doc_]->go(line);
        focusPanel(P_EDIT);
    } else if (tab_ < T_BUILD)
        bottomKey(KEY_ENTER);
    else if (tab_ == T_ERRORS)
        goToError(errorList_.sel);
    else if (tab_ == T_BUILD) {
        /* the same message in the other list, if this line is one */
        int i = errors_.of(buildList_.sel);
        if (i >= 0) {
            errorList_.select(i);
            goToError(i);
        }
    }
}

void App::drag(const Event &e)
{
    Window *w = top();
    bool in = false;
    switch (drag_) {
    case D_MOVE:
        moveWindow(w, e.x - dragX_, e.y);
        break;
    case D_SIZE:
        sizeWindow(w, e.x + dragX_ - w->r.x, e.y + 1 - w->r.y);
        break;
    case D_BORDER:
        if (e.type == EV_MOVE)
            layout_.moveTo(border_, e.x, e.y);
        break;
    case D_WINDOW:
        in = true;
        break;
    case D_TEXT:
        if (e.type == EV_MOVE)
            docList_[doc_]->mouse(e, textRect(), numbers_);
        break;
    case D_LIST:
        if (e.type == EV_MOVE && listOf(panel_))
            listOf(panel_)->mouse(e, listRect(panel_));
        break;
    case D_SCROLL:
        if (e.type == EV_MOVE)
            docList_[doc_]->scrollBar(e.y - panelRect(P_EDIT).y - 1);
        break;
    }
    if (e.type == EV_UP)
        drag_ = D_NONE;
    if (in)
        w->mouse(e);
}

/* Moves or resizes with the arrows */
void App::arrange(bool size)
{
    Event e;
    Window *w = current();
    message_ = size ? "\x18\x19\x1A\x1B Size   Enter Done"
                    : "\x18\x19\x1A\x1B Move   Enter Done";
    while (next(e)) {
        if (e.type != EV_KEY) {
            if (e.type == EV_DOWN)
                break;
            continue;
        }
        int dx = e.key == KEY_LEFT ? -1 : e.key == KEY_RIGHT ? 1 : 0;
        int dy = e.key == KEY_UP ? -1 : e.key == KEY_DOWN ? 1 : 0;
        if (e.key == KEY_ENTER || e.key == KEY_ESC)
            break;
        if (!dx && !dy)
            continue;
        if (w && size) {
            sizeWindow(w, w->r.w + dx, w->r.h + dy);
        } else if (w) {
            moveWindow(w, w->r.x + dx, w->r.y + dy);
        } else {
            int b = layout_.borderOf(panel_, dx != 0);
            if (b >= 0)
                layout_.grow(b, dx + dy);
        }
    }
    message_ = 0;
}

/* ------------------------------------------------------------------ */

bool App::enabled(int c) const
{
    if (!command(c).ready)
        return false;
    Window *w = current();
    switch (c) {
    case C_MOVE: return w != 0;
    case C_SIZE: return w ? w->sizable : !zoomed_;
    case C_ZOOM: return !w;
    case C_CLOSEWIN: return w || panel_ != P_EDIT || docs_;
    case C_NEXTTAB: return !w && tabCount(panel_) > 1;
    case C_DISPLAY: return !debug_.on();
    case C_OUTPUT: return debug_.hasScreen();
    }
    if (c >= C_NEW && c <= C_SAVEALL || c >= C_UNDO && c <= C_SELALL ||
        c >= C_FIND && c <= C_GOTO)
        return docEnabled(c);
    if (c == C_SUBS)
        return docs_ > 0 || hasPrj_;
    if (c >= C_NEWSUB && c <= C_FORMAT)
        return docs_ && basic(*docList_[doc_]) &&
               (c != C_FORMAT || editing());
    if (c >= C_PRJNEW && c <= C_PRJCLOSE)
        return projectEnabled(c);
    if (c >= C_COMPILE && c <= C_CONT)
        return buildEnabled(c);
    if (c >= C_STEP && c <= C_WHERE)
        return debugEnabled(c);
    return true;
}

bool App::checked(int c) const
{
    switch (c) {
    case C_PROJECT: return layout_.shown(P_PROJECT);
    case C_STRUCT: return layout_.shown(P_STRUCT);
    case C_BOTTOM: return layout_.shown(P_BOTTOM);
    case C_ZOOM: return zoomed_;
    case C_NUMBERS: return numbers_;
    case C_CATCH: return catch_;
    }
    return false;
}

void App::run(int c)
{
    if (!c || !enabled(c))
        return;
    switch (c) {
    case C_EXIT:
        quit_ = leave("Exit") || quit_;
        break;
    case C_PROJECT:
        showPanel(P_PROJECT, !layout_.shown(P_PROJECT));
        break;
    case C_STRUCT:
        showPanel(P_STRUCT, !layout_.shown(P_STRUCT));
        break;
    case C_BOTTOM:
        showPanel(P_BOTTOM, !layout_.shown(P_BOTTOM));
        break;
    case C_NUMBERS: numbers_ = !numbers_; break;
    case C_RESET:
        layout_.parse(defaultLayout(s_.rows()));
        zoomed_ = false;
        break;
    case C_NEXTWIN: step(1); break;
    case C_PREVWIN: step(-1); break;
    case C_NEXTTAB:
        if (panel_ == P_EDIT)
            doc_ = (doc_ + 1) % docs_;
        else
            tab_ = (tab_ + 1) % tabCount(P_BOTTOM);
        break;
    case C_MOVE: arrange(false); break;
    case C_SIZE: arrange(true); break;
    case C_ZOOM: zoom(!zoomed_); break;
    case C_CLOSEWIN:
        if (current())
            current()->close(0);
        else if (panel_ == P_EDIT)
            closeDoc(doc_);
        else
            showPanel(panel_, false);
        break;
    case C_LIST: list(); break;
    case C_OUTPUT: debug_.output(script.on() ? script.out() : 0); break;
    case C_DISPLAY: displayDialog(); break;
    case C_KEYS: keyDialog(); break;
    case C_COLORS: colorDialog(); break;
    case C_EDITOR: editorDialog(); break;
    case C_NEWSUB: case C_NEWFN: case C_FORMAT: case C_SUBS:
        sourceCommand(c);
        break;
    case C_CONTENTS: case C_INDEX: case C_TOPIC: helpCommand(c); break;
    case C_HELPKEYS: helpKeys(); break;
    case C_ABOUT: about(); break;
    case C_COMPILER: compilerDialog(); break;
    default:
        if (c >= C_PRJNEW && c <= C_PRJCLOSE)
            projectCommand(c);
        else if (c >= C_COMPILE && c <= C_CONT)
            buildCommand(c);
        else if (c >= C_STEP && c <= C_WHERE)
            debugCommand(c);
        else
            docCommand(c);
    }
}

} // namespace b16
