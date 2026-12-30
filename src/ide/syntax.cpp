/*
 * IDE16 - words of BASIC (see syntax.h). The reserved words are those of the
 * compiler; those of the VB extensions are not reserved, so a name may be the
 * same: they are taken as names after a point or before =.
 */
#include "syntax.h"
#include "../bc16/keywords.h"

#include <ctype.h>
#include <string.h>

namespace b16 {

typedef unsigned char U8;

static const char vbWords[] =
    " CATCH CLASS FINALIZE FINALLY FRIEND INHERITS ISNOT ME MUSTINHERIT"
    " MUSTOVERRIDE MYBASE MYCLASS NEW NOTHING OVERRIDABLE OVERRIDES PRIVATE"
    " PROPERTY PROTECTED PUBLIC READONLY THROW TRY TYPEOF WHEN WRITEONLY ";
static const char types[] =
    " ANY CURRENCY DOUBLE INTEGER LONG OBJECT SINGLE STRING ";

bool isWordChar(char c)
{
    return isalnum((U8)c) || c == '_' || (U8)c >= 128;
}

/* In capitals between two spaces, in a list */
static bool in(const char *list, const char *w, int n)
{
    char b[20];
    if (n > 16)
        return false;
    b[0] = ' ';
    for (int i = 0; i < n; ++i)
        b[i + 1] = (char)toupper((U8)w[i]);
    b[n + 1] = ' ';
    b[n + 2] = '\0';
    return strstr(list, b) != 0;
}

enum { S_START, S_REST, S_DATA };       /* START: of a statement */

int nextToken(const char *line, const char *s, int n, TokenKind &kind,
              int &state)
{
    int i = 1;
    char c = *s;
    kind = TK_TEXT;
    if (c == ' ' || c == '\t') {
        while (i < n && (s[i] == ' ' || s[i] == '\t'))
            ++i;
        return i;
    }
    if (c == '\'' && state != S_DATA) {
        kind = TK_COMMENT;
        return n;
    }
    if (c == '"') {
        kind = TK_STRING;
        while (i < n && s[i] != '"')
            ++i;
        return i < n ? i + 1 : n;
    }
    if (c == ':') {
        state = S_START;
        return 1;
    }
    if (state == S_DATA) {
        while (i < n && s[i] != ':' && s[i] != '"')
            ++i;
        return i;
    }
    bool point = s > line && s[-1] == '.';
    if (isdigit((U8)c) || (c == '.' && n > 1 && isdigit((U8)s[1]) &&
                           !(s > line && isWordChar(s[-1])))) {
        kind = TK_NUMBER;
        while (i < n && (isdigit((U8)s[i]) || s[i] == '.'))
            ++i;
        if (i < n && strchr("eEdD", s[i])) {
            int k = i + 1;
            if (k < n && (s[k] == '+' || s[k] == '-'))
                ++k;
            if (k < n && isdigit((U8)s[k])) {
                i = k;
                while (i < n && isdigit((U8)s[i]))
                    ++i;
            }
        }
        if (i < n && strchr("%&!#@", s[i]))
            ++i;
        /* (a line number leaves the start of a statement) */
        return i;
    }
    if (c == '&' && n > 1 && strchr("hHoO", s[1])) {
        kind = TK_NUMBER;
        i = 2;
        while (i < n && isxdigit((U8)s[i]))
            ++i;
        if (i < n && (s[i] == '&' || s[i] == '%'))
            ++i;
        return i;
    }
    if (!isWordChar(c)) {
        if (state == S_START && c != '(')
            state = S_REST;
        return 1;
    }
    while (i < n && isWordChar(s[i]))
        ++i;
    int len = i;
    if (i < n && strchr("$%&!#@", s[i]))
        ++i;
    bool start = state == S_START;
    state = S_REST;
    if (point)
        return i;
    if (in(types, s, len) && i == len) {
        /* STRING$, INTEGER: a type only after AS */
        kind = TK_TYPE;
        return i;
    }
    if (findKeyword(s, i)) {
        kind = TK_KEYWORD;
        if (len == 3 && in(" REM ", s, 3)) {
            kind = TK_COMMENT;
            return n;
        }
        if (len == 4 && in(" DATA ", s, 4) && start)
            state = S_DATA;
        if ((len == 4 && in(" THEN ELSE ", s, 4)))
            state = S_START;
        return i;
    }
    if (i == len && in(vbWords, s, len)) {
        int k = i;
        while (k < n && s[k] == ' ')
            ++k;
        if (k == n || s[k] != '=')
            kind = TK_KEYWORD;
    }
    return i;
}

} // namespace b16
