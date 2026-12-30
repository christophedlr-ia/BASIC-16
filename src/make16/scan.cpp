/*
 * MAKE16 - dependencies (see scan.h).
 */
#include "scan.h"
#include "../common/include.h"

#include <ctype.h>
#include <string.h>

namespace b16 {

typedef unsigned char U8;

enum { DEPTH = 8, LINE = 512 };

Sum addSum(Sum s, const void *data, int n)
{
    const U8 *p = (const U8 *)data;
    s = ~s & 0xFFFFFFFFUL;
    while (n-- > 0) {
        s ^= *p++;
        for (int i = 0; i < 8; ++i)
            s = s & 1 ? s >> 1 ^ 0xEDB88320UL : s >> 1;
    }
    return ~s & 0xFFFFFFFFUL;
}

/* The next word in capitals; 0: none. Strings are left out; ' ends */
static const char *nextWord(const char *p, char *w, int size)
{
    for (;;) {
        while (*p && !isalnum((U8)*p) && *p != '"' && *p != '\'' && *p != ':')
            ++p;
        if (*p != '"')
            break;
        ++p;
        while (*p && *p != '"')
            ++p;
        if (*p)
            ++p;
    }
    int n = 0;
    if (!*p || *p == '\'')
        return 0;
    if (*p == ':') {
        strcpy(w, ":");
        return p + 1;
    }
    for (; isalnum((U8)*p) || *p == '.' || *p == '$'; ++p)
        if (n < size - 1)
            w[n++] = (char)toupper((U8)*p);
    w[n] = '\0';
    return p;
}

static bool in(const char *const *list, const char *w)
{
    while (*list && strcmp(*list, w) != 0)
        ++list;
    return *list != 0;
}

/* '$INCLUDE: 'NAME' */
static void metacommand(const char *p, char *include, int size)
{
    static const char inc[] = "$INCLUDE";
    while (*p == ' ' || *p == '\t')
        ++p;
    if (*p != '$')
        return;
    for (; *p; ++p) {
        int i = 0;
        while (inc[i] && toupper((U8)p[i]) == inc[i])
            ++i;
        if (!inc[i]) {
            const char *a = strchr(p, '\''), *b = a ? strchr(a + 1, '\'') : 0;
            if (b && b - a - 1 < size) {
                memcpy(include, a + 1, b - a - 1);
                include[b - a - 1] = '\0';
            }
            return;
        }
    }
}

void scanLine(const char *line, Scan &s, char *include, int size)
{
    static const char *const events[] = { "COM", "KEY", "PEN", "PLAY",
        "SIGNAL", "STRIG", "TIMER", "UEVENT", 0 };
    char w[20], next[20];
    const char *p = line, *q;
    include[0] = '\0';
    while ((q = nextWord(p, w, sizeof w)) != 0) {
        p = q;
        if (strcmp(w, "REM") == 0) {
            metacommand(p, include, size);
            return;
        }
        if (strcmp(w, "ON") == 0) {
            q = nextWord(p, next, sizeof next);
            if (q && strcmp(next, "LOCAL") == 0)
                q = nextWord(q, next, sizeof next);
            if (q && strcmp(next, "ERROR") == 0)
                s.needsE = true;
            if (q && in(events, next))
                while ((q = nextWord(q, next, sizeof next)) != 0 &&
                       strcmp(next, ":") != 0)
                    if (strcmp(next, "GOSUB") == 0)
                        s.needsV = true;
        } else if (strcmp(w, "RESUME") == 0) {
            q = nextWord(p, next, sizeof next);
            if (!q || !strcmp(next, ":") || !strcmp(next, "NEXT") ||
                !strcmp(next, "0") || !strcmp(next, "ELSE"))
                s.needsX = true;
            else
                s.needsE = true;
        }
    }
    /* what stopped it: the end, or a remark */
    bool quoted = false;
    for (; *p; ++p) {
        if (*p == '"')
            quoted = !quoted;
        if (*p == '\'' && !quoted) {
            metacommand(p + 1, include, size);
            return;
        }
    }
}

static void scan(FILE *f, bool include, Scan &s, int depth)
{
    char line[LINE], name[80];
    ++s.files;
    while (fgets(line, sizeof line, f)) {
        int n = (int)strcspn(line, "\r\n");
        line[n] = '\0';
        /* (the end of the line counts, not its kind) */
        s.sum = addSum(s.sum, line, n + 1);
        scanLine(line, s, name, sizeof name);
        if (!include || !name[0] || depth == DEPTH)
            continue;
        FILE *g = openInclude(name);
        if (g) {
            scan(g, include, s, depth + 1);
            fclose(g);
        } else if (!s.missing[0]) {
            strcpy(s.missing, name);
        }
    }
}

bool scanFile(const char *name, bool include, Scan &s)
{
    memset(&s, 0, sizeof s);
    FILE *f = fopen(name, "rb");
    if (!f)
        return false;
    scan(f, include, s, 0);
    fclose(f);
    return true;
}

} // namespace b16
