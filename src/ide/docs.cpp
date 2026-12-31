/*
 * IDE16 - the open files: File, Edit and Search menus.
 */
#include "../common/platform.h"
#include "app.h"
#include "theme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

static const char basicFiles[] = "*.BAS;*.BI;*.CLS;*.INC";
static const char openFiles[] = "*.BAS;*.BI;*.CLS;*.INC;*.PRJ;*.MAK";

/* ------------------------------------------------------------------ */

/* File, Open and Save As */
class FileDialog : public Dialog {
public:
    FileDialog(App &a, const char *title, const char *dir, const char *name,
               const char *pattern = basicFiles, const char *ext = ".BAS");
    virtual void act(int i, bool twice);
    virtual bool key(Key k);
    virtual void draw(Screen &s, bool active);
    char path[PATH_SIZE], dir[PATH_SIZE];
private:
    void enter(const char *sub);
    void refresh();
    void accept();
    App &a_;
    const char *ext_;                   /* of a name without one */
    char name_[PATH_SIZE], pattern_[80];
    Names files_, dirs_;
    int in_, fileList_, dirList_;
};

FileDialog::FileDialog(App &a, const char *title, const char *d,
                       const char *name, const char *pattern, const char *ext)
    : Dialog(title, 62, 21), a_(a), ext_(ext)
{
    strcpy(dir, d);
    strcpy(pattern_, pattern);
    strcpy(name_, name[0] ? name : pattern_);
    in_ = input(13, 1, 44, "File &Name:", name_, sizeof name_);
    label(2, 5, "&Files");
    fileList_ = list(2, 6, 30, 10, &files_);
    label(36, 5, "&Directories");
    dirList_ = list(36, 6, 20, 10, &dirs_);
    button(18, 17, "OK", 1);
    button(32, 17, "Cancel", 0);
    refresh();
}

void FileDialog::refresh()
{
    files_.read(dir, pattern_, false, false);
    dirs_.read(dir, "", true, !a_.script.on());
    at(fileList_).list.sel = at(fileList_).list.top = 0;
    at(dirList_).list.sel = at(dirList_).list.top = 0;
}

void FileDialog::draw(Screen &s, bool active)
{
    char d[PATH_SIZE];
    a_.shownPath(dir, d);
    int len = strlen(d), w = r.w - 6;
    s.text(r.x + 3, r.y + 4, A_WINDOW, len > w ? d + len - w : d);
    Dialog::draw(s, active);
}

void FileDialog::enter(const char *sub)
{
    char to[PATH_SIZE], n[8];
    if (sub[0] == '[' && sub[1] == '-') {
        sprintf(n, "%c:", sub[2]);
        sub = n;
    }
    if (!fullPath(dir, sub, to) || !isDirectory(to)) {
        a_.ask("Directory", "This directory cannot be read", "&OK");
        return;
    }
    strcpy(dir, to);
    refresh();
    strcpy(name_, pattern_);
    setFocus(focus());
}

/* The name, whatever it is: a pattern, a directory, a file */
void FileDialog::accept()
{
    char *n = name_;
    while (*n == ' ')
        ++n;
    if (n[0] == '[' || !n[0]) {
        if (n[0])
            enter(n);
        return;
    }
    if (strpbrk(n, "*?")) {
        if (strlen(n) < sizeof pattern_) {
            strcpy(pattern_, n);
            refresh();
            setFocus(in_);
        }
        return;
    }
    if (!fullPath(dir, n, path)) {
        a_.ask(title, "This name is too long", "&OK");
        return;
    }
    if (isDirectory(path)) {
        enter(n);
        setFocus(in_);
        return;
    }
    if (!strchr(fileName(path), '.') && !fileExists(path) &&
        strlen(path) + 5 < PATH_SIZE)
        strcat(path, ext_);
    close(1);
}

void FileDialog::act(int i, bool twice)
{
    Control &c = at(i);
    if (c.type == CT_LIST) {
        Names &n = i == fileList_ ? files_ : dirs_;
        if (!n.count())
            return;
        strcpy(name_, n.at(c.list.sel));
        if (twice && i == dirList_)
            enter(name_);
        else if (twice)
            accept();
        at(in_).pos = strlen(name_);
    } else if (c.type == CT_BUTTON && c.value) {
        accept();
    } else {
        Dialog::act(i, twice);
    }
}

bool FileDialog::key(Key k)
{
    int f = focus();
    if (k == KEY_ENTER && (f == fileList_ || f == dirList_)) {
        act(f, true);                   /* the line, even just reached */
        return true;
    }
    if (k == KEY_ENTER && f == in_) {
        accept();
        return true;
    }
    return Dialog::key(k);
}

/* ------------------------------------------------------------------ */

/* The tests must not depend on where they run */
void App::shownPath(const char *path, char *out) const
{
    size_t n = strlen(start_);
    if (script.on() && strncmp(path, start_, n) == 0) {
        sprintf(out, ".%s", path + n);
        for (; *out; ++out)
            if (*out == '\\')
                *out = '/';
    } else {
        strcpy(out, path);
    }
}

bool App::askFile(const char *title, const char *name, const char *pattern,
                  const char *ext, char *path)
{
    FileDialog d(*this, title, dir_, name, pattern, ext);
    d.center(s_.cols(), s_.rows());
    if (!exec(d))
        return false;
    strcpy(dir_, d.dir);
    strcpy(path, d.path);
    return true;
}

bool App::editing() const
{
    return docs_ && inPanel_ && panel_ == P_EDIT;
}

void App::openAt(int i)
{
    doc_ = i;
    focusPanel(P_EDIT);
}

/* A new tab; 0: no room (the reason was shown) */
Editor *App::newDoc()
{
    Editor *e = 0;
    if (docs_ < DOCS)
        e = new Editor;
    if (!e) {
        ask("Open", docs_ == DOCS ? "Too many files are open"
                                  : "Out of memory", "&OK");
        return 0;
    }
    docList_[docs_] = e;
    openAt(docs_++);
    return e;
}

void App::dropDoc(int i)
{
    char key[PATH_SIZE];
    if (!docList_[i]->path[0]) {
        fileKey(*docList_[i], key);
        unmarked(key);
    }
    if (outlined_ == docList_[i])
        outlined_ = 0;
    delete docList_[i];
    memmove(docList_ + i, docList_ + i + 1,
            (docs_ - i - 1) * sizeof docList_[0]);
    --docs_;
    if (doc_ > i || doc_ == docs_)
        --doc_;
    if (doc_ < 0)
        doc_ = 0;
}

/* path: a full one. False: not open (the reason was shown) */
bool App::openFile(const char *path)
{
    char line[80];
    const char *n = fileName(path);
    int i, l = 0;
    if ((int)strlen(n) > 30)
        l = strlen(n) - 30;
    for (i = 0; i < docs_; ++i)
        if (docList_[i]->path[0] &&
#ifdef B16_HOST_UNIX
            strcmp(docList_[i]->path, path) == 0) {
#else
            stricmp_a(docList_[i]->path, path) == 0) {
#endif
            openAt(i);
            return true;
        }
    if (!fileExists(path)) {
        sprintf(line, "%s does not exist. Create it?", n + l);
        if (ask("Open", line, "&Yes|&No") != 1)
            return false;
    }
    /* an empty file that was never written leaves its place */
    if (docs_ == 1 && !docList_[0]->path[0] && !docList_[0]->text.modified())
        dropDoc(0);
    Editor *e = newDoc();
    if (!e)
        return false;
    strcpy(e->path, path);
    if (fileExists(path)) {
        const char *err = readFile(e->text, path);
        if (err) {
            dropDoc(docs_ - 1);
            ask(n + l, err, "&OK");
            return false;
        }
        e->mark = fileMark(path);
    }
    return true;
}

bool App::saveDoc(int i, bool as)
{
    Editor *e = docList_[i];
    char path[PATH_SIZE], line[80];
    doc_ = i;
    settle(i, true);
    strcpy(path, e->path);
    if (as || !path[0]) {
        FileDialog d(*this, "Save As", dir_, e->name());
        d.center(s_.cols(), s_.rows());
        if (!exec(d))
            return false;
        strcpy(dir_, d.dir);
        strcpy(path, d.path);
        for (int k = 0; k < docs_; ++k)
            if (k != i && strcmp(docList_[k]->path, path) == 0) {
                ask("Save As", "This file is open: close it first", "&OK");
                return false;
            }
        if (strcmp(path, e->path) != 0 && fileExists(path)) {
            sprintf(line, "%.30s exists already. Replace it?",
                    fileName(path));
            if (ask("Save As", line, "&Yes|&No") != 1)
                return false;
        }
    } else if (fileExists(path) && !(fileMark(path) == e->mark)) {
        sprintf(line, "%.30s has changed on the disk. Replace it?",
                e->name());
        if (ask("Save", line, "&Yes|&No") != 1)
            return false;
    }
    const char *err = writeFile(e->text, path);
    if (err) {
        ask("Save", err, "&OK");
        return false;
    }
    char was[PATH_SIZE];
    fileKey(*e, was);
    strcpy(e->path, path);
    renamed(was, path);
    e->mark = fileMark(path);
    e->text.saved();
    return true;
}

/* False: it stays */
bool App::closeDoc(int i)
{
    if (docList_[i]->text.modified()) {
        char line[80];
        openAt(i);
        sprintf(line, "Save the changes of %.30s?", docList_[i]->name());
        int r = ask("Close", line, "&Yes|&No|Cancel");
        if (r == 0 || r == 3 || (r == 1 && !saveDoc(i, false)))
            return false;
        if (r == 2)
            docList_[i]->giveUp();      /* the breakpoints go back too */
    }
    dropDoc(i);
    return true;
}

/* Every file that has changed is saved, or given up */
bool App::leave(const char *title)
{
    for (int i = 0; i < docs_; ++i) {
        if (!docList_[i]->text.modified())
            continue;
        char line[80];
        openAt(i);
        sprintf(line, "Save the changes of %.30s?", docList_[i]->name());
        int r = ask(title, line, "&Yes|&No|Cancel");
        if (r == 0 || r == 3 || (r == 1 && !saveDoc(i, false)))
            return false;
    }
    return true;
}

/* ------------------------------------------------------------------ */

enum { FD_FIND = 1, FD_VERIFY, FD_ALL };

/* What was looked for last stays in the fields */
int App::finderDialog(bool change)
{
    Editor *e = docList_[doc_];
    Pos a, b;
    e->range(a, b);
    int n = b.col - a.col;
    if (e->selected() && a.line == b.line && n < (int)sizeof finder_.what) {
        memcpy(finder_.what, e->text.line(a.line) + a.col, n);
        finder_.what[n] = '\0';
    }
    Dialog d(change ? "Change" : "Find", 60, change ? 11 : 9);
    int y = 1;
    d.input(15, y, 40, "Find &What:", finder_.what, sizeof finder_.what);
    if (change)
        d.input(15, y += 2, 40, "Change &To:", finder_.other,
                sizeof finder_.other);
    y += 2;
    int m = d.check(4, y, "&Match Upper/Lowercase", finder_.matchCase);
    int w = d.check(34, y, "Whole Wor&d", finder_.whole);
    y += 2;
    if (change) {
        d.button(3, y, "&Find and Verify", FD_VERIFY);
        d.button(27, y, "Change &All", FD_ALL);
        d.button(45, y, "Cancel", 0);
    } else {
        d.button(18, y, "OK", FD_FIND);
        d.button(32, y, "Cancel", 0);
    }
    d.center(s_.cols(), s_.rows());
    int r = exec(d);
    if (r) {
        finder_.matchCase = d.at(m).value != 0;
        finder_.whole = d.at(w).value != 0;
    }
    return finder_.what[0] ? r : 0;
}

void App::findNext()
{
    Editor *e = docList_[doc_];
    Pos a, b;
    if (!e->find(finder_, e->cur, true, a, b))
        ask("Find", "Match not found", "&OK");
    else
        e->select(a, b);
}

void App::change()
{
    Editor *e = docList_[doc_];
    char line[60];
    int n = 0;
    Pos a, b, from = e->cur, first;
    int what = finderDialog(true);
    if (!what)
        return;
    if (what == FD_ALL) {
        n = e->changeAll(finder_);
    } else {
        /* from the cursor, round to it */
        bool round = false, any = false;
        if (e->selected())
            e->range(from, b);
        first = from;
        for (;;) {
            if (!e->find(finder_, from, false, a, b)) {
                if (round)
                    break;
                round = true;
                from.set(0, 0);
                continue;
            }
            if (round && !(a < first))
                break;
            any = true;
            e->select(a, b);
            int r = ask("Change", "Change this one?", "&Change|&Skip|Cancel",
                        true);
            if (r == 0 || r == 3)
                break;
            from = b;
            if (r == 1) {
                e->insert(finder_.other, strlen(finder_.other));
                if (e->full)
                    break;
                from = e->cur;
                ++n;
                /* what is before "first" on its line has moved */
                if (round && a.line == first.line)
                    first.col += from.col - b.col;
            }
        }
        if (!any) {
            ask("Change", "Match not found", "&OK");
            return;
        }
    }
    if (what == FD_ALL && !n)
        strcpy(line, "Match not found");
    else
        sprintf(line, "%d change%s made", n, n == 1 ? "" : "s");
    ask("Change", line, "&OK");
}

void App::goToLine()
{
    static char n[12];
    Editor *e = docList_[doc_];
    Dialog d("Go to Line", 36, 7);
    d.input(15, 1, 12, "&Line:", n, sizeof n);
    d.button(6, 3, "OK", 1);
    d.button(18, 3, "Cancel", 0);
    d.center(s_.cols(), s_.rows());
    if (exec(d) && atoi(n) > 0)
        e->go(atoi(n) - 1);
}

/* ------------------------------------------------------------------ */

bool App::clip()
{
    Editor *e = docList_[doc_];
    Pos a, b;
    int n;
    e->range(a, b);
    char *t = e->text.copy(a, b, n);
    if (!t) {
        e->full = true;
        return false;
    }
    free(clip_);
    clip_ = t;
    clipSize_ = n;
    return true;
}

bool App::docEnabled(int c) const
{
    const Editor *e = docs_ ? docList_[doc_] : 0;
    switch (c) {
    case C_NEW: case C_OPEN: return true;
    case C_CLOSE: case C_SAVEAS: return e != 0;
    case C_SAVE: return e != 0;
    case C_SAVEALL:
        for (int i = 0; i < docs_; ++i)
            if (docList_[i]->text.modified())
                return true;
        return false;
    }
    /* the others are about the text: it must have the focus */
    if (!editing())
        return false;
    switch (c) {
    case C_UNDO: return e->text.canUndo();
    case C_REDO: return e->text.canRedo();
    case C_CUT: case C_COPY: case C_CLEAR: return e->selected();
    case C_PASTE: return clip_ != 0;
    case C_FINDSEL: {
        Pos a, b;
        e->range(a, b);
        return e->selected() && a.line == b.line;
    }
    case C_AGAIN: return finder_.what[0] != '\0';
    }
    return true;
}

void App::docCommand(int c)
{
    Editor *e = docs_ ? docList_[doc_] : 0;
    Pos a, b;
    int n;
    switch (c) {
    case C_NEW:
        newDoc();
        break;
    case C_OPEN: {
        char path[PATH_SIZE];
        if (!askFile("Open", "", openFiles, ".BAS", path))
            break;
        if (isProjectName(path) && fileExists(path))
            openProject(path);
        else
            openFile(path);
        break;
    }
    case C_CLOSE: closeDoc(doc_); break;
    case C_SAVE: saveDoc(doc_, false); break;
    case C_SAVEAS: saveDoc(doc_, true); break;
    case C_SAVEALL:
        n = doc_;
        for (int i = 0; i < docs_; ++i)
            if (docList_[i]->text.modified() && !saveDoc(i, false))
                return;
        doc_ = n;
        break;
    case C_UNDO: e->undo(false); break;
    case C_REDO: e->undo(true); break;
    case C_CUT:
        if (clip())
            e->insert("", 0);
        break;
    case C_COPY: clip(); break;
    case C_PASTE: e->insert(clip_, clipSize_); break;
    case C_CLEAR: e->insert("", 0); break;
    case C_SELALL: e->selectAll(); break;
    case C_FIND:
        if (finderDialog(false))
            findNext();
        break;
    case C_FINDSEL:
        e->range(a, b);
        n = b.col - a.col;
        if (n < (int)sizeof finder_.what) {
            memcpy(finder_.what, e->text.line(a.line) + a.col, n);
            finder_.what[n] = '\0';
            findNext();
        }
        break;
    case C_AGAIN: findNext(); break;
    case C_CHANGE: change(); break;
    case C_GOTO: goToLine(); break;
    }
    checkFull();
}

/* A change that could not be made: nothing was lost */
void App::checkFull()
{
    if (docs_ && docList_[doc_]->full) {
        docList_[doc_]->full = false;
        ask("Edit", "Out of memory: this change was not made", "&OK");
    }
}

} // namespace b16
