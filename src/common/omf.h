/*
 * BASIC-16 - OMF (Intel/Microsoft Object Module Format) objects.
 *
 * Shared by BC16 (writer) and LINK16 (reader). Only the 16-bit form of the
 * records is written; the reader also accepts the 32-bit variants (odd
 * record types) where the linker may meet them. See the wiki page
 * "File Formats" for the records and what BC 7.1 emits.
 *
 * Record layout: type byte, 16-bit length (of what follows), contents,
 * checksum byte (all bytes of the record sum to 0 modulo 256).
 */
#ifndef B16_OMF_H
#define B16_OMF_H

#include <stdio.h>

namespace b16 {

enum OmfRecType {
    OMF_THEADR = 0x80,
    OMF_LHEADR = 0x82,
    OMF_COMENT = 0x88,
    OMF_MODEND = 0x8A,
    OMF_EXTDEF = 0x8C,
    OMF_PUBDEF = 0x90,
    OMF_LINNUM = 0x94,
    OMF_LNAMES = 0x96,
    OMF_SEGDEF = 0x98,
    OMF_GRPDEF = 0x9A,
    OMF_FIXUPP = 0x9C,
    OMF_LEDATA = 0xA0,
    OMF_LIDATA = 0xA2,
    OMF_COMDEF = 0xB0,
    OMF_BAKPAT = 0xB2,
    OMF_LEXTDEF = 0xB4,
    OMF_LPUBDEF = 0xB6,
    OMF_LCOMDEF = 0xB8,
    OMF_CEXTDEF = 0xBC,
    OMF_COMDAT = 0xC2,
    OMF_LINSYM = 0xC4,
    OMF_ALIAS = 0xC6,
    OMF_NBKPAT = 0xC8,
    OMF_LLNAMES = 0xCA,
    OMF_LIBHDR = 0xF0,
    OMF_LIBEND = 0xF1
};

/* COMENT classes */
enum {
    OMF_CC_TRANSLATOR = 0x00,
    OMF_CC_DEFLIB = 0x9F,
    OMF_CC_NEWOMF = 0xA1
};

/* SEGDEF alignment (A field) and combination (C field) */
enum {
    OMF_ALIGN_ABS = 0,
    OMF_ALIGN_BYTE = 1,
    OMF_ALIGN_WORD = 2,
    OMF_ALIGN_PARA = 3,
    OMF_ALIGN_PAGE = 4,
    OMF_ALIGN_DWORD = 5
};
enum {
    OMF_COMB_PRIVATE = 0,
    OMF_COMB_PUBLIC = 2,
    OMF_COMB_STACK = 5,
    OMF_COMB_COMMON = 6
};

/* Fixup location types */
enum {
    OMF_LOC_LOBYTE = 0,
    OMF_LOC_OFFSET = 1,     /* 16-bit offset */
    OMF_LOC_BASE = 2,       /* 16-bit segment (paragraph) */
    OMF_LOC_POINTER = 3,    /* 32-bit segment:offset */
    OMF_LOC_HIBYTE = 4,
    OMF_LOC_LOADOFF = 5     /* loader-resolved offset, same as OFFSET */
};

/* Fixup frame and target methods */
enum {
    OMF_M_SEGMENT = 0,      /* SI: segment index */
    OMF_M_GROUP = 1,        /* GI: group index */
    OMF_M_EXTERNAL = 2,     /* EI: external index */
    OMF_M_FRAMENUM = 3,     /* frame number (absolute) */
    OMF_M_LOCATION = 4,     /* frame: the segment of the location */
    OMF_M_TARGET = 5        /* frame: the frame of the target */
};

struct OmfFixup {
    unsigned char loc;      /* OMF_LOC_... */
    bool selfRelative;      /* else segment-relative */
    unsigned char frameMethod;
    unsigned frameIndex;    /* for SI, GI, EI */
    unsigned char targetMethod;
    unsigned targetIndex;
    long displacement;
};

/* ---------------------------------------------------------------- */
/* Byte streams                                                       */
/* ---------------------------------------------------------------- */

class OmfOut {
public:
    virtual ~OmfOut() {}
    virtual bool write(const unsigned char *p, unsigned n) = 0;
    virtual long tell() = 0;
    virtual bool seek(long pos) = 0;
};

class OmfFileOut : public OmfOut {
public:
    explicit OmfFileOut(FILE *f) : f_(f) {}
    bool write(const unsigned char *p, unsigned n);
    long tell();
    bool seek(long pos);

private:
    FILE *f_;
};

/* Fixed buffer (tests). */
class OmfMemOut : public OmfOut {
public:
    OmfMemOut(unsigned char *buf, long size)
        : buf_(buf), size_(size), pos_(0), len_(0) {}
    bool write(const unsigned char *p, unsigned n);
    long tell() { return pos_; }
    bool seek(long pos);
    long length() const { return len_; }

private:
    unsigned char *buf_;
    long size_;
    long pos_;
    long len_;
};

class OmfIn {
public:
    virtual ~OmfIn() {}
    /* Reads exactly n bytes; false at end of data or on error. */
    virtual bool read(unsigned char *p, unsigned n) = 0;
    virtual long tell() = 0;
    virtual bool seek(long pos) = 0;
};

class OmfFileIn : public OmfIn {
public:
    explicit OmfFileIn(FILE *f) : f_(f) {}
    bool read(unsigned char *p, unsigned n);
    long tell();
    bool seek(long pos);

private:
    FILE *f_;
};

class OmfMemIn : public OmfIn {
public:
    OmfMemIn(const unsigned char *buf, long size)
        : buf_(buf), size_(size), pos_(0) {}
    bool read(unsigned char *p, unsigned n);
    long tell() { return pos_; }
    bool seek(long pos);

private:
    const unsigned char *buf_;
    long size_;
    long pos_;
};

/* ---------------------------------------------------------------- */
/* Writer                                                             */
/* ---------------------------------------------------------------- */

/*
 * Writes one object module. The order of the calls follows the order of
 * the records in the file:
 *
 *   header(), comments, name()s, segment()s, group()s,
 *   then in any order external(), publicSym(), data() with fixups,
 *   finish().
 *
 * Indices (names, segments, groups, externals) start at 1, as in OMF.
 * Names, externals and publics are collected and written in batches.
 * data() accumulates contiguous bytes of one segment into a LEDATA record
 * (at most 1024 bytes, the limit of Microsoft LINK) followed by its FIXUPP
 * record. The segment lengths are only known at the end: finish() rewrites
 * the SEGDEF records in place, so the output must be seekable.
 *
 * Errors (output, overflow of a table) are sticky: ok() turns false and
 * the other calls do nothing.
 */
class OmfWriter {
public:
    enum {
        MAX_DATA = 1024,        /* LEDATA contents */
        MAX_RECORD = 1100,
        MAX_FIXUPS = 100,       /* per LEDATA: one FIXUPP record */
        MAX_SEGMENTS = 64
    };

    explicit OmfWriter(OmfOut &out);

    bool ok() const { return ok_; }

    void header(const char *moduleName);
    void comment(unsigned char cls, const void *data, unsigned len,
                 unsigned char attrib = 0);
    void translator(const char *text);
    void defaultLibrary(const char *name);

    /* LNAMES entry */
    unsigned name(const char *text);
    /* SEGDEF; the length is patched by finish() */
    unsigned segment(unsigned nameIndex, unsigned classIndex,
                     int align, int combine);
    /* GRPDEF with segments segs[0..n) */
    unsigned group(unsigned nameIndex, const unsigned *segs, int n);
    /* EXTDEF entry */
    unsigned external(const char *text);
    /* PUBDEF entry: offset in segment seg (group 0 for none) */
    void publicSym(const char *text, unsigned group, unsigned seg,
                   unsigned offset);

    /*
     * Bytes at seg:offset. With a fixup, it applies to the first bytes of
     * this call (they are never split across two LEDATA records).
     */
    void data(unsigned seg, unsigned offset, const void *bytes, unsigned n,
              const OmfFixup *fixup = 0);

    /*
     * Rewrites bytes already given to data() (forward jumps): in place if
     * they are still in the pending LEDATA, else with a new LEDATA record
     * that overwrites them, as BC 7.1 does (linkers apply LEDATA records
     * in order).
     */
    void patch(unsigned seg, unsigned offset, const void *bytes, unsigned n);

    /* Uninitialized space: the segment is at least size bytes long. */
    void space(unsigned seg, unsigned long size);

    /* MODEND; with a start address for the main module of a program. */
    void finish(bool mainModule, const OmfFixup *start = 0);

    /* Size reached in a segment (highest offset written). */
    unsigned long segmentSize(unsigned seg) const;

private:
    OmfWriter(const OmfWriter &);
    OmfWriter &operator=(const OmfWriter &);

    struct PendingFixup {
        unsigned offset;        /* in the LEDATA */
        OmfFixup fix;
    };

    struct SegInfo {
        long filePos;           /* of the SEGDEF record */
        unsigned char acbp;
        unsigned nameIndex;
        unsigned classIndex;
        unsigned long size;
    };

    /* Record being built */
    void begin(unsigned char type);
    void put(unsigned char b);
    void put16(unsigned w);
    void putIndex(unsigned i);
    void putName(const char *s);
    void putBytes(const void *p, unsigned n);
    void end();
    unsigned room() const { return MAX_RECORD - 1 - len_; }

    void flushNames();
    void flushData();
    void putFixup(const OmfFixup &f, unsigned offset);
    void putFixData(const OmfFixup &f);
    void segdefRecord(const SegInfo &s);
    void fail() { ok_ = false; }

    OmfOut &out_;
    bool ok_;
    unsigned char rec_[MAX_RECORD];
    unsigned len_;
    unsigned names_;
    unsigned segs_;
    unsigned groups_;
    unsigned externs_;
    /* Batches: pending LNAMES / EXTDEF / PUBDEF contents */
    unsigned char batch_[MAX_RECORD];
    unsigned batchLen_;
    unsigned char batchType_;
    unsigned pubGroup_;
    unsigned pubSeg_;
    /* Current LEDATA */
    unsigned dataSeg_;
    unsigned dataOffset_;
    unsigned dataLen_;
    unsigned char data_[MAX_DATA];
    int nfix_;
    PendingFixup fixups_[MAX_FIXUPS];
    SegInfo seginfo_[MAX_SEGMENTS];
};

/* ---------------------------------------------------------------- */
/* Reader                                                             */
/* ---------------------------------------------------------------- */

/*
 * Reads records one by one. next() loads a whole record; the get*
 * functions then read its contents in order. Reading past the end of the
 * contents sets an error (bad()) and returns 0.
 */
class OmfReader {
public:
    explicit OmfReader(OmfIn &in);
    ~OmfReader();

    /* Loads the next record; false at end of input or on error. */
    bool next();
    /* The input did not hold a valid record (length). */
    bool error() const { return error_; }
    /* Records read with a wrong (non-zero) checksum */
    unsigned badChecksums() const { return badSums_; }

    unsigned char type() const { return type_; }
    /* Record type with the 32-bit bit cleared (0x99 -> 0x98). */
    unsigned char baseType() const { return (unsigned char)(type_ & ~1); }
    bool is32() const { return (type_ & 1) != 0; }
    long position() const { return pos_; }
    unsigned length() const { return len_; }   /* contents, no checksum */
    const unsigned char *contents() const { return buf_; }

    /* Cursor in the contents */
    bool atEnd() const { return cur_ >= len_; }
    unsigned remaining() const { return cur_ < len_ ? len_ - cur_ : 0; }
    unsigned offset() const { return cur_; }
    bool bad() const { return bad_; }
    unsigned getByte();
    unsigned getWord();
    unsigned long getDword();
    /* 16-bit, or 32-bit in a 32-bit record */
    unsigned long getOffset();
    unsigned long getComLength();   /* COMDEF: a variable-size number */
    unsigned getIndex();
    /* Length-prefixed name into out (size bytes); returns its length. */
    int getName(char *out, int size);
    void skip(unsigned n);

    /*
     * One FIXUPP subrecord. THREAD subrecords update the thread tables
     * and are reported with isThread; FIXUP subrecords are resolved
     * through the threads into fix.
     */
    bool getFixup(OmfFixup &fix, unsigned &dataOffset, bool &isThread);
    /* Forget the threads (new module). */
    void resetThreads();

private:
    OmfReader(const OmfReader &);
    OmfReader &operator=(const OmfReader &);

    struct Thread {
        unsigned char method;
        unsigned index;
    };

    OmfIn &in_;
    unsigned char *buf_;
    unsigned cap_;
    unsigned char type_;
    unsigned len_;
    unsigned cur_;
    long pos_;
    bool error_;
    unsigned badSums_;
    bool bad_;
    Thread frameThreads_[4];
    Thread targetThreads_[4];
};

} // namespace b16

#endif
