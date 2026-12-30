/*
 * IDE16 - the places of the panels (see layout.h).
 */
#include "layout.h"

#include <stdio.h>
#include <string.h>

namespace b16 {

const char *defaultLayout(int rows)
{
    return rows < 40 ? "V-7(H22(V8(1,2),3),4)" : "V-12(H26(V14(1,2),3),4)";
}

int Layout::read(const char *&s, unsigned &seen)
{
    if (count_ == MAX)
        return -1;
    int n = count_++;
    memset(&node_[n], 0, sizeof node_[n]);
    if (*s == 'V' || *s == 'H') {
        char kind = *s++;
        bool second = false;
        int size = 0;
        if (*s == '-') {
            second = true;
            ++s;
        }
        while (*s >= '0' && *s <= '9' && size < 1000)
            size = size * 10 + *s++ - '0';
        if (!size || *s++ != '(')
            return -1;
        int a = read(s, seen);
        if (a < 0 || *s++ != ',')
            return -1;
        int b = read(s, seen);
        if (b < 0 || *s++ != ')')
            return -1;
        Node &x = node_[n];
        x.kind = kind;
        x.second = second;
        x.size = size;
        x.a = a;
        x.b = b;
        return n;
    }
    int p = *s - '0';
    if (p < 1 || p >= P_COUNT || (seen & 1 << p))
        return -1;
    ++s;
    seen |= 1 << p;
    node_[n].panel = p;
    leaf_[p] = n;
    if (*s == '!') {
        node_[n].hidden = p != P_EDIT;  /* the editor stays */
        ++s;
    }
    return n;
}

bool Layout::parse(const char *text)
{
    Layout l;
    unsigned seen = 0;
    l.root_ = l.read(text, seen);
    if (l.root_ < 0 || *text || seen != (1 << P_COUNT) - 2)
        return false;
    *this = l;
    return true;
}

char *Layout::write(int n, char *p) const
{
    const Node &x = node_[n];
    if (!x.kind)
        return p + sprintf(p, "%d%s", x.panel, x.hidden ? "!" : "");
    p += sprintf(p, "%c%s%d(", x.kind, x.second ? "-" : "", x.size);
    p = write(x.a, p);
    *p++ = ',';
    p = write(x.b, p);
    *p++ = ')';
    *p = '\0';
    return p;
}

void Layout::format(char *buf) const
{
    write(root_, buf);
}

bool Layout::visible(int n) const
{
    const Node &x = node_[n];
    return x.kind ? visible(x.a) || visible(x.b) : !x.hidden;
}

/* The least width or height of an area */
int Layout::least(int n, bool width) const
{
    const Node &x = node_[n];
    if (!visible(n))
        return 0;
    if (!x.kind)
        return x.panel == P_EDIT ? (width ? 24 : 5) : (width ? 14 : 3);
    int a = least(x.a, width), b = least(x.b, width);
    return (x.kind == 'H') == width ? a + b : a > b ? a : b;
}

/* What the size may be */
void Layout::limits(const Node &x, int &lo, int &hi) const
{
    bool w = x.kind == 'H';
    int total = w ? x.r.w : x.r.h;
    lo = least(x.second ? x.b : x.a, w);
    hi = total - least(x.second ? x.a : x.b, w);
    if (hi < lo)
        hi = lo;
}

void Layout::placeNode(int n, const Rect &r)
{
    Node &x = node_[n];
    x.r = r;
    if (!x.kind)
        return;
    bool va = visible(x.a), vb = visible(x.b);
    if (!va || !vb) {
        placeNode(va ? x.a : x.b, r);
        return;
    }
    int lo, hi, size = x.size;
    limits(x, lo, hi);
    size = size < lo ? lo : size > hi ? hi : size;
    Rect a = r, b = r;
    if (x.kind == 'H') {
        a.w = x.second ? r.w - size : size;
        b.x = a.right();
        b.w = r.w - a.w;
    } else {
        a.h = x.second ? r.h - size : size;
        b.y = a.bottom();
        b.h = r.h - a.h;
    }
    placeNode(x.a, a);
    placeNode(x.b, b);
}

void Layout::place(const Rect &r)
{
    placeNode(root_, r);
}

int Layout::border(int x, int y) const
{
    for (int i = 0; i < count_; ++i) {
        const Node &n = node_[i];
        if (!n.kind || !n.r.has(x, y) || !visible(n.a) || !visible(n.b))
            continue;
        const Rect &b = node_[n.b].r;
        /* the last line of one, the first line of the other */
        if (n.kind == 'H' ? x == b.x || x == b.x - 1 :
                            y == b.y || y == b.y - 1)
            return i;
    }
    return -1;
}

void Layout::moveTo(int b, int x, int y)
{
    Node &n = node_[b];
    int lo, hi;
    limits(n, lo, hi);
    int first = n.kind == 'H' ? x - n.r.x : y - n.r.y;
    int size = n.second ? (n.kind == 'H' ? n.r.w : n.r.h) - first : first;
    n.size = size < lo ? lo : size > hi ? hi : size;
}

void Layout::grow(int b, int cells)
{
    const Rect &r = node_[node_[b].b].r;
    moveTo(b, r.x + cells, r.y + cells);
}

int Layout::parent(int n) const
{
    for (int i = 0; i < count_; ++i)
        if (node_[i].kind && (node_[i].a == n || node_[i].b == n))
            return i;
    return -1;
}

int Layout::borderOf(int panel, bool side) const
{
    for (int n = parent(leaf_[panel]); n >= 0; n = parent(n))
        if ((node_[n].kind == 'H') == side && visible(node_[n].a) &&
            visible(node_[n].b))
            return n;
    return -1;
}

} // namespace b16
