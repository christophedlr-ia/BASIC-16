/*
 * IDE16 - what a file declares (see outline.h).
 */
#include "outline.h"
#include "syntax.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

typedef unsigned char U8;

static bool same(const char *a, const char *b, int n)
{
    for (int i = 0; i < n; ++i)
        if (toupper((U8)a[i]) != toupper((U8)b[i]))
            return false;
    return true;
}

Outline::~Outline()
{
    free(item_);
}

const char *Outline::kindName(int k)
{
    static const char *const names[] = {
        "SUB", "FUNCTION", "DEF FN", "PROPERTY", "CLASS", "TYPE", "CONST", ""
    };
    return names[k];
}

void Outline::item(int i, char *buf, int)
{
    const OutlineItem &o = item_[i];
    const char *k = kindName(o.kind);
    sprintf(buf, "%s%s%s%s", o.depth ? "  " : "", o.name, *k ? " " : "", k);
}

void Outline::add(int line, int kind, int depth, const char *s, int len,
                  bool array)
{
    if (n_ == room_) {
        int want = room_ * 2 + 32;
        OutlineItem *p = (OutlineItem *)realloc(item_,
                                                want * sizeof(OutlineItem));
        if (!p)
            return;
        item_ = p;
        room_ = want;
    }
    OutlineItem &o = item_[n_++];
    o.line = o.last = line;
    o.kind = (U8)kind;
    o.depth = (U8)depth;
    sprintf(o.name, "%.*s%s", len > 42 ? 42 : len, s, array ? "()" : "");
}

/* Words of a line, with the points of names */
struct Words {
    const char *s;
    int n, at;                          /* at: after the word */
    const char *w;
    int len;                            /* of the word, 0: the end */
    bool next();
    bool is(const char *u) const
    {
        return (int)strlen(u) == len && same(w, u, len);
    }
};

bool Words::next()
{
    while (at < n && (s[at] == ' ' || s[at] == '\t'))
        ++at;
    w = s + at;
    len = 0;
    if (at < n && isWordChar(s[at])) {
        while (at < n && (isWordChar(s[at]) || s[at] == '.'))
            ++at;
        if (at < n && strchr("$%&!#@", s[at]))
            ++at;
        len = (int)(s + at - w);
    }
    return len > 0;
}

/* "A(1 TO 3) AS INTEGER, B$ = 3, ..." */
void Outline::names(const char *s, int n, int line, int kind, int depth)
{
    int level = 0, state = 1;
    Words w;
    w.s = s;
    w.n = n;
    w.at = 0;
    for (;;) {
        if (!w.next() || !isalpha((U8)w.w[0]))
            return;
        int i = w.at;
        while (i < n && s[i] == ' ')
            ++i;
        add(line, kind, depth, w.w, w.len, i < n && s[i] == '(');
        /* to the next comma */
        for (;;) {
            TokenKind k;
            if (i >= n)
                return;
            char c = s[i];
            i += nextToken(s, s + i, n - i, k, state);
            if (k == TK_COMMENT || (c == ':' && !level))
                return;
            level += c == '(' ? 1 : c == ')' ? -1 : 0;
            if (c == ',' && !level)
                break;
        }
        w.at = i;
    }
}

void Outline::scan(const Text &t)
{
    int outer = -1, proc = -1;          /* the class or type; the procedure */
    bool bare = false;                  /* DECLARE CLASS: nothing has a body */
    n_ = 0;
    for (int line = 0; line < t.count(); ++line) {
        Words w;
        w.s = t.line(line);
        w.n = t.length(line);
        w.at = 0;
        if (!w.next())
            continue;
        /* the number or the label */
        if (isdigit((U8)w.w[0]) && !w.next())
            continue;
        if (w.at < w.n && w.s[w.at] == ':') {
            ++w.at;
            if (!w.next())
                continue;
        }
        int depth = outer >= 0;
        bool type = depth && item_[outer].kind == OL_TYPE;
        if (w.is("END")) {
            if (!w.next())
                continue;
            if (w.is("SUB") || w.is("FUNCTION") || w.is("PROPERTY") ||
                w.is("DEF")) {
                if (proc >= 0)
                    item_[proc].last = line;
                proc = -1;
            } else if ((w.is("TYPE") || w.is("CLASS")) && depth) {
                item_[outer].last = line;
                outer = proc = -1;
                bare = false;
            }
            continue;
        }
        if (type) {
            if (!w.is("REM"))
                add(line, OL_VAR, 1, w.w, w.len, false);
            continue;
        }
        if (w.is("DECLARE")) {
            if (!w.next() || !w.is("CLASS"))
                continue;
            bare = true;
        }
        bool member = false, body = !bare;
        while (w.is("PUBLIC") || w.is("PRIVATE") || w.is("PROTECTED") ||
               w.is("FRIEND") || w.is("OVERRIDABLE") || w.is("OVERRIDES") ||
               w.is("MUSTOVERRIDE") || w.is("MUSTINHERIT") ||
               w.is("READONLY") || w.is("WRITEONLY")) {
            if (w.is("MUSTOVERRIDE"))
                body = false;
            member = true;
            if (!w.next())
                break;
        }
        if (!w.len)
            continue;
        int kind = w.is("SUB") ? OL_SUB : w.is("FUNCTION") ? OL_FUNCTION
                 : w.is("CLASS") ? OL_CLASS : w.is("TYPE") ? OL_TYPE
                 : w.is("PROPERTY") && depth ? OL_PROPERTY
                 : w.is("DEF") ? OL_DEF : -1;
        if (kind >= 0) {
            if (!w.next() || !isalpha((U8)w.w[0]) ||
                (kind == OL_DEF && (w.len < 3 || !same(w.w, "FN", 2))))
                continue;
            bool block = kind == OL_CLASS || kind == OL_TYPE;
            if (block && depth)
                continue;
            add(line, kind, depth, w.w, w.len, false);
            if (block) {
                outer = n_ - 1;
                proc = -1;
            } else if (kind == OL_DEF) {
                /* one line if there is "=" after the parameters */
                int level = 0;
                for (int i = w.at; i < w.n && body; ++i) {
                    level += w.s[i] == '(' ? 1 : w.s[i] == ')' ? -1 : 0;
                    if (w.s[i] == '=' && !level)
                        body = false;
                }
                if (body)
                    proc = n_ - 1;
            } else if (body) {
                proc = n_ - 1;
            }
            continue;
        }
        if (proc >= 0)
            continue;                   /* its own variables */
        if (member && depth) {
            if (w.is("SHARED"))
                w.next();
            w.at = (int)(w.w - w.s);
            names(w.s + w.at, w.n - w.at, line, OL_VAR, depth);
            continue;
        }
        if (w.is("CONST")) {
            names(w.s + w.at, w.n - w.at, line, OL_CONST, depth);
        } else if (w.is("DIM") || w.is("REDIM") || w.is("COMMON") ||
                   w.is("STATIC")) {
            int at = w.at;
            if (w.next() && (w.is("SHARED") || w.is("PRESERVE")))
                at = w.at;
            while (at < w.n && w.s[at] == ' ')
                ++at;
            if (at < w.n && w.s[at] == '/') {   /* the name of the block */
                for (++at; at < w.n && w.s[at] != '/'; ++at)
                    ;
                ++at;
            }
            if (at < w.n)
                names(w.s + at, w.n - at, line, OL_VAR, depth);
        }
    }
    /* what has no END goes on to the end */
    if (proc >= 0)
        item_[proc].last = t.count() - 1;
    if (outer >= 0)
        item_[outer].last = t.count() - 1;
}

int Outline::of(int line) const
{
    int best = -1;
    for (int i = 0; i < n_ && item_[i].line <= line; ++i)
        best = i;
    return best;
}

int Outline::classOf(int line) const
{
    for (int i = 0; i < n_; ++i)
        if (item_[i].kind == OL_CLASS && item_[i].line <= line &&
            line <= item_[i].last)
            return i;
    return -1;
}

int Outline::find(const char *name) const
{
    int n = strcspn(name, "$%&!#@");
    for (int i = 0; i < n_; ++i) {
        const OutlineItem &o = item_[i];
        if (!o.depth && o.kind <= OL_CLASS &&
            (int)strcspn(o.name, "$%&!#@") == n &&
            same(o.name, name, n))
            return i;
    }
    return -1;
}

} // namespace b16
