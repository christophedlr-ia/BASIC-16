/*
 * BASIC-16 runtime: the routines documented for C and assembly modules
 * (Mixed-Language Programming): strings and B_OnExit. Pascal convention.
 * Strings are given by the near address of their descriptor, or, for
 * StringAssign, by a far address and a length (0: a descriptor).
 */
#include "rt.h"

void __far B_ASSN(char __far *src, ushort slen, char __far *dst, ushort dlen);
#pragma aux (bcproc) B_ASSN "B$ASSN"

#pragma aux (bcproc) StringAssign "STRINGASSIGN"
void __far StringAssign(char __far *src, ushort slen, char __far *dst,
                        ushort dlen)
{
    B_ASSN(src, slen, dst, dlen);
}

#pragma aux (bcproc) StringAddress "STRINGADDRESS"
char __far *__far StringAddress(SD *s)
{
    return (char __far *)s->p;
}

#pragma aux (bcproc) StringLength "STRINGLENGTH"
int __far StringLength(SD *s)
{
    return s->len;
}

#pragma aux (bcproc) StringRelease "STRINGRELEASE"
void __far StringRelease(SD *s)
{
    str_free(s);
}

#define NONEXIT 32
typedef void (__far *ExitFn)(void);
static ExitFn list[NONEXIT];
static int count;

static void run_list(void)
{
    while (count)
        list[--count]();
}

#pragma aux (bcproc) B_OnExit "B_ONEXIT"
ExitFn __far B_OnExit(ExitFn f)
{
    if (count >= NONEXIT)
        return 0;
    rt_on_exit(run_list);
    list[count++] = f;
    return f;
}
