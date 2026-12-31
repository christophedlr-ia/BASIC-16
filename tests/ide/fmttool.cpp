/*
 * The lines of a file through the editor's formatter, for fmtcheck.sh:
 *
 *   fmttool format IN OUT     each line formatted, as when it is left
 *   fmttool squeeze IN OUT    the opposite: small letters, no optional blanks
 *   fmttool check FILE...     the errors that the editor would show
 *   fmttool outline FILE      what the Structure panel shows
 */
#include "../../src/bc16/keywords.h"
#include "../../src/ide/format.h"
#include "../../src/ide/help.h"
#include "../../src/ide/outline.h"
#include "../../src/ide/syntax.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using namespace b16;

static bool load(Text &t, const char *name)
{
    FILE *f = fopen(name, "rb");
    if (!f)
        return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    bool ok = t.load(f, n);
    fclose(f);
    return ok;
}

static bool save(Text &t, const char *name)
{
    FILE *f = fopen(name, "wb");
    return f && t.write(f) && fclose(f) == 0;
}

static bool put(Text &t, int line, const char *s, int n)
{
    Pos a, b, end;
    a.set(line, 0);
    b.set(line, t.length(line));
    return t.replace(a, b, s, n, end);
}

/* Blanks beside signs, commas and parentheses, except after a name and
   before "(", and those that part two words */
static int squeeze(const char *s, int n, char *out)
{
    int i = 0, k = 0, state = 0;
    while (i < n && (s[i] == ' ' || s[i] == '\t'))
        out[k++] = s[i++];
    int margin = k;
    while (i < n) {
        TokenKind kind;
        bool data = state == 2;
        int l = nextToken(s, s + i, n - i, kind, state);
        if (memchr(s + i, '_', l) && kind != TK_STRING &&
            kind != TK_COMMENT) {
            memcpy(out + k, s + i, n - i);
            return k + n - i;
        }
        if (s[i] == ' ' && !data && i + l < n && k > margin) {
            const char *sign = "=<>*/\\^+,;";
            if (strchr(sign, s[i + l]) || strchr(sign, out[k - 1])) {
                i += l;
                continue;
            }
        }
        memcpy(out + k, s + i, l);
        if (kind != TK_STRING && kind != TK_COMMENT && !data &&
            findKeyword(s + i, l) != KW_NONE)
            for (int j = 0; j < l; ++j)
                out[k + j] = (char)tolower((unsigned char)out[k + j]);
        k += l;
        i += l;
    }
    return k;
}

/* help FILE DIR: every reserved word has its page, every link leads to one,
   the programs are in order; they are written as DIR/H001.BAS..., and what
   they print as DIR/H001.WANT */
static int help(const char *path, const char *dir)
{
    static const char *const words[] = {
#define KW(id, text) text,
#include "../../src/bc16/kwlist.h"
#undef KW
        "CLASS", "NEW", "ME", "NOTHING", "SET", "FINALIZE", "PUBLIC",
        "PRIVATE", "PROTECTED", "PROPERTY", "READONLY", "WRITEONLY",
        "INHERITS", "MUSTINHERIT", "MUSTOVERRIDE", "OVERRIDABLE",
        "OVERRIDES", "MYBASE", "TYPEOF", "TRY", "CATCH", "FINALLY", "THROW",
        "WHEN", "CURRENCY"
    };
    static char out[LINE_ROOM];
    Help h;
    FILE *f = fopen(path, "rb"), *w = 0;
    int bad = 0, made = 0, i, k, n;
    if (!f || !h.load(f))
        return 2;
    fclose(f);
    for (i = 0; i < sizeof words / sizeof words[0]; ++i)
        if (h.find(words[i], strlen(words[i]), true) < 0) {
            printf("no page about %s\n", words[i]);
            ++bad;
        }
    for (i = 1; i < h.count(); ++i)
        if (strcmp(h.name(i), h.name(i - 1)) == 0) {
            printf("two pages about %s\n", h.name(i));
            ++bad;
        }
    for (i = 0; i < h.pages(); ++i) {
        const HelpPage &g = h.page(i);
        char last = 0;
        for (k = 0; k < g.count; ++k) {
            const char *s = h.line(g.first + k), *q;
            char name[100];
            if (strlen(s) > 72) {
                printf("%s: too long: %s\n", g.title, s);
                ++bad;
            }
            if (*s == '|') {
                if (last != '|') {
                    if (w)
                        fclose(w);
                    sprintf(name, "%s/H%03d.BAS", dir, ++made);
                    if ((w = fopen(name, "w")) == 0)
                        return 2;
                }
                s += s[1] ? 2 : 1;
                fprintf(w, "%s\n", s);
                Text t;
                Pos a, e;
                int at, col;
                a.set(0, 0);
                t.replace(a, a, s, strlen(s), e);
                q = checkLine(t, 0, at, col);
                if (q || formatLine(t, 0, out, n)) {
                    printf("%s: %s: %s\n", g.title,
                           q ? q : "not in order", s);
                    ++bad;
                }
                last = '|';
                continue;
            }
            if (*s == '>') {
                if (last == '|') {
                    fclose(w);
                    sprintf(name, "%s/H%03d.WANT", dir, made);
                    if ((w = fopen(name, "w")) == 0)
                        return 2;
                }
                fprintf(w, "%s\n", s + (s[1] ? 2 : 1));
                last = '>';
                continue;
            }
            last = 0;
            for (; (s = strchr(s, '{')) != 0; s = q)
                if ((q = strchr(s, '}')) == 0 ||
                    h.find(s + 1, (int)(q - s) - 1) < 0) {
                    printf("%s: no page: %s\n", g.title, s);
                    ++bad;
                    if (!q)
                        break;
                }
        }
    }
    if (w)
        fclose(w);
    printf("%d pages, %d names, %d programs\n", h.pages(), h.count(), made);
    return bad != 0;
}

int main(int argc, char **argv)
{
    static char out[2048];
    int n, i, bad = 0;
    if (argc < 3)
        return 2;
    if (strcmp(argv[1], "help") == 0 && argc == 4)
        return help(argv[2], argv[3]);
    if (strcmp(argv[1], "check") == 0) {
        for (int a = 2; a < argc; ++a) {
            Text t;
            if (!load(t, argv[a]))
                return 2;
            for (i = 0; i < t.count(); ++i) {
                int at, col, first, last;
                joinedLines(t, i, first, last);
                const char *e = i == last ? checkLine(t, i, at, col) : 0;
                if (e) {
                    printf("%s(%d,%d): %s: %.*s\n", argv[a], at + 1, col + 1,
                           e, t.length(i), t.line(i));
                    ++bad;
                }
            }
        }
        return bad != 0;
    }
    Text t;
    if (!load(t, argv[2]))
        return 2;
    if (strcmp(argv[1], "outline") == 0) {
        Outline o;
        o.scan(t);
        for (i = 0; i < o.count(); ++i) {
            o.item(i, out, sizeof out);
            printf("%d-%d %s\n", o.at(i).line + 1, o.at(i).last + 1, out);
        }
        return 0;
    }
    if (argc < 4)
        return 2;
    bool format = strcmp(argv[1], "format") == 0;
    for (i = 0; i < t.count(); ++i) {
        if (format ? formatLine(t, i, out, n)
                   : (n = squeeze(t.line(i), t.length(i), out)) >= 0) {
            if (!put(t, i, out, n))
                return 2;
            /* once more: nothing is left to do */
            if (format && formatLine(t, i, out, n)) {
                printf("%s(%d): formatted twice\n", argv[2], i + 1);
                ++bad;
            }
        }
    }
    return !save(t, argv[3]) || bad;
}
