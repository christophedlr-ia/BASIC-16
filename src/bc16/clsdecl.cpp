/*
 * BASIC-16 - declarations of classes (see clsdecl.h).
 */
#include "clsdecl.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

const char declMark[] = "' Written by BC16 /ZB";

typedef unsigned char U8;

ClassDecls::ClassDecls() : out_(0), used_(0), size_(0), failed_(false),
    classes_(0), inClass_(false), inProperty_(false),
    abstract_(false), end_(0)
{
    memset(types_, '!', sizeof types_);
}

ClassDecls::~ClassDecls()
{
    free(out_);
}

void ClassDecls::put(const char *s, int n)
{
    if (used_ + n + 1 > size_) {
        char *p = (char *)realloc(out_, size_ + n + 1024);
        if (!p) {
            failed_ = true;
            return;
        }
        out_ = p;
        size_ += n + 1024;
    }
    memcpy(out_ + used_, s, n);
    used_ += n;
    out_[used_] = '\0';
}

void ClassDecls::put(const char *s)
{
    put(s, (int)strlen(s));
}

static bool nameChar(char c)
{
    return isalnum((U8)c) || c == '.' || c == '_';
}

/* s begins with this word: what follows it, else 0 */
static char *word(char *s, const char *w)
{
    while (*w)
        if (toupper((U8)*s++) != *w++)
            return 0;
    if (nameChar(*s) || (*s && strchr("$%&!#@", *s)))
        return 0;
    while (*s == ' ' || *s == '\t')
        ++s;
    return s;
}

bool ClassDecls::read(Source &src)
{
    int len, used = 0;
    bool cut;
    while (src.readLine(line_ + used, LINE - used, &len, &cut)) {
        /* the statements of the line, without remarks */
        char *s = line_, *p = line_;
        bool quoted = false, more = false;
        for (;; ++p) {
            if (*p == '"')
                quoted = !quoted;
            bool end = !*p || (!quoted && *p == '\'');
            if (end || (!quoted && *p == ':')) {
                if (end) {
                    /* a line that goes on with the next one */
                    char *e = p;
                    while (e > line_ && isspace((U8)e[-1]))
                        --e;
                    more = !*p && !quoted && e > line_ && e[-1] == '_' &&
                           (e - 1 == line_ || !nameChar(e[-2])) &&
                           e - line_ < LINE - 2;
                    if (more) {
                        used = (int)(e - 1 - line_);
                        break;
                    }
                }
                *p = '\0';
                while (*s == ' ' || *s == '\t')
                    ++s;
                char *e = p;
                while (e > s && isspace((U8)e[-1]))
                    *--e = '\0';
                if (word(s, "REM"))
                    end = true;
                else if (*s)
                    statement(s);
                if (end)
                    break;
                s = p + 1;
            }
        }
        if (!more)
            used = 0;
        else if (s != line_) {
            /* only the last statement is not complete */
            used -= (int)(s - line_);
            memmove(line_, s, used);
        }
    }
    return !failed_;
}

/* DEFINT A-C, X */
void ClassDecls::defType(const char *s, char type)
{
    while (*s) {
        while (*s && !isalpha((U8)*s))
            ++s;
        if (!*s)
            break;
        int a = toupper((U8)*s++) - 'A', b = a;
        while (*s == ' ')
            ++s;
        if (*s == '-') {
            do
                ++s;
            while (*s == ' ');
            if (isalpha((U8)*s))
                b = toupper((U8)*s++) - 'A';
        }
        for (; a <= b; ++a)
            types_[a] = type;
        while (*s && *s != ',')
            ++s;
    }
}

void ClassDecls::statement(char *s)
{
    static const struct {
        const char *name;
        char type;
    } defs[] = { { "DEFINT", '%' }, { "DEFLNG", '&' }, { "DEFSNG", '!' },
                 { "DEFDBL", '#' }, { "DEFCUR", '@' }, { "DEFSTR", '$' } };
    char *p;
    if (end_) {
        if ((p = word(s, "END")) != 0 && word(p, end_))
            end_ = 0;
        return;
    }
    if (inClass_) {
        member(s);
        return;
    }
    for (int i = 0; i < 6; ++i)
        if ((p = word(s, defs[i].name)) != 0) {
            defType(p, defs[i].type);
            return;
        }
    p = word(s, "MUSTINHERIT");
    p = word(p ? p : s, "CLASS");
    if (p && (isalpha((U8)*p))) {
        put("DECLARE ");
        put(s);
        put("\n");
        ++classes_;
        inClass_ = true;
    }
}

/* What a declaration keeps: fields as they are, the first lines of the
   procedures */
void ClassDecls::member(char *s)
{
    char *p = word(s, "END"), *q = s, *t;
    bool mustOverride = false;
    if (p && word(p, "CLASS")) {
        put("END CLASS\n");
        inClass_ = inProperty_ = false;
        return;
    }
    if (p && word(p, "PROPERTY")) {
        put("  END PROPERTY\n");
        inProperty_ = false;
        return;
    }
    if (inProperty_) {
        bool get = word(s, "GET") != 0;
        if (get || word(s, "SET")) {
            put(get ? "    GET\n" : "    SET\n");
            if (!abstract_)
                end_ = get ? "GET" : "SET";
        }
        return;
    }
    put("  ");
    for (;;) {
        static const char *const before[] = { "PUBLIC", "PRIVATE",
            "PROTECTED", "OVERRIDABLE", "OVERRIDES", "MUSTOVERRIDE",
            "READONLY", "WRITEONLY" };
        int i;
        for (i = 0; i < 8 && (t = word(q, before[i])) == 0; ++i)
            ;
        if (i == 8)
            break;
        mustOverride = mustOverride || i == 5;
        q = t;
    }
    bool sub = word(q, "SUB") != 0, function = word(q, "FUNCTION") != 0;
    if (sub || function) {
        p = word(q, sub ? "SUB" : "FUNCTION");
        put(s, (int)(p - s));
        heading(p, function);
        if (!mustOverride)
            end_ = sub ? "SUB" : "FUNCTION";
    } else {
        if (word(q, "PROPERTY") || word(q, "INHERITS")) {
            put(s);
            inProperty_ = word(q, "PROPERTY") != 0;
            abstract_ = mustOverride;
        } else {
            t = word(q, "DIM");
            q = t ? t : q;
            put(s, (int)(q - s));
            list(q);
        }
    }
    put("\n");
}

/* Parameters or fields: name[suffix] [(bounds)] [AS type], ... */
void ClassDecls::list(char *p)
{
    for (;;) {
        char *e = p, *n, *name;
        int depth = 0;
        while (*e && (depth || *e != ',')) {
            depth += *e == '(' ? 1 : *e == ')' ? -1 : 0;
            ++e;
        }
        bool last = !*e;
        *e = '\0';
        while (*p == ' ' || *p == '\t')
            ++p;
        name = word(p, "BYVAL");
        if (!name)
            name = word(p, "SEG");
        if (!name)
            name = p;
        for (n = name; nameChar(*n); ++n)
            ;
        bool plain = n > name && !(*n && strchr("$%&!#@", *n));
        /* AS after the name, or after its () */
        char *as = n;
        while (*as && (depth || *as == ' ' || *as == '\t' || *as == '(')) {
            depth += *as == '(' ? 1 : *as == ')' ? -1 : 0;
            ++as;
        }
        if (word(as, "AS"))
            plain = false;
        put(p, (int)(n - p));
        if (plain)
            put(&types_[(toupper((U8)*name) - 'A') % 26], 1);
        char *t = e;
        while (t > n && (t[-1] == ' ' || t[-1] == '\t'))
            --t;
        put(n, (int)(t - n));
        if (last)
            return;
        put(", ");
        p = e + 1;
    }
}

/* name [(parameters)] [AS type] [STATIC]: a name without a type gets the
   suffix that DEFINT... gives it here */
void ClassDecls::heading(char *s, bool function)
{
    char *p = s;
    while (nameChar(*p))
        ++p;
    bool typed = *p && strchr("$%&!#@", *p) != 0;
    if (typed)
        ++p;
    put(s, (int)(p - s));
    char *close = strrchr(p, ')'), *rest = close ? close + 1 : p;
    while (*rest == ' ' || *rest == '\t')
        ++rest;
    if (word(rest, "STATIC"))
        *rest = '\0';
    if (function && !typed && !word(rest, "AS"))
        put(&types_[(toupper((U8)*s) - 'A') % 26], 1);
    char *open = strchr(p, '(');
    if (open && close && open < close) {
        put(" (");
        *close = '\0';
        list(open + 1);
        put(")");
    }
    if (*rest) {
        put(" ");
        int n = (int)strlen(rest);
        put(rest, n);
    }
}

} // namespace b16
