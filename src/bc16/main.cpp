/*
 * BC16 - BASIC-16 compiler driver.
 *
 *     BC16 [switches] source [,[object] [,[listing]]] [;]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../common/cmdline.h"
#include "../common/include.h"
#include "../common/memory.h"
#include "../common/path.h"
#include "../common/platform.h"
#include "../common/version.h"
#include "clsdecl.h"
#include "codegen.h"
#include "parser.h"
#include "sema.h"

using namespace b16;

enum { FNAME_MAX = 128 };

class FileIncludes : public IncludeHandler {
public:
    Source *open(const char *name)
    {
        FILE *f = openInclude(name);
        return f ? new FileSource(f, true) : 0;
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
           "  /AH      dynamic arrays may exceed 64 KB\n"
           "  /C:n     size of the COM receive buffer\n"
           "  /D       check overflows, subscripts, RETURN and Ctrl+Break\n"
           "  /E       error handling with ON ERROR and RESUME label\n"
           "  /ES      share expanded memory\n"
           "  /FS      far strings (QBX's runtime only)\n"
           "  /IB:n /IE:n /II:n  ISAM buffers, EMS to reserve, indexes\n"
           "  /MBF     CVS, CVD, MKS$, MKD$ use the Microsoft Binary Format\n"
           "  /NOLOGO  no banner\n"
           "  /R       arrays in row-major order\n"
           "  /V       event trapping, checked after each statement\n"
           "  /W       event trapping, checked at each line number or label\n"
           "  /X       error handling with RESUME, RESUME NEXT, RESUME 0 too\n"
           "  /ZA      print the syntax tree of each line (debugging)\n"
           "  /ZB      write the declarations of the classes, for other modules:\n"
           "           the .BI of a .CLS (object: its name); no object file\n"
           "  /ZI      write debugging information (for LINK16 /CO)\n"
           "  /ZS      check syntax and semantics only (no object file)\n"
           "\n"
           "/FPI, /G2, /LR, /O, /OT, /S, /T are accepted: they change nothing.\n");
}

/* The switches of BC 7.1 and ours. '=': takes a number; '!': known, but
   not supported */
static const char *const switches[] = {
    "?", "AH", "C=", "D", "E", "ES", "FPI", "FS", "G2", "IB=", "IE=", "II=",
    "LR", "MBF", "NOLOGO", "O", "OT", "R", "S", "T", "V", "W", "X", "ZA", "ZB", "ZI", "ZS",
    "!A", "!FBR", "!FBX", "!FPA", "!LP", "!Z", "!ZD", 0
};

/* /C:n, /Ib:n...: the number, or none */
static unsigned number(const CmdLine &cmd, const char *name, unsigned none)
{
    const CmdSwitch *s = cmd.findSwitch(name);
    if (!s)
        return none;
    unsigned long n = 0;
    const char *p = s->value ? s->value : "";
    if (!*p)
        n = 0x10000UL;
    for (; *p && n <= 0xFFFFUL; ++p) {
        if (*p < '0' || *p > '9') {
            n = 0x10000UL;
            break;
        }
        n = n * 10 + (unsigned long)(*p - '0');
    }
    if (n > 0xFFFFUL) {
        printf("BC16 : warning : /%s needs a number up to 65535, "
               "option ignored\n", name);
        return none;
    }
    return (unsigned)n;
}

/* Reports the switches that have no effect. */
static void checkSwitches(const CmdLine &cmd)
{
    char name[8];
    for (int i = 0; i < cmd.switchCount(); ++i) {
        const char *s = cmd.switchAt(i).name;
        int n = 0;
        for (; s[n] && n < 7; ++n)
            name[n] = (char)(s[n] >= 'a' && s[n] <= 'z' ? s[n] - 'a' + 'A'
                                                       : s[n]);
        name[n] = '\0';
        const char *const *k = switches;
        const char *w = 0;
        for (; *k && !w; ++k) {
            const char *t = **k == '!' ? *k + 1 : *k;
            int len = (int)strcspn(t, "=");
            if (!s[n] && len == n && strncmp(t, name, len) == 0)
                w = *k;
        }
        if (!w)
            printf("BC16 : warning : unknown option ignored : /%s\n", s);
        else if (*w == '!')
            printf("BC16 : warning : option not supported, ignored : /%s\n",
                   s);
    }
}

/* /ZB: writes the declarations of the classes in name, unless it holds them
   already: its date must not change for nothing. The exit code */
static int declarations(const char *source, const char *name, Source &src)
{
    ClassDecls *d = new ClassDecls;
    if (!d->read(src))
        outOfMemory();
    if (!d->classes()) {
        printf("BC16 : fatal error : no CLASS in %s\n", source);
        return 1;
    }
    const char *base = source + strlen(source);
    while (base > source && !strchr("/\\:", base[-1]))
        --base;
    /* what is there */
    int mark = (int)strlen(declMark), n = 0, c;
    const char *t = d->text();
    bool same = true;
    FILE *f = fopen(name, "rb");
    if (f) {
        for (; n < mark && (c = getc(f)) == (unsigned char)declMark[n]; ++n)
            ;
        if (n < mark) {
            printf("BC16 : fatal error : %s was not written by BC16 /ZB, "
                   "it is kept\n", name);
            fclose(f);
            return 1;
        }
        while ((c = getc(f)) != EOF && c != '\n')
            ;
        while (same && (c = getc(f)) != EOF)
            if (c != '\r')
                same = *t && (unsigned char)*t++ == c;
        same = same && !*t;
        fclose(f);
        if (same)
            return 0;
    }
    f = fopen(name, "w");
    if (f) {
        fprintf(f, "%s from %s: do not change it\n", declMark, base);
        fputs(d->text(), f);
        same = !ferror(f);
        same = fclose(f) == 0 && same;
    }
    if (!f || !same) {
        printf("BC16 : fatal error : cannot write %s\n", name);
        return 2;
    }
    delete d;
    return 0;
}

int main(int argc, char **argv)
{
    bool logo = true;
    for (int a = 1; a < argc; ++a)
        if (isSwitchChar(argv[a][0]) && stricmp_a(argv[a] + 1, "NOLOGO") == 0)
            logo = false;
    if (logo)
        banner();
    memoryMessage("BC16 : fatal error : Out of memory");

    CmdLine &cmd = *new CmdLine;        /* not on the DOS stack */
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

    checkSwitches(cmd);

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

    if (cmd.findSwitch("ZB")) {
        ok = obj ? defaultExt(obj, ".BI", object, FNAME_MAX)
                 : replaceExt(source, ".BI", object, FNAME_MAX);
        FileSource src(f, true);
        return ok ? declarations(source, object, src) : 2;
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
        CodeGen::Options &o = cg->options();
        o.hugeArr = cmd.findSwitch("AH") != 0;
        o.debug = cmd.findSwitch("D") != 0;
        o.rowMajor = cmd.findSwitch("R") != 0;
        o.mbf = cmd.findSwitch("MBF") != 0;
        o.farStrings = cmd.findSwitch("FS") != 0;
        o.noPacking = cmd.findSwitch("S") != 0;
        o.info = cmd.findSwitch("ZI") != 0;
        o.shareEms = cmd.findSwitch("ES") != 0;
        o.comBuffer = number(cmd, "C", 0xFFFF);
        o.isamBuffers = number(cmd, "IB", 0);
        o.isamIndexes = number(cmd, "II", 0);
        o.isamEms = number(cmd, "IE", 0);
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
