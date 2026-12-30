/*
 * MAKE16 - builds a BASIC-16 project: compiles what has changed, and links.
 *
 *     MAKE16 [switches] project | source
 */
#include "../common/memory.h"
#include "../common/path.h"
#include "../common/platform.h"
#include "../common/spawn.h"
#include "../common/version.h"
#include "build.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef B16_HOST_UNIX
#include <unistd.h>
#else
#include <direct.h>
#endif

using namespace b16;

static void usage()
{
    printf("Usage: MAKE16 [switches] project | source\n"
           "\n"
           "  project   a .PRJ, or a .MAK of QBX\n"
           "  source    a .BAS or .CLS alone\n"
           "\n"
           "Switches:\n"
           "  /A        compile and link all, even what has not changed\n"
           "  /C:file   only compile this file of the project\n"
           "  /NOLOGO   no banner\n"
           "  /O:file   for a source alone: a project file, for its options\n"
           "  /?        show this help\n"
           "\n"
           "BC16, LINK16 and B16RT.LIB are taken in the directory of MAKE16,\n"
           "else through PATH and LIB.\n"
           "Exit code: 0: done, 1: errors in the program, 2: other errors\n");
}

/* The length of the directory, with its separator */
static int dirLength(const char *path)
{
    int n = (int)strlen(path);
#ifdef B16_HOST_UNIX
    while (n && path[n - 1] != '/')
#else
    while (n && !strchr("/\\:", path[n - 1]))
#endif
        --n;
    return n;
}

int main(int argc, char **argv)
{
    static char path[_MAX_PATH], options[_MAX_PATH], tools[_MAX_PATH],
                home[_MAX_PATH];
    const char *name = 0, *only = 0, *opt = 0;
    bool all = false, logo = true, help = argc < 2;
    int rc = 2, i, n;
    memoryMessage("MAKE16 : fatal error : Out of memory");
    for (i = 1; i < argc; ++i) {
        char *a = argv[i];
        if (!isSwitchChar(a[0])) {
            if (name) {
                printf("MAKE16 : fatal error : only one project: %s\n", a);
                return 2;
            }
            name = a;
            continue;
        }
        ++a;
        if (strcmp(a, "?") == 0)
            help = true;
        else if (stricmp_a(a, "A") == 0)
            all = true;
        else if (stricmp_a(a, "NOLOGO") == 0)
            logo = false;
        else if ((*a == 'C' || *a == 'c') && a[1] == ':' && a[2])
            only = a + 2;
        else if ((*a == 'O' || *a == 'o') && a[1] == ':' && a[2])
            opt = a + 2;
        else {
            printf("MAKE16 : fatal error : unknown switch /%s\n", a);
            return 2;
        }
    }
    if (logo)
        printf("BASIC-16 Project Builder Version " B16_VERSION "\n"
               B16_COPYRIGHT "\n\n");
    if (help || !name) {
        usage();
        return help && argc > 1 ? 0 : 1;
    }

    /* full names, before the current directory changes */
    if (!_fullpath(path, name, sizeof path) ||
        (opt && !_fullpath(options, opt, sizeof options)) ||
        !getcwd(home, sizeof home)) {
        printf("MAKE16 : fatal error : bad file name\n");
        return 2;
    }
    if (dirLength(argv[0])) {
        _fullpath(tools, argv[0], sizeof tools);
        tools[dirLength(tools)] = '\0';
    }
    n = dirLength(path);
    if ((int)strlen(path) - n >= PRJ_NAME - 4 ||
        strlen(tools) >= PRJ_NAME) {
        printf("MAKE16 : fatal error : file name too long\n");
        return 2;
    }
    char file[PRJ_NAME];
    if (!findExt(path + n)) {
        /* the project, else the source */
        FILE *f = 0;
        strcat(path, ".PRJ");
        if ((f = fopen(path, "r")) == 0)
            replaceExt(path, ".BAS", path, sizeof path);
        else
            fclose(f);
    }
    strcpy(file, path + n);
    path[n] = '\0';
    if (n > 1 && path[n - 2] != ':')
        path[n - 1] = '\0';
    if (!changeDirectory(path)) {
        printf("MAKE16 : fatal error : no directory %s\n", path);
        return 2;
    }

    Project *p = new Project;
    bool ok;
    if (isProjectName(file)) {
        ok = p->load(file);
    } else {
        ok = !opt || p->loadOptions(options);
        if (ok)
            p->add(file);
    }
    if (!ok) {
        printf("MAKE16 : fatal error : %s\n", p->error());
    } else {
        Builder *b = new Builder(*p, file, tools);
        b->all = all;
        rc = only ? b->compile(only) : b->make();
        delete b;
    }
    delete p;
    changeDirectory(home);
    return rc;
}
