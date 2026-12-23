/*
 * LINK16 - BASIC-16 linker driver.
 *
 *     LINK16 [switches] objs [,[exe] [,[map] [,[libs]]]] [;]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "link.h"
#include "../common/cmdline.h"
#include "../common/path.h"
#include "../common/platform.h"
#include "../common/version.h"

using namespace b16;

static void banner()
{
    printf("BASIC-16 Linker Version " B16_VERSION "\n" B16_COPYRIGHT "\n\n");
}

static void usage()
{
    printf("Usage: LINK16 [switches] objs [,[exe] [,[map] [,[libs]]]] [;]\n"
           "\n"
           "  objs  object files, separated by spaces or '+' (default .OBJ)\n"
           "  exe   executable to write (default: first object name, .EXE)\n"
           "  map   map file (default: none; NUL for none)\n"
           "  libs  libraries to search (default extension .LIB; also the\n"
           "        LIB environment variable and the objects' default\n"
           "        libraries)\n"
           "\n"
           "Switches (may be abbreviated as in MS LINK):\n"
           "  /MAP          write a map file (exe name, .MAP)\n"
           "  /NOD          ignore the default libraries named in objects\n"
           "  /NOI          names are case-sensitive\n"
           "  /DOSSEG       DOS segment order (also set by an object)\n"
           "  /STACK:n      stack size in bytes\n"
           "  /NOLOGO       no banner\n"
           "  /?            show this help\n");
}

/* MS LINK switch: 'given' is an abbreviation of 'full' (at least 'min'
   characters) */
static bool isSwitch(const char *given, const char *full, int min)
{
    int n = (int)strlen(given);
    if (n < min || n > (int)strlen(full))
        return false;
    for (int i = 0; i < n; ++i) {
        char c = given[i];
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
        if (c != full[i])
            return false;
    }
    return true;
}

static bool isNul(const char *name)
{
    return stricmp_a(name, "NUL") == 0 || stricmp_a(name, "NUL.MAP") == 0;
}

int main(int argc, char **argv)
{
    CmdLine cmd;
    CmdError err = cmd.parse(argc - 1, argv + 1);
    if (err != CMD_OK) {
        banner();
        printf("LINK16 : fatal error : %s\n", CmdLine::errorText(err));
        return 2;
    }

    Linker *lk = new Linker;
    bool logo = true, map = false;
    for (int i = 0; i < cmd.switchCount(); ++i) {
        const CmdSwitch &s = cmd.switchAt(i);
        if (strcmp(s.name, "?") == 0) {
            banner();
            usage();
            return 0;
        } else if (isSwitch(s.name, "NOLOGO", 5)) {
            logo = false;
        } else if (isSwitch(s.name, "NODEFAULTLIBRARYSEARCH", 3)) {
            lk->noDefaultLibs = true;
        } else if (isSwitch(s.name, "NOIGNORECASE", 3)) {
            lk->ignoreCase = false;
        } else if (isSwitch(s.name, "DOSSEG", 2)) {
            lk->dosseg = true;
        } else if (isSwitch(s.name, "MAP", 1)) {
            map = true;
        } else if (isSwitch(s.name, "STACK", 2)) {
            char *end;
            long v = s.value ? strtol(s.value, &end, 0) : -1;
            if (v <= 0 || v > 0xFFFEL || *end) {
                banner();
                printf("LINK16 : fatal error L1004: %s : invalid numeric "
                       "value\n", s.value ? s.value : "");
                return 2;
            }
            lk->stackSize = (v + 1) & ~1L;
        } else if (isSwitch(s.name, "NOEXTDICTIONARY", 3) ||
                   isSwitch(s.name, "EXEPACK", 1) ||
                   isSwitch(s.name, "FARCALLTRANSLATION", 1) ||
                   isSwitch(s.name, "PACKCODE", 5) ||
                   isSwitch(s.name, "CODEVIEW", 2) ||
                   isSwitch(s.name, "LINENUMBERS", 2) ||
                   isSwitch(s.name, "BATCH", 1) ||
                   isSwitch(s.name, "INFORMATION", 1)) {
            /* accepted, no effect */
        } else {
            banner();
            printf("LINK16 : warning L4017: /%s : unrecognized option name; "
                   "option ignored\n", s.name);
            logo = false;
        }
    }
    if (logo)
        banner();
    if (cmd.fieldCount() == 0 || cmd.first(0) == 0) {
        usage();
        return 1;
    }

    char exe[LINK_NAME_MAX], mapName[LINK_NAME_MAX];
    if (cmd.first(1) ? !defaultExt(cmd.first(1), ".EXE", exe, LINK_NAME_MAX)
                     : !replaceExt(cmd.first(0), ".EXE", exe, LINK_NAME_MAX))
        goto too_long;
    if (cmd.first(2) && !isNul(cmd.first(2))) {
        if (!defaultExt(cmd.first(2), ".MAP", mapName, LINK_NAME_MAX))
            goto too_long;
        map = true;
    } else if (cmd.first(2)) {
        map = false;
    } else if (map && !replaceExt(exe, ".MAP", mapName, LINK_NAME_MAX)) {
        goto too_long;
    }

    {
        const CmdField &objs = cmd.field(0);
        for (int i = 0; i < objs.count; ++i)
            if (!lk->addObject(objs.items[i]))
                return 2;
        if (cmd.fieldCount() > 3) {
            const CmdField &libs = cmd.field(3);
            for (int i = 0; i < libs.count; ++i)
                if (!lk->addLibrary(libs.items[i], false))
                    return 2;
        }
    }
    {
        bool ok = lk->load() && lk->layout();
        /* the map first: it helps to understand a fixup error */
        if (ok && map)
            ok = lk->writeMap(mapName);
        if (ok)
            ok = lk->writeExe(exe);
        if (lk->errors() == 1)
            printf("\n\nThere was 1 error detected\n");
        else if (lk->errors() > 1)
            printf("\n\nThere were %d errors detected\n", lk->errors());
        return ok ? 0 : 2;
    }

too_long:
    printf("LINK16 : fatal error : file name too long\n");
    return 2;
}
