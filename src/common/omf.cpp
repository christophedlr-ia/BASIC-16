/*
 * BASIC-16 - OMF objects.
 */
#include "memory.h"
#include "omf.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

/* ---------------------------------------------------------------- */
/* Byte streams                                                       */
/* ---------------------------------------------------------------- */

bool OmfFileOut::write(const unsigned char *p, unsigned n)
{
    return fwrite(p, 1, n, f_) == n;
}

long OmfFileOut::tell()
{
    return ftell(f_);
}

bool OmfFileOut::seek(long pos)
{
    return fseek(f_, pos, SEEK_SET) == 0;
}

bool OmfMemOut::write(const unsigned char *p, unsigned n)
{
    if (pos_ + (long)n > size_)
        return false;
    memcpy(buf_ + pos_, p, n);
    pos_ += n;
    if (pos_ > len_)
        len_ = pos_;
    return true;
}

bool OmfMemOut::seek(long pos)
{
    if (pos < 0 || pos > len_)
        return false;
    pos_ = pos;
    return true;
}

bool OmfFileIn::read(unsigned char *p, unsigned n)
{
    return fread(p, 1, n, f_) == n;
}

long OmfFileIn::tell()
{
    return ftell(f_);
}

bool OmfFileIn::seek(long pos)
{
    return fseek(f_, pos, SEEK_SET) == 0;
}

bool OmfMemIn::read(unsigned char *p, unsigned n)
{
    if (pos_ + (long)n > size_)
        return false;
    memcpy(p, buf_ + pos_, n);
    pos_ += n;
    return true;
}

bool OmfMemIn::seek(long pos)
{
    if (pos < 0 || pos > size_)
        return false;
    pos_ = pos;
    return true;
}

/* ---------------------------------------------------------------- */
/* Writer                                                             */
/* ---------------------------------------------------------------- */

/* Bytes covered by a fixup of each location type. */
static unsigned fixupSize(unsigned char loc)
{
    switch (loc) {
    case OMF_LOC_LOBYTE:
    case OMF_LOC_HIBYTE:
        return 1;
    case OMF_LOC_POINTER:
        return 4;
    default:
        return 2;
    }
}

OmfWriter::OmfWriter(OmfOut &out)
    : out_(out), ok_(true), len_(0), names_(0), segs_(0), groups_(0),
      externs_(0), batchLen_(0), batchType_(0), pubGroup_(0), pubSeg_(0),
      dataSeg_(0), dataOffset_(0), dataLen_(0), nfix_(0)
{
}

void OmfWriter::begin(unsigned char type)
{
    rec_[0] = type;
    len_ = 3;
}

void OmfWriter::put(unsigned char b)
{
    if (len_ >= MAX_RECORD - 1) {
        fail();
        return;
    }
    rec_[len_++] = b;
}

void OmfWriter::put16(unsigned w)
{
    put((unsigned char)(w & 0xFF));
    put((unsigned char)((w >> 8) & 0xFF));
}

void OmfWriter::putIndex(unsigned i)
{
    if (i < 0x80) {
        put((unsigned char)i);
    } else {
        put((unsigned char)(0x80 | ((i >> 8) & 0x7F)));
        put((unsigned char)(i & 0xFF));
    }
}

void OmfWriter::putName(const char *s)
{
    unsigned n = (unsigned)strlen(s);
    if (n > 255)
        n = 255;
    put((unsigned char)n);
    putBytes(s, n);
}

void OmfWriter::putBytes(const void *p, unsigned n)
{
    if (len_ + n > MAX_RECORD - 1) {
        fail();
        return;
    }
    memcpy(rec_ + len_, p, n);
    len_ += n;
}

/* Length, checksum, output. */
void OmfWriter::end()
{
    if (!ok_)
        return;
    unsigned n = len_ - 3 + 1;
    rec_[1] = (unsigned char)(n & 0xFF);
    rec_[2] = (unsigned char)(n >> 8);
    unsigned char sum = 0;
    for (unsigned i = 0; i < len_; ++i)
        sum = (unsigned char)(sum + rec_[i]);
    rec_[len_] = (unsigned char)(0x100 - sum);
    if (!out_.write(rec_, len_ + 1))
        fail();
}

void OmfWriter::header(const char *moduleName)
{
    begin(OMF_THEADR);
    putName(moduleName);
    end();
}

void OmfWriter::comment(unsigned char cls, const void *data, unsigned len,
                        unsigned char attrib)
{
    flushNames();
    begin(OMF_COMENT);
    put(attrib);
    put(cls);
    putBytes(data, len);
    end();
}

void OmfWriter::translator(const char *text)
{
    comment(OMF_CC_TRANSLATOR, text, (unsigned)strlen(text));
}

void OmfWriter::defaultLibrary(const char *name)
{
    comment(OMF_CC_DEFLIB, name, (unsigned)strlen(name));
}

/* Pending LNAMES / EXTDEF / PUBDEF contents. */
void OmfWriter::flushNames()
{
    if (!batchLen_ || !ok_) {
        batchLen_ = 0;
        return;
    }
    begin(batchType_);
    putBytes(batch_, batchLen_);
    end();
    batchLen_ = 0;
}

unsigned OmfWriter::name(const char *text)
{
    unsigned n = (unsigned)strlen(text);
    if (n > 255)
        n = 255;
    if (batchType_ != OMF_LNAMES || batchLen_ + 1 + n > MAX_RECORD - 8) {
        flushNames();
        batchType_ = OMF_LNAMES;
    }
    batch_[batchLen_++] = (unsigned char)n;
    memcpy(batch_ + batchLen_, text, n);
    batchLen_ += n;
    return ++names_;
}

void OmfWriter::segdefRecord(const SegInfo &s)
{
    unsigned char acbp = s.acbp;
    unsigned long size = s.size;
    if (size == 0x10000UL) {
        acbp |= 0x02;                       /* B: exactly 64 KB */
        size = 0;
    }
    begin(OMF_SEGDEF);
    put(acbp);
    put16((unsigned)size);
    putIndex(s.nameIndex);
    putIndex(s.classIndex);
    putIndex(0);                            /* overlay */
    end();
}

unsigned OmfWriter::segment(unsigned nameIndex, unsigned classIndex,
                            int align, int combine)
{
    flushNames();
    if (segs_ >= MAX_SEGMENTS) {
        fail();
        return 0;
    }
    SegInfo &s = seginfo_[segs_];
    s.filePos = out_.tell();
    s.acbp = (unsigned char)(((align & 7) << 5) | ((combine & 7) << 2));
    s.nameIndex = nameIndex;
    s.classIndex = classIndex;
    s.size = 0;
    segdefRecord(s);
    return ++segs_;
}

unsigned OmfWriter::group(unsigned nameIndex, const unsigned *segs, int n)
{
    flushNames();
    begin(OMF_GRPDEF);
    putIndex(nameIndex);
    for (int i = 0; i < n; ++i) {
        put(0xFF);
        putIndex(segs[i]);
    }
    end();
    return ++groups_;
}

unsigned OmfWriter::external(const char *text)
{
    unsigned n = (unsigned)strlen(text);
    if (n > 255)
        n = 255;
    if (batchType_ != OMF_EXTDEF || batchLen_ + 1 + n + 1 > MAX_RECORD - 8) {
        flushNames();
        batchType_ = OMF_EXTDEF;
    }
    batch_[batchLen_++] = (unsigned char)n;
    memcpy(batch_ + batchLen_, text, n);
    batchLen_ += n;
    batch_[batchLen_++] = 0;                /* type index */
    return ++externs_;
}

void OmfWriter::publicSym(const char *text, unsigned group, unsigned seg,
                          unsigned offset)
{
    unsigned n = (unsigned)strlen(text);
    if (n > 255)
        n = 255;
    /* batchLen_ == 0: the batch was flushed (by a LEDATA), its base
       indices must be written again */
    if (batchType_ != OMF_PUBDEF || pubGroup_ != group || pubSeg_ != seg ||
        batchLen_ == 0 || batchLen_ + 1 + n + 3 > MAX_RECORD - 8) {
        flushNames();
        batchType_ = OMF_PUBDEF;
        pubGroup_ = group;
        pubSeg_ = seg;
        /* base group and segment indices (both < 0x80 here) */
        batchLen_ = 0;
        if (group >= 0x80 || seg >= 0x80) {
            fail();
            return;
        }
        batch_[batchLen_++] = (unsigned char)group;
        batch_[batchLen_++] = (unsigned char)seg;
    }
    batch_[batchLen_++] = (unsigned char)n;
    memcpy(batch_ + batchLen_, text, n);
    batchLen_ += n;
    batch_[batchLen_++] = (unsigned char)(offset & 0xFF);
    batch_[batchLen_++] = (unsigned char)(offset >> 8);
    batch_[batchLen_++] = 0;                /* type index */
}

void OmfWriter::data(unsigned seg, unsigned offset, const void *bytes,
                     unsigned n, const OmfFixup *fixup)
{
    const unsigned char *p = (const unsigned char *)bytes;
    if (!ok_)
        return;
    if (seg < 1 || seg > segs_) {
        fail();
        return;
    }
    unsigned need = fixup ? fixupSize(fixup->loc) : 1;
    if (fixup && n < need) {
        fail();
        return;
    }
    while (n > 0 && ok_) {
        bool contiguous = dataLen_ > 0 && seg == dataSeg_ &&
                          offset == dataOffset_ + dataLen_;
        if (dataLen_ > 0 &&
            (!contiguous || MAX_DATA - dataLen_ < need ||
             (fixup && nfix_ >= MAX_FIXUPS)))
            flushData();
        if (dataLen_ == 0) {
            dataSeg_ = seg;
            dataOffset_ = offset;
        }
        unsigned chunk = MAX_DATA - dataLen_;
        if (chunk > n)
            chunk = n;
        if (fixup) {
            fixups_[nfix_].offset = dataLen_;
            fixups_[nfix_].fix = *fixup;
            ++nfix_;
            fixup = 0;
        }
        memcpy(data_ + dataLen_, p, chunk);
        dataLen_ += chunk;
        unsigned long top = (unsigned long)offset + chunk;
        if (top > 0x10000UL) {
            fail();
            return;
        }
        if (top > seginfo_[seg - 1].size)
            seginfo_[seg - 1].size = top;
        p += chunk;
        offset += chunk;
        n -= chunk;
        need = 1;
    }
}

void OmfWriter::patch(unsigned seg, unsigned offset, const void *bytes,
                      unsigned n)
{
    const unsigned char *p = (const unsigned char *)bytes;
    if (!ok_)
        return;
    if (seg < 1 || seg > segs_ || n > MAX_DATA) {
        fail();
        return;
    }
    while (n > 0) {
        /* Bytes still in the pending LEDATA: changed in place. */
        if (dataLen_ && seg == dataSeg_ && offset >= dataOffset_ &&
            offset < dataOffset_ + dataLen_) {
            unsigned k = dataOffset_ + dataLen_ - offset;
            if (k > n)
                k = n;
            memcpy(data_ + (offset - dataOffset_), p, k);
            offset += k;
            p += k;
            n -= k;
            continue;
        }
        /* Already written: a small LEDATA that overwrites them (up to the
           pending one, which must not be overwritten by it). */
        unsigned k = n;
        if (dataLen_ && seg == dataSeg_ && offset < dataOffset_ &&
            offset + k > dataOffset_)
            k = dataOffset_ - offset;
        begin(OMF_LEDATA);
        putIndex(seg);
        put16(offset);
        putBytes(p, k);
        end();
        offset += k;
        p += k;
        n -= k;
    }
}

void OmfWriter::space(unsigned seg, unsigned long size)
{
    if (seg < 1 || seg > segs_ || size > 0x10000UL) {
        fail();
        return;
    }
    if (size > seginfo_[seg - 1].size)
        seginfo_[seg - 1].size = size;
}

void OmfWriter::putFixData(const OmfFixup &f)
{
    bool disp = f.displacement != 0;
    unsigned char fixdat = (unsigned char)(((f.frameMethod & 7) << 4) |
                                           (f.targetMethod & 3) |
                                           (disp ? 0 : 0x04));
    put(fixdat);
    if (f.frameMethod < OMF_M_FRAMENUM)
        putIndex(f.frameIndex);
    else if (f.frameMethod == OMF_M_FRAMENUM)
        put16(f.frameIndex);
    if (f.targetMethod < OMF_M_FRAMENUM)
        putIndex(f.targetIndex);
    else
        put16(f.targetIndex);
    if (disp)
        put16((unsigned)(f.displacement & 0xFFFF));
}

void OmfWriter::putFixup(const OmfFixup &f, unsigned offset)
{
    put((unsigned char)(0x80 | (f.selfRelative ? 0 : 0x40) |
                        ((f.loc & 0x0F) << 2) | ((offset >> 8) & 3)));
    put((unsigned char)(offset & 0xFF));
    putFixData(f);
}

void OmfWriter::flushData()
{
    if (!dataLen_ || !ok_) {
        dataLen_ = 0;
        nfix_ = 0;
        return;
    }
    /* Externals and publics must come before the FIXUPP using them. */
    flushNames();
    begin(OMF_LEDATA);
    putIndex(dataSeg_);
    put16(dataOffset_);
    putBytes(data_, dataLen_);
    end();
    if (nfix_) {
        begin(OMF_FIXUPP);
        for (int i = 0; i < nfix_; ++i)
            putFixup(fixups_[i].fix, fixups_[i].offset);
        end();
    }
    dataLen_ = 0;
    nfix_ = 0;
}

void OmfWriter::finish(bool mainModule, const OmfFixup *start)
{
    flushData();
    flushNames();
    begin(OMF_MODEND);
    unsigned char type = (unsigned char)(mainModule ? 0x80 : 0);
    if (start)
        type |= 0x41;
    put(type);
    if (start)
        putFixData(*start);
    end();

    /* Now that the sizes are known, rewrite the SEGDEF records. */
    long endPos = out_.tell();
    for (unsigned i = 0; i < segs_ && ok_; ++i) {
        if (!out_.seek(seginfo_[i].filePos)) {
            fail();
            break;
        }
        segdefRecord(seginfo_[i]);
    }
    if (!out_.seek(endPos))
        fail();
}

unsigned long OmfWriter::segmentSize(unsigned seg) const
{
    return (seg >= 1 && seg <= segs_) ? seginfo_[seg - 1].size : 0;
}

/* ---------------------------------------------------------------- */
/* Reader                                                             */
/* ---------------------------------------------------------------- */

OmfReader::OmfReader(OmfIn &in)
    : in_(in), buf_(0), cap_(0), type_(0), len_(0), cur_(0), pos_(0),
      error_(false), bad_(false), badSums_(0)
{
    resetThreads();
}

OmfReader::~OmfReader()
{
    free(buf_);
}

void OmfReader::resetThreads()
{
    for (int i = 0; i < 4; ++i) {
        frameThreads_[i].method = 0;
        frameThreads_[i].index = 0;
        targetThreads_[i].method = 0;
        targetThreads_[i].index = 0;
    }
}

bool OmfReader::next()
{
    unsigned char h[3];
    len_ = 0;
    cur_ = 0;
    bad_ = false;
    pos_ = in_.tell();
    if (!in_.read(h, 1))
        return false;                       /* end of input */
    if (!in_.read(h + 1, 2)) {
        error_ = true;
        return false;
    }
    unsigned n = (unsigned)h[1] | ((unsigned)h[2] << 8);
    if (n == 0) {
        error_ = true;
        return false;
    }
    if (n > cap_) {
        unsigned char *b = (unsigned char *)realloc(buf_, n);
        if (!b) {
            outOfMemory();
            error_ = true;
            return false;
        }
        buf_ = b;
        cap_ = n;
    }
    if (!in_.read(buf_, n)) {
        error_ = true;
        return false;
    }
    type_ = h[0];
    len_ = n - 1;
    /* A checksum of 0 means "not computed" (some tools write it). A
       wrong one is only counted: BC 7.1 writes some FIXUPP records with
       a wrong checksum (DATA statements), and LINK ignores it. */
    if (buf_[n - 1] != 0) {
        unsigned char sum = (unsigned char)(h[0] + h[1] + h[2]);
        for (unsigned i = 0; i < n; ++i)
            sum = (unsigned char)(sum + buf_[i]);
        if (sum != 0)
            ++badSums_;
    }
    return true;
}

unsigned OmfReader::getByte()
{
    if (cur_ >= len_) {
        bad_ = true;
        return 0;
    }
    return buf_[cur_++];
}

unsigned OmfReader::getWord()
{
    unsigned lo = getByte();
    return lo | (getByte() << 8);
}

unsigned long OmfReader::getDword()
{
    unsigned long lo = getWord();
    return lo | ((unsigned long)getWord() << 16);
}

unsigned long OmfReader::getComLength()
{
    unsigned b = getByte();
    unsigned long v = 0;
    int n = b == 0x81 ? 2 : b == 0x84 ? 3 : b == 0x88 ? 4 : 0;
    if (!n) {
        if (b > 0x80)
            bad_ = true;
        return b;
    }
    for (int i = 0; i < n; ++i)
        v |= (unsigned long)getByte() << (8 * i);
    return v;
}

unsigned long OmfReader::getOffset()
{
    return is32() ? getDword() : getWord();
}

unsigned OmfReader::getIndex()
{
    unsigned b = getByte();
    if (b & 0x80)
        return ((b & 0x7F) << 8) | getByte();
    return b;
}

int OmfReader::getName(char *out, int size)
{
    unsigned n = getByte();
    if (cur_ + n > len_) {
        bad_ = true;
        n = len_ - cur_;
    }
    unsigned k = n < (unsigned)(size - 1) ? n : (unsigned)(size - 1);
    memcpy(out, buf_ + cur_, k);
    out[k] = '\0';
    cur_ += n;
    return (int)n;
}

void OmfReader::skip(unsigned n)
{
    if (cur_ + n > len_) {
        bad_ = true;
        cur_ = len_;
    } else {
        cur_ += n;
    }
}

bool OmfReader::getFixup(OmfFixup &fix, unsigned &dataOffset, bool &isThread)
{
    if (atEnd())
        return false;
    unsigned b = getByte();
    if (!(b & 0x80)) {
        /* THREAD: 0 D 0 Method Thred */
        isThread = true;
        unsigned method = (b >> 2) & 7;
        unsigned thred = b & 3;
        unsigned index = 0;
        if (method < OMF_M_FRAMENUM)
            index = getIndex();
        else if (method == OMF_M_FRAMENUM)
            index = getWord();
        Thread &t = (b & 0x40) ? frameThreads_[thred] : targetThreads_[thred];
        t.method = (unsigned char)method;
        t.index = index;
        return !bad_;
    }
    /* FIXUP: 1 M Location(4) Offset(10), then Fix Data */
    isThread = false;
    fix.selfRelative = (b & 0x40) == 0;
    fix.loc = (unsigned char)((b >> 2) & 0x0F);
    dataOffset = ((b & 3) << 8) | getByte();
    unsigned fixdat = getByte();
    if (fixdat & 0x80) {
        const Thread &t = frameThreads_[(fixdat >> 4) & 3];
        fix.frameMethod = t.method;
        fix.frameIndex = t.index;
    } else {
        fix.frameMethod = (unsigned char)((fixdat >> 4) & 7);
        fix.frameIndex = 0;
        if (fix.frameMethod < OMF_M_FRAMENUM)
            fix.frameIndex = getIndex();
        else if (fix.frameMethod == OMF_M_FRAMENUM)
            fix.frameIndex = getWord();
    }
    if (fixdat & 0x08) {
        const Thread &t = targetThreads_[fixdat & 3];
        fix.targetMethod = (unsigned char)(t.method & 3);
        fix.targetIndex = t.index;
    } else {
        fix.targetMethod = (unsigned char)(fixdat & 3);
        fix.targetIndex = fix.targetMethod < OMF_M_FRAMENUM ? getIndex()
                                                            : getWord();
    }
    fix.displacement = (fixdat & 0x04) ? 0 : (long)getOffset();
    return !bad_;
}

} // namespace b16
