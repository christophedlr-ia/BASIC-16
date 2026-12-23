/*
 * BC16 - BASIC-16 compiler driver.
 *
 *     BC16 [switches] source [,[object] [,[listing]]] [;]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../common/cmdline.h"
#include "../common/path.h"
#include "../common/platform.h"
#include "../common/version.h"
#include "codegen.h"
#include "parser.h"
#include "sema.h"

using namespace b16;

enum { FNAME_MAX = 128 };

/*
 * $INCLUDE files are searched as given, then in each directory of the
 * INCLUDE environment variable (';'-separated), as BC 7.1 does.
 */
class FileIncludes : public IncludeHandler {
public:
    Source *open(const char *name)
    {
        FILE *f = tryOpen(name);
        const char *dirs = getenv("INCLUDE");
        char path[FNAME_MAX];
        while (!f && dirs && *dirs) {
            int n = 0;
            while (*dirs && *dirs != ';' && n < FNAME_MAX - 2)
                path[n++] = *dirs++;
            if (*dirs == ';')
                ++dirs;
            if (n == 0)
                continue;
            if (path[n - 1] != '/' && path[n - 1] != '\\')
                path[n++] = B16_PATH_SEP;
            path[n] = '\0';
            if ((int)(strlen(name) + n) < FNAME_MAX) {
                strcat(path, name);
                f = tryOpen(path);
            }
        }
        return f ? new FileSource(f, true) : 0;
    }

private:
    /*
     * DOS names are case-insensitive. On a Unix host, also try the file
     * name (last component) in upper case, then in lower case.
     */
    static FILE *tryOpen(const char *path)
    {
        FILE *f = fopen(path, "rb");
#ifdef B16_HOST_UNIX
        char alt[FNAME_MAX];
        int n = (int)strlen(path);
        if (!f && n < FNAME_MAX) {
            int base = n;
            while (base > 0 && path[base - 1] != '/')
                --base;
            for (int pass = 0; pass < 2 && !f; ++pass) {
                strcpy(alt, path);
                for (int i = base; i < n; ++i) {
                    char c = alt[i];
                    if (pass == 0 && c >= 'a' && c <= 'z')
                        alt[i] = (char)(c - 'a' + 'A');
                    else if (pass == 1 && c >= 'A' && c <= 'Z')
                        alt[i] = (char)(c - 'A' + 'a');
                }
                f = fopen(alt, "rb");
            }
        }
#endif
        return f;
    }
};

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
           "  /?       show this help\n"
           "  /E       error handling with ON ERROR and RESUME label\n"
           "  /V       event trapping, checked after each statement\n"
           "  /W       event trapping, checked at each line number or label\n"
           "  /X       error handling with RESUME, RESUME NEXT, RESUME 0 too\n"
           "  /ZA      print the syntax tree of each line (debugging)\n"
           "  /ZS      check syntax and semantics only (no object file)\n");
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

    FILE *f = fopen(source, "rb");
    if (!f) {
        printf("BC16 : fatal error : cannot open source file %s\n", source);
        return 2;
    }

    bool dump = cmd.findSwitch("ZA") != 0;
    bool checkOnly = cmd.findSwitch("ZS") != 0;
    bool optX = cmd.findSwitch("X") != 0;
    bool optE = optX || cmd.findSwitch("E") != 0;
    bool optV = cmd.findSwitch("V") != 0;
    bool optW = cmd.findSwitch("W") != 0;
    Diag diag;
    diag.setFile(source);
    FileSource src(f);
    /* On the heap: the 16-bit stack is small (see the Makefile). */
    Lexer *lexer = new Lexer(src, diag);
    Parser *parser = new Parser(*lexer, diag);
    Sema *sema = new Sema(diag);
    sema->setErrorOptions(optE, optX);
    sema->setEventOptions(optV || optW);
    FileIncludes includes;
    parser->setIncludeHandler(&includes);

    FILE *of = 0;
    OmfFileOut *out = 0;
    CodeGen *cg = 0;
    if (!checkOnly) {
        of = fopen(object, "wb");
        if (!of) {
            printf("BC16 : fatal error : cannot open object file %s\n",
                   object);
            fclose(f);
            return 2;
        }
        out = new OmfFileOut(of);
        cg = new CodeGen(diag, *sema, *out);
        cg->setErrorMode(optX ? CodeGen::ERR_X :
                         optE ? CodeGen::ERR_E : CodeGen::ERR_NONE);
        cg->setEventMode(optV ? CodeGen::EV_V :
                         optW ? CodeGen::EV_W : CodeGen::EV_NONE);
        cg->begin(source);
        sema->setSink(cg);
    }

    static char text[1024];
    Stmt *line;
    while (parser->parseLine(&line)) {
        sema->analyze(line);
        if (dump && line) {
            dumpStmts(line, text, sizeof text);
            printf("%d: %s\n", line->line, text);
        }
    }
    sema->finish();
    if (cg) {
        ok = cg->finish();
        delete cg;
        delete out;
        if (fclose(of) != 0)
            ok = false;
        if (!ok)
            remove(object);
    }
    delete sema;
    delete parser;
    delete lexer;
    fclose(f);

    printf("\n%5d Warning Error(s)\n%5d Severe  Error(s)\n",
           diag.warningCount(), diag.severeCount());
    if (diag.severeCount() > 0)
        return 1;
    if (!ok) {
        printf("BC16 : fatal error : cannot write %s\n", object);
        return 2;
    }
    return 0;
}
