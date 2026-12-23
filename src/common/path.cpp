#include "path.h"

namespace b16 {

static bool isSep(char c)
{
    return c == '/' || c == '\\' || c == ':';
}

const char *findExt(const char *path)
{
    const char *dot = 0;
    for (const char *p = path; *p; ++p) {
        if (*p == '.')
            dot = p;
        else if (isSep(*p))
            dot = 0;
    }
    return dot;
}

static bool copyJoin(const char *path, int pathLen, const char *ext,
                     char *out, int size)
{
    int n = 0;
    for (int i = 0; i < pathLen; ++i) {
        if (n + 1 >= size)
            return false;
        out[n++] = path[i];
    }
    for (; *ext; ++ext) {
        if (n + 1 >= size)
            return false;
        out[n++] = *ext;
    }
    out[n] = '\0';
    return true;
}

static int length(const char *s)
{
    int n = 0;
    while (s[n])
        ++n;
    return n;
}

bool replaceExt(const char *path, const char *ext, char *out, int size)
{
    const char *dot = findExt(path);
    int len = dot ? (int)(dot - path) : length(path);
    return copyJoin(path, len, ext, out, size);
}

bool defaultExt(const char *path, const char *ext, char *out, int size)
{
    return copyJoin(path, length(path), findExt(path) ? "" : ext, out, size);
}

} // namespace b16
