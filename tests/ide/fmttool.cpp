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

int main(int argc, char **argv)
{
    static char out[2048];
    int n, i, bad = 0;
    if (argc < 3)
        return 2;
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
