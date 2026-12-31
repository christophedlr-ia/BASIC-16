/*
 * IDE16 - the editor (see edit.h). Keys: QBX's, with WordStar's.
 */
#include "edit.h"
#include "commands.h"
#include "syntax.h"
#include "theme.h"
#include "window.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

enum { TAB = 8, SIDE = 4 };             /* tabs in files; left and right */

bool Editor::over = false;
int Editor::step = 4;
EditorWatcher *Editor::watcher = 0;

Editor::Editor() : full(false), wanted(0), top_(0), left_(0),
    typedA_(-1), typedB_(-1),
    want_(0), rows_(20), cols_(1), follow_(true), ctrlQ_(false)
{
    path[0] = '\0';
    mark.time = 0;
    mark.size = -1;
    cur.set(0, 0);
    anchor_ = cur;
    text.watcher = this;
}

const char *Editor::name() const
{
    return path[0] ? fileName(path) : "UNTITLED.BAS";
}

int Editor::visual(int line, int col) const
{
    const char *s = text.line(line);
    int v = 0;
    for (int i = 0; i < col; ++i)
        v = s[i] == '\t' ? (v / TAB + 1) * TAB : v + 1;
    return v;
}

int Editor::colAt(int line, int v) const
{
    const char *s = text.line(line);
    int n = text.length(line), at = 0, i;
    for (i = 0; i < n; ++i) {
        at = s[i] == '\t' ? (at / TAB + 1) * TAB : at + 1;
        if (at > v)
            break;
    }
    return i;
}

/* Marks, numbers, a space */
int Editor::gutter(bool numbers) const
{
    int w = 4;
    for (long n = 10000; numbers && text.count() >= n; n *= 10)
        ++w;
    return numbers ? w + 3 : 2;
}

/* ------------------------------------------------------------------ */

void Editor::draw(Screen &s, const Rect &r, bool active, bool numbers,
                  const LineMark *marks, int count)
{
    const U8 colors[TK_KINDS] = { A_TEXT, A_KEYWORD, A_TYPE, A_STRING,
                                         A_NUMBER, A_COMMENT };
    int g = gutter(numbers), v = visual(cur.line, cur.col), y;
    Pos a, b;
    rows_ = r.h > 0 ? r.h : 1;
    cols_ = r.w - g > 1 ? r.w - g : 1;
    if (follow_) {
        if (cur.line < top_)
            top_ = cur.line;
        if (cur.line >= top_ + rows_)
            top_ = cur.line - rows_ + 1;
        if (v < left_)
            left_ = v > SIDE ? v - SIDE : 0;
        if (v >= left_ + cols_)
            left_ = v - cols_ + 1 + SIDE;
        follow_ = false;
    }
    if (top_ >= text.count())
        top_ = text.count() - 1;
    range(a, b);
    for (y = 0; y < rows_ && top_ + y < text.count(); ++y) {
        int line = top_ + y, n = text.length(line), i = 0, at = 0, state = 0;
        const char *t = text.line(line);
        if (numbers) {
            char num[12];
            sprintf(num, "%*d", g - 3, line + 1);
            s.text(r.x + 2, r.y + y, A_FAINT, num);
        }
        int kinds = 0, from = 0, back = 0;
        for (int m = 0; m < count; ++m)
            if (marks[m].line == line) {
                kinds |= marks[m].kinds;
                if (marks[m].kinds & MK_HERE)
                    from = marks[m].col;
            }
        if (kinds & (MK_BREAK | MK_OFF))
            s.put(r.x, r.y + y, kinds & MK_BREAK ? 0x07 : 0x09, A_BREAK);
        if (kinds & (MK_STOP | MK_CALL))
            s.put(r.x + 1, r.y + y, kinds & MK_STOP ? 0x10 : 0x1A, A_STOP);
        Rect c;
        c.set(r.x + g, r.y + y, cols_, 1);
        s.clip(c);
        if (kinds & (MK_HERE | MK_BREAK)) {
            back = kinds & MK_HERE ? A_STOP_LINE : A_BREAK_LINE;
            Rect l = c;
            l.x += visual(line, from < n ? from : 0) - left_;
            if (l.x < c.x)
                l.x = c.x;
            l.w = c.right() - l.x;
            s.fill(l, ' ', back);
        }
        while (i < n && at < left_ + cols_) {
            TokenKind k;
            int end = i + nextToken(t, t + i, n - i, k, state);
            for (; i < end; ++i) {
                Pos p;
                p.set(line, i);
                int attr = !(p < a) && p < b ? (back ? A_SELECT_ON : A_SELECT)
                         : !back || i < from ? colors[k]
                         : k == TK_TYPE ? back
                         : (back & 0xF0) | (colors[k] & 15);
                int to = t[i] == '\t' ? (at / TAB + 1) * TAB : at + 1;
                for (; at < to; ++at)
                    s.put(c.x + at - left_, c.y, t[i] == '\t' ? ' ' : (U8)t[i],
                          attr);
            }
        }
        Pos e;
        e.set(line, n);
        if (i == n && !(e < a) && e < b)
            s.put(c.x + at - left_, c.y, ' ', A_SELECT);    /* the line end */
        if (active && line == cur.line)
            s.caret(c.x + v - left_, c.y, over);
        s.noClip();
    }
    drawScroll(s, r.right(), r.y, r.h, top_, text.count() + rows_ - 1, rows_,
               active ? A_FRAME_ON : A_FRAME);
}

void Editor::scroll(int lines)
{
    top_ += lines;
    if (top_ >= text.count())
        top_ = text.count() - 1;
    if (top_ < 0)
        top_ = 0;
    follow_ = false;
}

void Editor::scrollBar(int at)
{
    scroll(scrollTo(at, rows_, top_, text.count() + rows_ - 1, rows_) - top_);
}

/* ------------------------------------------------------------------ */

void Editor::range(Pos &a, Pos &b) const
{
    bool first = anchor_ < cur;
    a = first ? anchor_ : cur;
    b = first ? cur : anchor_;
}

void Editor::move(Pos p, bool extend, bool keep)
{
    text.apart();
    cur = text.fit(p);
    if (!extend)
        anchor_ = cur;
    if (!keep)
        want_ = visual(cur.line, cur.col);
    follow_ = true;
}

void Editor::select(Pos a, Pos b)
{
    move(b, false);
    anchor_ = text.fit(a);
    /* not at the very edge */
    if (cur.line < top_ || cur.line >= top_ + rows_)
        top_ = cur.line > rows_ / 3 ? cur.line - rows_ / 3 : 0;
}

void Editor::selectAll()
{
    Pos a;
    int t = top_;
    a.set(0, 0);
    move(text.end(), false);
    anchor_ = a;
    top_ = t;
    follow_ = false;
}

void Editor::go(int line)
{
    Pos p;
    p.set(line, 0);
    p = text.fit(p);
    p.col = 0;
    select(p, p);
}

void Editor::put(Pos a, Pos b, const char *s, int n, bool typed)
{
    Pos end;
    /* the lines that will not be as they were: not those that are only
       pushed down or pulled up */
    int from = a.line, tail = text.length(b.line) - b.col;
    bool was = typedA_ >= a.line && typedA_ <= b.line;
    if (!was && a.col == text.length(a.line) &&
        ((n && s[0] == '\n') || (!n && b.line > a.line && !tail)))
        ++from;
    if (typed ? text.type(a, b, s, n, end) : text.replace(a, b, s, n, end)) {
        int to = end.line;
        if (!end.col && !b.col && typedA_ != b.line)
            --to;                       /* what follows was only moved */
        typedA_ = from <= to ? from : -1;
        typedB_ = to;
        cur = anchor_ = end;
        want_ = visual(cur.line, cur.col);
        follow_ = true;
    } else {
        full = true;
    }
}

bool Editor::left(bool all, int &a, int &b)
{
    a = typedA_;
    b = typedB_ < text.count() ? typedB_ : text.count() - 1;
    typedA_ = -1;
    if (a >= 0 && a <= b && !all && cur.line >= a && cur.line <= b) {
        typedA_ = typedB_ = cur.line;
        /* (the cursor is at one end of what was put) */
        if (cur.line == b)
            --b;
        else
            a = cur.line + 1;
    }
    return a >= 0 && a <= b;
}

void Editor::tidy(int line, const char *s, int n)
{
    Pos a, b, end;
    const char *old = text.line(line);
    int words = 0, i, col = cur.col, l = text.length(line);
    if (cur.line == line)
        for (i = 0; i < col; ++i)
            words += old[i] != ' ' && old[i] != '\t';
    bool atEnd = col == l;
    a.set(line, 0);
    b.set(line, l);
    if (!text.replace(a, b, s, n, end)) {
        full = true;
        return;
    }
    if (cur.line != line)
        return;
    for (i = 0; i < n && words; ++i)
        words -= s[i] != ' ' && s[i] != '\t';
    cur.col = atEnd ? n : col && i ? i : col < n ? col : n;
    anchor_ = cur;
    want_ = visual(line, cur.col);
}

void Editor::insert(const char *s, int n)
{
    Pos a, b;
    range(a, b);
    put(a, b, s, n, false);
}

void Editor::undo(bool again)
{
    Pos a, b;
    a = b = cur;
    typedA_ = -1;
    if (!(again ? text.redo(a, b) : text.undo(a, b)))
        full = true;
    move(b, false);
    if (a.line != b.line)               /* several lines are shown again */
        anchor_ = text.fit(a);
}

void Editor::vertical(int lines, bool extend)
{
    Pos p = cur;
    p.line += lines;
    if (p.line < 0)
        p.line = 0;
    if (p.line >= text.count())
        p.line = text.count() - 1;
    p.col = colAt(p.line, want_);
    move(p, extend, true);
}

Pos Editor::wordLeft() const
{
    Pos p = cur;
    const char *s = text.line(p.line);
    while (p.col > 0 && !isWordChar(s[p.col - 1]))
        --p.col;
    if (!p.col && p.line > 0 && !cur.col) {
        --p.line;
        p.col = text.length(p.line);
        return p;
    }
    while (p.col > 0 && isWordChar(s[p.col - 1]))
        --p.col;
    return p;
}

Pos Editor::wordRight() const
{
    Pos p = cur;
    const char *s = text.line(p.line);
    int n = text.length(p.line);
    if (p.col == n) {
        if (p.line + 1 < text.count())
            p.set(p.line + 1, 0);
        return p;
    }
    while (p.col < n && isWordChar(s[p.col]))
        ++p.col;
    while (p.col < n && !isWordChar(s[p.col]))
        ++p.col;
    return p;
}

/* The lines of the selection, or the current one */
void Editor::indent(bool more)
{
    Pos a, b, p, q, end;
    range(a, b);
    bool some = selected();
    int last = b.line > a.line && !b.col ? b.line - 1 : b.line;
    text.beginGroup();
    for (int i = a.line; i <= last; ++i) {
        const char *s = text.line(i);
        int n = text.length(i), k = 0;
        p.set(i, 0);
        if (more) {
            if (n && !text.replace(p, p, "        ", step, end))
                full = true;
            continue;
        }
        if (n && s[0] == '\t')
            k = 1;
        else
            while (k < n && k < step && s[k] == ' ')
                ++k;
        q.set(i, k);
        if (k && !text.replace(p, q, "", 0, end))
            full = true;
        if (!some && i == cur.line)
            cur.col = cur.col > k ? cur.col - k : 0;
    }
    text.endGroup();
    if (some) {
        a.col = 0;
        if (last == b.line)
            b.col = text.length(b.line);
        move(b, false);
        anchor_ = a;
    } else {
        move(cur, false);
    }
}

/* With the blanks that begin the current line */
void Editor::newLine()
{
    Pos a, b;
    range(a, b);
    const char *s = text.line(a.line);
    int k = 0;
    while (k < a.col && (s[k] == ' ' || s[k] == '\t'))
        ++k;
    char *t = (char *)malloc(k + 1);
    if (!t) {
        full = true;
        return;
    }
    t[0] = '\n';
    memcpy(t + 1, s, k);
    put(a, b, t, k + 1, false);
    free(t);
}

bool Editor::key(Key k)
{
    static const struct {
        char letter;
        Key key;
    } star[] = {
        { 'E', KEY_UP }, { 'X', KEY_DOWN }, { 'S', KEY_LEFT },
        { 'D', KEY_RIGHT }, { 'A', KEY_LEFT | KEY_CTRL },
        { 'F', KEY_RIGHT | KEY_CTRL }, { 'R', KEY_PGUP }, { 'C', KEY_PGDN },
        { 'W', KEY_UP | KEY_CTRL }, { 'Z', KEY_DOWN | KEY_CTRL },
        { 'G', KEY_DEL }, { 'H', KEY_BACK }, { 'V', KEY_INS },
        { 'I', KEY_TAB }, { 'M', KEY_ENTER }
    }, second[] = {
        { 'S', KEY_HOME }, { 'D', KEY_END }, { 'R', KEY_HOME | KEY_CTRL },
        { 'C', KEY_END | KEY_CTRL }
    };
    int i;
    Pos a, b, p = cur;
    if (ctrlQ_) {
        Key l = keyUpper((Key)(k & KEY_CODE));
        ctrlQ_ = false;
        if (l == 'F' || l == 'A') {
            wanted = l == 'F' ? C_FIND : C_CHANGE;
            return true;
        }
        if (l == 'Y') {
            b.set(cur.line, text.length(cur.line));
            put(cur, b, "", 0, false);
            return true;
        }
        if (l == 'E' || l == 'X') {
            vertical((l == 'E' ? top_ : top_ + rows_ - 1) - cur.line, false);
            return true;
        }
        for (i = 0; i < sizeof second / sizeof second[0]; ++i)
            if (second[i].letter == (char)l)
                return key(second[i].key);
        return true;
    }
    if ((k & ~KEY_CODE) == KEY_CTRL) {
        if (k == (KEY_CTRL | 'Q')) {
            ctrlQ_ = true;
            return true;
        }
        for (i = 0; i < sizeof star / sizeof star[0]; ++i)
            if ((KEY_CTRL | star[i].letter) == k) {
                k = star[i].key;
                break;
            }
    }
    range(a, b);
    bool shift = (k & KEY_SHIFT) != 0;
    int n = text.length(cur.line);
    if (keyIsChar(k)) {
        char c = (char)k;
        if (!selected() && over && cur.col < n)
            ++b.col;
        put(a, b, &c, 1, true);
        return true;
    }
    switch (k) {
    case KEY_ENTER:
        newLine();
        return true;
    case KEY_TAB:
        if (selected() && a.line != b.line) {
            indent(true);
        } else {
            i = step - visual(a.line, a.col) % step;
            put(a, b, "        ", i, !selected());
        }
        return true;
    case KEY_TAB | KEY_SHIFT:
        indent(false);
        return true;
    case KEY_BACK:
    case KEY_BACK | KEY_SHIFT:
        if (selected()) {
            put(a, b, "", 0, false);
        } else if (cur.col) {
            const char *s = text.line(cur.line);
            i = 0;
            while (i < cur.col && s[i] == ' ')
                ++i;
            /* in the blanks of the beginning: to the step before */
            a.col -= i == cur.col ? (cur.col - 1) % step + 1 : 1;
            put(a, b, "", 0, true);
        } else if (cur.line) {
            a.set(cur.line - 1, text.length(cur.line - 1));
            put(a, b, "", 0, true);
        }
        return true;
    case KEY_DEL:
        if (!selected()) {
            if (cur.col < n)
                ++b.col;
            else if (cur.line + 1 < text.count())
                b.set(cur.line + 1, 0);
            else
                return true;
        }
        put(a, b, "", 0, !selected());
        return true;
    case KEY_INS:
        over = !over;
        return true;
    case KEY_ESC:
        anchor_ = cur;
        return true;
    case KEY_CTRL | 'Y':                /* the line */
        a.set(cur.line, 0);
        if (cur.line + 1 < text.count())
            b.set(cur.line + 1, 0);
        else
            b.set(cur.line, n);
        put(a, b, "", 0, false);
        return true;
    case KEY_CTRL | 'T':                /* the end of the word */
        put(cur, wordRight(), "", 0, false);
        return true;
    case KEY_CTRL | 'N':                /* a line after the cursor */
        put(cur, cur, "\n", 1, false);
        if (!full)
            move(p, false);
        return true;
    }
    switch (k & ~KEY_SHIFT) {
    case KEY_LEFT:
        if (cur.col)
            --p.col;
        else if (cur.line)
            p.set(cur.line - 1, text.length(cur.line - 1));
        break;
    case KEY_RIGHT:
        if (cur.col < n)
            ++p.col;
        else if (cur.line + 1 < text.count())
            p.set(cur.line + 1, 0);
        break;
    case KEY_LEFT | KEY_CTRL: p = wordLeft(); break;
    case KEY_RIGHT | KEY_CTRL: p = wordRight(); break;
    case KEY_HOME: {
        /* the first word, then the first column */
        const char *s = text.line(cur.line);
        for (i = 0; i < n && (s[i] == ' ' || s[i] == '\t'); ++i)
            ;
        p.col = cur.col == i ? 0 : i;
        break;
    }
    case KEY_END: p.col = n; break;
    case KEY_HOME | KEY_CTRL: p.set(0, 0); break;
    case KEY_END | KEY_CTRL: p = text.end(); break;
    case KEY_UP: vertical(-1, shift); return true;
    case KEY_DOWN: vertical(1, shift); return true;
    case KEY_PGUP:
    case KEY_PGDN:
        i = (k & KEY_CODE) == KEY_PGUP ? -rows_ : rows_;
        scroll(i);
        vertical(i, shift);
        return true;
    case KEY_UP | KEY_CTRL:
    case KEY_DOWN | KEY_CTRL:
        scroll((k & KEY_CODE) == KEY_UP ? -1 : 1);
        if (cur.line < top_)
            vertical(top_ - cur.line, shift);
        else if (cur.line >= top_ + rows_)
            vertical(top_ + rows_ - 1 - cur.line, shift);
        return true;
    default:
        return false;
    }
    move(p, shift);
    return true;
}

void Editor::mouse(const Event &e, const Rect &r, bool numbers)
{
    Pos p;
    int v = e.x - r.x - gutter(numbers) + left_;
    int y = e.y - r.y;
    if (e.type == EV_MOVE && y < 0)
        scroll(-1);
    if (e.type == EV_MOVE && y >= rows_)
        scroll(1);
    y = y < 0 ? 0 : y >= rows_ ? rows_ - 1 : y;
    p.line = top_ + y;
    if (p.line >= text.count())
        p.line = text.count() - 1;
    p.col = colAt(p.line, v < 0 ? 0 : v);
    if (e.type == EV_DOWN && e.twice) {
        const char *s = text.line(p.line);
        Pos a = p;
        while (a.col && isWordChar(s[a.col - 1]))
            --a.col;
        while (p.col < text.length(p.line) && isWordChar(s[p.col]))
            ++p.col;
        if (p.col < text.length(p.line) && a.col < p.col &&
            strchr("$%&!#@", s[p.col]))
            ++p.col;
        move(p, false);
        anchor_ = a;
        return;
    }
    move(p, e.type == EV_MOVE);
}

/* A name with its fields and subscripts, the cursor being in one of the
   names; the closing parenthesis ends it */
bool Editor::expression(char *buf, int size) const
{
    const char *s = text.line(cur.line);
    int n = text.length(cur.line), i = cur.col, to;
    if (selected()) {
        Pos a, b;
        range(a, b);
        if (a.line != b.line)
            return false;
        i = a.col;
        to = b.col;
    } else {
        for (;;) {
            while (i > 0 && (isWordChar(s[i - 1]) || s[i - 1] == '.'))
                --i;
            if (i < 2 || s[i] != '.' || s[i - 1] != ')')
                break;
            int depth = 0;              /* the subscripts before a field */
            do
                depth += s[--i] == ')' ? 1 : s[i] == '(' ? -1 : 0;
            while (i > 0 && depth);
        }
        if (i == n || !isalpha((U8)s[i]))
            return false;
        to = i;
        while (to < n) {
            while (to < n && (isWordChar(s[to]) || strchr("$%&!#@", s[to])))
                ++to;
            if (to < n && s[to] == '(' && to > cur.col - 1) {
                int depth = 0, end = to;
                bool quoted = false;
                do {
                    char c = s[end++];
                    quoted = quoted != (c == '"');
                    depth += quoted ? 0 : c == '(' ? 1 : c == ')' ? -1 : 0;
                } while (end < n && depth);
                if (depth)
                    break;
                to = end;
            }
            if (to + 1 < n && s[to] == '.' && isalpha((U8)s[to + 1]) &&
                to < cur.col)
                ++to;
            else
                break;
        }
    }
    if (to <= i || to - i >= size)
        return false;
    memcpy(buf, s + i, to - i);
    buf[to - i] = '\0';
    return true;
}

void Editor::giveUp()
{
    Pos a, b;
    while (text.modified() && text.canUndo() && text.undo(a, b))
        ;
}

/* ------------------------------------------------------------------ */

static bool same(const char *a, const char *b, int n, bool matchCase)
{
    if (matchCase)
        return memcmp(a, b, n) == 0;
    for (int i = 0; i < n; ++i)
        if (toupper((U8)a[i]) != toupper((U8)b[i]))
            return false;
    return true;
}

bool Editor::find(const Finder &f, Pos from, bool wrap, Pos &a, Pos &b) const
{
    int n = strlen(f.what), lines = text.count(), i, c;
    if (!n)
        return false;
    from = text.fit(from);
    /* the first line again at the end, for what is before "from" */
    for (i = 0; i <= lines; ++i) {
        int l = from.line + i;
        if (l >= lines) {
            if (!wrap)
                return false;
            l -= lines;
        }
        const char *s = text.line(l);
        int len = text.length(l);
        for (c = i ? 0 : from.col; c + n <= len; ++c) {
            if (!same(s + c, f.what, n, f.matchCase))
                continue;
            if (f.whole && ((c && isWordChar(s[c - 1]) &&
                             isWordChar(f.what[0])) ||
                            (c + n < len && isWordChar(s[c + n]) &&
                             isWordChar(f.what[n - 1]))))
                continue;
            a.set(l, c);
            b.set(l, c + n);
            return true;
        }
    }
    return false;
}

int Editor::changeAll(const Finder &f)
{
    Pos p, a, b, last = cur;
    int n = 0;
    p.set(0, 0);
    text.beginGroup();
    while (find(f, p, false, a, b)) {
        if (!text.replace(a, b, f.other, strlen(f.other), p)) {
            full = true;
            break;
        }
        last = p;
        ++n;
    }
    text.endGroup();
    if (n)
        select(last, last);
    return n;
}

} // namespace b16
