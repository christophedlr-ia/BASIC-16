/*
 * IDE16 - the development environment of BASIC-16.
 */
#include "../common/platform.h"
#include "../common/version.h"
#include "app.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using namespace b16;

static void usage()
{
    printf("BASIC-16 Development Environment Version %s\n%s\n\n", B16_VERSION,
           B16_COPYRIGHT);
    printf("Usage: IDE16 [switches] [files]\n\n"
           "Switches:\n"
           "  /VESA       1024 x 768 graphics: 128 x 48 characters\n"
           "  /VGA50      VGA text, 80 x 50 characters\n"
           "  /VGA25      VGA text, 80 x 25 characters\n"
           "  /BANK       /VESA without the linear memory of the card\n"
           "  /INI:file   the file of the options (default: IDE16.INI, in\n"
           "              the directory of the program)\n"
           "  /KEYS:file  play these keys and clicks, then leave\n"
           "  /OUT:file   where /KEYS writes the screens\n"
           "  /?          show this help\n");
}

/* The options: beside the program; on Linux, in the user's directory */
#ifdef B16_HOST_UNIX
static void optionsFile(const char *, char *buf, int size)
{
    const char *home = getenv("HOME");
    buf[0] = '\0';
    if (home && strlen(home) + 8 < (size_t)size)
        sprintf(buf, "%s/.ide16", home);
}
#else
static void optionsFile(const char *prog, char *buf, int size)
{
    const char *p = strrchr(prog, '\\');
    int n = p ? p + 1 - prog : 0;
    buf[0] = '\0';
    if (n + 10 <= size)
        sprintf(buf, "%.*sIDE16.INI", n, prog);
}
#endif

int main(int argc, char **argv)
{
    static char ini[128];
    const char *keys = "", *out = "", *options = 0;
    DisplayKind kind = DK_AUTO;
    bool banks = false;
    for (int i = 1; i < argc; ++i) {
        const char *a = argv[i], *v = strchr(a, ':');
        if (!isSwitchChar(a[0])) {
            continue;
        }
        ++a;
        v = v ? v + 1 : "";
        if (strcmp(a, "?") == 0) {
            usage();
            return 0;
        } else if (stricmp_a(a, "VESA") == 0)
            kind = DK_VESA;
        else if (stricmp_a(a, "VGA50") == 0)
            kind = DK_VGA50;
        else if (stricmp_a(a, "VGA25") == 0)
            kind = DK_VGA25;
        else if (stricmp_a(a, "BANK") == 0)
            banks = true;
        else if ((a[0] | 32) == 'k' && *v)
            keys = v;
        else if ((a[0] | 32) == 'o' && *v)
            out = v;
        else if ((a[0] | 32) == 'i' && *v)
            options = v;
        else {
            printf("IDE16: unknown switch or bad value: %s\n", argv[i]);
            return 2;
        }
    }
    if (!options) {
        options = ini;
        if (!keys[0])                   /* a test begins with nothing */
            optionsFile(argv[0], ini, sizeof ini);
    }
    signal(SIGINT, SIG_IGN);
#ifdef SIGBREAK
    signal(SIGBREAK, SIG_IGN);
#endif
    App *a = new App;
    if (!a) {
        printf("IDE16: Out of memory\n");
        return 2;
    }
    if (keys[0] && !a->script.open(keys, out)) {
        printf("IDE16: cannot read %s or write %s\n", keys, out);
        return 2;
    }
    a->tools(argv[0]);
    const char *err = a->begin(kind, keys[0] != 0, banks, options);
    if (!err) {
        for (int k = 1; k < argc; ++k)
            if (!isSwitchChar(argv[k][0]))
                a->open(argv[k]);
        a->run();
        err = a->end();
    }
    delete a;
    if (err) {
        printf("IDE16: %s\n", err);
        return 1;
    }
    return 0;
}
