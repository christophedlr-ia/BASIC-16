/*
 * BC16 - BASIC-16 compiler driver.
 *
 *     BC16 [switches] source [,[object] [,[listing]]] [;]
 */
#include <stdio.h>

#include "../common/cmdline.h"
#include "../common/path.h"
#include "../common/version.h"

using namespace b16;

enum { FNAME_MAX = 128 };

static void banner()
{
    printf("BASIC-16 Compiler Version " B16_VERSION "\n" B16_COPYRIGHT "\n\n");
}

static void usage()
{
    printf("Usage: BC16 [switches] source [,[object] [,[listing]]] [;]\n"
           "\n"
           "  source   BASIC source file (default extension .BAS)\n"
           "  object   object file to write (default: source name, .OBJ)\n"
           "  listing  listing file (not supported yet)\n"
           "\n"
           "Switches:\n"
           "  /?       show this help\n");
}

int main(int argc, char **argv)
{
    banner();

    CmdLine cmd;
    CmdError err = cmd.parse(argc - 1, argv + 1);
    if (err != CMD_OK) {
        printf("BC16 : fatal error : %s\n", CmdLine::errorText(err));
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

    char source[FNAME_MAX];
    char object[FNAME_MAX];
    if (!defaultExt(cmd.first(0), ".BAS", source, FNAME_MAX)) {
        printf("BC16 : fatal error : file name too long\n");
        return 2;
    }
    const char *obj = cmd.first(1);
    bool ok = obj ? defaultExt(obj, ".OBJ", object, FNAME_MAX)
                  : replaceExt(source, ".OBJ", object, FNAME_MAX);
    if (!ok) {
        printf("BC16 : fatal error : file name too long\n");
        return 2;
    }

    printf("Source: %s\nObject: %s\n", source, object);
    printf("BC16 : fatal error : compilation is not implemented yet\n");
    return 2;
}
