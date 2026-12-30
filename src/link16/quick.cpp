/*
 * LINK16 - Quick Libraries (/QU): the format that QBX.EXE loads with /L.
 *
 * A .QLB is an MZ file that cannot run (it asks for all the memory and
 * more). Its image is that of an .EXE in DOSSEG order, followed by a
 * segment SYMBOL that holds the names; the entry point of the header gives
 * the place of SYMBOL in the file. The code and DGROUP each start with a
 * word: the number of zero bytes removed at the start of their first segment. The relocations and the
 * addresses are those of the image before that.
 *
 * SYMBOL starts with:
 *   00  jmp far to __aulstart (QBXQLB.LIB, which also holds the thunks
 *       that call QBX's runtime)
 *   05  02h, "ul"
 *   08  offsets of three tables: code, data and absolute symbols, segments
 *   0E  segment of the image, 10 of DGROUP, 12 of SYMBOL, 14 its size
 *   16  segment of FAR_DATA, 18 its size (4 bytes)
 *   1C  segment of FAR_BSS, 1E its size (4 bytes)
 * and an entry of a table is: type (1 code, 2 data, 5 absolute; 3 segment,
 * 4 common segment), offset of the name, offset, segment. A 0 word ends
 * the table. The names end with a 0 byte.
 */
#include <stdlib.h>
#include <string.h>

#include "link.h"

namespace b16 {

enum { QHEADER = 0x22, QENTRY = 8, COPY_BUF = 4096 };

static void put16(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
}

/* Type of a symbol in the tables; 0: not listed */
static int entryType(const Symbol *s)
{
    if (s->module || (s->kind != SYM_PUBLIC && s->kind != SYM_ABS))
        return 0;
    /* the runtime's own names */
    if ((s->name[0] == 'B' || s->name[0] == 'b') && s->name[1] == '$')
        return 0;
    if (s->kind == SYM_ABS)
        return s->strong == 2 ? 2 : 5;
    return isCodeClass(s->seg->cls) ? 1 : 2;
}

/* Sizes of SYMBOL's tables; room for its relocations (layout) */
bool Linker::quickLayout()
{
    const Symbol *start = lookup("__aulstart", 0, false);
    if (!start || start->kind != SYM_PUBLIC) {
        error(0, "error L2043: Quick library support module missing", 0);
        return false;
    }
    unsigned long n[3], names = 0;
    n[0] = n[1] = n[2] = 0;
    for (unsigned h = 0; h < HASH_SIZE; ++h)
        for (const Symbol *s = table_[h]; s; s = s->next) {
            int t = entryType(s);
            if (!t)
                continue;
            ++n[t == 1 ? 0 : 1];
            names += strlen(s->name) + 1;
        }
    for (const Segment *g = order_; g; g = g->ordered) {
        ++n[2];
        names += strlen(g->name) + 1;
    }
    ++n[2];
    names += sizeof "SYMBOL";
    quickCode_ = QHEADER;
    quickData_ = quickCode_ + n[0] * QENTRY + 2;
    quickSegs_ = quickData_ + n[1] * QENTRY + 2;
    quickNames_ = quickSegs_ + n[2] * QENTRY + 2;
    quickSize_ = quickNames_ + names;
    if (quickSize_ > 0xFFFFUL) {
        error(0, "fatal error L1050: too many names", 0);
        return false;
    }
    maxRelocs_ += 6 + n[0] + n[1] + n[2];
    /* SYMBOL follows the program, all of which is in the file */
    quickAddr_ = (total_ + 15) & ~15UL;
    imageEnd_ = total_ = quickAddr_ + quickSize_;
    return true;
}

bool Linker::quickReloc(unsigned long at)
{
    if (nrelocs_ >= relocRoom_) {
        error(0, "fatal error L1053: too many relocations", 0);
        return false;
    }
    relocs_[nrelocs_++] = (quickAddr_ >> 4) << 16 | at;
    return true;
}

bool Linker::quickEntry(unsigned long &at, unsigned long &name, int type,
                        const char *text, unsigned long seg,
                        unsigned long off)
{
    unsigned char e[QENTRY];
    put16(e, type);
    put16(e + 2, name);
    put16(e + 4, off);
    put16(e + 6, seg);
    unsigned len = (unsigned)strlen(text) + 1;
    if (!writeAt(quickAddr_ + at, e, QENTRY) ||
        !writeAt(quickAddr_ + name, (const unsigned char *)text, len))
        return false;
    if (type != 5 && !quickReloc(at + 6))
        return false;
    at += QENTRY;
    name += len;
    return true;
}

/* Writes SYMBOL (pass 2, after the data) */
bool Linker::quickSymbols()
{
    unsigned char h[QHEADER];
    unsigned long lin = 0, frame = 0;
    bool abs;
    memset(h, 0, sizeof h);
    if (!symAddr(lookup("__aulstart", 0, false), lin, frame, abs))
        return false;
    h[0] = 0xEA;
    put16(h + 1, lin - (frame << 4));
    put16(h + 3, frame);
    h[5] = 2;
    h[6] = 'u';
    h[7] = 'l';
    put16(h + 8, quickCode_);
    put16(h + 0x0A, quickData_);
    put16(h + 0x0C, quickSegs_);
    const Group *dg = dgroup();
    put16(h + 0x10, dg ? dg->frame : 0);
    put16(h + 0x12, quickAddr_ >> 4);
    put16(h + 0x14, quickSize_);
    static const unsigned char fixed[] = { 0x03, 0x0E, 0x10, 0x12 };
    for (unsigned i = 0; i < sizeof fixed; ++i)
        if (!quickReloc(fixed[i]))
            return false;
    /* the segments of class FAR_DATA, then FAR_BSS, follow each other */
    for (int k = 0; k < 2; ++k) {
        unsigned at = k ? 0x1C : 0x16;
        unsigned long lo = 0, hi = 0;
        bool any = false;
        for (const Segment *s = order_; s; s = s->ordered) {
            if (strcmp(s->cls, k ? "FAR_BSS" : "FAR_DATA") != 0)
                continue;
            if (!any)
                lo = s->addr;
            hi = s->addr + s->size;
            any = true;
        }
        if (!any)
            continue;
        put16(h + at, lo >> 4);
        put16(h + at + 2, hi - lo);
        put16(h + at + 4, (hi - lo) >> 16);
        if (!quickReloc(at))
            return false;
    }
    if (!writeAt(quickAddr_, h, QHEADER))
        return false;

    unsigned long name = quickNames_;
    for (int table = 0; table < 2; ++table) {
        unsigned long at = table ? quickData_ : quickCode_;
        for (unsigned b = 0; b < HASH_SIZE; ++b)
            for (const Symbol *s = table_[b]; s; s = s->next) {
                int t = entryType(s);
                if (!t || (t == 1) != (table == 0))
                    continue;
                if (!symAddr(s, lin, frame, abs) ||
                    !quickEntry(at, name, t, s->name, frame,
                                lin - (frame << 4)))
                    return false;
            }
    }
    unsigned long at = quickSegs_;
    for (const Segment *g = order_; g; g = g->ordered)
        if (!quickEntry(at, name, g->combine == OMF_COMB_COMMON ? 4 : 3,
                        g->name, g->addr >> 4, g->addr & 15))
            return false;
    return quickEntry(at, name, 3, "SYMBOL", quickAddr_ >> 4, 0);
}

/* Copies n bytes at 'from' in out_ to the end of f */
static bool copyPart(FILE *in, unsigned long from, unsigned long n, FILE *f,
                     unsigned char *buf)
{
    if (fseek(in, (long)from, SEEK_SET) != 0)
        return false;
    while (n) {
        unsigned k = n > COPY_BUF ? COPY_BUF : (unsigned)n;
        if (fread(buf, 1, k, in) != k || fwrite(buf, 1, k, f) != k)
            return false;
        n -= k;
    }
    return true;
}

/* Zero bytes at 'from' in 'in', at most n and 64 KB - 1 */
static bool countZeros(FILE *in, unsigned long from, unsigned long n,
                       unsigned long &zeros, unsigned char *buf)
{
    zeros = 0;
    if (n > 0xFFFFUL)
        n = 0xFFFFUL;
    if (fseek(in, (long)from, SEEK_SET) != 0)
        return false;
    while (zeros < n) {
        unsigned k = n - zeros > COPY_BUF ? COPY_BUF : (unsigned)(n - zeros);
        if (fread(buf, 1, k, in) != k)
            return false;
        for (unsigned i = 0; i < k; ++i) {
            if (buf[i])
                return true;
            ++zeros;
        }
    }
    return true;
}

/*
 * The complete file is in out_, with its header: copies it to 'path'
 * without the zeros that start the code and DGROUP.
 */
bool Linker::quickPack(const char *path)
{
    const Group *dg = dgroup();
    unsigned long part[3], zeros[2];
    part[0] = 0;
    part[1] = dg && dg->placed ? dg->frame << 4 : quickAddr_;
    part[2] = quickAddr_;
    FILE *f = fopen(path, "wb");
    if (!f) {
        error(0, "fatal error L1083: cannot open run file", 0);
        return false;
    }
    bool ok = copyPart(out_, 0, headerSize_, f, data_);
    unsigned long pos = 0;
    for (int k = 0; k < 2 && ok; ++k) {
        unsigned long n = part[k + 1] - part[k];
        unsigned char w[2];
        /* only the zeros of the first segment: what follows is the data
           of the library, which QBX moves elsewhere */
        const Segment *s = order_;
        while (s && (s->addr < part[k] || !s->size))
            s = s->ordered;
        unsigned long first = s ? s->addr + s->size - part[k] : 0;
        ok = countZeros(out_, headerSize_ + part[k], first < n ? first : n,
                        zeros[k], data_);
        if (!ok)
            break;
        put16(w, zeros[k]);
        ok = fwrite(w, 1, 2, f) == 2 &&
             copyPart(out_, headerSize_ + part[k] + zeros[k], n - zeros[k], f,
                      data_);
        pos += 2 + n - zeros[k];
    }
    ok = ok && copyPart(out_, headerSize_ + quickAddr_, quickSize_, f, data_);
    /* CS:IP: SYMBOL in the file; it needs more memory than there is */
    unsigned char ip[4], need[2];
    put16(ip, pos & 15);
    put16(ip + 2, pos >> 4);
    put16(need, 0xFFFF);
    ok = ok && fseek(f, 0x14, SEEK_SET) == 0 && fwrite(ip, 1, 4, f) == 4 &&
         fseek(f, 0x0A, SEEK_SET) == 0 && fwrite(need, 1, 2, f) == 2;
    if (fclose(f) != 0)
        ok = false;
    if (!ok) {
        error(0, "fatal error L1085: cannot write the executable", 0);
        remove(path);
    }
    return ok;
}

} // namespace b16
