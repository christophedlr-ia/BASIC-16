/*
 * DBG16 - BASIC-16 debugger.
 *
 *     DBG16 [switches] program [its command line]
 */
#include <ctype.h>
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <share.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "commands.h"
#include "../common/path.h"
#include "../common/platform.h"
#include "../common/version.h"

using namespace b16;

static void banner()
{
    printf("BASIC-16 Debugger Version " B16_VERSION "\n" B16_COPYRIGHT "\n\n");
}

static void usage()
{
    printf("Usage: DBG16 [switches] program [its command line]\n"
           "\n"
           "  program  an .EXE compiled by BC16 /ZI and linked by LINK16 /CO\n"
           "\n"
           "Switches:\n"
           "  /X:file    read the commands from this file first\n"
           "  /BATCH     leave at the end of that file\n"
           "  /OUT:file  what the debugger says goes there (a file, or a\n"
           "             device such as PRN or COM1)\n"
           "  /SWAP      the debugger has a screen of its own (VGA); /SWAP:ALL:\n"
           "             for programs that write to the video memory\n"
           "  /NOLOGO    no banner\n"
           "  /?         show this help\n"
           "\n"
           "The command \"help\" lists the commands.\n");
}

/* A file that the program does not inherit */
static FILE *openOwn(const char *name, bool write)
{
    int h = sopen(name, (write ? O_WRONLY | O_CREAT | O_TRUNC : O_RDONLY) |
                  O_TEXT | O_NOINHERIT, SH_DENYNO, 0600);
    return h < 0 ? 0 : fdopen(h, write ? "w" : "r");
}

int main()
{
    static char tail[130], script[80], log[80], path[128];
    bool logo = true, batch = false, showHelp = false, swap = false,
         all = false;
    const char *bad = 0;
    getcmd(tail);
    char *p = tail;
    for (;;) {
        while (isspace((unsigned char)*p))
            ++p;
        if (!isSwitchChar(*p))
            break;
        char *name = ++p;
        while (*p && !isspace((unsigned char)*p))
            ++p;
        if (*p)
            *p++ = '\0';
        char *value = strchr(name, ':');
        if (value)
            *value++ = '\0';
        if (strcmp(name, "?") == 0)
            showHelp = true;
        else if (stricmp_a(name, "NOLOGO") == 0)
            logo = false;
        else if (stricmp_a(name, "BATCH") == 0)
            batch = true;
        else if (stricmp_a(name, "SWAP") == 0 &&
                 (!value || stricmp_a(value, "ALL") == 0)) {
            swap = true;
            all = value != 0;
        } else if (stricmp_a(name, "X") == 0 && value && *value &&
                 strlen(value) < sizeof script)
            strcpy(script, value);
        else if (stricmp_a(name, "OUT") == 0 && value && *value &&
                 strlen(value) < sizeof log)
            strcpy(log, value);
        else if (!bad)
            bad = name;
    }
    if (logo)
        banner();
    if (showHelp) {
        usage();
        return 0;
    }
    if (bad) {
        printf("DBG16: unknown switch or bad value: /%s\n", bad);
        return 2;
    }
    if (!*p) {
        usage();
        return 2;
    }
    char *prog = p;
    while (*p && !isspace((unsigned char)*p))
        ++p;
    if (*p)
        *p++ = '\0';
    while (isspace((unsigned char)*p))
        ++p;
    if (!defaultExt(prog, ".EXE", path, sizeof path)) {
        printf("DBG16: file name too long\n");
        return 2;
    }

    FILE *out = stdout, *in = 0;
    if (log[0] && (out = openOwn(log, true)) == 0) {
        printf("DBG16: cannot write %s\n", log);
        return 2;
    }
    if (script[0] && (in = openOwn(script, false)) == 0) {
        printf("DBG16: cannot read %s\n", script);
        return 2;
    }

    Engine *e = new Engine;
    const char *err = e ? e->open(path) : "Out of memory";
    if (err) {
        printf("DBG16: %s: %s\n", path, err);
        return 2;
    }
    if (!e->hasInfo())
        fprintf(out, "%s has no debugging information (BC16 /ZI, LINK16 /CO): "
                "it can only be run\n", path);
    Commands *c = new Commands(*e, out);
    if (!c) {
        printf("DBG16: Out of memory\n");
        return 2;
    }
    c->setArgs(p);
    e->begin();
    if (swap && !e->screens().begin(all))
        fprintf(out, "/SWAP needs a VGA card\n");
    bool more = !in || c->read(in, false);
    if (more && !(in && batch))
        c->read(stdin, isatty(0) != 0);
    fflush(out);
    fflush(stdout);
    e->end();
    return 0;
}
