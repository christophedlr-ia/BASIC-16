/*
 * LINK16 tests: library dictionary hashes, LIDATA, prompts, and small programs
 * linked from two objects written with OmfWriter. Real programs are linked
 * by tests/rt/rtcheck.sh and tests/cg/cgcheck.sh (B16_LINK16=1).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "../../src/common/omf.h"
#include "../../src/link16/link.h"
#include "../../src/link16/linkcmd.h"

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

/* an OMF record: type, length, contents, checksum */
static void record(FILE *f, int type, const void *p, unsigned n)
{
    const unsigned char *c = (const unsigned char *)p;
    unsigned sum = type + ((n + 1) & 0xFF) + ((n + 1) >> 8);
    fputc(type, f);
    fputc((n + 1) & 0xFF, f);
    fputc((n + 1) >> 8, f);
    for (unsigned i = 0; i < n; ++i) {
        fputc(c[i], f);
        sum += c[i];
    }
    fputc((0x100 - (sum & 0xFF)) & 0xFF, f);
}

/*
 * Communal variables (COMDEF): the largest size, a public definition wins,
 * near ones in DGROUP; and an absolute segment (SEGMENT AT 40h).
 */
TEST(link_communal_absolute)
{
    static const char names[] = "\0\5_TEXT\4CODE\4BIOS\6DGROUP\5_DATA\4DATA";
    static const unsigned char text[] = { 0x28, 14, 0, 2, 3, 1 };
    static const unsigned char bios[] = { 0x00, 0x40, 0, 0, 0, 0, 4, 1, 1 };
    static const unsigned char dseg[] = { 0x48, 2, 0, 6, 7, 1 };
    static const unsigned char grp[] = { 5, 0xFF, 3 };
    /* V1 near 2, V2 near 300, V3 far 3 x 4 (the first module) */
    static const unsigned char com1[] = { 2, 'V', '1', 0, 0x62, 2,
                                          2, 'V', '2', 0, 0x62, 0x81, 44, 1,
                                          2, 'V', '3', 0, 0x61, 3, 4 };
    /* V1 near 6; V2 is defined by the second module */
    static const unsigned char com2[] = { 2, 'V', '1', 0, 0x62, 6 };
    static const unsigned char pub2[] = { 1, 3, 2, 'V', '2', 0, 0, 0 };
    /* 5 offsets or segments: V1, V2, V3 (far pointer), BIOS:17h, BIOS */
    static const unsigned char data[] = { 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                          0x17, 0, 0, 0 };
    static const unsigned char fixes[] = {
        0xC4, 0, 0x16, 1, 1,                /* offset, group 1, extern 1 */
        0xC4, 2, 0x16, 1, 2,
        0xCC, 4, 0x56, 3,                   /* pointer, target's frame */
        0xC4, 8, 0x54, 2,                   /* offset, segment 2 */
        0xC8, 10, 0x54, 2 };                /* its segment */
    static const unsigned char modend[] = { 0xC1, 0x50, 1, 0, 0 };
    static const unsigned char modend2[] = { 0 };
    static const char *files[2] = { "B16LC1.OBJ", "B16LC2.OBJ" };
    for (int k = 0; k < 2; ++k) {
        FILE *f = fopen(files[k], "wb");
        CHECK(f != 0);
        if (!f)
            return;
        record(f, 0x80, "\1M", 2);
        record(f, 0x96, names, sizeof names - 1);
        record(f, 0x98, text, sizeof text);
        record(f, 0x98, bios, sizeof bios);
        record(f, 0x98, dseg, sizeof dseg);
        record(f, 0x9A, grp, sizeof grp);
        if (k == 0) {
            unsigned char le[sizeof data + 2];
            record(f, 0xB0, com1, sizeof com1);
            memcpy(le, data, sizeof data);
            le[1] = le[2] = 0;
            record(f, 0xA0, le, sizeof data);
            record(f, 0x9C, fixes, sizeof fixes);
            record(f, 0x8A, modend, sizeof modend);
        } else {
            record(f, 0xB0, com2, sizeof com2);
            record(f, 0x90, pub2, sizeof pub2);
            record(f, 0x8A, modend2, sizeof modend2);
        }
        fclose(f);
    }
    Linker *lk = new Linker;
    lk->addObject(files[0]);
    lk->addObject(files[1]);
    CHECK(lk->load());
    lk->dosseg = true;
    CHECK(lk->layout());
    CHECK(lk->writeExe("B16LC.EXE"));
    delete lk;
    unsigned char *exe = (unsigned char *)malloc(1024);
    FILE *f = fopen("B16LC.EXE", "rb");
    CHECK(f != 0);
    if (f) {
        memset(exe, 0, 1024);
        fread(exe, 1, 1024, f);
        fclose(f);
        /* _TEXT 2 x 14 bytes, FAR_BSS at 20h (12 bytes), then DGROUP:
           _DATA at 2Ch (frame 2), 2 bytes of each module, c_common at 30h */
        const unsigned char *p = exe + 512;
        CHECK_INT(p[0] | p[1] << 8, 0x10);          /* V1: 30h - 20h */
        CHECK_INT(p[2] | p[3] << 8, 0x0E);          /* V2, public */
        CHECK_INT(p[4] | p[5] << 8, 0);             /* V3: 0002:0000 */
        CHECK_INT(p[6] | p[7] << 8, 2);
        CHECK_INT(p[8] | p[9] << 8, 0x17);          /* 0040:0017 */
        CHECK_INT(p[10] | p[11] << 8, 0x40);
        CHECK_INT(exe[6] | exe[7] << 8, 1);         /* only V3's segment */
        /* the file ends with the last initialized bytes */
        CHECK_INT(exe[2] | exe[3] << 8, 0x0C);
    }
    free(exe);
    remove("B16LC1.OBJ");
    remove("B16LC2.OBJ");
    remove("B16LC.EXE");
}

/*
 * COMDAT, BAKPAT, NBKPAT and fixups of LIDATA. The images were compared
 * with those of MS LINK 5.10 (LIDATA, BAKPAT; it refuses COMDAT) and of
 * wlink (COMDAT; it ignores the fixups of LIDATA).
 */
static const unsigned char TEXT1[] = { 0x28, 6, 0, 2, 3, 1 };
static const unsigned char CALL1[] = { 1, 0, 0, 0x9A, 0, 0, 0, 0, 0x90 };
static const unsigned char CALLFIX[] = { 0xCC, 1, 0x56, 1 };
static const unsigned char START1[] = { 0xC1, 0x50, 1, 0, 0 };

static FILE *beginObj(const char *path, unsigned textLen)
{
    static const char names[] = "\0\5_TEXT\4CODE\3FUN";
    unsigned char seg[sizeof TEXT1];
    FILE *f = fopen(path, "wb");
    if (!f)
        return 0;
    memcpy(seg, TEXT1, sizeof seg);
    seg[1] = (unsigned char)textLen;
    record(f, 0x80, "\1M", 2);
    record(f, 0x96, names, sizeof names - 1);
    record(f, 0x98, seg, sizeof seg);
    return f;
}

/* links B16LD1 and B16LD2; the image goes to img (64 bytes, FFh after its
   end), the relocations are counted. Returns the number of errors */
static int linkPair(unsigned char *img, unsigned &relocs)
{
    Linker *lk = new Linker;
    lk->addObject("B16LD1.OBJ");
    lk->addObject("B16LD2.OBJ");
    if (lk->load() && lk->layout())
        lk->writeExe("B16LD.EXE");
    int errors = lk->errors();
    delete lk;
    memset(img, 0xFF, 64);
    relocs = 0;
    FILE *f = fopen("B16LD.EXE", "rb");
    if (f) {
        unsigned char h[32];
        fread(h, 1, 32, f);
        relocs = h[6] | h[7] << 8;
        fseek(f, 512, SEEK_SET);
        fread(img, 1, 64, f);
        fclose(f);
    }
    remove("B16LD1.OBJ");
    remove("B16LD2.OBJ");
    remove("B16LD.EXE");
    return errors;
}

/* the first module calls FUN and defines it as the COMDAT a, the second one
   as the COMDAT b */
static int comdatPair(const void *a, unsigned na, const void *b, unsigned nb,
                      unsigned char *img)
{
    static const unsigned char fun[] = { 3, 'F', 'U', 'N', 0 };
    static const unsigned char end[] = { 0 };
    unsigned relocs;
    FILE *f = beginObj("B16LD1.OBJ", 6);
    record(f, 0x8C, fun, sizeof fun);
    record(f, 0xA0, CALL1, sizeof CALL1);
    record(f, 0x9C, CALLFIX, sizeof CALLFIX);
    record(f, 0xC2, a, na);
    record(f, 0x8A, START1, sizeof START1);
    fclose(f);
    f = beginObj("B16LD2.OBJ", 0);
    record(f, 0xC2, b, nb);
    /* a fixup of a COMDAT not kept is not applied */
    static const unsigned char fx[] = { 0xC4, 0, 0x54, 1 };
    record(f, 0x9C, fx, sizeof fx);
    record(f, 0x8A, end, sizeof end);
    fclose(f);
    int errors = linkPair(img, relocs);
    if (!errors)
        CHECK_INT(relocs, 1);
    return errors;
}

TEST(link_comdat)
{
    /* flags, attributes, align, offset, type, group, segment, name, data */
    unsigned char a[] = { 0, 0x10, 1, 0, 0, 0, 0, 1, 4, 0xCB, '1' };
    unsigned char b[] = { 0, 0x10, 1, 0, 0, 0, 0, 1, 4, 0xCB, '2', '3' };
    unsigned char img[64];
    /* pick any: the first one */
    CHECK_INT(comdatPair(a, sizeof a, b, sizeof b, img), 0);
    CHECK_INT(img[1], 6);
    CHECK_INT(img[6], 0xCB);
    CHECK_INT(img[7], '1');
    CHECK_INT(img[8], 0xFF);
    /* same size */
    a[1] = b[1] = 0x20;
    CHECK_INT(comdatPair(a, sizeof a, b, sizeof b, img), 1);
    CHECK_INT(comdatPair(a, sizeof a, b, sizeof b - 1, img), 0);
    /* same contents */
    a[1] = b[1] = 0x30;
    CHECK_INT(comdatPair(a, sizeof a, b, sizeof b - 1, img), 1);
    CHECK_INT(comdatPair(a, sizeof a, a, sizeof a, img), 0);
    /* only one */
    a[1] = b[1] = 0;
    CHECK_INT(comdatPair(a, sizeof a, a, sizeof a, img), 1);
}

TEST(link_comdat_far)
{
    /* far code: a segment of its own; iterated data, 3 x "\xCBZ" */
    static const unsigned char a[] = { 2, 0x11, 3, 0, 0, 0, 4,
                                       3, 0, 0, 0, 2, 0xCB, 'Z' };
    unsigned char img[64];
    CHECK_INT(comdatPair(a, sizeof a, a, sizeof a, img), 0);
    CHECK_INT(img[1] | img[2] << 8, 0);
    CHECK_INT(img[3] | img[4] << 8, 1);
    CHECK_INT(img[0x10], 0xCB);
    CHECK_INT(img[0x15], 'Z');
    CHECK_INT(img[0x16], 0xFF);
}

/* a public replaces a COMDAT; continuation records; NBKPAT */
TEST(link_comdat_public)
{
    static const unsigned char fun[] = { 3, 'F', 'U', 'N', 0 };
    static const unsigned char a[] = { 0, 0x10, 1, 0, 0, 0, 0, 1, 4, 0xCB, 1 };
    static const unsigned char a2[] = { 1, 0x10, 1, 2, 0, 0, 0, 1, 4, 2, 3 };
    static const unsigned char nb[] = { 1, 4, 1, 0, 0x01, 0x01 };
    static const unsigned char pub[] = { 0, 1, 3, 'F', 'U', 'N', 1, 0, 0 };
    static const unsigned char two[] = { 1, 0, 0, 0x90, 0xCB };
    static const unsigned char end[] = { 0 };
    unsigned char img[64];
    unsigned relocs;
    for (int withPublic = 0; withPublic < 2; ++withPublic) {
        FILE *f = beginObj("B16LD1.OBJ", 6);
        record(f, 0x8C, fun, sizeof fun);
        record(f, 0xA0, CALL1, sizeof CALL1);
        record(f, 0x9C, CALLFIX, sizeof CALLFIX);
        record(f, 0xC2, a, sizeof a);
        record(f, 0xC2, a2, sizeof a2);
        record(f, 0xC8, nb, sizeof nb);
        record(f, 0x8A, START1, sizeof START1);
        fclose(f);
        f = beginObj("B16LD2.OBJ", 2);
        if (withPublic)
            record(f, 0x90, pub, sizeof pub);
        record(f, 0xA0, two, sizeof two);
        record(f, 0x8A, end, sizeof end);
        fclose(f);
        CHECK_INT(linkPair(img, relocs), 0);
        CHECK_INT(img[6], 0x90);
        CHECK_INT(img[7], 0xCB);
        CHECK_INT(img[1], withPublic ? 7 : 8);
        if (!withPublic) {
            CHECK_INT(img[8], 0xCB);
            CHECK_INT(img[9], 2);
            CHECK_INT(img[10], 3);
            CHECK_INT(img[11], 3);
        }
        CHECK_INT(img[withPublic ? 8 : 12], 0xFF);
    }
}

TEST(link_lidata_fixups)
{
    /* 3 x (offset, 2 x ("AB", far pointer)) at 6 */
    static const unsigned char li[] = { 1, 6, 0, 3, 0, 2, 0,
                                        1, 0, 0, 0, 2, 0, 0,
                                        2, 0, 0, 0, 6, 'A', 'B', 0, 0, 0, 0 };
    static const unsigned char fx[] = { 0xC4, 9, 0x56, 1, 0xCC, 18, 0x56, 1 };
    /* BAKPAT: + 5 to the byte at 0, + 1234h to the word at 5 */
    static const unsigned char bp1[] = { 1, 0, 0, 0, 5, 0 };
    static const unsigned char bp2[] = { 1, 1, 5, 0, 0x34, 0x12 };
    static const unsigned char fun[] = { 3, 'F', 'U', 'N', 0 };
    static const unsigned char pub[] = { 0, 1, 3, 'F', 'U', 'N', 0, 0, 0 };
    static const unsigned char ret[] = { 1, 0, 0, 0xCB };
    static const unsigned char end[] = { 0 };
    unsigned char img[64];
    unsigned relocs;
    FILE *f = beginObj("B16LD1.OBJ", 48);
    record(f, 0x8C, fun, sizeof fun);
    record(f, 0xA0, CALL1, sizeof CALL1);
    record(f, 0x9C, CALLFIX, sizeof CALLFIX);
    record(f, 0xA2, li, sizeof li);
    record(f, 0x9C, fx, sizeof fx);
    record(f, 0xB2, bp1, sizeof bp1);
    record(f, 0xB2, bp2, sizeof bp2);
    record(f, 0x8A, START1, sizeof START1);
    fclose(f);
    f = beginObj("B16LD2.OBJ", 1);
    record(f, 0x90, pub, sizeof pub);
    record(f, 0xA0, ret, sizeof ret);
    record(f, 0x8A, end, sizeof end);
    fclose(f);
    CHECK_INT(linkPair(img, relocs), 0);
    CHECK_INT(relocs, 7);
    CHECK_INT(img[0], 0x9F);
    CHECK_INT(img[5], 0xC4);                /* 90h + 34h */
    CHECK_INT(img[6], 48 + 0x12);
    for (int k = 0; k < 3; ++k) {
        const unsigned char *p = img + 6 + 14 * k;
        if (k)
            CHECK_INT(p[0], 48);
        for (int j = 0; j < 2; ++j) {
            CHECK_INT(p[2 + 6 * j], 'A');
            CHECK_INT(p[4 + 6 * j] | p[5 + 6 * j] << 8, 48);
            CHECK_INT(p[6 + 6 * j] | p[7 + 6 * j] << 8, 0);
        }
    }
    CHECK_INT(img[48], 0xCB);
}

/* Prompts and response files: the rules were observed with MS LINK 5.10 */
static LinkCmd *command(const char *text, const char *answers, bool &ok)
{
    FILE *f = fopen("B16LK.IN", "w+");
    fputs(answers, f);
    rewind(f);
    LinkCmd *c = new LinkCmd(f);
    ok = c->run(text);
    fclose(f);
    remove("B16LK.IN");
    return c;
}

TEST(link_prompts)
{
    bool ok;
    LinkCmd *c = command("", "A+\nB\nX\n\nL1+\nL2\n\n", ok);
    CHECK(ok);
    CHECK_INT(c->line().field(0).count, 2);
    CHECK_STR(c->line().first(1), "X");
    CHECK(c->line().first(2) == 0);
    CHECK(!c->mapByComma());
    CHECK_INT(c->line().field(3).count, 2);
    delete c;
    /* a ';' ends the questions */
    c = command("A", "X;\nNO\n", ok);
    CHECK(ok);
    CHECK_STR(c->line().first(1), "X");
    CHECK_INT(c->line().fieldCount(), 2);
    delete c;
    /* the map field opened by a ',': a map file */
    c = command("A,X,;", "", ok);
    CHECK(ok && c->mapByComma());
    delete c;
    c = command("A,X,", "\nL\n", ok);
    CHECK(ok && c->mapByComma());
    CHECK_STR(c->line().first(3), "L");
    delete c;
    /* no objects */
    c = command(";", "", ok);
    CHECK(!ok);
    delete c;
    c = command("", "\n\nA\n", ok);
    CHECK(!ok);
    delete c;
    /* the end of the input: default values */
    c = command("A", "", ok);
    CHECK(ok);
    delete c;
}

TEST(link_response_file)
{
    bool ok;
    FILE *f = fopen("B16LR.RSP", "w");
    fputs("A+\nB\nX\nNUL\nL\n", f);
    fclose(f);
    LinkCmd *c = command("@B16LR.RSP", "\n", ok);
    CHECK(ok);
    CHECK_INT(c->line().field(0).count, 2);
    CHECK_STR(c->line().first(1), "X");
    CHECK_STR(c->line().first(2), "NUL");
    CHECK_STR(c->line().first(3), "L");
    delete c;
    /* the command line goes on after the last answer */
    c = command("@B16LR.RSP+M;", "", ok);
    CHECK(ok);
    CHECK_INT(c->line().field(3).count, 2);
    delete c;
    c = command("@NOFILE.RSP;", "", ok);
    CHECK(!ok);
    delete c;
    remove("B16LR.RSP");
}

/*
 * A Quick Library (/QU): MS LINK 5.10 writes this layout (its own tables
 * are in another order). tests/qlb runs real ones with QBX.EXE.
 */
TEST(link_quick)
{
    static const char names[] = "\0\5_TEXT\4CODE\5_DATA\4DATA\6DGROUP"
                                "\11$$SYMBOLS\6DEBSYM";
    static const unsigned char text[] = { 0x28, 2, 0, 2, 3, 1 };
    static const unsigned char dseg[] = { 0x68, 40, 0, 4, 5, 1 };
    static const unsigned char debug[] = { 0x28, 1, 0, 7, 8, 1 };
    static const unsigned char grp[] = { 6, 0xFF, 2 };
    static const unsigned char pub[] = { 0, 1, 10, '_', '_', 'a', 'u', 'l',
                                         's', 't', 'a', 'r', 't', 0, 0, 0,
                                         3, 'B', '$', 'X', 1, 0, 0 };
    static const unsigned char pubd[] = { 1, 2, 2, 'D', 'V', 20, 0, 0 };
    static const unsigned char code[] = { 1, 0, 0, 0x90, 0xCB };
    static const unsigned char data[] = { 2, 20, 0, 'A', 'B' };
    static const unsigned char dbg[] = { 3, 0, 0, 'X' };
    static const unsigned char end[] = { 0 };
    FILE *f = fopen("B16LQ.OBJ", "wb");
    record(f, 0x80, "\1M", 2);
    record(f, 0x96, names, sizeof names - 1);
    record(f, 0x98, text, sizeof text);
    record(f, 0x98, dseg, sizeof dseg);
    record(f, 0x98, debug, sizeof debug);
    record(f, 0x9A, grp, sizeof grp);
    record(f, 0x90, pub, sizeof pub);
    record(f, 0x90, pubd, sizeof pubd);
    record(f, 0xA0, code, sizeof code);
    record(f, 0xA0, data, sizeof data);
    record(f, 0xA0, dbg, sizeof dbg);
    record(f, 0x8A, end, sizeof end);
    fclose(f);
    Linker *lk = new Linker;
    lk->quick = true;
    lk->addObject("B16LQ");
    CHECK(lk->load());
    CHECK(lk->layout());
    CHECK(lk->writeExe("B16LQ.QLB"));
    delete lk;
    unsigned char *q = (unsigned char *)malloc(1024);
    memset(q, 0, 1024);
    f = fopen("B16LQ.QLB", "rb");
    CHECK(f != 0);
    if (f) {
        fread(q, 1, 1024, f);
        fclose(f);
    }
    /* _TEXT: 16 zeros, 2 bytes; DGROUP at 20h, 40 bytes; SYMBOL at 50h.
       In the file: 2 + (32 - 16) + 2 + (48 - 20) = 48 */
    const unsigned char *p = q + 512;
    CHECK_INT(p[0], 16);
    CHECK_INT(p[2], 0x90);
    CHECK_INT(p[18], 20);
    CHECK_INT(p[20], 'A');
    CHECK_INT(q[0x14] | q[0x15] << 8, 0);
    CHECK_INT(q[0x16] | q[0x17] << 8, 3);
    CHECK_INT(q[0x0A] & q[0x0B], 0xFF);
    p += 48;
    CHECK_INT(p[0], 0xEA);
    CHECK_INT(p[1], 0x10);
    CHECK(p[5] == 2 && p[6] == 'u' && p[7] == 'l');
    CHECK_INT(p[0x10], 2);                  /* DGROUP */
    CHECK_INT(p[0x12], 5);                  /* SYMBOL */
    /* one code symbol (not B$X), then the data symbols */
    CHECK_INT(p[8], 0x22);
    CHECK_INT(p[0x0A], 0x22 + 8 + 2);
    CHECK_INT(p[0x22], 1);
    CHECK_INT(memcmp(p + (p[0x24] | p[0x25] << 8), "__aulstart", 11), 0);
    CHECK_INT(p[0x0C], 0x2C + 8 + 2);
    CHECK_INT(p[0x2C], 2);
    CHECK_INT(p[0x30], 20);
    CHECK_INT(p[0x32], 2);
    free(q);
    remove("B16LQ.OBJ");
    remove("B16LQ.QLB");
}
