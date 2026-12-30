/*
 * BASIC-16 - reading of the debugging information of an .EXE.
 */
#include "dbginfo.h"

#include <string.h>

namespace b16 {

static unsigned get16(const unsigned char *p)
{
    return p[0] | (unsigned)p[1] << 8;
}

static unsigned long get32(const unsigned char *p)
{
    return get16(p) | (unsigned long)get16(p + 2) << 16;
}

unsigned DbgRecord::byte()
{
    return pos < len ? data[pos++] : 0;
}

unsigned DbgRecord::word()
{
    unsigned lo = byte();
    return lo | byte() << 8;
}

bool DbgFile::open(FILE *f)
{
    unsigned char t[DBG_TRAILER];
    f_ = f;
    modules_ = publics_ = 0;
    if (fseek(f, -(long)DBG_TRAILER, SEEK_END) != 0)
        return false;
    unsigned long end = (unsigned long)ftell(f) + DBG_TRAILER;
    if (fread(t, 1, DBG_TRAILER, f) != DBG_TRAILER ||
        memcmp(t + 20, "B16D", 4) != 0 || get16(t + 14) != DBG_VERSION)
        return false;
    dir_ = get32(t);
    pub_ = get32(t + 4);
    dgroup_ = get16(t + 12);
    size_ = get32(t + 16);
    if (dir_ >= end || pub_ > dir_ || size_ > end)
        return false;
    modules_ = get16(t + 8);
    publics_ = get16(t + 10);
    return true;
}

bool DbgFile::module(unsigned i)
{
    unsigned char e[8];
    if (i >= modules_ || fseek(f_, (long)(dir_ + 8UL * i), SEEK_SET) != 0 ||
        fread(e, 1, 8, f_) != 8)
        return false;
    at_ = get32(e);
    end_ = at_ + get32(e + 4);
    return true;
}

/* (it seeks each time: several readings may be mixed) */
bool DbgFile::next(DbgRecord &r)
{
    unsigned char h[2];
    if (at_ + 2 > end_ || fseek(f_, (long)at_, SEEK_SET) != 0 ||
        fread(h, 1, 2, f_) != 2 || at_ + 2 + h[0] > end_ ||
        fread(r.data, 1, h[0], f_) != h[0])
        return false;
    r.len = h[0];
    r.tag = h[1];
    r.data[r.len] = 0;
    r.pos = 0;
    at_ += 2 + r.len;
    return true;
}

bool DbgFile::rewindPublics()
{
    left_ = publics_;
    at_ = pub_;
    end_ = dir_;
    return true;
}

bool DbgFile::nextPublic(unsigned &seg, unsigned &off, char *name, int size)
{
    unsigned char h[5];
    if (!left_ || at_ + 5 > end_ || fseek(f_, (long)at_, SEEK_SET) != 0 ||
        fread(h, 1, 5, f_) != 5)
        return false;
    int n = h[4] < size ? h[4] : size - 1;
    if ((int)fread(name, 1, n, f_) != n)
        return false;
    name[n] = '\0';
    seg = get16(h);
    off = get16(h + 2);
    at_ += 5 + h[4];
    --left_;
    return true;
}

} // namespace b16
