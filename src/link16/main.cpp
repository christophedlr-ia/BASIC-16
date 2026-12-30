/*
 * LINK16 - BASIC-16 linker driver.
 *
 *     LINK16 [switches] objs [,[exe] [,[map] [,[libs]]]] [;]
 *
 * The missing fields are asked for (linkcmd.h).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "link.h"
#include "linkcmd.h"
#include "../common/cmdline.h"
#include "../common/memory.h"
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
           "  map   map file (default: none, or the exe name after its comma)\n"
           "  libs  libraries to search (default extension .LIB; also the\n"
           "        LIB environment variable and the objects' default\n"
           "        libraries)\n"
           "\n"
           "Missing fields are asked for, unless the line ends with ';'.\n"
           "@FILE reads the answers from a response file.\n"
           "\n"
           "Switches (may be abbreviated as in MS LINK):\n"
           "  /MAP          write a map file (exe name, .MAP)\n"
           "  /CO           keep the debugging information of BC16 /ZI\n"
           "  /NOD          ignore the default libraries named in objects\n"
           "  /NOI          names are case-sensitive\n"
           "  /DOSSEG       DOS segment order (also set by an object)\n"
           "  /STACK:n      stack size in bytes\n"
           "  /QU           make a Quick Library (.QLB) for QBX.EXE, with\n"
           "                QBXQLB.LIB\n"
           "  /BATCH        do not ask for a library not found\n"
           "  /NOLOGO       no banner\n"
           "  /?            show this help\n");
}

static char upper(char c)
{
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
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
        if (upper(c) != full[i])
            return false;
    }
    return true;
}

static bool isNul(const char *name)
{
    return stricmp_a(name, "NUL") == 0 || stricmp_a(name, "NUL.MAP") == 0 ||
           stricmp_a(name, "NUL.DEF") == 0;
}

int main(int argc, char **argv)
{
    /* the banner comes before the prompts */
    bool logo = true;
    for (int a = 1; a < argc; ++a)
        for (const char *p = argv[a]; *p; ++p)
            if (isSwitchChar(*p) && upper(p[1]) == 'N' && upper(p[2]) == 'O' &&
                upper(p[3]) == 'L')
                logo = false;
    if (logo)
        banner();

    for (int h = 1; h < argc; ++h)
        if (isSwitchChar(argv[h][0]) && strcmp(argv[h] + 1, "?") == 0) {
            usage();
            return 0;
        }
    memoryMessage("LINK16 : fatal error L1102: out of memory");
    LinkCmd *lc = new LinkCmd(stdin);
    if (!lc->run(argc - 1, argv + 1))
        return 2;
    const CmdLine &cmd = lc->line();

    Linker *lk = new Linker;
    lk->askLibraries = true;
    bool map = false;
    for (int i = 0; i < cmd.switchCount(); ++i) {
        const CmdSwitch &s = cmd.switchAt(i);
        if (strcmp(s.name, "?") == 0) {
            usage();
            return 0;
        } else if (isSwitch(s.name, "NOLOGO", 5)) {
            /* seen above */
        } else if (isSwitch(s.name, "BATCH", 1)) {
            lk->askLibraries = false;
        } else if (isSwitch(s.name, "NODEFAULTLIBRARYSEARCH", 3)) {
            lk->noDefaultLibs = true;
        } else if (isSwitch(s.name, "NOIGNORECASE", 3)) {
            lk->ignoreCase = false;
        } else if (isSwitch(s.name, "DOSSEG", 2)) {
            lk->dosseg = true;
        } else if (isSwitch(s.name, "QUICKLIB", 1)) {
            lk->quick = true;
        } else if (isSwitch(s.name, "CODEVIEW", 2)) {
            lk->debugInfo = true;
        } else if (isSwitch(s.name, "MAP", 1)) {
            map = true;
        } else if (isSwitch(s.name, "STACK", 2)) {
            char *end;
            long v = s.value ? strtol(s.value, &end, 0) : -1;
            if (v <= 0 || v > 0xFFFEL || *end) {
                printf("LINK16 : fatal error L1004: %s : invalid numeric "
                       "value\n", s.value ? s.value : "");
                return 2;
            }
            lk->stackSize = (v + 1) & ~1L;
        } else if (isSwitch(s.name, "NOEXTDICTIONARY", 3) ||
                   isSwitch(s.name, "EXEPACK", 1) ||
                   isSwitch(s.name, "FARCALLTRANSLATION", 1) ||
                   isSwitch(s.name, "PACKCODE", 5) ||
                   isSwitch(s.name, "LINENUMBERS", 2) ||
                   isSwitch(s.name, "INFORMATION", 1)) {
            /* accepted, no effect */
        } else {
            printf("LINK16 : warning L4017: /%s : unrecognized option name; "
                   "option ignored\n", s.name);
        }
    }
    if (cmd.first(4) && !isNul(cmd.first(4)))
        printf("LINK16 : warning : module-definition file ignored : %s\n",
               cmd.first(4));

    char exe[LINK_NAME_MAX], mapName[LINK_NAME_MAX];
    {
        const char *ext = lk->quick ? ".QLB" : ".EXE";
        if (cmd.first(1) ? !defaultExt(cmd.first(1), ext, exe, LINK_NAME_MAX)
                         : !replaceExt(cmd.first(0), ext, exe, LINK_NAME_MAX))
            goto too_long;
        if (lk->quick && (!cmd.first(1) || !findExt(cmd.first(1))))
            printf("LINK16 : warning L4045: name of output file is '%s'\n",
                   exe);
    }
    if (cmd.first(2) && !isNul(cmd.first(2))) {
        if (!defaultExt(cmd.first(2), ".MAP", mapName, LINK_NAME_MAX))
            goto too_long;
        map = true;
    } else if (cmd.first(2)) {
        map = false;
    } else if (map || lc->mapByComma()) {
        map = true;
        if (!replaceExt(exe, ".MAP", mapName, LINK_NAME_MAX))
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
