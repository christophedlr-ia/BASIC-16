/*
 * BASIC-16 - running another program (see spawn.h).
 */
#include "platform.h"
#include "spawn.h"

#include <errno.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef B16_HOST_UNIX
#include <unistd.h>
#else
#include <direct.h>
#include <dos.h>
#include <i86.h>
#endif

namespace b16 {

#if defined(B16_HOST_DOS) && defined(__386__)
/* DOS changes INT 22h for each program; the extender finds it at the end and
   would print its "warning (9003)" */
static void vectors(bool put, unsigned long *v)
{
    union REGS r;
    for (int i = 0; i < 3; ++i) {
        memset(&r, 0, sizeof r);
        r.w.ax = put ? 0x201 : 0x200;   /* DPMI: a real-mode vector */
        r.h.bl = (unsigned char)(0x22 + i);
        r.w.cx = (unsigned short)(v[i] >> 16);
        r.w.dx = (unsigned short)v[i];
        int386(0x31, &r, &r);
        if (!put)
            v[i] = (unsigned long)r.w.cx << 16 | r.w.dx;
    }
}

/* Each program with DOS/32A begins with its banner, written by the BIOS: over
   the IDE's screen, even when the output goes to a file */
static void quiet()
{
    static char var[160];
    const char *old = getenv("DOS32A");
    if (var[0] || (old && strlen(old) > 120))
        return;
    sprintf(var, "DOS32A=/QUIET %s", old ? old : "");
    putenv(var);
}
#else
static void vectors(bool, unsigned long *)
{
}

static void quiet()
{
}
#endif

int runProgram(const char *path, char **args)
{
    unsigned long v[3] = { 0, 0, 0 };
    fflush(stdout);
    quiet();
    vectors(false, v);
    errno = 0;
    int rc = strpbrk(path, "/\\:") ? spawnv(P_WAIT, path, args)
                                   : spawnvp(P_WAIT, path, args);
    int e = errno;
    vectors(true, v);
    return rc >= 0 ? rc : e == ENOMEM ? -2 : -1;
}

bool changeDirectory(const char *path)
{
#ifdef B16_HOST_DOS
    if (path[0] && path[1] == ':') {
        unsigned n;
        _dos_setdrive(path[0] & 31, &n);
    }
#endif
    return chdir(path) == 0;
}

} // namespace b16
