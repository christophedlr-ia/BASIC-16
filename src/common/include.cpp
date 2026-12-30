/*
 * BASIC-16 - $INCLUDE files (see include.h).
 */
#include "include.h"
#include "platform.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

enum { FNAME_MAX = 128 };

/* DOS names are case-insensitive. On a Unix host, also try the file name
   (last component) in upper case, then in lower case. */
static FILE *tryOpen(const char *path)
{
    FILE *f = fopen(path, "rb");
#ifdef B16_HOST_UNIX
    char alt[FNAME_MAX];
    int n = (int)strlen(path);
    if (!f && n < FNAME_MAX) {
        int base = n;
        while (base > 0 && path[base - 1] != '/')
            --base;
        for (int pass = 0; pass < 2 && !f; ++pass) {
            strcpy(alt, path);
            for (int i = base; i < n; ++i) {
                char c = alt[i];
                if (pass == 0 && c >= 'a' && c <= 'z')
                    alt[i] = (char)(c - 'a' + 'A');
                else if (pass == 1 && c >= 'A' && c <= 'Z')
                    alt[i] = (char)(c - 'A' + 'a');
            }
            f = fopen(alt, "rb");
        }
    }
#endif
    return f;
}

FILE *openInclude(const char *name)
{
    FILE *f = tryOpen(name);
    const char *dirs = getenv("INCLUDE");
    char path[FNAME_MAX];
    while (!f && dirs && *dirs) {
        int n = 0;
        while (*dirs && *dirs != ';' && n < FNAME_MAX - 2)
            path[n++] = *dirs++;
        if (*dirs == ';')
            ++dirs;
        if (n == 0)
            continue;
        if (path[n - 1] != '/' && path[n - 1] != '\\')
            path[n++] = B16_PATH_SEP;
        path[n] = '\0';
        if ((int)(strlen(name) + n) < FNAME_MAX) {
            strcat(path, name);
            f = tryOpen(path);
        }
    }
    return f;
}

} // namespace b16
