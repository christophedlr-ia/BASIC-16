/*
 * LINK16 tests: library dictionary hashes, LIDATA, and a small program
 * linked from two objects written with OmfWriter. Real programs are linked
 * by tests/rt/rtcheck.sh and tests/cg/cgcheck.sh (B16_LINK16=1).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "../../src/common/omf.h"
#include "../../src/link16/link.h"

using namespace b16;

/*
 * Expected values from the dictionaries of BCL71ENR.LIB (59 blocks, MS
 * LIB) where these names are stored: a prototype of the lookup found all
 * 2016 names of that library, all 762 of BRT71ENR.LIB and all those of a
 * wlib library. Some of these names need the probe to go on to the next
 * block keeping its bucket (they are not found when it restarts there).
 */
TEST(link_dict_hash)
{
    LibHash h;
    libHash("__sdivdr", 8, 59, h);
    CHECK_INT(h.block, 25);
    CHECK_INT(h.blockStep, 8);
    CHECK_INT(h.bucket, 16);
    CHECK_INT(h.bucketStep, 14);
    libHash("__ssubdr", 8, 59, h);
    CHECK_INT(h.block, 8);
    CHECK_INT(h.blockStep, 58);
    CHECK_INT(h.bucket, 0);
    CHECK_INT(h.bucketStep, 25);
    libHash("iotty!", 6, 59, h);
    CHECK_INT(h.block, 41);
    CHECK_INT(h.blockStep, 29);
    CHECK_INT(h.bucket, 27);
    CHECK_INT(h.bucketStep, 17);
}

TEST(link_lidata_size)
{
    /* repeat 3 of the 2 bytes "AB" */
    static const unsigned char a[] = { 3, 0, 0, 0, 2, 'A', 'B' };
    unsigned i = 0;
    unsigned long size = 0;
    CHECK(lidataBlockSize(a, sizeof a, false, i, size, 0));
    CHECK_INT(size, 6);
    CHECK_INT(i, sizeof a);
    /* repeat 2 of { 1 x "X", 2 x "YZ" } */
    static const unsigned char b[] = { 2, 0, 2, 0,
                                       1, 0, 0, 0, 1, 'X',
                                       2, 0, 0, 0, 2, 'Y', 'Z' };
    i = 0;
    CHECK(lidataBlockSize(b, sizeof b, false, i, size, 0));
    CHECK_INT(size, 10);
    CHECK_INT(i, sizeof b);
    /* truncated */
    i = 0;
    CHECK(!lidataBlockSize(b, sizeof b - 1, false, i, size, 0));
}

static OmfFixup fix(unsigned char loc, unsigned char fm, unsigned fi,
                    unsigned char tm, unsigned ti)
{
    OmfFixup f;
    f.loc = loc;
    f.selfRelative = false;
    f.frameMethod = fm;
    f.frameIndex = fi;
    f.targetMethod = tm;
    f.targetIndex = ti;
    f.displacement = 0;
    return f;
}

static bool writeObj(const char *path, bool main)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return false;
    OmfFileOut out(f);
    OmfWriter *w = new OmfWriter(out);
    w->header(main ? "T1" : "T2");
    unsigned text = w->name("_TEXT"), code = w->name("CODE");
    unsigned ts = w->segment(text, code, OMF_ALIGN_BYTE, OMF_COMB_PUBLIC);
    if (main) {
        unsigned dn = w->name("_DATA"), dc = w->name("DATA");
        unsigned sn = w->name("STACK");
        unsigned gn = w->name("DGROUP");
        unsigned ds = w->segment(dn, dc, OMF_ALIGN_PARA, OMF_COMB_PUBLIC);
        unsigned ss = w->segment(sn, sn, OMF_ALIGN_PARA, OMF_COMB_STACK);
        unsigned members[2];
        members[0] = ds;
        members[1] = ss;
        unsigned g = w->group(gn, members, 2);
        unsigned ext = w->external("FAR1");
        w->publicSym("MSG", g, ds, 0);
        /* mov ax,DGROUP; call far FAR1; mov ax,offset DGROUP:MSG */
        static const unsigned char movax[] = { 0xB8, 0, 0 };
        static const unsigned char call[] = { 0x9A, 0, 0, 0, 0 };
        static const unsigned char movoff[] = { 0xB8, 0, 0 };
        OmfFixup base = fix(OMF_LOC_BASE, OMF_M_GROUP, g, OMF_M_GROUP, g);
        OmfFixup ptr = fix(OMF_LOC_POINTER, OMF_M_TARGET, 0,
                           OMF_M_EXTERNAL, ext);
        OmfFixup off = fix(OMF_LOC_OFFSET, OMF_M_GROUP, g, OMF_M_SEGMENT, ds);
        w->data(ts, 0, movax, 1);
        w->data(ts, 1, movax + 1, 2, &base);
        w->data(ts, 3, call, 1);
        w->data(ts, 4, call + 1, 4, &ptr);
        w->data(ts, 8, movoff, 1);
        w->data(ts, 9, movoff + 1, 2, &off);
        w->data(ds, 0, "HI", 2);
        w->space(ss, 0x100);
        OmfFixup start = fix(0, OMF_M_SEGMENT, ts, OMF_M_SEGMENT, ts);
        w->finish(true, &start);
    } else {
        static const unsigned char retf[] = { 0xCB };
        w->publicSym("FAR1", 0, ts, 0);
        w->data(ts, 0, retf, 1);
        w->finish(false);
    }
    bool ok = w->ok();
    delete w;
    return fclose(f) == 0 && ok;
}

TEST(link_two_objects)
{
    CHECK(writeObj("B16LT1.OBJ", true));
    CHECK(writeObj("B16LT2.OBJ", false));
    Linker *lk = new Linker;
    CHECK(lk->addObject("B16LT1"));
    CHECK(lk->addObject("B16LT2.OBJ"));
    CHECK(lk->load());
    CHECK(lk->layout());
    CHECK(lk->writeExe("B16LT.EXE"));
    CHECK_INT(lk->errors(), 0);
    delete lk;

    unsigned char *exe = (unsigned char *)malloc(1024);
    FILE *f = fopen("B16LT.EXE", "rb");
    CHECK(f != 0);
    unsigned n = f ? (unsigned)fread(exe, 1, 1024, f) : 0;
    if (f)
        fclose(f);
    /* _TEXT 0-0Bh (T1 11 bytes, then FAR1 at 0Bh), _DATA at 10h,
       STACK at 20h-11Fh; DGROUP frame 1 */
    CHECK_INT(n, 512 + 0x12);
    CHECK(exe[0] == 'M' && exe[1] == 'Z');
    CHECK_INT(exe[6] | exe[7] << 8, 2);             /* relocations */
    CHECK_INT(exe[8] | exe[9] << 8, 32);            /* header paragraphs */
    CHECK_INT(exe[10] | exe[11] << 8, (0x120 - 0x12 + 15) >> 4);
    CHECK_INT(exe[14] | exe[15] << 8, 2);           /* SS */
    CHECK_INT(exe[16] | exe[17] << 8, 0x100);       /* SP */
    CHECK_INT(exe[20] | exe[21] << 8, 0);           /* IP */
    CHECK_INT(exe[22] | exe[23] << 8, 0);           /* CS */
    /* the relocations: 0000:0001 (DGROUP), 0000:0006 (seg of FAR1) */
    CHECK_INT(exe[28] | exe[29] << 8, 1);
    CHECK_INT(exe[30] | exe[31] << 8, 0);
    CHECK_INT(exe[32] | exe[33] << 8, 6);
    CHECK_INT(exe[34] | exe[35] << 8, 0);
    const unsigned char *img = exe + 512;
    CHECK_INT(img[1] | img[2] << 8, 1);             /* DGROUP */
    CHECK_INT(img[4] | img[5] << 8, 0x0B);          /* FAR1 offset */
    CHECK_INT(img[6] | img[7] << 8, 0);             /* FAR1 segment */
    CHECK_INT(img[9] | img[10] << 8, 0);            /* DGROUP:MSG */
    CHECK_INT(img[0x0B], 0xCB);
    CHECK(img[0x10] == 'H' && img[0x11] == 'I');
    free(exe);
    remove("B16LT1.OBJ");
    remove("B16LT2.OBJ");
    remove("B16LT.EXE");
}
