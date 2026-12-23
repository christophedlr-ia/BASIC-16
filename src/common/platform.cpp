#include "platform.h"

namespace b16 {

static char lowerA(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

int stricmp_a(const char *a, const char *b)
{
    for (;;) {
        char ca = lowerA(*a++);
        char cb = lowerA(*b++);
        if (ca != cb)
            return (unsigned char)ca < (unsigned char)cb ? -1 : 1;
        if (ca == '\0')
            return 0;
    }
}

bool isSwitchChar(char c)
{
#ifdef B16_HOST_UNIX
    /* '/' starts absolute paths on Unix: only '-' introduces a switch. */
    return c == '-';
#else
    return c == '/' || c == '-';
#endif
}

} // namespace b16
