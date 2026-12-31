/*
 * IDE16 - formatting and checking of lines (see format.h).
 */
#include "format.h"
#include "syntax.h"
#include "../bc16/parser.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

enum { JOINED = LEX_MAX_SEGMENTS };

/* Where "_" ends the line, for the compiler; -1: nowhere */
static int joinAt(const char *s, int n)
{
    int i = 0, state = 0;
    while (i < n) {
        TokenKind k;
        int l = nextToken(s, s + i, n - i, k, state);
        const char *u = k == TK_STRING || k == TK_COMMENT || state == 2 ? 0
                      : (const char *)memchr(s + i, '_', l);
        if (u)
            return (int)(u - s);
        i += l;
    }
    return -1;
}

void joinedLines(const Text &t, int line, int &first, int &last)
{
    first = last = line;
    while (first > 0 && line - first < JOINED &&
           joinAt(t.line(first - 1), t.length(first - 1)) >= 0)
        --first;
    while (last + 1 < t.count() && last - first < JOINED &&
           joinAt(t.line(last), t.length(last)) >= 0)
        ++last;
}

/* ------------------------------------------------------------------ */
/* The same words? */

/* ? is PRINT, for QBX's editor and not for the compiler */
static char *copyLines(const Text &t, int first, int last, int which,
                       const char *instead, int len)
{
    int size = 1, i;
    for (i = first; i <= last; ++i)
        size += t.length(i) * 7 + 1 + (i == which ? len * 7 : 0);
    char *b = (char *)malloc(size), *p = b;
    if (!b)
        return 0;
    for (i = first; i <= last; ++i) {
        const char *s = i == which && instead ? instead : t.line(i);
        int n = i == which && instead ? len : t.length(i), k = 0, state = 0;
        while (k < n) {
            TokenKind kind;
            bool start = state == 0;
            int l = nextToken(s, s + k, n - k, kind, state);
            if (start && s[k] == '?' && l == 1) {
                memcpy(p, " PRINT ", 7);
                p += 7;
            } else {
                memcpy(p, s + k, l);
                p += l;
            }
            k += l;
        }
        *p++ = '\n';
    }
    *p = '\0';
    return b;
}

static bool sameText(const char *a, int n, const char *b, int m)
{
    return n == m && memcmp(a, b, n) == 0;
}

static bool sameName(const Token &x, const Token &y)
{
    for (int i = 0; i < x.len; ++i)
        if (i >= y.len || toupper((unsigned char)x.text[i]) !=
                          toupper((unsigned char)y.text[i]))
            return false;
    return x.len == y.len;
}

static bool sameWords(const char *a, const char *b)
{
    StringSource sa(a), sb(b);
    Diag da, db;
    da.setEcho(false);
    db.setEcho(false);
    Lexer *la = new Lexer(sa, da), *lb = new Lexer(sb, db);
    bool same = la && lb;
    while (same) {
        const Token &x = la->next(), &y = lb->next();
        same = x.kind == y.kind && x.keyword == y.keyword &&
               x.suffix == y.suffix && x.ntype == y.ntype &&
               x.ival == y.ival && x.line == y.line &&
               (x.kind == T_KEYWORD || sameText(x.text, x.len, y.text, y.len) ||
                (x.kind == T_IDENT && sameName(x, y)));
        if (x.kind == T_EOF || !same)
            break;
        if (x.keyword == KW_DATA) {
            const char *p, *q;
            int n, m;
            la->rawStatement(&p, &n);
            lb->rawStatement(&q, &m);
            same = sameText(p, n, q, m);
        }
    }
    same = same && da.severeCount() == db.severeCount();
    delete la;
    delete lb;
    return same;
}

/* ------------------------------------------------------------------ */
/* Formatting */

static bool in(const char *list, const char *w, int n)
{
    char b[16];
    if (n > 12)
        return false;
    b[0] = ' ';
    for (int i = 0; i < n; ++i)
        b[i + 1] = (char)toupper((unsigned char)w[i]);
    b[n + 1] = ' ';
    b[n + 2] = '\0';
    return strstr(list, b) != 0;
}

enum Before { B_START, B_OPERAND, B_OPERATOR, B_WORD, B_OTHER };

/* Reads one line after another of a statement */
class Formatter {
public:
    Formatter() : state_(0), before_(B_START), depth_(0), minus_(false),
        as_(false) {}
    /* False: too long */
    bool line(const char *s, int n);
    char out[LINE_ROOM * 2];
    int n;
private:
    void add(const char *s, int l);
    void blank();
    void word(const char *s, int l, int left, TokenKind k, bool upper);
    int state_;
    Before before_;                     /* what comes before */
    int depth_;
    bool minus_;                        /* outside parentheses, "-" is not
                                           an operator: LINE, DEFINT */
    bool as_;
};

void Formatter::add(const char *s, int l)
{
    if (n + l < (int)sizeof out) {
        memcpy(out + n, s, l);
        n += l;
    }
}

/* One, unless there is one or the line begins */
void Formatter::blank()
{
    if (n && out[n - 1] != ' ' && out[n - 1] != '\t')
        add(" ", 1);
}

void Formatter::word(const char *s, int l, int left, TokenKind kind,
                     bool start)
{
    static const char spaced[] =
        " IF ELSEIF WHILE UNTIL AND OR NOT XOR EQV IMP MOD THEN ELSE TO CASE"
        " PRINT LPRINT IS LOOP DO ";
    static const char values[] =
        " RND TIMER ERR ERL CSRLIN INKEY$ DATE$ TIME$ COMMAND$ FREEFILE"
        " ERDEV ERDEV$ DIR$ FRE ";
    bool reserved = findKeyword(s, l) != KW_NONE;
    bool point = n && out[n - 1] == '.';
    /* (the words of the VB extensions may be names) */
    bool upper = !point && (reserved || (kind == TK_TYPE && as_));
    if (!upper && !point && kind == TK_KEYWORD && !as_) {
        int k = l;
        while (k < left && s[k] == ' ')
            ++k;
        upper = k == left || (s[k] != '(' && s[k] != '.' && s[k] != ',') ||
                in(" ME MYBASE MYCLASS NOTHING CATCH ", s, l);
    }
    if (!point && n && (out[n - 1] == ')' || out[n - 1] == '"' ||
                        isWordChar(out[n - 1])))
        blank();
    int at = n;
    add(s, l);
    if (upper)
        for (; at < n; ++at)
            out[at] = (char)toupper((unsigned char)out[at]);
    as_ = in(" AS ", s, l);
    if (start)
        minus_ = in(" LINE GET PUT VIEW WINDOW DEFINT DEFLNG DEFSNG DEFDBL"
                    " DEFCUR DEFSTR ", s, l);
    if (!reserved || point) {
        before_ = B_OPERAND;
        return;
    }
    before_ = in(values, s, l) ? B_OPERAND : B_WORD;
    if (l < left && ((s[l] == '(' && in(spaced, s, l)) || s[l] == '"'))
        blank();
}

bool Formatter::line(const char *s, int len)
{
    int i = 0, end = joinAt(s, len);
    n = 0;
    if (end < 0)
        end = len;
    while (i < end) {
        TokenKind k;
        bool start = state_ == 0;
        int l = nextToken(s, s + i, end - i, k, state_), left = end - i;
        char c = s[i], next = i + l < end ? s[i + l] : '\0';
        const char *t = s + i;
        if (c == ' ' || c == '\t' || state_ == 2 && !start &&
                                     !isWordChar(c)) {
            add(t, l);                  /* blanks; the text of DATA */
        } else if (k == TK_COMMENT) {
            if (c == '\'') {
                blank();
                add(t, l);
            } else {
                int at = n;
                add(t, l);
                memcpy(out + at, "REM", 3);
            }
        } else if (k == TK_STRING) {
            if (before_ == B_OPERAND && n && out[n - 1] != ' ' &&
                out[n - 1] != '\t' && out[n - 1] != '(')
                blank();
            add(t, l);
            before_ = B_OPERAND;
        } else if (k == TK_NUMBER) {
            if (n && isWordChar(out[n - 1]))
                blank();
            add(t, l);
            if (start)                  /* the number of the line */
                before_ = B_START;
            else
                before_ = B_OPERAND;
        } else if (isWordChar(c)) {
            if (state_ == 2 && !start) {        /* in DATA */
                add(t, l);
            } else if (t[l - 1] == '#' && l > 1 &&
                       findKeyword(t, l - 1) != KW_NONE) {
                word(t, l - 1, left, TK_KEYWORD, start);
                blank();                /* PRINT#1 */
                add("#", 1);
                before_ = B_OTHER;
            } else {
                word(t, l, left, k, start);
            }
            /* after THEN, ELSE */
            if (state_ == 0)
                before_ = B_START;
        } else if (c == ':') {
            add(t, 1);
            before_ = B_START;
            minus_ = as_ = false;
            depth_ = 0;
            if (next && next != ' ' && next != '\t' && next != ':')
                blank();
        } else if (c == '?' && start) {
            if (n && isWordChar(out[n - 1]))
                blank();
            add("PRINT", 5);
            before_ = B_WORD;
            if (next)
                blank();
        } else if (strchr("<>=*/\\^+-", c)) {
            bool sign = c == '+' || c == '-';
            if (sign && (before_ != B_OPERAND || (minus_ && !depth_))) {
                if (before_ == B_WORD && n && isWordChar(out[n - 1]))
                    blank();
                add(t, 1);
                if (before_ == B_OPERAND)
                    before_ = B_OTHER;
            } else {
                blank();
                add(t, 1);
                if (strchr("<>=", c))
                    while (i + l < end && strchr("<>=", s[i + l])) {
                        add(s + i + l, 1);
                        ++l;
                    }
                if (i + l < end && s[i + l] != ' ' && s[i + l] != '\t')
                    blank();
                before_ = B_OPERATOR;
            }
        } else {
            add(t, l);
            depth_ += c == '(' ? 1 : c == ')' ? -1 : 0;
            if (c == ')')
                before_ = B_OPERAND;
            else if (c != '.')
                before_ = B_OTHER;
            if ((c == ',' || c == ';') && next && !strchr(" \t,;:)'", next))
                blank();
            as_ = false;
        }
        i += l;
    }
    add(s + end, len - end);
    return n < LINE_ROOM - 2;
}

bool formatLine(const Text &t, int line, char *out, int &n)
{
    int first, last, i;
    bool ok = true;
    if (!t.length(line))
        return false;
    joinedLines(t, line, first, last);
    Formatter *f = new Formatter;
    if (!f)
        return false;
    for (i = first; i <= line; ++i)
        ok = f->line(t.line(i), t.length(i));
    ok = ok && !(f->n == t.length(line) &&
                 memcmp(f->out, t.line(line), f->n) == 0);
    if (ok) {
        char *a = copyLines(t, first, last, -1, 0, 0);
        char *b = copyLines(t, first, last, line, f->out, f->n);
        ok = a && b && sameWords(a, b);
        free(a);
        free(b);
    }
    if (ok) {
        n = f->n;
        memcpy(out, f->out, n);
    }
    delete f;
    return ok;
}

/* ------------------------------------------------------------------ */
/* Checking */

/* Those that say something about the line alone; the others may come from
   what is around it */
static bool ofLine(DiagCode c)
{
    switch (c) {
    case D_INVALID_CHAR: case D_ILLEGAL_TYPE_CHAR_NUM: case D_OVERFLOW_NUM:
    case D_LINE_TOO_LONG: case D_SYNTAX: case D_STMT_UNRECOGNIZABLE:
    case D_EQUAL_MISSING: case D_RPAREN_MISSING: case D_LPAREN_MISSING:
    case D_MINUS_MISSING: case D_THEN_MISSING: case D_TO_MISSING:
    case D_AS_MISSING: case D_COMMA_MISSING: case D_LABEL_MISSING:
    case D_FOR_VAR_ILLEGAL: case D_VAR_REQUIRED: case D_IDENT_EXPECTED:
    case D_SUB_NAME_ILLEGAL: case D_FN_NAME_ILLEGAL: case D_DEFTYPE_ILLEGAL:
        return true;
    }
    return false;
}

/* A block that the rest of the file would end */
static bool open(DiagCode c)
{
    switch (c) {
    case D_TYPE_EOF: case D_SUB_WITHOUT_END: case D_DEF_WITHOUT_END:
    case D_FOR_WITHOUT_NEXT: case D_DO_WITHOUT_LOOP:
    case D_WHILE_WITHOUT_WEND: case D_IF_WITHOUT_ENDIF:
    case D_SELECT_WITHOUT_END: case D_CLASS_WITHOUT_END:
    case D_PROP_WITHOUT_END: case D_TRY_WITHOUT_END:
    case D_TRY_WITHOUT_CATCH:
        return true;
    }
    return false;
}

/* The first error in "text", after "before"; D_COUNT: none. all: also those
   that come from what is around the line */
static DiagCode parse(const char *before, const char *text, DiagRecord &r,
                      bool all = false)
{
    int skip = 0, lines = 0, k = strlen(before);
    char *b = (char *)malloc(k + strlen(text) + 1);
    if (!b)
        return D_COUNT;
    strcpy(b, before);
    strcpy(b + k, text);
    while (k)
        skip += before[--k] == '\n';
    while (text[k])
        lines += text[k++] == '\n';
    DiagCode found = D_COUNT;
    StringSource src(b);
    Diag diag;
    diag.setEcho(false);
    Lexer *lx = new Lexer(src, diag);
    Parser *p = lx ? new Parser(*lx, diag) : 0;
    Stmt *s;
    if (p)
        while (p->parseLine(&s))
            ;
    for (k = 0; k < diag.recordCount() && found == D_COUNT; ++k)
        if ((all ? !open(diag.record(k).code) : ofLine(diag.record(k).code)) &&
            diag.record(k).line > skip &&
            diag.record(k).line <= skip + lines) {
            r = diag.record(k);
            r.line -= skip;
            found = r.code;
        }
    delete p;
    delete lx;
    free(b);
    return found;
}

/* DECLARE SUB for the names that begin a statement: they may be calls; the
   classes after NEW and the like */
static void calls(const char *text, char *out, int size, bool subs)
{
    int i = 0, n = strlen(text), state = 0, used = 0;
    bool named = false;                 /* a class comes now */
    out[0] = '\0';
    while (i < n) {
        TokenKind k;
        bool start = state == 0;
        int l = nextToken(text, text + i, n - i, k, state);
        if (text[i] == '\n')
            break;
        if (isWordChar(text[i])) {
            if (named && used + l + 32 < size)
                used += sprintf(out + used, "DECLARE CLASS %.*s\nEND CLASS\n",
                                l, text + i);
            named = in(" NEW IS ISNOT AS INHERITS ", text + i, l);
        }
        if (subs && start && isalpha((unsigned char)text[i]) &&
            !findKeyword(text + i, l) && used + l + 16 < size) {
            /* not A = 1, A(1) = 1, A(1).X = 1; nor A.X, a method */
            int e = i + l, depth = 0;
            while (e < n && text[e] == ' ')
                ++e;
            if (e < n && text[e] == '(')
                do
                    depth += text[e] == '(' ? 1 : text[e] == ')' ? -1 : 0;
                while (++e < n && depth);
            while (e < n && text[e] == ' ')
                ++e;
            if (text[e] != '=' && text[e] != '.')
                used += sprintf(out + used, "DECLARE SUB %.*s\n", l,
                                text + i);
        }
        i += l;
    }
}

const char *checkLine(const Text &t, int line, int &at, int &col)
{
    static const char *const around[] = {
        "SUB ZZ\n", "TYPE ZZ\n", "CLASS ZZ\n", "CLASS ZZ\nSUB ZY\n",
        "CLASS ZZ\nPROPERTY ZY AS INTEGER\n",
        "CLASS ZZ\nPROPERTY ZY AS INTEGER\nGET\n",
        "CLASS ZZ\nPROPERTY ZY AS INTEGER\nSET(V%)\n", "DECLARE CLASS ZZ\n",
        "SELECT CASE 1\n", "TRY\n"
    };
    static char before[1024];
    int first, last, i;
    DiagRecord r, other;
    joinedLines(t, line, first, last);
    if (joinAt(t.line(last), t.length(last)) >= 0)
        return 0;                       /* not finished */
    char *text = copyLines(t, first, last, -1, 0, 0);
    if (!text)
        return 0;
    DiagCode c = parse("", text, r);
    /* with and without the words that may be names of procedures */
    for (int subs = 1; subs >= 0 && c != D_COUNT; --subs) {
        calls(text, before, sizeof before - 64, subs != 0);
        int n = strlen(before);
        if (n) {
            /* what is wrong in a call says more than "Equal sign missing" */
            DiagCode d = parse(before, text, other);
            if (d == D_COUNT || (subs && c == D_EQUAL_MISSING)) {
                c = d;
                r = other;
            }
        }
        for (i = 0; i < sizeof around / sizeof around[0] && c != D_COUNT;
             ++i) {
            strcpy(before + n, around[i]);
            if (parse(before, text, other, true) == D_COUNT)
                c = D_COUNT;
        }
    }
    free(text);
    if (c == D_COUNT)
        return 0;
    at = first + r.line - 1;
    col = r.col - 1;
    if (at > last)
        at = last;
    return Diag::text(c);
}

} // namespace b16
