#include "keywords.h"

namespace b16 {

static const char *const kwNames[] = {
    "",
#define KW(id, text) text,
#include "kwlist.h"
#undef KW
};

enum { KW_MAX_LEN = 16 };

Keyword findKeyword(const char *name, int len)
{
    if (len <= 0 || len > KW_MAX_LEN)
        return KW_NONE;

    char up[KW_MAX_LEN + 1];
    for (int i = 0; i < len; ++i) {
        char c = name[i];
        up[i] = (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
    }
    up[len] = '\0';

    int lo = 1, hi = KW_COUNT - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        const char *a = up;
        const char *b = kwNames[mid];
        while (*a && *a == *b) {
            ++a;
            ++b;
        }
        int cmp = (unsigned char)*a - (unsigned char)*b;
        if (cmp == 0)
            return (Keyword)mid;
        if (cmp < 0)
            hi = mid - 1;
        else
            lo = mid + 1;
    }
    return KW_NONE;
}

const char *keywordText(Keyword kw)
{
    if (kw <= KW_NONE || kw >= KW_COUNT)
        return "";
    return kwNames[kw];
}

} // namespace b16
