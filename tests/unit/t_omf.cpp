/*
 * OMF writer and reader tests (in memory). The objects are also checked
 * against real tools by tests/omf/omfcheck.sh (dmpobj, wlink, QBX LINK).
 */
#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "../../src/common/omf.h"

using namespace b16;

enum { BUF_SIZE = 8192 };

static OmfFixup fix(unsigned char loc, unsigned char fm, unsigned fi,
                    unsigned char tm, unsigned ti, long disp)
{
    OmfFixup f;
    f.loc = loc;
    f.selfRelative = false;
    f.frameMethod = fm;
    f.frameIndex = fi;
    f.targetMethod = tm;
    f.targetIndex = ti;
    f.displacement = disp;
    return f;
}

/* Reads records until one of type t; false if none. */
static bool seekRecord(OmfReader &r, unsigned char t)
{
    while (r.next())
        if (r.type() == t)
            return true;
    return false;
}

TEST(omf_record_checksum)
{
    unsigned char *buf = (unsigned char *)malloc(BUF_SIZE);
    OmfMemOut out(buf, BUF_SIZE);
    OmfWriter *w = new OmfWriter(out);
    w->header("TEST");
    w->finish(false);
    CHECK(w->ok());
    delete w;
    /* THEADR: 80 0005 04 'TEST' checksum */
    CHECK_INT(buf[0], 0x80);
    CHECK_INT(buf[1], 6);
    CHECK_INT(buf[2], 0);
    CHECK_INT(buf[3], 4);
    unsigned char sum = 0;
    for (int i = 0; i < 9; ++i)
        sum = (unsigned char)(sum + buf[i]);
    CHECK_INT(sum, 0);
    /* MODEND, non-main: 8A 0002 00 checksum */
    CHECK_INT(buf[9], 0x8A);
    CHECK_INT(buf[12], 0);
    CHECK_INT(out.length(), 14);

    OmfMemIn in(buf, out.length());
    OmfReader *r = new OmfReader(in);
    CHECK(r->next());
    char name[16];
    CHECK_INT(r->getName(name, sizeof name), 4);
    CHECK_STR(name, "TEST");
    CHECK(r->atEnd());
    CHECK(r->next());
    CHECK_INT(r->type(), OMF_MODEND);
    CHECK(!r->next());
    CHECK(!r->error());
    delete r;

    /* A wrong checksum is counted (LINK ignores it, and BC writes some);
       a zero checksum is accepted. */
    buf[8] ^= 1;
    OmfMemIn in2(buf, out.length());
    r = new OmfReader(in2);
    CHECK(r->next());
    CHECK(!r->error());
    CHECK_INT(r->badChecksums(), 1);
    delete r;
    buf[8] = 0;
    OmfMemIn in3(buf, out.length());
    r = new OmfReader(in3);
    CHECK(r->next());
    delete r;
    free(buf);
}

TEST(omf_segments_and_names)
{
    unsigned char *buf = (unsigned char *)malloc(BUF_SIZE);
    OmfMemOut out(buf, BUF_SIZE);
    OmfWriter *w = new OmfWriter(out);
    w->header("M");
    unsigned n1 = w->name("");
    unsigned n2 = w->name("CODE");
    /* indices above 127 take two bytes */
    unsigned last = 0;
    char nm[8];
    for (int i = 0; i < 200; ++i) {
        nm[0] = 'N';
        nm[1] = (char)('0' + i / 100);
        nm[2] = (char)('0' + i / 10 % 10);
        nm[3] = (char)('0' + i % 10);
        nm[4] = '\0';
        last = w->name(nm);
    }
    CHECK_INT(n1, 1);
    CHECK_INT(n2, 2);
    CHECK_INT(last, 202);
    unsigned s1 = w->segment(last, n2, OMF_ALIGN_PARA, OMF_COMB_PUBLIC);
    unsigned s2 = w->segment(n2, n2, OMF_ALIGN_BYTE, OMF_COMB_PRIVATE);
    unsigned members[1] = { s1 };
    CHECK_INT(w->group(n1, members, 1), 1);
    static unsigned char big[3000];
    w->data(s1, 0, big, sizeof big);          /* three LEDATA records */
    w->space(s2, 0x10000UL);                  /* exactly 64 KB */
    w->finish(false);
    CHECK(w->ok());
    CHECK_INT((long)w->segmentSize(s1), 3000);
    delete w;

    OmfMemIn in(buf, out.length());
    OmfReader *r = new OmfReader(in);
    CHECK(seekRecord(*r, OMF_SEGDEF));
    /* rewritten by finish(): PARA PUBLIC, length 3000 */
    CHECK_INT(r->getByte(), (OMF_ALIGN_PARA << 5) | (OMF_COMB_PUBLIC << 2));
    CHECK_INT(r->getWord(), 3000);
    CHECK_INT(r->getIndex(), 202);
    CHECK_INT(r->getIndex(), 2);
    CHECK(r->next());
    CHECK_INT(r->getByte() & 0x02, 0x02);    /* B bit */
    CHECK_INT(r->getWord(), 0);
    int ledata = 0;
    while (r->next()) {
        if (r->type() == OMF_LEDATA) {
            CHECK_INT(r->getIndex(), 1);
            CHECK_INT(r->getWord(), ledata * 1024);
            CHECK(r->remaining() <= 1024);
            ++ledata;
        }
    }
    CHECK_INT(ledata, 3);
    CHECK(!r->error());
    delete r;
    free(buf);
}

TEST(omf_fixups_roundtrip)
{
    unsigned char *buf = (unsigned char *)malloc(BUF_SIZE);
    OmfMemOut out(buf, BUF_SIZE);
    OmfWriter *w = new OmfWriter(out);
    w->header("F");
    unsigned n = w->name("CODE");
    unsigned seg = w->segment(n, n, OMF_ALIGN_PARA, OMF_COMB_PUBLIC);
    unsigned ext = w->external("B$PEI2");
    w->publicSym("MAIN", 0, seg, 0x10);
    static unsigned char pad[1020];
    w->data(seg, 0, pad, sizeof pad);
    /* a 4-byte pointer at 1020 fits; one at 1024 opens a new record,
       and so does one that would cross the 1024-byte limit */
    static const unsigned char p4[4] = { 0, 0, 0, 0 };
    OmfFixup f1 = fix(OMF_LOC_POINTER, OMF_M_TARGET, 0, OMF_M_EXTERNAL, ext, 0);
    OmfFixup f2 = fix(OMF_LOC_OFFSET, OMF_M_SEGMENT, seg, OMF_M_SEGMENT, seg,
                      0x1234);
    w->data(seg, 1020, p4, 4, &f1);
    w->data(seg, 1024, p4, 2, &f2);
    w->data(seg, 1026, pad, 1020);
    w->data(seg, 2046, p4, 4, &f1);
    w->finish(false);
    CHECK(w->ok());
    delete w;

    OmfMemIn in(buf, out.length());
    OmfReader *r = new OmfReader(in);
    CHECK(seekRecord(*r, OMF_EXTDEF));
    char name[32];
    r->getName(name, sizeof name);
    CHECK_STR(name, "B$PEI2");
    CHECK(seekRecord(*r, OMF_PUBDEF));
    CHECK_INT(r->getIndex(), 0);
    CHECK_INT(r->getIndex(), 1);
    r->getName(name, sizeof name);
    CHECK_STR(name, "MAIN");
    CHECK_INT(r->getWord(), 0x10);

    /* 1st LEDATA: 0..1023 with the pointer at 1020 */
    CHECK(seekRecord(*r, OMF_LEDATA));
    r->getIndex();
    CHECK_INT(r->getWord(), 0);
    CHECK_INT(r->remaining(), 1024);
    CHECK(r->next());
    CHECK_INT(r->type(), OMF_FIXUPP);
    OmfFixup g;
    unsigned at;
    bool thread;
    CHECK(r->getFixup(g, at, thread));
    CHECK(!thread);
    CHECK_INT(at, 1020);
    CHECK_INT(g.loc, OMF_LOC_POINTER);
    CHECK(!g.selfRelative);
    CHECK_INT(g.frameMethod, OMF_M_TARGET);
    CHECK_INT(g.targetMethod, OMF_M_EXTERNAL);
    CHECK_INT(g.targetIndex, 1);
    CHECK_INT(g.displacement, 0);
    CHECK(!r->getFixup(g, at, thread));

    /* 2nd LEDATA starts at 1024: offset fixup with a displacement */
    CHECK(r->next());
    CHECK_INT(r->type(), OMF_LEDATA);
    r->getIndex();
    CHECK_INT(r->getWord(), 1024);
    CHECK_INT(r->remaining(), 1022);
    CHECK(r->next());
    CHECK(r->getFixup(g, at, thread));
    CHECK_INT(at, 0);
    CHECK_INT(g.loc, OMF_LOC_OFFSET);
    CHECK_INT(g.frameMethod, OMF_M_SEGMENT);
    CHECK_INT(g.frameIndex, 1);
    CHECK_INT(g.displacement, 0x1234);

    /* the pointer at 2046 would cross 2048: a 3rd record holds it */
    CHECK(r->next());
    CHECK_INT(r->type(), OMF_LEDATA);
    r->getIndex();
    CHECK_INT(r->getWord(), 2046);
    delete r;
    free(buf);
}

/* THREAD subrecords, as BC 7.1 writes them (FRAME 0 = GI(1), TARGET 0 =
   SI(1)), then a fixup that uses both threads. */
TEST(omf_fixup_threads)
{
    static const unsigned char body[] = {
        0x44, 0x01,             /* frame thread 0: GI 1 */
        0x00, 0x01,             /* target thread 0: SI 1 */
        0x01, 0x09,             /* target thread 1: SI 9 */
        0xC4, 0x18, 0x8C,       /* seg-rel OFFSET at 0x18, F0, T0, no disp */
        0xC4, 0x20, 0x89, 0x02, 0x00   /* T1, displacement 2 */
    };
    unsigned char rec[32];
    unsigned n = sizeof body;
    rec[0] = OMF_FIXUPP;
    rec[1] = (unsigned char)(n + 1);
    rec[2] = 0;
    memcpy(rec + 3, body, n);
    unsigned char sum = 0;
    for (unsigned i = 0; i < n + 3; ++i)
        sum = (unsigned char)(sum + rec[i]);
    rec[n + 3] = (unsigned char)(0x100 - sum);

    OmfMemIn in(rec, (long)(n + 4));
    OmfReader *r = new OmfReader(in);
    CHECK(r->next());
    OmfFixup f;
    unsigned at;
    bool thread;
    for (int i = 0; i < 3; ++i) {
        CHECK(r->getFixup(f, at, thread));
        CHECK(thread);
    }
    CHECK(r->getFixup(f, at, thread));
    CHECK(!thread);
    CHECK_INT(at, 0x18);
    CHECK_INT(f.loc, OMF_LOC_OFFSET);
    CHECK_INT(f.frameMethod, OMF_M_GROUP);
    CHECK_INT(f.frameIndex, 1);
    CHECK_INT(f.targetMethod, OMF_M_SEGMENT);
    CHECK_INT(f.targetIndex, 1);
    CHECK_INT(f.displacement, 0);
    CHECK(r->getFixup(f, at, thread));
    CHECK_INT(at, 0x20);
    CHECK_INT(f.targetIndex, 9);
    CHECK_INT(f.displacement, 2);
    CHECK(!r->getFixup(f, at, thread));
    CHECK(!r->bad());
    delete r;
}

TEST(omf_modend_start)
{
    unsigned char *buf = (unsigned char *)malloc(BUF_SIZE);
    OmfMemOut out(buf, BUF_SIZE);
    OmfWriter *w = new OmfWriter(out);
    w->header("S");
    w->defaultLibrary("bcl71enr");
    unsigned n = w->name("CODE");
    unsigned seg = w->segment(n, n, OMF_ALIGN_PARA, OMF_COMB_PUBLIC);
    OmfFixup start = fix(0, OMF_M_SEGMENT, seg, OMF_M_SEGMENT, seg, 0);
    w->finish(true, &start);
    CHECK(w->ok());
    delete w;

    OmfMemIn in(buf, out.length());
    OmfReader *r = new OmfReader(in);
    CHECK(seekRecord(*r, OMF_COMENT));
    CHECK_INT(r->getByte(), 0);
    CHECK_INT(r->getByte(), OMF_CC_DEFLIB);
    CHECK_INT(r->remaining(), 8);
    CHECK(memcmp(r->contents() + r->offset(), "bcl71enr", 8) == 0);
    CHECK(seekRecord(*r, OMF_MODEND));
    CHECK_INT(r->getByte(), 0xC1);           /* main, start address */
    CHECK_INT(r->getByte(), 0x04);           /* F0 SI, T0 SI, no disp */
    CHECK_INT(r->getIndex(), 1);
    CHECK_INT(r->getIndex(), 1);
    CHECK(r->atEnd());
    delete r;
    free(buf);
}

TEST(omf_writer_errors)
{
    unsigned char *buf = (unsigned char *)malloc(64);
    OmfMemOut out(buf, 64);
    OmfWriter *w = new OmfWriter(out);
    w->header("A");
    unsigned n = w->name("CODE");
    unsigned seg = w->segment(n, n, OMF_ALIGN_PARA, OMF_COMB_PUBLIC);
    CHECK(w->ok());
    static unsigned char big[200];
    w->data(seg, 0, big, sizeof big);
    w->finish(false);
    CHECK(!w->ok());                        /* output buffer too small */
    delete w;
    free(buf);

    buf = (unsigned char *)malloc(BUF_SIZE);
    OmfMemOut out2(buf, BUF_SIZE);
    w = new OmfWriter(out2);
    w->data(1, 0, big, 1);                  /* no such segment */
    CHECK(!w->ok());
    delete w;
    free(buf);
}
