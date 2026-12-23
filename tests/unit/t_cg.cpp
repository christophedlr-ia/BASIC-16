/*
 * Code generation tests: x86 encoding and label patching (CodeBuf), the
 * module layout BC 7.1 uses (CodeGen). Running the generated programs is
 * checked by tests/cg/cgcheck.sh (make cgcheck).
 */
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

static Diag cdiag;

/* Compiles src into obj; returns the number of severe errors. */
static int compile(const char *src)
{
    cdiag = Diag();
    cdiag.setEcho(false);
    StringSource s(src);
    Lexer *lx = new Lexer(s, cdiag);
    Parser *p = new Parser(*lx, cdiag);
    Sema *sema = new Sema(cdiag);
    OmfMemOut *o = new OmfMemOut(obj, sizeof obj);
    CodeGen *cg = new CodeGen(cdiag, *sema, *o);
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

TEST(cg_unsupported)
{
    CHECK_INT(compile("X = 1.5 * Y\n"), 1);
    CHECK_INT(cdiag.record(0).code, D_CG_UNSUPPORTED);
    CHECK_INT(compile("DIM A%(10)\n"), 1);
    CHECK_INT(cdiag.record(0).code, D_CG_UNSUPPORTED);
    /* Only the first one is reported: generation stops there. */
    CHECK_INT(compile("INPUT A$\nX = 1.5 * Y\n"), 1);
    /* An analysis error: no code, no extra message */
    CHECK_INT(compile("X% = \"A\"\nPRINT 1.5 * Y\n"), 1);
    CHECK_INT(cdiag.record(0).code, D_TYPE_MISMATCH);
}
