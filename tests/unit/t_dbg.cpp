/* DBG16's map of the statements (src/dbg16/srcmap.h) */
#include "test.h"

#include <stdio.h>
#include <string.h>

#include "../../src/dbg16/srcmap.h"

using namespace b16;

static void w16(FILE *f, unsigned v)
{
    fputc(v & 255, f);
    fputc(v >> 8 & 255, f);
}

static void w32(FILE *f, unsigned long v)
{
    w16(f, (unsigned)(v & 0xFFFF));
    w16(f, (unsigned)(v >> 16));
}

static void name(FILE *f, int tag, int bytes, const char *s)
{
    fputc(bytes + (int)strlen(s), f);
    fputc(tag, f);
}

/* A module at seg:off with one file, a SUB at +40h (16 bytes) and the
   statements given as offset, line, column */
static void module(FILE *f, unsigned seg, unsigned off, const char *file,
                   const char *sub, const unsigned *st, int n)
{
    name(f, DBG_MODULE, 7, "MOD");
    w16(f, seg); w16(f, off); fputc(1, f); w16(f, 0); fputs("MOD", f);
    name(f, DBG_FILE, 1, file);
    fputc(1, f); fputs(file, f);
    name(f, DBG_PROC, 11, sub);
    w16(f, seg); w16(f, off + 0x40); w16(f, 16);
    fputc(DPK_SUB, f); fputc(0, f); fputc(0, f); w16(f, 0); fputs(sub, f);
    fputc(5 + 5 * n, f); fputc(DBG_LINES, f);
    w16(f, seg); w16(f, off); fputc(1, f);
    for (int i = 0; i < n; ++i, st += 3) {
        w16(f, st[0]); w16(f, st[1]); fputc((int)st[2], f);
    }
    fputc(2, f); fputc(DBG_END, f); w16(f, 0x50);
}

TEST(dbg_srcmap)
{
    static const unsigned a[] = { 0x30, 1, 1, 0x34, 2, 11, 0x38, 2, 3,
                                  0x40, 5, 5, 0x48, 6, 1 };
    static const unsigned b[] = { 0x30, 2, 1, 0x40, 9, 5 };
    FILE *f = fopen("SRCMAP.TMP", "wb+");
    CHECK(f != 0);
    if (!f)
        return;
    /* two modules in one segment: the second one starts at 50h */
    module(f, 7, 0, "ONE.BAS", "CLS@SHOW", a, 5);
    long m2 = ftell(f);
    module(f, 7, 0x50, "SRC\\TWO.BAS", "SHOW2", b, 2);
    long end = ftell(f);
    w32(f, 0); w32(f, m2); w32(f, m2); w32(f, end - m2);
    w32(f, end); w32(f, end); w16(f, 2); w16(f, 0); w16(f, 0x20);
    w16(f, DBG_VERSION); w32(f, end + 40); fputs("B16D", f);

    DbgFile d;
    SrcMap *m = new SrcMap;
    Place p;
    CHECK(d.open(f));
    CHECK(m->load(d));
    CHECK(m->exact(7, 0x34, p) && p.stmt().line == 2);
    CHECK(m->last(m->proc("SHOW"), p) && p.stmt().line == 6);
    CHECK(m->exact(7, 0x34, p));
    CHECK(m->notFirst(p));
    CHECK(!m->exact(7, 0x35, p));
    CHECK(!m->exact(8, 0x34, p));
    /* the second module's addresses are after its start */
    CHECK(m->exact(7, 0x80, p) && p.stmt().line == 2);
    CHECK_STR(p.run->file->name, "SRC\\TWO.BAS");
    /* the statement of an address, of a return address */
    CHECK(m->at(7, 0x37, false, p) && p.stmt().off == 0x34);
    CHECK(m->at(7, 0x38, false, p) && p.stmt().off == 0x38);
    CHECK(m->at(7, 0x38, true, p) && p.stmt().off == 0x34);
    CHECK(!m->at(7, 0x60, false, p));       /* before the first one of TWO */
    CHECK(!m->at(7, 0xA0, false, p));       /* after its code */
    /* lines: the leftmost statement, from a column, the next line */
    const SrcFile *one = m->file("one"), *two = m->file("two.bas");
    CHECK(one != 0 && two != 0 && one != two);
    CHECK(m->file("three") == 0);
    CHECK(m->line(one, 2, 0, p) && p.stmt().off == 0x38);
    CHECK(!m->notFirst(p));
    CHECK(m->line(one, 2, 4, p) && p.stmt().off == 0x34);
    CHECK(m->line(one, 3, 0, p) && p.stmt().line == 5);
    CHECK(!m->line(one, 7, 0, p));
    /* procedures: with or without the class */
    const Proc *q = m->proc("cls.show");
    CHECK(q != 0 && q == m->proc("Show"));
    CHECK(m->first(q, p) && p.stmt().off == 0x40);
    CHECK(m->proc("SHOW2%") == m->procAt(7, 0x95));
    CHECK(m->procAt(7, 0x50) == 0);
    delete m;
    fclose(f);
    remove("SRCMAP.TMP");
}
