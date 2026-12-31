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

/* What the margin and the color of a line show */
enum {
    MK_BREAK = 1, MK_OFF = 2,           /* a breakpoint; not active */
    MK_STOP = 4,                        /* the program is stopped there */
    MK_CALL = 8,                        /* ... in a procedure called there */
    MK_HERE = 16                        /* the whole line */
};
struct LineMark {
    int line, kinds;
    int col;                            /* MK_HERE: from this byte on */
};

class Editor;

/* Told when the lines of a file move */
class EditorWatcher {
public:
    virtual ~EditorWatcher() {}
    virtual void moved(Editor &e, const LineMove &m) = 0;
};

class Editor : private LineWatcher {
public:
    Editor();
    static EditorWatcher *watcher;
    Text text;
    char path[PATH_SIZE];               /* "": never saved */
    FileMark mark;                      /* the file when it was read */
    Pos cur;

    /* The file name alone */
    const char *name() const;

    /* r: inside the frame */
    void draw(Screen &s, const Rect &r, bool active, bool numbers,
              const LineMark *marks = 0, int count = 0);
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
    /* Lines typed in since they were left, without the current one unless
       all; false: none. They are forgotten */
    bool left(bool all, int &a, int &b);
    bool typing() const { return typedA_ >= 0; }
    /* A line in order; the cursor stays on its word */
    void tidy(int line, const char *s, int n);
    /* The expression at the cursor, or the selection: "A(I).NAME$". False:
       none, or too long */
    bool expression(char *buf, int size) const;
    /* Takes back all that is not in the file */
    void giveUp();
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
    static int step;                    /* of the Tab key */

private:
    virtual void moved(const LineMove &m)
    {
        if (watcher)
            watcher->moved(*this, m);
    }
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
    int typedA_, typedB_;               /* lines typed in; -1 */
    int want_;                          /* the column up and down */
    int rows_, cols_;
    bool follow_;                       /* the cursor must be seen */
    bool ctrlQ_;
};

} // namespace b16

#endif
