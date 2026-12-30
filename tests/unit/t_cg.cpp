/*
 * Code generation tests: x86 encoding and label patching (CodeBuf), the
 * module layout BC 7.1 uses (CodeGen). Running the generated programs is
 * checked by tests/cg/cgcheck.sh (make cgcheck).
 */
#include <stdio.h>
#include <string.h>

#include "test.h"
#include "../../src/bc16/codegen.h"
#include "../../src/bc16/parser.h"
#include "../../src/common/omf.h"

using namespace b16;

/* Static: the DOS stack is small. */
static unsigned char obj[16384];
static long objLen;
static unsigned char img[8192];

/* Image of segment seg of obj (LEDATA records applied in order). */
static unsigned image(unsigned seg)
{
    memset(img, 0, sizeof img);
    OmfMemIn in(obj, objLen);
    OmfReader *r = new OmfReader(in);
    unsigned size = 0;
    while (r->next()) {
        if (r->baseType() != OMF_LEDATA || r->getIndex() != seg)
            continue;
        unsigned long o = r->getOffset();
        while (!r->atEnd() && o < sizeof img)
            img[o++] = (unsigned char)r->getByte();
        if (o > size)
            size = (unsigned)o;
    }
    delete r;
    return size;
}

static bool hasExtern(const char *want)
{
    OmfMemIn in(obj, objLen);
    OmfReader *r = new OmfReader(in);
    char name[64];
    bool found = false;
    while (!found && r->next()) {
        if (r->baseType() != OMF_EXTDEF)
            continue;
        while (!r->atEnd() && !r->bad()) {
            r->getName(name, sizeof name);
            r->getIndex();
            if (strcmp(name, want) == 0)
                found = true;
        }
    }
    delete r;
    return found;
}

/* Offset of public want in segment 1, or -1 (PUBDEF records must be
   well-formed: base group and segment, then names). */
static long publicAt(const char *want)
{
    OmfMemIn in(obj, objLen);
    OmfReader *r = new OmfReader(in);
    char name[64];
    long found = -1;
    while (r->next()) {
        if (r->baseType() != OMF_PUBDEF)
            continue;
        unsigned group = r->getIndex();
        unsigned seg = r->getIndex();
        if (group == 0 && seg == 0)
            r->getWord();
        while (!r->atEnd() && !r->bad()) {
            r->getName(name, sizeof name);
            unsigned long off = r->getOffset();
            r->getIndex();
            if (!r->bad() && seg == 1 && strcmp(name, want) == 0)
                found = (long)off;
        }
        if (r->bad())
            found = -2;
    }
    delete r;
    return found;
}

static bool bytesAt(unsigned at, const char *hex)
{
    for (unsigned i = 0; hex[0] && hex[1]; hex += 2, ++i) {
        unsigned v = 0;
        for (int k = 0; k < 2; ++k) {
            char c = hex[k];
            v = v * 16 + (unsigned)(c <= '9' ? c - '0' : c - 'A' + 10);
        }
        if (img[at + i] != v)
            return false;
        if (hex[2] == ' ')
            ++hex;
    }
    return true;
}

/* A writer with one code segment (index 1) */
static OmfMemOut *out;
static OmfWriter *writer;

static void open()
{
    out = new OmfMemOut(obj, sizeof obj);
    writer = new OmfWriter(*out);
    writer->header("T");
    unsigned n = writer->name("CODE");
    writer->segment(n, n, OMF_ALIGN_PARA, OMF_COMB_PUBLIC);
}

static void close()
{
    writer->finish(false);
    objLen = out->length();
    delete writer;
    delete out;
}

TEST(x86_encoding)
{
    open();
    CodeBuf *c = new CodeBuf(*writer, 1, 0);
    Mem bp = { Mem::BP, 0, -0x14 };
    Mem si = { Mem::SI, 0, 0 };
    Mem si2 = { Mem::SI, 0, 200 };
    c->movRegImm(R_AX, 0x1234);         /* B8 34 12 */
    c->movRegMem(R_AX, bp);             /* 8B 46 EC */
    c->movMemReg(si2, R_DX);            /* 89 94 C8 00 */
    c->aluRegImm(A_ADD, R_AX, 5);       /* 83 C0 05 */
    c->aluRegImm(A_CMP, R_AX, 300);     /* 3D 2C 01 */
    c->aluRegImm(A_SUB, R_DX, 1000);    /* 81 EA E8 03 */
    c->aluRegReg(A_OR, R_AX, R_DX);     /* 0B C2 */
    c->group3Reg(G3_NEG, R_DX);         /* F7 DA */
    c->group3Mem(G3_IDIV, bp);          /* F7 7E EC */
    c->push(R_AX);                      /* 50 */
    c->pop(R_CX);                       /* 59 */
    c->incDecMem(false, si);            /* FF 04 */
    c->xchgRegMem(R_DX, si);            /* 87 14 */
    c->movMemImm(bp, 7);                /* C7 46 EC 07 00 */
    c->flush();
    CHECK(!c->failed());
    delete c;
    close();
    CHECK_INT(image(1), 38);
    CHECK(bytesAt(0, "B83412 8B46EC 8994C800 83C005 3D2C01 81EAE803 0BC2 F7DA"));
    CHECK(bytesAt(24, "F77EEC 50 59 FF04 8714 C746EC0700"));
}

TEST(x86_labels)
{
    open();
    CodeBuf *c = new CodeBuf(*writer, 1, 0);
    unsigned back = c->newLabel();
    c->bind(back);
    unsigned fwd = c->newLabel();
    c->jmp(fwd);                        /* 0: E9 rel16 */
    c->jcc(CC_E, fwd);                  /* 3: 75 03 E9 rel16 */
    for (int i = 0; i < 3000; ++i)      /* flushes the buffer */
        c->byte(0x90);
    CHECK_INT(c->pending(), 2);
    c->bind(fwd);                       /* 3008 */
    CHECK_INT(c->pending(), 0);
    c->jmp(back);                       /* 3008: E9 3D F4 */
    c->jcc(CC_NE, back);                /* 3011: 74 03 E9 38 F4 */
    unsigned self = c->newLabel();
    c->bind(self);
    c->jmp(self);                       /* 3016: EB FE */
    unsigned call = c->newLabel();
    c->call(call);                      /* 3018: E8 02 00 */
    c->address(call);                   /* 3021: offset 3023 */
    c->bind(call);
    c->flush();
    CHECK(!c->failed());
    delete c;
    close();
    CHECK_INT(image(1), 3023);
    CHECK(bytesAt(0, "E9BD0B 7503E9B80B 90"));
    CHECK(bytesAt(3008, "E93DF4 7403E938F4 EBFE E80200 CF0B"));
}

TEST(omf_patch_pending)
{
    /* A patch over the end of a written LEDATA and the start of the
       pending one (CodeBuf patches forward jumps this way). */
    static unsigned char zeros[1024];
    static const unsigned char ab[2] = { 0xAA, 0xBB };
    open();
    writer->data(1, 0, zeros, 1024);
    writer->data(1, 1024, zeros, 10);
    writer->patch(1, 1023, ab, 2);
    writer->patch(1, 2, ab, 1);
    close();
    CHECK_INT(image(1), 1034);
    CHECK_INT(img[1023], 0xAA);
    CHECK_INT(img[1024], 0xBB);
    CHECK_INT(img[2], 0xAA);
    CHECK_INT(img[3], 0);
}

TEST(omf_pubdef_after_data)
{
    /* A PUBDEF batch flushed by a LEDATA: the next public starts a new
       record with its base indices (it used to be written without). */
    static const unsigned char nop[1] = { 0x90 };
    open();
    writer->publicSym("ONE", 0, 1, 0);
    writer->data(1, 0, nop, 1);
    writer->data(1, 1, nop, 1, 0);
    writer->publicSym("TWO", 0, 1, 1);
    close();
    CHECK_INT(publicAt("ONE"), 0);
    CHECK_INT(publicAt("TWO"), 1);
}

static Diag cdiag;

/* Compiles src into obj; returns the number of severe errors. */
static CodeGen::Options *switches;   /* for the next compile(), or 0 */

static int compile(const char *src, int errMode = CodeGen::ERR_NONE,
                   int evMode = CodeGen::EV_NONE)
{
    cdiag = Diag();
    cdiag.setEcho(false);
    StringSource s(src);
    Lexer *lx = new Lexer(s, cdiag);
    Parser *p = new Parser(*lx, cdiag);
    Sema *sema = new Sema(cdiag);
    sema->setErrorOptions(errMode != CodeGen::ERR_NONE,
                          errMode == CodeGen::ERR_X);
    sema->setEventOptions(evMode != CodeGen::EV_NONE);
    OmfMemOut *o = new OmfMemOut(obj, sizeof obj);
    CodeGen *cg = new CodeGen(cdiag, *sema, *o);
    cg->setErrorMode(errMode);
    cg->setEventMode(evMode);
    if (switches)
        cg->options() = *switches;
    cg->begin("C:\\DIR\\T1.BAS");
    sema->setSink(cg);
    Stmt *st;
    while (p->parseLine(&st))
        sema->analyze(st);
    sema->finish();
    cg->finish();
    objLen = o->length();
    delete cg;
    delete o;
    delete sema;
    delete p;
    delete lx;
    return cdiag.severeCount();
}

TEST(cg_module_layout)
{
    CHECK_INT(compile("PRINT 1\nX% = 2\nPRINT X%\n"), 0);
    CHECK(image(1) > 0x30);
    /* Header: "bl", the module name, FFFF 1084 */
    CHECK(bytesAt(0, "626C 5431202020202020 0000"));
    CHECK(bytesAt(0x2C, "FFFF8410"));
    /* PRINT 1: mov ax,1; push ax; call far B$PEI2 */
    CHECK(bytesAt(0x30, "B80100 50 9A00000000"));
    /* X% = 2: mov word [X%],2 (offset 6 of BC_DATA, by the fixup) */
    CHECK(bytesAt(0x39, "C7060000 0200"));
    /* PRINT X%: mov ax,[X%]; push ax; call far B$PEI2; call far B$CENP */
    CHECK(bytesAt(0x3F, "8B060000 50 9A00000000 9A00000000"));
    CHECK(hasExtern("B$PEI2"));
    CHECK(hasExtern("B$CENP"));
    CHECK(hasExtern("B$mpsbps"));
    /* BC_DS (segment 10): the end of the DATA list */
    CHECK_INT(image(10), 3);
    CHECK(bytesAt(0, "FFFF01"));
}

/* The statement table of /E and /X (laid out as BC 7.1 does) */
TEST(cg_string_append)
{
    /* x$ = a + b with no temporary: B$SACT(x, a, b), as BC 7.1; with a
       temporary (a function result): B$SCAT then B$SASS */
    CHECK_INT(compile("X$ = X$ + \"a\"\n"), 0);
    CHECK(hasExtern("B$SACT"));
    CHECK(!hasExtern("B$SCAT"));
    CHECK_INT(compile("X$ = X$ + LEFT$(Y$, 1)\n"), 0);
    CHECK(!hasExtern("B$SACT"));
    CHECK(hasExtern("B$SCAT"));
}

TEST(cg_error_table)
{
    const char *src = "10 X% = 1\nERROR 5\n20 RESUME NEXT\n";
    CHECK_INT(compile(src, CodeGen::ERR_X), 0);
    CHECK(image(1) > 0x30);
    /* 0Ah: offset of the table; 2Eh: flags 40h (/E), 20h (/X) and
       1000h (/O) (BC 7.1) */
    CHECK(bytesAt(0x0A, "4900"));
    CHECK(bytesAt(0x2E, "E410"));
    CHECK(bytesAt(0, "626C"));
    /* ERROR 5: B$SERR(5); RESUME NEXT: B$RESN; then B$CENP */
    CHECK(bytesAt(0x36, "B80500 50 9A00000000 9A00000000 9A00000000"));
    /* one entry per statement: (offset, last line number), then 0 */
    CHECK(bytesAt(0x49, "30000A00 36000A00 3F001400 0000"));
    CHECK(hasExtern("B$SERR"));
    CHECK(hasExtern("B$RESN"));
    /* /E: the line numbers only */
    CHECK_INT(compile(src, CodeGen::ERR_E), 1);   /* RESUME NEXT needs /X */
    CHECK_INT(compile("10 X% = 1\nERROR 5\n20 RESUME 10\n", CodeGen::ERR_E),
              0);
    CHECK(image(1) > 0x30);
    CHECK(bytesAt(0x2E, "C410"));
    CHECK(bytesAt(0x4C, "30000A00 3F001400 0000"));
    CHECK(bytesAt(0x0A, "4C00"));
}

/* OPEN FOR ISAM: the TYPE description in BC_CN, B$IOPN; a SEEK key */
TEST(cg_isam)
{
    const char *src = "TYPE R\nID AS INTEGER\nNm AS STRING * 3\nEND TYPE\n"
                      "OPEN \"A\" FOR ISAM R \"T\" AS 1\nSEEKGT 1, 5&\n";
    CHECK_INT(compile(src), 0);
    /* BC_CN (segment 9): 2 elements, INTEGER ID, STRING * 3 NM (BC 7.1) */
    CHECK(image(9) >= 12);
    CHECK(bytesAt(0, "0200 03494400 0C03004E4D00"));
    CHECK(image(1) > 0x30);
    /* B$IOPN("A", "T", 1, 0, far description) */
    CHECK(bytesAt(0x30, "B8000050 B8000050 B8010050 33C050 BB0000 1E 53"
                        "9A00000000"));
    /* B$ISEK(1, 4, 5&, 6 bytes, 8 = GT) */
    CHECK(bytesAt(0x49, "B8010050 B8040050 B80500 BA0000 52 50 B8060050"
                        "B8080050 9A00000000"));
    CHECK(hasExtern("B$IOPN"));
    CHECK(hasExtern("B$ISEK"));
}

/* /V and /W: the event check routine after the header, and its calls */
TEST(cg_events)
{
    const char *src = "ON UEVENT GOSUB 10\nX% = 1\n10 RETURN\n";
    CHECK_INT(compile(src, CodeGen::ERR_NONE, CodeGen::EV_V), 0);
    CHECK(image(1) > 0x30);
    CHECK(bytesAt(0, "626C"));
    CHECK(bytesAt(0x2E, "841C"));
    /* jmp over / cmp b$EVTFLG, 0 / jnz / ret / pop ax / push cs / push ax /
       jmp far B$EVK1 */
    CHECK(bytesAt(0x30, "E91000 833E000000 7501 C3 58 0E 50 EA00000000"));
    CHECK(hasExtern("B$EVK1"));
    CHECK(hasExtern("B$ONUE"));
    CHECK(hasExtern("B$RETA"));
    /* B$ONUE(far label), check, X% = 1, check, RETURN */
    CHECK(bytesAt(0x43, "B8 5600 0E 50 9A00000000 E8E3FF C70600000100 E8DAFF"
                        " 9A00000000"));
    CHECK_INT(compile(src, CodeGen::ERR_NONE, CodeGen::EV_W), 0);
    CHECK(image(1) > 0x30);
    CHECK(bytesAt(0x2E, "8418"));
    /* the check at line 10 only */
    CHECK(bytesAt(0x4D, "C70600000100 E8DDFF 9A00000000"));
    /* ON event needs /V or /W */
    CHECK_INT(compile(src), 1);
    CHECK_INT(cdiag.record(0).code, D_NEED_V);
}

TEST(cg_unsupported)
{
    const char *f = "COMMON F()\nREDIM F(1,1,1,1,1,1,1,1,1)\n";
    char src[128];
    sprintf(src, "%sPRINT 1\n", f);
    CHECK_INT(compile(src), 1);
    CHECK_INT(cdiag.record(0).code, D_CG_UNSUPPORTED);
    /* Only the first one is reported: generation stops there. */
    sprintf(src, "%s%s", f, "DIM G(1,1,1,1,1,1,1,1,1)\n");
    CHECK_INT(compile(src), 1);
    /* An analysis error: no code, no extra message */
    CHECK_INT(compile("X% = \"A\"\nPRINT 1.5 * Y\n"), 1);
    CHECK_INT(cdiag.record(0).code, D_TYPE_MISMATCH);
    /* Array limits, as BC 7.1 */
    CHECK_INT(compile("DIM A(20000) AS LONG\n"), 1);
    CHECK_INT(cdiag.record(0).code, D_ARRAY_TOO_BIG);
}

/* The header flags and the code of BC's switches, as BC 7.1 */
TEST(cg_switches)
{
    CodeGen::Options o;
    memset(&o, 0, sizeof o);
    o.comBuffer = 4096;
    o.isamBuffers = 5;
    o.isamIndexes = 7;
    o.isamEms = 20;
    o.shareEms = o.noPacking = true;
    switches = &o;
    CHECK_INT(compile("X! = CVS(\"abcd\")\n"), 0);
    CHECK(hasExtern("B$FCVS"));
    CHECK(image(1) > 0x30);
    CHECK(bytesAt(0x24, "0500 0700 1400 0000 0010 9430"));
    o.mbf = o.rowMajor = true;
    CHECK_INT(compile("DIM A%(2, 3)\nI% = 1\nA%(1, I%) = 5\n"
                      "X! = CVS(\"abcd\")\n"), 0);
    CHECK(hasExtern("B$MCVS"));
    CHECK(!hasExtern("B$HARY"));
    CHECK(image(1) > 0x30);
    CHECK(bytesAt(0x2E, "9431"));
    /* /D: B$LINA, X% = X% + 1 with INTO, the element by B$HARY */
    memset(&o, 0, sizeof o);
    o.debug = true;
    CHECK_INT(compile("DIM A%(2)\nX% = X% + 1\nA%(X%) = 1\n"), 0);
    CHECK(hasExtern("B$HARY"));
    CHECK(image(1) > 0x30);
    CHECK(bytesAt(0x2E, "8510"));
    CHECK(bytesAt(0x30, "9A00000000 9A00000000 8B060000 83C001 CE"));
    /* /Ah: only dynamic arrays, flag 02h of the descriptor */
    memset(&o, 0, sizeof o);
    o.hugeArr = true;
    CHECK_INT(compile("DIM A%(2)\nI% = 1\nA%(I%) = 1\n"), 0);
    CHECK(!hasExtern("B$HARY"));
    CHECK_INT(compile("REM $DYNAMIC\nDIM A%(2)\nI% = 1\nA%(I%) = 1\n"), 0);
    CHECK(hasExtern("B$HARY"));
    CHECK(image(1) > 0x30);
    CHECK(bytesAt(0x2E, "8450"));
    /* /Fs: far string constants; LEN calls the runtime */
    memset(&o, 0, sizeof o);
    o.farStrings = true;
    CHECK_INT(compile("X$ = \"ab\"\nPRINT LEN(X$)\n"), 0);
    CHECK(hasExtern("B$FLEN"));
    CHECK(image(9) == 10);
    CHECK(bytesAt(4, "0000 0200 6162"));
    switches = 0;
}

TEST(cg_files)
{
    /* the statements cgcheck does not run (DOSBox has no SHARE, no
       printer...): their runtime entry points, as BC 7.1 calls them */
    CHECK_INT(compile("LOCK #1: UNLOCK 1, 2 TO 3\nIOCTL #1, \"X\": "
                      "PRINT IOCTL$(1); LPOS(1)\n"
                      "BSAVE \"A\", 0, 10: BLOAD \"A\", 5\n"
                      "WIDTH 80: WIDTH #1, 40: WIDTH \"LPT1:\", 80: "
                      "WIDTH LPRINT 132\nFILES: CHDRIVE \"C\"\n"
                      "PRINT CURDIR$; DIR$\nLPRINT \"A\";\n"), 0);
    const char *const names[] = {
        "B$LOCK", "B$SICT", "B$FICT", "B$LPOS", "B$BSAV", "B$BLOD",
        "B$WIDT", "B$FWID", "B$DWID", "B$LWID", "B$FILS", "B$CHDR",
        "B$FCD0", "B$FDR0", "B$LPRT", "B$PEOS"
    };
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; ++i)
        CHECK(hasExtern(names[i]));
    /* B$OPEN(name, number, LEN or FFFFh, mode | access << 8 | lock << 12) */
    CHECK_INT(compile("OPEN \"F\" FOR BINARY ACCESS READ LOCK WRITE AS 3\n"), 0);
    image(1);
    CHECK(bytesAt(0x33, "50 B80300 50 B8FFFF 50 B82021 50"));
}

TEST(cg_procedures)
{
    CHECK_INT(compile("DECLARE SUB S (A%, BYVAL B%)\n"
                      "S 1, 2\n"
                      "SUB S (A%, BYVAL B%)\n"
                      "A% = B%\n"
                      "L$ = \"\"\n"
                      "END SUB\n"), 0);
    image(1);
    long at = publicAt("S");
    CHECK(at > 0x30);
    /* mov cx,4 (the local L$); call far B$ENRA;
       A% = B%: mov ax,[bp+6]; mov si,[bp+8]; mov [si],ax;
       L$ = "": mov ax,offset ""; push ax; lea ax,[bp-16h]; push ax;
       call far B$SASS;
       free L$: lea ax,[bp-16h]; push ax; call far B$STDL;
       call far B$EXSA; retf 4 */
    CHECK(bytesAt((unsigned)at, "B90400 9A00000000 8B4606 8B7608 8904"
                                "B80000 50 8D46EA 50 9A00000000"
                                "8D46EA 50 9A00000000 9A00000000 CA0400"));
    CHECK(hasExtern("B$ENRA"));
    CHECK(hasExtern("B$STDL"));
    /* the call: the constant 1 goes to a temporary, B% by value */
    CHECK(hasExtern("S"));
    CHECK_INT(compile("DEF FNA% (X%) = X% + 1\nPRINT FNA%(2)\n"), 0);
    CHECK(hasExtern("B$ENFA"));
    CHECK(hasExtern("B$EXFA"));
}

TEST(cg_external_names)
{
    /* As BC 7.1: CDECL is _name in lower case (arguments pushed right to
       left, removed by the caller), ALIAS is used as is, the others are
       in upper case; an undeclared CALL passes addresses. */
    CHECK_INT(compile("DECLARE SUB Ext1 CDECL (BYVAL A%, BYVAL B%)\n"
                      "DECLARE SUB Ext2 ALIAS \"real_name\" (A%)\n"
                      "DECLARE FUNCTION Ext3& (SEG A%)\n"
                      "Ext1 1, 2\nExt2 3\nX& = Ext3&(Y%)\n"
                      "CALL Und(Y%, \"s\")\n"), 0);
    CHECK(hasExtern("_ext1"));
    CHECK(hasExtern("real_name"));
    CHECK(hasExtern("EXT3"));
    CHECK(hasExtern("UND"));
    CHECK(!hasExtern("EXT1"));
    image(1);
    /* Ext1 1, 2: mov ax,2; push ax; mov ax,1; push ax; call; add sp,4 */
    CHECK(bytesAt(0x30, "B80200 50 B80100 50 9A00000000 83C404"));
}

TEST(cg_arrays_data)
{
    CHECK_INT(compile("DEFINT A-Z\nDIM A(10)\nA(3) = 5\nI = 4\n"
                      "A(I) = A(3) + 1\n' $DYNAMIC\nDIM D(10)\nD(I) = 7\n"
                      "DATA 1, \"two\"\nREAD X\nINPUT ; \"p\", Y\n"), 0);
    image(1);
    /* A(I) = ...: push ax; mov ax,[I]; mov bx,ax; shl bx,1; pop ax;
       mov [bx+A],ax (static: the fixup gives the address of A) */
    CHECK(bytesAt(0x43, "50 8B060000 8BD8 D1E3 58 89870000"));
    /* DIM D(10): lower bound, upper bound, size 2, 1 dimension + far,
       descriptor; call far B$DDIM */
    CHECK(bytesAt(0x51, "B80000 50 B80A00 50 B80200 50 B80101 50 B80000 50"
                        "9A00000000"));
    CHECK(hasExtern("B$DDIM"));
    /* D(I) = 7: ... mov si,offset D; add bx,[si+0Ah]; mov es,[si+2];
       mov word es:[bx],7 */
    CHECK(bytesAt(0x72, "BE0000 035C0A 8E4402 26C7070700"));
    /* DATA: a NOP; INPUT: table after jmp short: 1 item + 1, 0, flags
       (comma: no "?", ";": no new line), INTEGER */
    CHECK(bytesAt(0x80, "90"));
    CHECK(bytesAt(0x9D, "EB04 02000302"));
    CHECK(hasExtern("B$INPP"));
    CHECK(hasExtern("B$PEOS"));
    /* BC_DS: code offset of the DATA's NOP, its text, 0; the end mark */
    CHECK_INT(image(10), 15);
    CHECK(bytesAt(0, "8000 2031 2C20 2274 776F 22 00 FFFF01"));
}

TEST(cg_float)
{
    CHECK_INT(compile("A! = B! * 2 + C!\nIF A! < B! THEN K% = 1\n"
                      "Y@ = Z@ + 1\nD# = 2 * (A! - B!)\n"), 0);
    image(1);
    /* 8087 instructions as emulator interrupts (INT 34h-3Dh), as BC:
       fld dword [B]; fmul dword [2.0 in BC_CN]; fadd dword [C];
       fstp dword [A]; fwait */
    CHECK(bytesAt(0x30, "CD350600 00CD340E 0000CD34 06 0000 CD351E0000 CD3D"));
    CHECK(hasExtern("FIDRQQ"));             /* pulls in the emulator */
    /* A! < B!: fld [B]; fld [A]; fwait; call far B$FCMP; jc (unsigned) */
    CHECK(bytesAt(0x46, "CD350600 00 CD350600 00 CD3D 9A00000000 72"));
    CHECK(hasExtern("B$FCMP"));
    /* CURRENCY on the CPU stack: mov bx,offset Z; call far __aFcyld ... */
    CHECK(bytesAt(0x62, "BB0000 9A00000000 BB0000 9A00000000 9A00000000"
                        "BB0000 9A00000000"));
    CHECK(hasExtern("__aFcyadd"));
    CHECK(hasExtern("__aFcyst"));
    /* 2 * (A! - B!): the complex operand first, then fmul dword [2.0];
       fstp qword [D] */
    CHECK(bytesAt(0x7F, "CD350600 00 CD342600 00 CD340E0000 CD391E0000 CD3D"));
    /* BC_CN: 2.0 as a SINGLE, the CURRENCY 1 (10000), 2.0 again */
    CHECK_INT(image(9), 16);
    CHECK(bytesAt(0, "00000040 10270000 00000000 00000040"));
}
