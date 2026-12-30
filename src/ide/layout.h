/*
 * IDE16 - where the panels are: a tree of areas, written as a text in the
 * options:
 *
 *   V-12(H26(V14(1,2),3),4)
 *
 * V: one above the other, H: side by side; the number is the size of the
 * first one, or, with -, of the second one. A leaf is the number of a panel,
 * with ! when it is hidden.
 */
#ifndef B16_IDE_LAYOUT_H
#define B16_IDE_LAYOUT_H

#include "screen.h"

namespace b16 {

enum PanelId { P_NONE, P_PROJECT, P_STRUCT, P_EDIT, P_BOTTOM, P_COUNT };

enum { LAYOUT_TEXT = 80 };

class Layout {
public:
    Layout() : count_(0), root_(-1) {}
    /* False: not a layout with each panel once; nothing changes */
    bool parse(const char *text);
    void format(char *buf) const;       /* LAYOUT_TEXT */

    void place(const Rect &r);
    bool shown(int panel) const { return !leaf(panel).hidden; }
    void show(int panel, bool on) { leaf(panel).hidden = !on; }
    const Rect &rect(int panel) const { return leaf(panel).r; }

    /* The border between two areas that is at x, y; -1 */
    int border(int x, int y) const;
    bool sideBySide(int b) const { return node_[b].kind == 'H'; }
    /* It goes to column x or line y */
    void moveTo(int b, int x, int y);
    /* The nearest border of a panel, of this kind; -1 */
    int borderOf(int panel, bool sideBySide) const;
    void grow(int b, int cells);        /* > 0: to the right, down */

private:
    enum { MAX = 2 * P_COUNT };
    struct Node {
        char kind;                      /* 'V', 'H', 0: a panel */
        bool second, hidden;
        int size, a, b, panel;
        Rect r;
    };
    int read(const char *&s, unsigned &seen);
    char *write(int n, char *p) const;
    bool visible(int n) const;
    int least(int n, bool width) const;
    void placeNode(int n, const Rect &r);
    int parent(int n) const;
    void limits(const Node &n, int &lo, int &hi) const;
    Node &leaf(int panel) { return node_[leaf_[panel]]; }
    const Node &leaf(int panel) const { return node_[leaf_[panel]]; }

    Node node_[MAX];
    int leaf_[P_COUNT];
    int count_, root_;
};

/* The one to begin with, for a screen of this height */
const char *defaultLayout(int rows);

} // namespace b16

#endif
