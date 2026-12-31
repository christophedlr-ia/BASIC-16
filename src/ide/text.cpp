/*
 * IDE16 - texts (see text.h). All memory is taken before anything changes,
 * so that a full memory never damages a text.
 */
#include "text.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

long textMemory = -1;

static void *get(size_t n)
{
    if (textMemory >= 0) {
        if ((long)n > textMemory)
            return 0;
        textMemory -= n;
    }
    return malloc(n ? n : 1);
}

/* n: elements that are used */
static bool grow(void **p, int n, int more, int &room, size_t size)
{
    if (n + more <= room)
        return true;
    int want = n + more + (n + more) / 4 + 16;
    void *q = get(want * size);
    if (!q) {
        want = n + more;
        q = get(want * size);
    }
    if (!q)
        return false;
    if (n)
        memcpy(q, *p, n * size);
    free(*p);
    *p = q;
    room = want;
    return true;
}

Text::Text() : watcher(0), line_(0), count_(0), room_(0), block_(0), edit_(0), edits_(0),
    editRoom_(0), at_(0), savedAt_(0), group_(0), open_(0), version_(0), typing_(0)
{
#ifdef __LINUX__
    lineEnd_ = 1;
#else
    lineEnd_ = 2;
#endif
    clear();
}

Text::~Text()
{
    clear();
    free(line_);
    free(edit_);
}

void Text::dropLine(Line &l)
{
    if (l.own)
        free(l.s);
}

/* One empty line */
void Text::clear()
{
    for (int i = 0; i < count_; ++i)
        dropLine(line_[i]);
    forget(0);
    free(block_);
    block_ = 0;
    at_ = savedAt_ = typing_ = 0;
    ++version_;
    count_ = 0;
    if (!line_) {
        room_ = 16;
        line_ = (Line *)malloc(room_ * sizeof(Line));
    }
    if (line_) {
        memset(line_, 0, sizeof(Line));
        count_ = 1;
    }
}

bool Text::load(FILE *f, long size)
{
    clear();
    if (!count_)
        return false;
    char *b = (char *)get(size + 1);
    if (!b)
        return false;
    size = (long)fread(b, 1, size, f);
    long i, n = 1;
    for (i = 0; i < size; ++i)
        n += b[i] == '\n';
    if (!grow((void **)&line_, 0, n, room_, sizeof(Line))) {
        free(b);
        return false;
    }
    block_ = b;
    char *s = b, *e = b + size;
    count_ = 0;
    for (;;) {
        char *p = (char *)memchr(s, '\n', e - s);
        Line &l = line_[count_++];
        l.s = s;
        l.own = 0;
        l.end = 0;
        l.len = (int)((p ? p : e) - s);
        if (!p)
            break;
        l.end = 1;
        if (l.len && p[-1] == '\r') {
            l.end = 2;
            --l.len;
        }
        s = p + 1;
    }
    if (count_ > 1)
        lineEnd_ = line_[0].end;        /* as the first one */
    return true;
}

bool Text::write(FILE *f)
{
    for (int i = 0; i < count_; ++i) {
        const Line &l = line_[i];
        if (l.len && fwrite(l.s, 1, l.len, f) != (size_t)l.len)
            return false;
        if (l.end == 2)
            putc('\r', f);
        if (l.end)
            putc('\n', f);
        if (ferror(f))
            return false;
    }
    return true;
}

Pos Text::end() const
{
    Pos p;
    p.set(count_ - 1, line_[count_ - 1].len);
    return p;
}

Pos Text::fit(Pos p) const
{
    if (p.line < 0)
        p.set(0, 0);
    if (p.line >= count_)
        return end();
    if (p.col > line_[p.line].len)
        p.col = line_[p.line].len;
    if (p.col < 0)
        p.col = 0;
    return p;
}

/* From a to b, with the line ends as they are */
char *Text::take(Pos a, Pos b, int &n) const
{
    int i;
    n = 0;
    for (i = a.line; i < b.line; ++i)
        n += line_[i].len + line_[i].end;
    n += b.col - a.col;
    char *r = (char *)get(n + 1), *p = r;
    if (!r)
        return 0;
    for (i = a.line; i <= b.line; ++i) {
        const Line &l = line_[i];
        int from = i == a.line ? a.col : 0, to = i == b.line ? b.col : l.len;
        if (to > from)
            memcpy(p, l.s + from, to - from);
        p += to - from;
        if (i < b.line) {
            if (l.end == 2)
                *p++ = '\r';
            *p++ = '\n';
        }
    }
    *p = '\0';
    return r;
}

char *Text::copy(Pos a, Pos b, int &n) const
{
    char *r = take(a, b, n);
    int k = 0;
    if (r) {
        for (int i = 0; i < n; ++i)
            if (r[i] != '\r' || r[i + 1] != '\n')
                r[k++] = r[i];
        r[n = k] = '\0';
    }
    return r;
}

/* Only blanks before p */
static bool blankBefore(const char *s, int col)
{
    while (col > 0 && (s[col - 1] == ' ' || s[col - 1] == '\t'))
        --col;
    return col == 0;
}

/* raw: s has the line ends of take() */
bool Text::change(Pos a, Pos b, const char *s, int n, bool raw, Pos &end)
{
    int added = 0, removed = b.line - a.line, i;
    const char *p, *e = s + n;
    for (p = s; p < e; ++p)
        added += *p == '\n';
    /* everything that is needed: the new lines, room in the table */
    Line *fresh = (Line *)get((added + 1) * sizeof(Line));
    if (!fresh)
        return false;
    int head = a.col, tail = line_[b.line].len - b.col, made = 0;
    p = s;
    for (i = 0; i <= added; ++i) {
        const char *q = i < added ? (const char *)memchr(p, '\n', e - p) : e;
        int len = (int)(q - p);
        Line &l = fresh[i];
        l.end = i == added ? line_[b.line].end : lineEnd_;
        l.own = 1;
        if (i < added && len && q[-1] == '\r') {
            --len;
            if (raw)
                l.end = 2;
        } else if (raw && i < added) {
            l.end = 1;
        }
        int all = len + (i ? 0 : head) + (i == added ? tail : 0);
        l.len = all;
        l.s = (char *)get(all);
        if (!l.s)
            break;
        ++made;
        char *t = l.s;
        if (!i && head) {
            memcpy(t, line_[a.line].s, head);
            t += head;
        }
        if (len)
            memcpy(t, p, len);
        t += len;
        if (i == added) {
            end.set(a.line + added, (int)(t - l.s));
            if (tail)
                memcpy(t, line_[b.line].s + b.col, tail);
        }
        p = q + 1;
    }
    if (made <= added ||
        (added > removed &&
         !grow((void **)&line_, count_, added - removed, room_,
               sizeof(Line)))) {
        for (i = 0; i < made; ++i)
            free(fresh[i].s);
        free(fresh);
        return false;
    }
    LineMove m;
    m.a = a.line;
    m.b = b.line;
    m.added = added;
    m.head = blankBefore(line_[a.line].s, a.col);
    m.tail = blankBefore(line_[b.line].s, b.col);
    for (i = a.line; i <= b.line; ++i)
        dropLine(line_[i]);
    if (added != removed)
        memmove(line_ + a.line + added + 1, line_ + b.line + 1,
                (count_ - b.line - 1) * sizeof(Line));
    memcpy(line_ + a.line, fresh, (added + 1) * sizeof(Line));
    count_ += added - removed;
    ++version_;
    free(fresh);
    if (watcher && (added || removed))
        watcher->moved(m);
    return true;
}

/* ------------------------------------------------------------------ */

/* What could be done again is lost */
void Text::forget(int from)
{
    while (edits_ > from)
        free(edit_[--edits_].other);
    if (savedAt_ > edits_)
        savedAt_ = -1;
}

bool Text::replace(Pos a, Pos b, const char *s, int n, Pos &end)
{
    int old;
    Pos from = a;
    typing_ = 0;
    if (a == b && !n) {
        end = a;
        return true;
    }
    if (!grow((void **)&edit_, edits_, 1, editRoom_, sizeof(Edit)))
        return false;
    char *was = take(a, b, old);
    if (!was)
        return false;
    if (!change(a, b, s, n, false, end)) {
        free(was);
        return false;
    }
    forget(at_);
    Edit &e = edit_[edits_++];
    at_ = edits_;
    e.at = from;
    e.end = end;
    e.other = was;
    e.n = old;
    e.group = open_ ? group_ : ++group_;
    return true;
}

bool Text::type(Pos a, Pos b, const char *s, int n, Pos &end)
{
    int kind = n ? 1 : 2, was = typing_;
    bool newLine = (n && memchr(s, '\n', n)) || a.line != b.line;
    Edit *e = at_ ? &edit_[at_ - 1] : 0;
    if (!newLine && was && !open_ && at_ == edits_ && at_ != savedAt_) {
        if (kind == 1 && was == 1 && e->end == a) {
            int len = b.col - a.col;    /* typed over */
            char *t = 0;
            if (len) {
                t = (char *)get(e->n + len + 1);
                if (!t)
                    return false;
                memcpy(t, e->other, e->n);
                memcpy(t + e->n, line_[a.line].s + a.col, len);
                t[e->n + len] = '\0';
            }
            if (!change(a, b, s, n, false, end)) {
                free(t);
                return false;
            }
            if (t) {
                free(e->other);
                e->other = t;
                e->n += len;
            }
            e->end = end;
            return true;
        }
        /* Backspace, Del: the text removed grows at one end */
        bool before = b == e->at, after = a == e->at;
        if (kind == 2 && !n && was >= 2 && e->at == e->end &&
            (before || after)) {
            int len = b.col - a.col;
            char *t = (char *)get(e->n + len + 1);
            if (!t)
                return false;
            memcpy(t + (before ? len : 0), e->other, e->n);
            memcpy(t + (before ? 0 : e->n), line_[a.line].s + a.col, len);
            t[e->n + len] = '\0';
            if (!change(a, b, s, n, false, end)) {
                free(t);
                return false;
            }
            free(e->other);
            e->other = t;
            e->n += len;
            e->at = e->end = a;
            return true;
        }
    }
    if (!replace(a, b, s, n, end))
        return false;
    /* (typing over a selection goes on as typing) */
    typing_ = newLine ? 0 : n ? 1 : 2;
    return true;
}

/* An edit becomes its contrary */
bool Text::turn(Edit &e)
{
    int n;
    Pos end;
    char *now = take(e.at, e.end, n);
    if (!now)
        return false;
    if (!change(e.at, e.end, e.other, e.n, true, end)) {
        free(now);
        return false;
    }
    free(e.other);
    e.other = now;
    e.n = n;
    e.end = end;
    return true;
}

bool Text::undo(Pos &from, Pos &to)
{
    typing_ = 0;
    int g = at_ ? edit_[at_ - 1].group : 0;
    while (at_ && edit_[at_ - 1].group == g) {
        Edit &e = edit_[at_ - 1];
        if (!turn(e))
            return false;
        --at_;
        from = e.at;
        to = e.end;
    }
    return true;
}

bool Text::redo(Pos &from, Pos &to)
{
    typing_ = 0;
    int g = at_ < edits_ ? edit_[at_].group : 0;
    while (at_ < edits_ && edit_[at_].group == g) {
        Edit &e = edit_[at_];
        if (!turn(e))
            return false;
        ++at_;
        from = e.at;
        to = e.end;
    }
    return true;
}

} // namespace b16
