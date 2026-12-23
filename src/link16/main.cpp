/*
 * LINK16 - BASIC-16 linker driver.
 *
 *     LINK16 [switches] objs [,[exe] [,[map] [,[libs]]]] [;]
 */
#include <stdio.h>

#include "../common/cmdline.h"
#include "../common/path.h"
#include "../common/version.h"

using namespace b16;

enum { FNAME_MAX = 128 };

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
           "  map   map file (not supported yet)\n"
           "  libs  libraries to search (default extension .LIB)\n"
           "\n"
           "Switches:\n"
           "  /?    show this help\n");
}

int main(int argc, char **argv)
{
    banner();

    CmdLine cmd;
    CmdError err = cmd.parse(argc - 1, argv + 1);
    if (err != CMD_OK) {
        printf("LINK16 : fatal error : %s\n", CmdLine::errorText(err));
        return 2;
    }
    if (cmd.findSwitch("?")) {
        usage();
        return 0;
    }
    if (cmd.fieldCount() == 0 || cmd.first(0) == 0) {
        usage();
        return 1;
    }

    char name[FNAME_MAX];
    const CmdField &objs = cmd.field(0);
    for (int i = 0; i < objs.count; ++i) {
        if (!defaultExt(objs.items[i], ".OBJ", name, FNAME_MAX))
            goto too_long;
        printf("Object: %s\n", name);
    }

    if (cmd.first(1) ? !defaultExt(cmd.first(1), ".EXE", name, FNAME_MAX)
                     : !replaceExt(cmd.first(0), ".EXE", name, FNAME_MAX))
        goto too_long;
    printf("Executable: %s\n", name);

    if (cmd.fieldCount() > 3) {
        const CmdField &libs = cmd.field(3);
        for (int i = 0; i < libs.count; ++i) {
            if (!defaultExt(libs.items[i], ".LIB", name, FNAME_MAX))
                goto too_long;
            printf("Library: %s\n", name);
        }
    }

    printf("LINK16 : fatal error : linking is not implemented yet\n");
    return 2;

too_long:
    printf("LINK16 : fatal error : file name too long\n");
    return 2;
}
