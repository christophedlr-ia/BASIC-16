/*
 * IDE16 - what knows that a text is a BASIC source: lines put in order and
 * checked, list of procedures and classes, new procedures.
 */
#include "../bc16/keywords.h"
#include "../common/path.h"
#include "../common/platform.h"
#include "app.h"
#include "format.h"
#include "theme.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

static bool basicName(const char *name)
{
    static const char *const exts[] = { ".BAS", ".BI", ".CLS", ".INC" };
    const char *e = findExt(name);
    for (int i = 0; e && i < 4; ++i)
        if (stricmp_a(e, exts[i]) == 0)
            return true;
    return false;
}

bool App::basic(const Editor &e) const
{
    return basicName(e.name());
}

/* The lines typed in that the cursor has left (all: also the one where it
   is) are put in order, and the first error is said */
void App::settle(int doc, bool all)
{
    Editor *e = docList_[doc];
    int a, b, n, at, col;
    char out[LINE_ROOM], line[120];
    const char *err = 0;
    if (!e->left(all, a, b) || !basic(*e))
        return;
    e->text.beginGroup();
    for (int i = a; i <= b; ++i) {
        if (format_ && formatLine(e->text, i, out, n))
            e->tidy(i, out, n);
        if (check_ && !err && (err = checkLine(e->text, i, at, col)) != 0)
            sprintf(line, "Line %d, column %d: %.80s", at + 1, col + 1, err);
    }
    e->text.endGroup();
    if (err)
        note(line);
}

void App::formatLines()
{
    Editor *e = docList_[doc_];
    char out[LINE_ROOM], line[60];
    Pos a, b;
    int n, changed = 0;
    e->range(a, b);
    if (!e->selected()) {
        a.set(0, 0);
        b = e->text.end();
    } else if (b.line > a.line && !b.col) {
        --b.line;
    }
    e->text.beginGroup();
    for (int i = a.line; i <= b.line && !e->full; ++i)
        if (formatLine(e->text, i, out, n)) {
            e->tidy(i, out, n);
            ++changed;
        }
    e->text.endGroup();
    sprintf(line, "%d line%s changed", changed, changed == 1 ? "" : "s");
    note(line);
}

/* ------------------------------------------------------------------ */

/* In a long file it waits until the line is left */
const Outline &App::outline()
{
    const Editor *e = docList_[doc_];
    if (outlined_ != e || (version_ != e->text.version() &&
                           (e->text.count() < 2000 || !e->typing()))) {
        if (basic(*e))
            outline_.scan(e->text);
        else
            outline_.clear();
        outlined_ = e;
        version_ = e->text.version();
        outlineList_.select(outlineList_.sel);
    }
    return outline_;
}

/* The procedures and classes of the open files and of the project */
class ProcItems : public Items {
public:
    ProcItems() : at(0), n(0), room(0) {}
    virtual ~ProcItems() { free(at); }
    struct Proc {
        int file, line;                 /* line -1: the name of the file */
        char text[60];
    };
    Proc *at;
    int n, room;
    bool add(int file, int line, const char *text);
    void add(int file, const char *name, const Text &t);
    virtual int count() { return n; }
    virtual void item(int i, char *buf, int) { strcpy(buf, at[i].text); }
};

bool ProcItems::add(int file, int line, const char *text)
{
    if (n == room) {
        Proc *p = (Proc *)realloc(at, (room * 2 + 64) * sizeof(Proc));
        if (!p)
            return false;
        at = p;
        room = room * 2 + 64;
    }
    at[n].file = file;
    at[n].line = line;
    sprintf(at[n++].text, "%.59s", text);
    return true;
}

void ProcItems::add(int file, const char *name, const Text &t)
{
    Outline o;
    char line[80];
    o.scan(t);
    add(file, -1, name);
    for (int i = 0; i < o.count(); ++i) {
        const OutlineItem &p = o.at(i);
        if (p.kind > OL_CLASS)
            continue;
        sprintf(line, "  %s%-*s %s", p.depth ? "  " : "", p.depth ? 28 : 30,
                p.name, Outline::kindName(p.kind));
        add(file, p.line, line);
    }
}

void App::outlineList()
{
    ProcItems items;
    char path[PATH_SIZE];
    int i, now = 0;
    /* files: the open ones, then those of the project */
    for (i = 0; i < docs_; ++i) {
        if (!basic(*docList_[i]))
            continue;
        int first = items.n;
        items.add(i, docList_[i]->name(), docList_[i]->text);
        for (int k = first; i == doc_ && k < items.n; ++k)
            if (items.at[k].line <= docList_[i]->cur.line)
                now = k;
    }
    for (i = 0; hasPrj_ && i < prj_.count(); ++i) {
        const char *name = prj_.at(i).name;
        bool open = false;
        if (!basicName(name) || !fullPath(prjDir_, name, path))
            continue;
        for (int k = 0; k < docs_; ++k)
#ifdef B16_HOST_UNIX
            open = open || strcmp(docList_[k]->path, path) == 0;
#else
            open = open || stricmp_a(docList_[k]->path, path) == 0;
#endif
        Text *t = open ? 0 : new Text;
        if (t && fileExists(path) && !readFile(*t, path))
            items.add(DOCS + i, name, *t);
        delete t;
    }
    if (!items.n) {
        note("There is no source file");
        return;
    }
    int h = items.n + 2;
    if (h > s_.rows() - 4)
        h = s_.rows() - 4;
    ListWindow w("SUBs and Classes", &items, 56, h < 8 ? 8 : h);
    w.center(s_.cols(), s_.rows());
    w.list.select(now);
    if ((i = exec(w) - 1) < 0)
        return;
    int file = items.at[i].file, line = items.at[i].line;
    if (file < DOCS)
        openAt(file);
    else if (!fullPath(prjDir_, prj_.at(file - DOCS).name, path) ||
             !openFile(path))
        return;
    if (line >= 0)
        docList_[doc_]->go(line);
}

/* At the end of the file, or of the class where the cursor is */
void App::newProcedure(bool function)
{
    static char name[44];
    char text[200], in[12];
    const char *what = function ? "FUNCTION" : "SUB";
    Editor *e = docList_[doc_];
    int i;
    settle(doc_, true);
    name[0] = '\0';
    outlined_ = 0;
    int cls = outline().classOf(e->cur.line);
    for (;;) {
        sprintf(text, "New %s%s%.40s", what, cls < 0 ? "" : " in ",
                cls < 0 ? "" : outline_.at(cls).name);
        Dialog d(text, 56, 7);
        d.input(10, 1, 41, "&Name:", name, sizeof name);
        d.button(14, 3, "OK", 1);
        d.button(28, 3, "Cancel", 0);
        d.center(s_.cols(), s_.rows());
        if (!exec(d))
            return;
        for (i = 0; isalnum((U8)name[i]) || (i && name[i] == '.'); ++i)
            ;
        if (function && i && name[i] && strchr("%&!#@$", name[i]))
            ++i;
        const char *err = 0;
        if (!isalpha((U8)name[0]) || name[i] || i > 41 ||
            findKeyword(name, i) != KW_NONE)
            err = "This cannot be the name of a procedure";
        else if (cls < 0 && outline_.find(name) >= 0)
            err = "This name is already in the file";
        if (!err)
            break;
        ask(d.title, err, "&OK");
    }
    Pos p;
    in[0] = '\0';
    if (cls >= 0 && outline_.at(cls).last > outline_.at(cls).line) {
        p.set(outline_.at(cls).last, 0);
        sprintf(in, "%*s", Editor::step, "");
        sprintf(text, "\n%s%s %s ()\n%s%s\n%sEND %s\n", in, what, name, in, in,
                in, what);
    } else {
        p = e->text.end();
        sprintf(text, "%s\n%s %s ()\n%*s\nEND %s\n", p.col ? "\n" : "", what,
                name, Editor::step, "", what);
    }
    e->select(p, p);
    e->insert(text, strlen(text));
    if (e->full)
        return;
    /* in the empty line; what follows the text was moved down */
    p.set(e->cur.line - 2, e->text.length(e->cur.line - 2));
    e->go(p.line);
    e->select(p, p);
    focusPanel(P_EDIT);
}

void App::sourceCommand(int c)
{
    switch (c) {
    case C_SUBS: outlineList(); break;
    case C_NEWSUB: case C_NEWFN: newProcedure(c == C_NEWFN); break;
    case C_FORMAT: formatLines(); break;
    }
    checkFull();
}

/* ------------------------------------------------------------------ */
/* Their options, and the colors */

void App::editorDialog()
{
    Dialog d("Editor", 58, 13);
    int f = d.check(3, 1, "&Capitals and blanks in the lines that are left",
                    format_);
    int k = d.check(3, 3, "Check the &syntax of the lines that are left",
                    check_);
    d.label(3, 5, "Tab key:");
    int t = d.radio(13, 5, "&2 columns|&4 columns|&8 columns",
                    Editor::step == 2 ? 0 : Editor::step == 4 ? 1 : 2);
    d.button(15, 9, "OK", 1);
    d.button(29, 9, "Cancel", 0);
    d.center(s_.cols(), s_.rows());
    if (!exec(d))
        return;
    format_ = d.at(f).value != 0;
    check_ = d.at(k).value != 0;
    Editor::step = 2 << d.at(t).value;
}

/* "line numbers" */
class TintItems : public Items {
public:
    virtual int count() { return TINTS; }
    virtual void item(int i, char *buf, int)
    {
        strcpy(buf, tintDefs[i].name);
        buf[0] = (char)toupper((U8)buf[0]);
    }
};

enum { CD_DEFAULT = 2, CD_ALL };

/* What is chosen is seen at once, on the whole screen */
class ColorDialog : public Dialog {
public:
    ColorDialog();
    virtual void act(int i, bool twice);
private:
    void show();
    TintItems items_;
    int list_, fore_, back_;
};

ColorDialog::ColorDialog() : Dialog("Colors", 64, 19)
{
    list_ = list(1, 1, 24, 14, &items_);
    label(28, 1, "Co&lor:");
    fore_ = colors(28, 2);
    label(28, 7, "&Background:");
    back_ = colors(28, 8);
    button(28, 13, "&Default", CD_DEFAULT);
    button(41, 13, "&All Default", CD_ALL);
    button(20, 16, "OK", 1);
    button(34, 16, "Cancel", 0);
    show();
}

void ColorDialog::show()
{
    int i = at(list_).list.sel;
    at(fore_).value = tints[i] & 15;
    at(back_).value = tints[i] >> 4;
    at(back_).off = !tintDefs[i].back;
}

void ColorDialog::act(int i, bool twice)
{
    int t = at(list_).list.sel;
    U8 was = tints[t];
    if (i == fore_ || i == back_) {
        tints[t] = (U8)(tintDefs[t].back
                            ? at(back_).value << 4 | at(fore_).value
                            : at(fore_).value);
    } else if (at(i).type == CT_BUTTON && at(i).value == CD_DEFAULT) {
        tints[t] = tintDefs[t].first;
    } else if (at(i).type == CT_BUTTON && at(i).value == CD_ALL) {
        resetTints();
    } else if (at(i).type == CT_BUTTON) {
        Dialog::act(i, twice);
        return;
    }
    if (!applyTints()) {                /* a text would not be seen */
        tints[t] = was;
        applyTints();
    }
    show();
}

void App::colorDialog()
{
    U8 was[TINTS];
    memcpy(was, tints, sizeof was);
    ColorDialog d;
    d.center(s_.cols(), s_.rows());
    if (!exec(d)) {
        memcpy(tints, was, sizeof was);
        applyTints();
    }
}

} // namespace b16
