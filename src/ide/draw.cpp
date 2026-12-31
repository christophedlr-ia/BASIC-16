/*
 * IDE16 - what is on the screen: menu bar, panels, windows, status bar.
 */
#include "app.h"
#include "theme.h"

#include <stdio.h>
#include <string.h>

namespace b16 {

/* The colors of the mock-up (wiki "IDE Design") */
const U8 thePalette[16][3] = {
    { 0, 0, 0 }, { 4, 8, 28 }, { 0, 34, 20 }, { 0, 40, 42 },
    { 42, 8, 8 }, { 42, 0, 42 }, { 42, 28, 0 }, { 44, 45, 48 },
    { 20, 22, 26 }, { 24, 34, 63 }, { 28, 58, 34 }, { 26, 56, 62 },
    { 63, 26, 26 }, { 58, 36, 60 }, { 63, 56, 24 }, { 62, 62, 62 }
};

static const char *const panelNames[P_COUNT] = {
    "", "Project", "Structure", "Editor", ""
};
static const char *const bottomTabs[] = {
    "Watches", "Locals", "Calls", "Breakpoints", "Build", "Errors"
};
static const char *const emptyText[P_COUNT] = {
    "", "No project", "Nothing to show", "No file is open", ""
};
static const char *const emptyTab[] = {
    "No watches", "The program is not running", "The program is not running",
    "No breakpoints", "Nothing has been built", "No errors"
};

static const char closeBox[] = "[\xFE]";

int App::tabCount(int p) const
{
    return p == P_BOTTOM ? sizeof bottomTabs / sizeof bottomTabs[0]
         : p == P_EDIT ? docs_ : 0;
}

/* buf: 40 characters */
const char *App::tabName(int p, int i, char *buf) const
{
    if (p == P_BOTTOM)
        return bottomTabs[i];
    sprintf(buf, "%.30s%s", docList_[i]->name(),
            docList_[i]->text.modified() ? " *" : "");
    return buf;
}

int App::tabAt(int p, int i, int &end) const
{
    char buf[40];
    int x = panelRect(p).x + 2, t = p == P_EDIT ? firstTab_ : 0;
    end = -1;
    if (i < t)
        return -1;
    for (;; ++t) {
        end = x + (int)strlen(tabName(p, t, buf)) + 2;
        if (t == i)
            return x;
        x = end + 1;
    }
}

bool App::panelShown(int p) const
{
    return zoomed_ ? p == panel_ : layout_.shown(p);
}

Rect App::panelRect(int p) const
{
    Rect r;
    if (!zoomed_)
        return layout_.rect(p);
    r.set(0, 1, s_.cols(), s_.rows() - 2);
    return r;
}

void App::place()
{
    Rect r;
    r.set(0, 1, s_.cols(), s_.rows() - 2);
    layout_.place(r);
}

/* The text, inside the frame of the editor */
Rect App::textRect() const
{
    Rect r = panelRect(P_EDIT);
    r.set(r.x + 1, r.y + 1, r.w - 2, r.h - 2);
    return r;
}

/* The tab of the current file must be seen */
void App::showTab()
{
    int end;
    if (firstTab_ > doc_)
        firstTab_ = doc_;
    while (firstTab_ < doc_ && (tabAt(P_EDIT, doc_, end),
                                end >= panelRect(P_EDIT).right() - 6))
        ++firstTab_;
}

void App::drawPanel(int p)
{
    char buf[40];
    if (p == P_EDIT)
        showTab();
    int cur = p == P_EDIT ? doc_ : tab_;
    Rect r = panelRect(p);
    bool on = inPanel_ && p == panel_;
    int attr = on ? A_FRAME_ON : A_FRAME, n = tabCount(p), i;
    s_.clip(r);
    s_.fill(r, ' ', A_TEXT);
    s_.frame(r, attr);
    if (!n) {
        const char *t = panelNames[p];
        if (p == P_PROJECT && hasPrj_)
            t = fileName(prjPath_);
        int x = s_.text(r.x + 3, r.y, attr, t, r.w - 11);
        s_.put(r.x + 2, r.y, ' ', attr);
        s_.put(x, r.y, ' ', attr);
    }
    for (i = 0; i < n; ++i) {
        int end, x = tabAt(p, i, end);
        if (x < 0)
            continue;
        if (end >= r.right() - 6) {
            s_.put(x, r.y, 0xAF, attr); /* there are others */
            break;
        }
        int a = i == cur ? (on ? A_SELECT : A_TAB_ON) : attr;
        s_.put(x, r.y, ' ', a);
        s_.text(x + 1, r.y, a, tabName(p, i, buf));
        s_.put(end - 1, r.y, ' ', a);
        s_.put(end, r.y, i < n - 1 ? 0xB3 : 0xC4, attr);
    }
    if (p == P_EDIT && firstTab_)
        s_.put(r.x + 1, r.y, 0xAE, attr);
    if (p != P_EDIT || docs_)
        s_.text(r.right() - 5, r.y, attr, closeBox);
    if (p == P_EDIT && docs_) {
        s_.noClip();
        LineMark m[MARKS];
        int count = marks(m);
        docList_[doc_]->draw(s_, textRect(), on, numbers_, m, count);
        return;
    }
    if (p == P_STRUCT && docs_) {
        outline();
        if (!on)                        /* where the cursor is */
            outlineList_.select(outline_.of(docList_[doc_]->cur.line));
    }
    List *l = listOf(p);
    if (l) {
        s_.noClip();
        l->draw(s_, listRect(p), A_TEXT, on ? A_SELECT : A_TAB_ON);
        return;
    }
    s_.text(r.x + 2, r.y + 1, A_WEAK,
            p == P_PROJECT && hasPrj_ ? "No files" :
            p == P_BOTTOM ? emptyTab[tab_] : emptyText[p], r.w - 4);
    s_.noClip();
}

void App::drawWindow(Window *w, bool active)
{
    const Rect &r = w->r;
    s_.shadow(r);
    s_.fill(r, ' ', A_WINDOW);
    s_.frame(r, active ? A_WINDOW : A_BAR_OFF);
    int a = active ? A_WINDOW : A_BAR_OFF, len = (int)strlen(w->title);
    if (len > r.w - 11)
        len = r.w - 11;
    s_.put(r.x + 2, r.y, ' ', a);
    s_.text(r.x + 3, r.y, a, w->title, len);
    s_.put(r.x + 3 + len, r.y, ' ', a);
    s_.text(r.right() - 5, r.y, a, closeBox);
    if (w->sizable && active)
        s_.put(r.right() - 1, r.bottom() - 1, 0xFE, a);
    s_.clip(r);
    w->draw(s_, active);
    s_.noClip();
}

/* ------------------------------------------------------------------ */

int App::menuX(int m) const
{
    if (m == menuCount - 1)
        return s_.cols() - labelSize(menus[m].title) - 4;
    int x = 1;
    /* closer together when the screen is narrow */
    for (int i = 0; i < m; ++i)
        x += labelSize(menus[i].title) + (s_.cols() < 100 ? 1 : 2);
    return x;
}

int App::menuAt(int x) const
{
    for (int i = 0; i < menuCount; ++i) {
        int m = menuX(i);
        if (x >= m && x < m + labelSize(menus[i].title) + 2)
            return i;
    }
    return -1;
}

int App::itemCount(int m) const
{
    int n = 0;
    while (menus[m].items[n] >= 0)
        ++n;
    return n;
}

Rect App::menuRect(int m) const
{
    char k[KEY_NAME];
    int w = 0, kw = 0, n = itemCount(m);
    for (int i = 0; i < n; ++i) {
        int c = menus[m].items[i];
        int a = labelSize(command(c).title), b = strlen(keyName(keys.key(c), k));
        w = a > w ? a : w;
        kw = b > kw ? b : kw;
    }
    Rect r;
    w += 6 + (kw ? kw + 2 : 0);
    int x = menuX(m);
    if (x + w + 2 > s_.cols())
        x = s_.cols() - w - 2;
    r.set(x, 1, w, n + 2);
    return r;
}

void App::drawBar()
{
    Rect r;
    r.set(0, 0, s_.cols(), 1);
    s_.fill(r, ' ', A_BAR);
    for (int i = 0; i < menuCount; ++i) {
        int x = menuX(i), a = i == menu_ ? A_BAR_SELECT : A_BAR;
        s_.put(x, 0, ' ', a);
        x = s_.label(x + 1, 0, a, i == menu_ ? a : A_BAR_HOT, menus[i].title);
        s_.put(x, 0, ' ', a);
    }
}

void App::drawMenu()
{
    char k[KEY_NAME];
    Rect r = menuRect(menu_);
    s_.shadow(r);
    s_.fill(r, ' ', A_BAR);
    s_.frame(r, A_BAR);
    for (int i = 0; i < r.h - 2; ++i) {
        int c = menus[menu_].items[i], y = r.y + 1 + i;
        if (!c) {
            s_.put(r.x, y, 0xC3, A_BAR);
            for (int x = r.x + 1; x < r.right() - 1; ++x)
                s_.put(x, y, 0xC4, A_BAR);
            s_.put(r.right() - 1, y, 0xB4, A_BAR);
            continue;
        }
        bool sel = i == item_, on = enabled(c);
        int a = sel ? (on ? A_BAR_SELECT : A_BAR_SELECT_OFF)
                    : (on ? A_BAR : A_BAR_OFF);
        Rect l;
        l.set(r.x + 1, y, r.w - 2, 1);
        s_.fill(l, ' ', a);
        if (checked(c))
            s_.put(r.x + 1, y, 0xFB, a);
        s_.label(r.x + 3, y, a, on && !sel ? A_BAR_HOT : a, command(c).title);
        keyName(keys.key(c), k);
        s_.text(r.right() - 2 - (int)strlen(k), y, a, k);
    }
}

void App::drawStatus()
{
    static const int panel[] = { C_NEXTWIN, C_SIZE, C_ZOOM };
    static const int text[] = { C_SAVE, C_AGAIN, C_NEXTTAB };
    static const int debug[] = { C_STEP, C_NEXT, C_CONT };
    static const char *const debugWords[] = { "Step", "Over", "Continue" };
    const int *hints = debug_.on() ? debug : editing() ? text : panel;
    static const char *const panelWords[] = { "Next panel", "Size", "Zoom" };
    static const char *const textWords[] = { "Save", "Find again",
                                             "Next file" };
    const char *const *words = debug_.on() ? debugWords
                             : editing() ? textWords : panelWords;
    static const char *const listWords[] = {
        "Ins Add   Enter Change   Del Remove   Space Stops",
        "Enter Change", "Enter Go to it, and show its variables",
        "Enter Go to it   Del Remove   Space On/Off", "", ""
    };
    char k[KEY_NAME];
    Rect r;
    int cols = s_.cols(), y = s_.rows() - 1, x = 1;
    r.set(0, y, cols, 1);
    s_.fill(r, ' ', A_BAR);
    Window *w = current();
    const char *t = message_;
    if (menu_ >= 0) {
        int c = item_ >= 0 ? menus[menu_].items[item_] : 0;
        t = command(c).help;
    } else if (!t && w && (w != helpWin_ || !note_[0])) {
        t = w->hint();
    }
    if (!t && note_[0])
        t = note_;
    if (!t && editing() && docList_[doc_]->pending())
        t = "Ctrl+Q ...   S D Line   E X Window   R C File   Y Delete   "
            "F Find   A Change";
    if (t) {
        s_.text(x, y, A_BAR, t, cols - 24);
    } else {
        const char *l = inPanel_ && panel_ == P_BOTTOM &&
                        (listOf(P_BOTTOM) || tab_ == T_WATCHES)
                      ? listWords[tab_] : "";
        x = s_.text(x, y, A_BAR, l[0] ? l : "Alt Menus", cols - 24) + 3;
        for (int i = 0; i < 3; ++i)
            if (enabled(hints[i]) && keys.key(hints[i])) {
                keyName(keys.key(hints[i]), k);
                if (x + (int)(strlen(k) + strlen(words[i])) > cols - 24)
                    break;
                x = s_.text(x, y, A_BAR, k);
                x = s_.text(x + 1, y, A_BAR, words[i]) + 3;
            }
    }
    int l = script.on() ? script.locks : d_->locks();
    s_.text(cols - 22, y, A_BAR, l & Display::NUM ? "NUM" : "   ");
    s_.text(cols - 17, y, A_BAR, l & Display::CAPS ? "CAPS" : "    ");
    if (docs_) {
        const Editor *e = docList_[doc_];
        char pos[24];
        sprintf(pos, "%d:%d", e->cur.line + 1, e->column());
        s_.text(cols - 2 - (int)strlen(pos), y, A_BAR, pos);
    }
}

void App::draw()
{
    int i;
    s_.noCaret();
    place();
    drawBar();
    for (i = 1; i < P_COUNT; ++i)
        if (panelShown(i))
            drawPanel(i);
    for (i = 0; i < windows_; ++i)
        drawWindow(win_[i], win_[i] == current());
    if (menu_ >= 0)
        drawMenu();
    drawStatus();
}

} // namespace b16
