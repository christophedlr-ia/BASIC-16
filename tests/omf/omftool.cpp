/*
 * OMF test tool (host).
 *
 *   omftool gen DIR    writes HELLO.OBJ and B16PUT.OBJ into DIR: a small
 *                      DOS program in two modules, built with OmfWriter
 *   omftool dump FILE  lists the records of an object file with OmfReader
 *   omftool seg FILE N OUT  writes the image of segment N (LEDATA records
 *                      applied in order, fixups not applied) to OUT
 *   omftool dbg FILE.EXE [-a]  the debugging information LINK16 /CO left in
 *                      it, without addresses, or with them
 *
 * tests/omf/omfcheck.sh links the generated modules with wlink and with
 * the QBX LINK.EXE, runs them in DOSBox, and checks the reader on objects
 * made by other tools.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/common/omf.h"
#include "../../src/common/dbginfo.h"
#include "../../src/bc16/types.h"

using namespace b16;

static OmfFixup fixup(unsigned char loc, unsigned char frameMethod,
                      unsigned frameIndex, unsigned char targetMethod,
                      unsigned targetIndex, long disp)
{
    OmfFixup f;
    f.loc = loc;
    f.selfRelative = false;
    f.frameMethod = frameMethod;
    f.frameIndex = frameIndex;
    f.targetMethod = targetMethod;
    f.targetIndex = targetIndex;
    f.displacement = disp;
    return f;
}

static FILE *create(const char *dir, const char *name)
{
    char path[512];
    sprintf(path, "%s/%s", dir, name);
    FILE *f = fopen(path, "w+b");
    if (!f)
        fprintf(stderr, "omftool: cannot create %s\n", path);
    return f;
}

/*
 * HELLO: prints a message from DGROUP, calls B16PUT (far, external) and
 * exits. The message is placed after 1010 bytes of padding, so that the
 * data spans two LEDATA records.
 */
static bool genHello(const char *dir)
{
    FILE *f = create(dir, "HELLO.OBJ");
    if (!f)
        return false;
    OmfFileOut out(f);
    OmfWriter *w = new OmfWriter(out);
    w->header("hello");
    w->translator("BASIC-16 OMF test");

    unsigned nText = w->name("_TEXT");
    unsigned nCode = w->name("CODE");
    unsigned nData = w->name("_DATA");
    unsigned nDataC = w->name("DATA");
    unsigned nStack = w->name("STACK");
    unsigned nDgroup = w->name("DGROUP");
    unsigned text = w->segment(nText, nCode, OMF_ALIGN_PARA, OMF_COMB_PUBLIC);
    unsigned data = w->segment(nData, nDataC, OMF_ALIGN_WORD, OMF_COMB_PUBLIC);
    unsigned stack = w->segment(nStack, nStack, OMF_ALIGN_PARA,
                                OMF_COMB_STACK);
    unsigned members[2] = { data, stack };
    unsigned dgroup = w->group(nDgroup, members, 2);
    unsigned put = w->external("B16PUT");
    w->publicSym("main_", 0, text, 0);

    /* data: padding, then the message */
    static unsigned char pad[1010];
    memset(pad, '.', sizeof pad);
    w->data(data, 0, pad, sizeof pad);
    static const char msg[] = "Hello from BASIC-16 OMF$";
    w->data(data, 1010, msg, sizeof msg - 1);
    w->space(stack, 512);

    /* code */
    unsigned pc = 0;
    static const unsigned char movAx[] = { 0xB8, 0, 0 };     /* mov ax,DGROUP */
    static const unsigned char movDs[] = { 0x8E, 0xD8 };     /* mov ds,ax */
    static const unsigned char movDx[] = { 0xBA, 0, 0 };     /* mov dx,msg */
    static const unsigned char dos9[] = { 0xB4, 0x09, 0xCD, 0x21 };
    static const unsigned char call[] = { 0x9A, 0, 0, 0, 0 }; /* call far */
    static const unsigned char quit[] = { 0xB8, 0x00, 0x4C, 0xCD, 0x21 };
    OmfFixup seg = fixup(OMF_LOC_BASE, OMF_M_TARGET, 0, OMF_M_GROUP, dgroup, 0);
    OmfFixup off = fixup(OMF_LOC_OFFSET, OMF_M_GROUP, dgroup, OMF_M_SEGMENT,
                         data, 1010);
    OmfFixup farCall = fixup(OMF_LOC_POINTER, OMF_M_TARGET, 0, OMF_M_EXTERNAL,
                         put, 0);
    w->data(text, pc, movAx, 1);
    w->data(text, pc + 1, movAx + 1, 2, &seg);
    pc += 3;
    w->data(text, pc, movDs, 2);
    pc += 2;
    w->data(text, pc, movDx, 1);
    w->data(text, pc + 1, movDx + 1, 2, &off);
    pc += 3;
    w->data(text, pc, dos9, 4);
    pc += 4;
    w->data(text, pc, call, 1);
    w->data(text, pc + 1, call + 1, 4, &farCall);
    pc += 5;
    w->data(text, pc, quit, 5);
    pc += 5;

    OmfFixup start = fixup(0, OMF_M_SEGMENT, text, OMF_M_SEGMENT, text, 0);
    w->finish(true, &start);
    bool ok = w->ok();
    delete w;
    fclose(f);
    return ok;
}

/* B16PUT: PUBLIC far routine that prints "!" and a new line. */
static bool genPut(const char *dir)
{
    FILE *f = create(dir, "B16PUT.OBJ");
    if (!f)
        return false;
    OmfFileOut out(f);
    OmfWriter *w = new OmfWriter(out);
    w->header("b16put");
    unsigned nSeg = w->name("B16PUT_TEXT");
    unsigned nCode = w->name("CODE");
    unsigned seg = w->segment(nSeg, nCode, OMF_ALIGN_BYTE, OMF_COMB_PUBLIC);
    w->publicSym("B16PUT", 0, seg, 2);
    static const unsigned char code[] = {
        0x90, 0x90,                         /* the entry is at offset 2 */
        0xB2, '!', 0xB4, 0x02, 0xCD, 0x21,  /* mov dl,'!'; mov ah,2; int 21h */
        0xB2, 13, 0xCD, 0x21,
        0xB2, 10, 0xCD, 0x21,
        0xCB                                /* retf */
    };
    w->data(seg, 0, code, sizeof code);
    w->finish(false);
    bool ok = w->ok();
    delete w;
    fclose(f);
    return ok;
}

static const char *recName(unsigned t)
{
    switch (t & ~1U) {
    case OMF_THEADR: return "THEADR";
    case OMF_LHEADR: return "LHEADR";
    case OMF_COMENT: return "COMENT";
    case OMF_MODEND: return "MODEND";
    case OMF_EXTDEF: return "EXTDEF";
    case OMF_PUBDEF: return "PUBDEF";
    case OMF_LINNUM: return "LINNUM";
    case OMF_LNAMES: return "LNAMES";
    case OMF_SEGDEF: return "SEGDEF";
    case OMF_GRPDEF: return "GRPDEF";
    case OMF_FIXUPP: return "FIXUPP";
    case OMF_LEDATA: return "LEDATA";
    case OMF_LIDATA: return "LIDATA";
    case OMF_COMDEF: return "COMDEF";
    case OMF_LEXTDEF: return "LEXTDEF";
    case OMF_LPUBDEF: return "LPUBDEF";
    case OMF_COMDAT: return "COMDAT";
    case OMF_LIBHDR: return "LIBHDR";
    case OMF_LIBEND: return "LIBEND";
    default: return "?";
    }
}

/* One line per record, plus the decoded contents of the main ones. */
static int segImage(const char *file, unsigned seg, const char *outName)
{
    FILE *f = fopen(file, "rb");
    if (!f) {
        fprintf(stderr, "omftool: cannot open %s\n", file);
        return 2;
    }
    OmfFileIn in(f);
    OmfReader *r = new OmfReader(in);
    static unsigned char image[65536];
    unsigned long size = 0;
    while (r->next()) {
        if (r->baseType() != OMF_LEDATA || r->getIndex() != seg)
            continue;
        unsigned long o = r->getOffset();
        while (!r->atEnd() && o < sizeof image)
            image[o++] = (unsigned char)r->getByte();
        if (o > size)
            size = o;
    }
    bool bad = r->error();
    delete r;
    fclose(f);
    FILE *out = fopen(outName, "wb");
    if (bad || !out) {
        fprintf(stderr, "omftool: cannot read %s or write %s\n", file, outName);
        if (out)
            fclose(out);
        return 2;
    }
    fwrite(image, 1, size, out);
    fclose(out);
    return 0;
}

static int dump(const char *file)
{
    FILE *f = fopen(file, "rb");
    if (!f) {
        fprintf(stderr, "omftool: cannot open %s\n", file);
        return 2;
    }
    OmfFileIn in(f);
    OmfReader *r = new OmfReader(in);
    char name[256];
    int records = 0;
    bool bad = false;
    while (r->next()) {
        ++records;
        printf("%s(%02X) len %u\n", recName(r->type()), r->type(), r->length());
        switch (r->baseType()) {
        case OMF_THEADR:
            r->getName(name, sizeof name);
            printf("  '%s'\n", name);
            break;
        case OMF_LNAMES:
            while (!r->atEnd() && !r->bad()) {
                r->getName(name, sizeof name);
                printf("  '%s'\n", name);
            }
            break;
        case OMF_SEGDEF: {
            unsigned acbp = r->getByte();
            unsigned long len = r->getOffset();
            if (acbp & 0x02)
                len = r->is32() ? 0x100000000UL - 1 : 0x10000UL;
            unsigned n = r->getIndex(), c = r->getIndex();
            printf("  acbp %02X len %lu name %u class %u\n", acbp, len, n, c);
            r->getIndex();
            break;
        }
        case OMF_GRPDEF:
            printf("  name %u:", r->getIndex());
            while (!r->atEnd() && !r->bad()) {
                r->getByte();
                printf(" %u", r->getIndex());
            }
            printf("\n");
            break;
        case OMF_EXTDEF:
            while (!r->atEnd() && !r->bad()) {
                r->getName(name, sizeof name);
                r->getIndex();
                printf("  '%s'\n", name);
            }
            break;
        case OMF_PUBDEF: {
            unsigned g = r->getIndex(), s = r->getIndex();
            if (s == 0)
                r->getWord();
            while (!r->atEnd() && !r->bad()) {
                r->getName(name, sizeof name);
                unsigned long o = r->getOffset();
                r->getIndex();
                printf("  '%s' %u:%u:%04lX\n", name, g, s, o);
            }
            break;
        }
        case OMF_LEDATA: {
            unsigned s = r->getIndex();
            unsigned long o = r->getOffset();
            printf("  seg %u offset %04lX bytes %u\n", s, o, r->remaining());
            break;
        }
        case OMF_FIXUPP: {
            OmfFixup fx;
            unsigned at;
            bool thread;
            while (r->getFixup(fx, at, thread)) {
                if (thread)
                    continue;
                printf("  %04X loc %u %s frame %u:%u target %u:%u+%ld\n", at,
                       fx.loc, fx.selfRelative ? "self" : "seg",
                       fx.frameMethod, fx.frameIndex, fx.targetMethod,
                       fx.targetIndex, fx.displacement);
            }
            break;
        }
        case OMF_MODEND:
            r->resetThreads();
            break;
        default:
            break;
        }
        if (r->bad()) {
            printf("  ** malformed contents\n");
            bad = true;
        }
    }
    if (r->error()) {
        printf("** bad record at offset %ld\n", r->position());
        bad = true;
    }
    printf("%d record(s)\n", records);
    delete r;
    fclose(f);
    return bad ? 1 : 0;
}

/* ---------------------------------------------------------------- */

static bool dbgAddrs;

static const char *dbgType(DbgRecord &r)
{
    static char t[32];
    int base = r.byte();
    unsigned arg = r.word();
    if (base == TB_FIXSTR || base == TB_RECORD || base == TB_OBJECT)
        sprintf(t, "%s:%u", typeName(base), arg);
    else
        strcpy(t, typeName(base));
    return t;
}

static void dbgAddr(DbgRecord &r)
{
    unsigned seg = r.word(), off = r.word();
    if (dbgAddrs)
        printf(" %04X:%04X", seg, off);
}

static void dbgFlags(unsigned f)
{
    static const char *const names[] = { "as", "shared", "static", "param",
                                         "result", "byval" };
    for (int i = 0; i < 6; ++i)
        if (f & (1u << i))
            printf(" %s", names[i]);
}

static void dbgPlace(DbgRecord &r)
{
    int how = r.byte();
    int off = r.sword();
    if (how == DST_NONE)
        printf(" (unused)");
    else if (how == DST_FRAME || how == DST_POINTER)
        printf(how == DST_FRAME ? " [bp%+d]" : " [[bp%+d]]", off);
}

static int dbgDump(const char *path)
{
    static DbgFile d;
    static DbgRecord r;
    FILE *f = fopen(path, "rb");
    if (!f || !d.open(f)) {
        fprintf(stderr, "omftool: no debugging information in %s\n", path);
        return 1;
    }
    for (unsigned i = 0; i < d.modules(); ++i) {
        d.module(i);
        while (d.next(r)) {
            switch (r.tag) {
            case DBG_MODULE: {
                printf("MODULE");
                dbgAddr(r);
                unsigned v = r.byte(), fl = r.word();
                printf(" v%u flags %u %s\n", v, fl, r.rest());
                break;
            }
            case DBG_END: {
                unsigned n = r.word();
                printf("END");
                if (dbgAddrs)
                    printf(" %u bytes", n);
                printf("\n");
                break;
            }
            case DBG_FILE: {
                unsigned n = r.byte();
                printf("FILE %u %s\n", n, r.rest());
                break;
            }
            case DBG_LINES: {
                printf("LINES");
                unsigned seg = r.word(), base = r.word();
                printf(" file %u:", r.byte());
                while (r.pos < r.len) {
                    unsigned off = r.word(), line = r.word(), col = r.byte();
                    printf(" %u.%u", line, col);
                    if (dbgAddrs)
                        printf("=%04X:%04X", seg, base + off);
                }
                printf("\n");
                break;
            }
            case DBG_TYPE: {
                unsigned n = r.word(), size = r.word();
                printf("TYPE %u %s size %u\n", n, r.rest(), size);
                break;
            }
            case DBG_ELEM:
            case DBG_FIELD: {
                const char *t = dbgType(r);
                unsigned off = r.word();
                unsigned dims = r.tag == DBG_FIELD ? r.byte() : 0;
                printf("  +%u %s %s", off, r.rest(), t);
                if (dims)
                    printf(" dims %u", dims);
                printf("\n");
                break;
            }
            case DBG_CLASS: {
                unsigned n = r.word(), base = r.word(), size = r.word();
                printf("CLASS %u %s base %u size %u\n", n, r.rest(), base,
                       size);
                break;
            }
            case DBG_CLASSAT:
                printf("CLASSAT");
                dbgAddr(r);
                printf(" %u\n", r.word());
                break;
            case DBG_CONST: {
                const char *t = dbgType(r);
                bool str = r.data[0] == TB_STRING;
                int fp = r.data[0] == TB_SINGLE || r.data[0] == TB_DOUBLE;
                printf("CONST %s %s = ", r.rest(), t);
                r.pos += strlen(r.rest()) + 1;
                double x;
                long long n;
                memcpy(&x, r.rest(), 8);
                memcpy(&n, r.rest(), 8);
                if (str)
                    printf("\"%s\"\n", r.rest());
                else if (fp)
                    printf("%g\n", x);
                else
                    printf("%lld\n", n);
                break;
            }
            case DBG_VARAT:
            case DBG_VAR:
            case DBG_ARRAYAT:
            case DBG_ARRAY: {
                bool arr = (r.tag & 0x7F) == DBG_ARRAY;
                printf(arr ? "ARRAY" : "VAR");
                if (r.tag & DBG_ADDR)
                    dbgAddr(r);
                const char *t = dbgType(r);
                unsigned fl = r.byte();
                dbgPlace(r);
                unsigned dims = arr ? r.byte() : 0;
                printf(" %s", r.rest());
                if (arr)
                    printf("(%u)", dims);
                printf(" %s", t);
                dbgFlags(fl);
                printf("\n");
                break;
            }
            case DBG_STATICARRAY: {
                printf("ARRAY");
                dbgAddr(r);
                const char *t = dbgType(r);
                unsigned fl = r.byte(), dims = r.byte();
                printf(" (");
                while (dims--) {
                    int lb = r.sword();
                    printf("%d TO %ld%s", lb, lb + (long)r.word() - 1,
                           dims ? ", " : "");
                }
                printf(") %s %s", r.rest(), t);
                dbgFlags(fl);
                printf("\n");
                break;
            }
            case DBG_SHARED: {
                const char *t = dbgType(r);
                unsigned arr = r.byte();
                printf("SHARED %s%s %s\n", r.rest(), arr ? "()" : "", t);
                break;
            }
            case DBG_PROC: {
                static const char *const kinds[] = { "SUB", "FUNCTION",
                                                     "DEF" };
                printf("PROC");
                dbgAddr(r);
                unsigned n = r.word(), k = r.byte(), fl = r.byte();
                const char *t = dbgType(r);
                printf(" %s %s", k < 3 ? kinds[k] : "?", r.rest());
                if (k != DPK_SUB)
                    printf(" %s", t);
                if (fl & DPF_STATIC)
                    printf(" static");
                if (fl & DPF_METHOD)
                    printf(" method");
                if (dbgAddrs)
                    printf(" %u bytes", n);
                printf("\n");
                break;
            }
            case DBG_ENDPROC:
                printf("ENDPROC\n");
                break;
            default:
                printf("?? %02X\n", r.tag);
                break;
            }
        }
    }
    if (dbgAddrs) {
        static char name[256];
        unsigned seg, off;
        d.rewindPublics();
        while (d.nextPublic(seg, off, name, sizeof name))
            printf("PUBLIC %04X:%04X %s\n", seg, off, name);
        printf("DGROUP %04X, %lu bytes\n", d.dgroup(), d.size());
    }
    fclose(f);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "dbg") == 0) {
        dbgAddrs = argc > 3 && strcmp(argv[3], "-a") == 0;
        return dbgDump(argv[2]);
    }
    if (argc == 3 && strcmp(argv[1], "gen") == 0)
        return genHello(argv[2]) && genPut(argv[2]) ? 0 : 1;
    if (argc == 3 && strcmp(argv[1], "dump") == 0)
        return dump(argv[2]);
    if (argc == 5 && strcmp(argv[1], "seg") == 0)
        return segImage(argv[2], (unsigned)atoi(argv[3]), argv[4]);
    fprintf(stderr, "usage: omftool gen DIR | dump FILE | seg FILE N OUT\n");
    return 2;
}
