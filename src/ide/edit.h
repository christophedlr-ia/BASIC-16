/*
 * IDE16 - one open file: its text, the cursor, the selection.
 */
#ifndef B16_IDE_EDIT_H
#define B16_IDE_EDIT_H

#include "disk.h"
#include "screen.h"
#include "text.h"

namespace b16 {

/* What is looked for: within a line */
struct Finder {
    char what[80], other[80];
    bool matchCase, whole;
};

class Editor {
public:
    Editor();
    Text text;
    char path[PATH_SIZE];               /* "": never saved */
    FileMark mark;                      /* the file when it was read */
    Pos cur;

    /* The file name alone */
    const char *name() const;

    /* r: inside the frame */
    void draw(Screen &s, const Rect &r, bool active, bool numbers);
    /* True: it was for the text. k: not a command of the menus */
    bool key(Key k);
    /* It waits for the second key of Ctrl+Q */
    bool pending() const { return ctrlQ_; }
    /* EV_DOWN in the text, then EV_MOVE */
    void mouse(const Event &e, const Rect &r, bool numbers);
    void scroll(int lines);
    void scrollBar(int at);             /* a click on this line of the bar */
    int column() const { return visual(cur.line, cur.col) + 1; }

    bool selected() const { return !(anchor_ == cur); }
    void range(Pos &a, Pos &b) const;
    void select(Pos a, Pos b);
    void selectAll();
    void go(int line);                  /* from 0 */
    /* Instead of the selection, if there is one */
    void insert(const char *s, int n);
    void undo(bool again);

    /* From "from" on, going round if wrap. False: not there */
    bool find(const Finder &f, Pos from, bool wrap, Pos &a, Pos &b) const;
    /* All of them; how many */
    int changeAll(const Finder &f);

    bool full;                          /* no memory: something was not done */
    int wanted;                         /* a command (Ctrl+Q, F) */
    static bool over;                   /* overtype */

private:
    int visual(int line, int col) const;
    int colAt(int line, int v) const;
    int gutter(bool numbers) const;
    void put(Pos a, Pos b, const char *s, int n, bool typed);
    void move(Pos p, bool extend, bool keep = false);
    void vertical(int lines, bool extend);
    Pos wordLeft() const;
    Pos wordRight() const;
    void indent(bool more);
    void newLine();

    Pos anchor_;
    int top_, left_;
    int want_;                          /* the column up and down */
    int rows_, cols_;
    bool follow_;                       /* the cursor must be seen */
    bool ctrlQ_;
};

} // namespace b16

#endif
