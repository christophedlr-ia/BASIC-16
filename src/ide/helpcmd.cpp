/*
 * IDE16 - the commands of the Help menu about the pages of IDE16.HLP.
 */
#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

/* The file is beside the program, and read once */
bool App::readHelp()
{
    char path[PATH_SIZE];
    if (help_.pages())
        return true;
    if (!fullPath(tools_[0] ? tools_ : start_, "IDE16.HLP", path))
        return false;
    FILE *f = fopen(path, "rb");
    bool ok = f && help_.load(f);
    if (f)
        fclose(f);
    if (!ok)
        ask("Help", f ? "IDE16.HLP cannot be used"
                      : "IDE16.HLP is not beside IDE16", "&OK");
    return ok;
}

void App::showHelp(int page, const char *text)
{
    if (!helpWin_) {
        int h = s_.rows() - 6;
        HelpWindow *w = new HelpWindow(help_, &helpWin_, h > 34 ? 34 : h);
        if (!w)
            return;
        w->go(page, text);
        w->center(s_.cols(), s_.rows());
        show(w);
        return;
    }
    helpWin_->go(page, text);
    for (int i = 0; i < windows_; ++i)
        if (win_[i] == helpWin_)
            raise(i);
}

/* A name to type, that the list follows */
class IndexDialog : public Dialog {
public:
    IndexDialog(Help &h, const char *name);
    virtual bool key(Key k);
    int chosen() { return at(list_).list.sel; }
private:
    Help &help_;
    char name_[40];
    int input_, list_;
};

IndexDialog::IndexDialog(Help &h, const char *name) :
    Dialog("Index", 46, 24), help_(h)
{
    sprintf(name_, "%.39s", name);
    input_ = input(9, 1, 32, "&Name:", name_, sizeof name_);
    list_ = list(2, 3, 39, 15, &h);
    button(9, 20, "OK", 1);
    button(23, 20, "Cancel", 0);
    at(list_).list.select(h.nearest(name_));
}

bool IndexDialog::key(Key k)
{
    char was[40];
    if (focus() == input_ && (k == KEY_UP || k == KEY_DOWN || k == KEY_PGUP ||
                              k == KEY_PGDN))
        return at(list_).list.key(k);
    strcpy(was, name_);
    bool taken = Dialog::key(k);
    if (strcmp(was, name_) != 0)
        at(list_).list.select(help_.nearest(name_));
    return taken;
}

void App::helpIndex(const char *name)
{
    IndexDialog d(help_, name);
    d.center(s_.cols(), s_.rows());
    if (exec(d))
        showHelp(help_.pageOf(d.chosen()));
}

/* About the word at the cursor, the message, or what has the focus */
void App::helpTopic()
{
    static const char *const names[] = { "Projects", "Structure" };
    char word[48];
    const char *name = "Contents", *text = 0;
    Message m;
    word[0] = '\0';
    if (current()) {
        name = current() == helpWin_ ? "Help" : "Contents";
    } else if (panel_ == P_EDIT && docs_) {
        const Editor *e = docList_[doc_];
        int p = help_.find(e->text.line(e->cur.line),
                           e->text.length(e->cur.line), e->cur.col, word,
                           sizeof word);
        if (p >= 0) {
            showHelp(p);
            return;
        }
        if (word[0]) {
            helpIndex(word);
            return;
        }
    } else if (panel_ == P_PROJECT || panel_ == P_STRUCT) {
        name = names[panel_ == P_STRUCT];
    } else if (panel_ == P_BOTTOM) {
        name = tab_ == T_BUILD ? "Building" : "Debugging";
        if (tab_ == T_ERRORS) {
            name = "Compiler errors";
            if (errors_.get(errorList_.sel, m))
                text = m.text;
        }
    }
    int p = help_.find(name, strlen(name));
    if (p >= 0)
        showHelp(p, text);
}

void App::helpCommand(int c)
{
    if (!readHelp())
        return;
    if (c == C_TOPIC)
        helpTopic();
    else if (c == C_INDEX)
        helpIndex("");
    else
        showHelp(help_.find("Contents", 8));
}

/* The programs of the page, for the editor */
void App::copyHelp()
{
    int n;
    char *t = helpWin_->programs(n);
    if (!t) {
        note("There is no example in this page");
        return;
    }
    free(clip_);
    clip_ = t;
    clipSize_ = n;
    note("The examples are copied: Shift+Ins puts them in a file");
}

} // namespace b16
