/*
 * LINK16 - pass 2: data, fixups, the MZ .EXE and the map file.
 */
#include <stdlib.h>
#include <string.h>

#include "link.h"
#include "../common/dbginfo.h"
#include "../common/path.h"

namespace b16 {

enum { MZ_HEADER = 0x1C, MAX_RELOCS = 16000, ZERO_CHUNK = 512 };

static void put16(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
}

static unsigned get16(const unsigned char *p)
{
    return p[0] | p[1] << 8;
}

/* ------------------------------------------------------------------ */
/* LIDATA: repeat count, block count, then the blocks or the bytes */

static bool lidHeader(const unsigned char *p, unsigned len, bool is32,
                      unsigned &i, unsigned long &repeat, unsigned &blocks)
{
    unsigned need = is32 ? 6 : 4;
    if (i + need > len)
        return false;
    if (is32) {
        repeat = (unsigned long)get16(p + i) |
                 (unsigned long)get16(p + i + 2) << 16;
        i += 4;
    } else {
        repeat = get16(p + i);
        i += 2;
    }
    blocks = get16(p + i);
    i += 2;
    return true;
}

bool lidataBlockSize(const unsigned char *p, unsigned len, bool is32,
                     unsigned &i, unsigned long &size, int depth)
{
    unsigned long repeat;
    unsigned blocks;
    if (depth > 16 || !lidHeader(p, len, is32, i, repeat, blocks))
        return false;
    unsigned long one = 0;
    if (blocks == 0) {
        if (i >= len || i + 1 + p[i] > len)
            return false;
        one = p[i];
        i += 1 + p[i];
    } else {
        for (unsigned b = 0; b < blocks; ++b) {
            unsigned long sz;
            if (!lidataBlockSize(p, len, is32, i, sz, depth + 1))
                return false;
            one += sz;
        }
    }
    size = repeat * one;
    return true;
}

unsigned long lidataCopies(const unsigned char *p, unsigned len, bool is32,
                           unsigned &i, unsigned at, int depth)
{
    unsigned long repeat, n = 0;
    unsigned blocks;
    if (depth > 16 || !lidHeader(p, len, is32, i, repeat, blocks)) {
        i = len;
        return 0;
    }
    if (blocks == 0) {
        if (i >= len)
            return 0;
        if (at > i && at <= i + p[i])
            n = 1;
        i += 1 + p[i];
    } else {
        for (unsigned b = 0; b < blocks; ++b)
            n += lidataCopies(p, len, is32, i, at, depth + 1);
    }
    return repeat * n;
}

bool Linker::lidata(const unsigned char *p, unsigned len, bool is32,
                    unsigned &i, unsigned long &at, int depth)
{
    unsigned long repeat;
    unsigned blocks;
    if (depth > 16 || !lidHeader(p, len, is32, i, repeat, blocks)) {
        error(cur_, "fatal error L1101: invalid object module", 0);
        return false;
    }
    unsigned start = i, end = i;
    unsigned long sz;
    /* the end of the block, even when it is repeated 0 times */
    unsigned j = start - (is32 ? 6 : 4);
    if (!lidataBlockSize(p, len, is32, j, sz, depth)) {
        error(cur_, "fatal error L1101: invalid object module", 0);
        return false;
    }
    end = j;
    for (unsigned long k = 0; k < repeat; ++k) {
        unsigned q = start;
        if (blocks == 0) {
            const unsigned char *bytes = p + q + 1;
            if (niterFix_) {
                /* each copy has its own fixups */
                static unsigned char copy[256];
                memcpy(copy, bytes, p[q]);
                bytes = copy;
                for (unsigned x = 0; x < niterFix_; ++x) {
                    unsigned fa = iterFix_[x].at;
                    if (fa <= q || fa > q + p[q])
                        continue;
                    fa -= q + 1;
                    if (!applyFixup(iterFix_[x].fix, copy + fa, p[q] - fa,
                                    at + fa))
                        return false;
                }
            }
            if (!writeAt(at, bytes, p[q]))
                return false;
            at += p[q];
        } else {
            for (unsigned b = 0; b < blocks; ++b)
                if (!lidata(p, len, is32, q, at, depth + 1))
                    return false;
        }
    }
    i = end;
    return true;
}

/* ------------------------------------------------------------------ */
/* Data and fixups */

bool Linker::writeAt(unsigned long imageOff, const unsigned char *p,
                     unsigned n)
{
    if (!n)
        return true;
    if (imageOff + n > imageEnd_) {
        error(cur_, "fatal error L1101: invalid object module", 0);
        return false;
    }
    if (fseek(out_, (long)(headerSize_ + imageOff), SEEK_SET) != 0 ||
        fwrite(p, 1, n, out_) != n) {
        error(0, "fatal error L1085: cannot write the executable", 0);
        return false;
    }
    return true;
}

bool Linker::flushData()
{
    if (!dataPending_)
        return true;
    dataPending_ = false;
    unsigned long at = dataContrib_.seg->addr + dataContrib_.off + dataOff_;
    if (!dataIter_)
        return writeAt(at, data_, dataLen_);
    unsigned i = 0;
    while (i < dataLen_)
        if (!lidata(data_, dataLen_, dataIs32_, i, at, 0))
            return false;
    return true;
}

/* new data, whose fixups may follow */
bool Linker::setData(const Contrib &c, unsigned long off,
                     const unsigned char *p, unsigned n, bool iterated,
                     bool is32)
{
    if (n > MAX_DATA) {
        error(cur_, "fatal error L1101: invalid object module", 0);
        return false;
    }
    memcpy(data_, p, n);
    dataLen_ = n;
    dataContrib_ = c;
    dataOff_ = off;
    dataIter_ = iterated;
    dataIs32_ = is32;
    niterFix_ = 0;
    dataPending_ = true;
    dataSkipped_ = false;
    return true;
}

/* a fixup of the last data: at once, or for each copy of iterated data */
bool Linker::addFixup(const OmfFixup &f, unsigned at)
{
    if (at >= dataLen_) {
        error(cur_, "fatal error L1101: invalid object module", 0);
        return false;
    }
    if (!dataIter_)
        return applyFixup(f, data_ + at, dataLen_ - at,
                          dataContrib_.seg->addr + dataContrib_.off +
                              dataOff_ + at);
    if (niterFix_ >= capIterFix_) {
        unsigned cap = capIterFix_ ? capIterFix_ * 2 : 32;
        IterFix *v = (IterFix *)realloc(iterFix_, cap * sizeof(IterFix));
        if (!v) {
            error(0, "fatal error L1102: out of memory", 0);
            return false;
        }
        iterFix_ = v;
        capIterFix_ = cap;
    }
    iterFix_[niterFix_].at = at;
    iterFix_[niterFix_++].fix = f;
    return true;
}

/*
 * BAKPAT (offsets in a segment) and NBKPAT (in a COMDAT): values added to
 * bytes already written.
 */
bool Linker::backpatch(OmfReader &r, Module *m, bool named)
{
    if (!flushData())
        return false;
    unsigned index = named ? 0 : r.getIndex();
    unsigned loc = r.getByte();
    if (named)
        index = r.getIndex();
    Contrib c;
    bool skip = false;
    unsigned size = loc == 0 ? 1 : loc == 1 ? 2 : 4;
    if (!index || index > (named ? nlnames_ : nsegdefs_) || loc > 2)
        goto bad;
    if (named) {
        Symbol *s = lookup(lnames_[index - 1], m->id, false);
        if (!s)
            s = lookup(lnames_[index - 1], 0, false);
        Comdat *d = comdats_;
        while (d && (d->sym != s || d->module != m->id))
            d = d->next;
        skip = !d;
        if (d) {
            c.seg = s->seg;
            c.off = s->off;
        }
    } else {
        c = contribs_[m->firstContrib + index - 1];
        if (!c.seg)
            goto bad;
    }
    while (!r.atEnd() && !r.bad()) {
        unsigned long off = r.getOffset(), v = r.getOffset();
        if (skip)
            continue;
        unsigned char b[4];
        unsigned long at = c.seg->addr + c.off + off;
        if (at + size > imageEnd_)
            goto bad;
        if (fseek(out_, (long)(headerSize_ + at), SEEK_SET) != 0 ||
            fread(b, 1, size, out_) != size) {
            error(0, "fatal error L1085: cannot write the executable", 0);
            return false;
        }
        for (unsigned k = 0; k < size; ++k) {
            v += b[k];
            b[k] = (unsigned char)(v & 0xFF);
            v >>= 8;
        }
        if (!writeAt(at, b, size))
            return false;
    }
    return true;
bad:
    error(m, "fatal error L1101: invalid object module", 0);
    return false;
}

/* linear address of a fixup's target, and its own frame */
bool Linker::target(const OmfFixup &f, unsigned long &linear,
                    unsigned long &frame, bool &absolute)
{
    absolute = false;
    unsigned i = f.targetIndex;
    switch (f.targetMethod) {
    case OMF_M_SEGMENT:
        if (!i || i > cur_->ncontrib)
            break;
        {
            const Contrib &c = contribs_[cur_->firstContrib + i - 1];
            if (!c.seg) {
                linear = c.off;
                frame = c.off >> 4;
                absolute = true;
                return true;
            }
            linear = c.seg->addr + c.off;
            frame = segFrame(c.seg);
        }
        return true;
    case OMF_M_GROUP:
        if (!i || i > nlgroups_)
            break;
        frame = lgroups_[i - 1]->frame;
        linear = frame << 4;
        return true;
    case OMF_M_EXTERNAL:
        if (!i || i > nlexterns_)
            break;
        return symAddr(lexterns_[i - 1], linear, frame, absolute);
    case OMF_M_FRAMENUM:
        frame = i;
        linear = frame << 4;
        absolute = true;
        return true;
    default:
        break;
    }
    error(cur_, "fatal error L1101: invalid object module", 0);
    return false;
}

/* the bytes to fix are at p ('room' bytes left), at 'loc' in the image */
bool Linker::applyFixup(const OmfFixup &f, unsigned char *p, unsigned room,
                        unsigned long loc)
{
    unsigned long tlin = 0, tframe = 0;
    bool tabs;
    if (!target(f, tlin, tframe, tabs))
        return false;
    /* a 16-bit displacement is signed (MASM writes sym-2 as FFFEh) */
    long disp = f.displacement;
    if (disp >= 0x8000L && disp <= 0xFFFFL)
        disp -= 0x10000L;
    tlin += (unsigned long)disp;

    /* the frame */
    unsigned long frame = 0;
    bool fabs = false;
    unsigned i = f.frameIndex;
    switch (f.frameMethod) {
    case OMF_M_SEGMENT:
        if (!i || i > cur_->ncontrib)
            goto bad;
        {
            const Contrib &c = contribs_[cur_->firstContrib + i - 1];
            fabs = !c.seg;
            frame = c.seg ? segFrame(c.seg) : c.off >> 4;
        }
        break;
    case OMF_M_GROUP:
        if (!i || i > nlgroups_)
            goto bad;
        frame = lgroups_[i - 1]->frame;
        break;
    case OMF_M_EXTERNAL: {
        if (!i || i > nlexterns_)
            goto bad;
        unsigned long lin;
        if (!symAddr(lexterns_[i - 1], lin, frame, fabs))
            return false;
        break;
    }
    case OMF_M_FRAMENUM:
        frame = i;
        fabs = true;
        break;
    case OMF_M_LOCATION:
        frame = segFrame(dataContrib_.seg);
        break;
    case OMF_M_TARGET:
        frame = tframe;
        fabs = tabs;
        break;
    default:
        goto bad;
    }

    {
        unsigned size;
        switch (f.loc) {
        case OMF_LOC_LOBYTE:
        case OMF_LOC_HIBYTE: size = 1; break;
        case OMF_LOC_POINTER: size = 4; break;
        default: size = 2; break;
        }
        if (size > room)
            goto bad;
        unsigned long base = frame << 4;
        long off;
        bool constant = tabs && f.targetMethod == OMF_M_EXTERNAL;
        if (constant && f.loc != OMF_LOC_BASE && f.loc != OMF_LOC_POINTER) {
            /* an absolute symbol (e.g. the 8087 emulator's FIxxQQ): its
               value, whatever the frame */
            off = (long)(tlin - (tframe << 4)) & 0xFFFFL;
        } else if (f.selfRelative)
            off = (long)tlin - (long)(loc + size);
        else
            off = (long)tlin - (long)base;
        /* the symbol must be within reach of the frame; the displacement
           wraps around, as with MS LINK (the address of element 0 of an
           array (1 TO n) at the start of DGROUP is negative) */
        long sym = off - disp;
        if (!constant && !f.selfRelative && f.loc != OMF_LOC_BASE &&
            (sym < 0 || sym > 0x10000L)) {
            char msg[80];
            sprintf(msg, "error L2002: fixup overflow at %04lX:%04lX",
                    segFrame(dataContrib_.seg),
                    loc - (segFrame(dataContrib_.seg) << 4));
            error(cur_, "%s", msg);
            return false;
        }
        switch (f.loc) {
        case OMF_LOC_LOBYTE:
            p[0] = (unsigned char)(p[0] + off);
            break;
        case OMF_LOC_HIBYTE:
            p[0] = (unsigned char)(p[0] + (off >> 8));
            break;
        case OMF_LOC_OFFSET:
        case OMF_LOC_LOADOFF:
            put16(p, get16(p) + (unsigned long)off);
            break;
        case OMF_LOC_BASE:
        case OMF_LOC_POINTER: {
            unsigned char *sp = p;
            if (f.loc == OMF_LOC_POINTER) {
                put16(p, get16(p) + (unsigned long)off);
                sp = p + 2;
            }
            put16(sp, get16(sp) + frame);
            if (!fabs) {
                if (nrelocs_ >= relocRoom_) {
                    error(0, "fatal error L1053: too many relocations", 0);
                    return false;
                }
                unsigned long sl = loc + (sp - p);
                unsigned long seg = segFrame(dataContrib_.seg);
                relocs_[nrelocs_++] = seg << 16 | ((sl - (seg << 4)) & 0xFFFF);
            }
            break;
        }
        default:
            error(cur_, "error L2000: fixup location type not supported", 0);
            return false;
        }
    }
    return true;
bad:
    error(cur_, "fatal error L1101: invalid object module", 0);
    return false;
}

/* ------------------------------------------------------------------ */
/* Debugging information (common/dbginfo.h), after the image: the header of
   the .EXE does not count it, so that DOS does not load it */

bool Linker::append(const unsigned char *p, unsigned n)
{
    if (fseek(out_, (long)dbgEnd_, SEEK_SET) != 0 ||
        fwrite(p, 1, n, out_) != n) {
        error(0, "fatal error L1085: cannot write the executable", 0);
        return false;
    }
    dbgEnd_ += n;
    return true;
}

/* A COMENT of BC16: whole records, whose addresses become those of the
   program */
bool Linker::debugRecords(OmfReader &r, Module *m)
{
    static unsigned char rec[2 + 255];
    if (!m->dbgLen)
        m->dbgPos = dbgEnd_;
    while (!r.atEnd()) {
        unsigned n = 2 + r.getByte();
        rec[0] = (unsigned char)(n - 2);
        for (unsigned i = 1; i < n; ++i)
            rec[i] = (unsigned char)r.getByte();
        if (rec[1] & DBG_ADDR) {
            unsigned si = n >= 6 ? get16(rec + 2) : 0;
            if (!si || si > nsegdefs_ || !contribs_[m->firstContrib + si - 1].seg)
                break;
            const Contrib &c = contribs_[m->firstContrib + si - 1];
            unsigned long frame = c.seg->group ? c.seg->group->frame
                                               : segFrame(c.seg);
            put16(rec + 2, frame);
            put16(rec + 4, c.seg->addr + c.off + get16(rec + 4) -
                               (frame << 4));
        }
        if (r.bad())
            break;
        if (!append(rec, n))
            return false;
        m->dbgLen += n;
    }
    if (r.atEnd() && !r.bad())
        return true;
    error(m, "fatal error L1101: invalid object module", 0);
    return false;
}

/* The publics, the directory of the modules and the trailer */
bool Linker::debugEnd()
{
    unsigned char b[5 + 255];
    unsigned long publics = dbgEnd_;
    unsigned npublics = 0, nmodules = 0;
    for (unsigned h = 0; h < HASH_SIZE; ++h)
        for (Symbol *s = table_[h]; s; s = s->next) {
            if (s->module || s->kind != SYM_PUBLIC)
                continue;
            unsigned long frame = s->group ? s->group->frame : segFrame(s->seg);
            unsigned n = (unsigned)strlen(s->name);
            if (n > 255)
                n = 255;
            put16(b, frame);
            put16(b + 2, s->seg->addr + s->off - (frame << 4));
            b[4] = (unsigned char)n;
            memcpy(b + 5, s->name, n);
            if (!append(b, 5 + n))
                return false;
            ++npublics;
        }
    unsigned long dir = dbgEnd_;
    for (Module *m = modules_; m; m = m->next) {
        if (!m->dbgLen)
            continue;
        put16(b, m->dbgPos);
        put16(b + 2, m->dbgPos >> 16);
        put16(b + 4, m->dbgLen);
        put16(b + 6, m->dbgLen >> 16);
        if (!append(b, 8))
            return false;
        ++nmodules;
    }
    const Group *dg = dgroup();
    unsigned long size = dbgEnd_ + DBG_TRAILER - (headerSize_ + imageEnd_);
    put16(b, dir);
    put16(b + 2, dir >> 16);
    put16(b + 4, publics);
    put16(b + 6, publics >> 16);
    put16(b + 8, nmodules);
    put16(b + 10, npublics);
    put16(b + 12, dg ? dg->frame : 0);
    put16(b + 14, DBG_VERSION);
    put16(b + 16, size);
    put16(b + 18, size >> 16);
    memcpy(b + 20, "B16D", 4);
    return append(b, DBG_TRAILER);
}

/* ------------------------------------------------------------------ */
/* The .EXE */

bool Linker::writeExe(const char *path)
{
    unsigned long nr = maxRelocs_ < MAX_RELOCS ? maxRelocs_ : MAX_RELOCS;
    const char *final = path;
    char temp[LINK_NAME_MAX];
    if (quick) {
        /* the complete file first, then packed */
        if (!replaceExt(path, ".$$$", temp, LINK_NAME_MAX)) {
            error(0, "fatal error L1083: cannot open run file", 0);
            return false;
        }
        path = temp;
    }
    relocRoom_ = nr;
    relocs_ = (unsigned long *)malloc((size_t)(nr ? nr : 1) *
                                      sizeof(unsigned long));
    if (!relocs_) {
        error(0, "fatal error L1102: out of memory", 0);
        return false;
    }
    /* header, then the relocation table; padded to 512 bytes as MS LINK */
    headerSize_ = (MZ_HEADER + 4 * nr + 511) & ~511UL;
    out_ = fopen(path, "wb+");
    if (!out_) {
        error(0, "fatal error L1083: cannot open run file", 0);
        return false;
    }
    /* zeros for the header and the image (gaps between segments) */
    static unsigned char zero[ZERO_CHUNK];
    unsigned long n = headerSize_ + imageEnd_;
    bool ok = true;
    while (n && ok) {
        unsigned k = n > ZERO_CHUNK ? ZERO_CHUNK : (unsigned)n;
        ok = fwrite(zero, 1, k, out_) == k;
        n -= k;
    }
    if (!ok)
        error(0, "fatal error L1085: cannot write the executable", 0);

    dbgEnd_ = headerSize_ + imageEnd_;
    for (Module *m = modules_; m && ok; m = m->next)
        ok = readModule(m, true);
    if (ok && debugInfo && !quick)
        ok = debugEnd();
    if (ok && quick)
        ok = quickSymbols();

    if (ok) {
        unsigned char h[MZ_HEADER];
        unsigned long fileSize = headerSize_ + imageEnd_;
        unsigned long extra = (total_ - imageEnd_ + 15) >> 4;
        memset(h, 0, sizeof h);
        h[0] = 'M';
        h[1] = 'Z';
        put16(h + 2, fileSize % 512);
        put16(h + 4, (fileSize + 511) / 512);
        put16(h + 6, nrelocs_);
        put16(h + 8, headerSize_ >> 4);
        put16(h + 10, extra);
        put16(h + 12, 0xFFFF);
        put16(h + 14, sssp_ >> 16);
        put16(h + 16, sssp_ & 0xFFFF);
        put16(h + 20, csip_ & 0xFFFF);
        put16(h + 22, csip_ >> 16);
        put16(h + 24, MZ_HEADER);
        ok = fseek(out_, 0, SEEK_SET) == 0 &&
             fwrite(h, 1, MZ_HEADER, out_) == MZ_HEADER;
        for (unsigned long r = 0; r < nrelocs_ && ok; ++r) {
            unsigned char e[4];
            put16(e, relocs_[r] & 0xFFFF);
            put16(e + 2, relocs_[r] >> 16);
            ok = fwrite(e, 1, 4, out_) == 4;
        }
        if (!ok)
            error(0, "fatal error L1085: cannot write the executable", 0);
    }
    if (ok && quick)
        ok = fflush(out_) == 0 && quickPack(final);
    if (fclose(out_) != 0 && ok) {
        error(0, "fatal error L1085: cannot write the executable", 0);
        ok = false;
    }
    out_ = 0;
    if (!ok || quick)
        remove(path);
    return ok;
}

/* ------------------------------------------------------------------ */
/* The map file: segments, groups, publics by value, entry point */

static int cmpSym(const void *a, const void *b)
{
    const Symbol *x = *(const Symbol *const *)a;
    const Symbol *y = *(const Symbol *const *)b;
    unsigned long xa = x->kind == SYM_PUBLIC ? x->seg->addr + x->off
                                             : ((unsigned long)x->frame << 4) + x->off;
    unsigned long ya = y->kind == SYM_PUBLIC ? y->seg->addr + y->off
                                             : ((unsigned long)y->frame << 4) + y->off;
    if (xa != ya)
        return xa < ya ? -1 : 1;
    return strcmp(x->name, y->name);
}

bool Linker::writeMap(const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f) {
        error(0, "fatal error L1089: cannot open list file", 0);
        return false;
    }
    fprintf(f, "\n Start  Stop   Length Name                   Class\n");
    for (Segment *s = order_; s; s = s->ordered) {
        unsigned long stop = s->size ? s->addr + s->size - 1 : s->addr;
        fprintf(f, " %05lXH %05lXH %05lXH %-22s %s\n", s->addr, stop, s->size,
                s->name, s->cls);
    }
    fprintf(f, "\n Origin   Group\n");
    for (Group *g = groups_; g; g = g->next)
        if (g->placed)
            fprintf(f, " %04lX:0   %s\n", g->frame, g->name);

    /* publics, sorted by address */
    unsigned count = 0;
    for (unsigned h = 0; h < HASH_SIZE; ++h)
        for (Symbol *s = table_[h]; s; s = s->next)
            if (!s->module && (s->kind == SYM_PUBLIC || s->kind == SYM_ABS))
                ++count;
    Symbol **v = (Symbol **)malloc((size_t)(count ? count : 1) *
                                   sizeof(Symbol *));
    if (v) {
        unsigned k = 0;
        for (unsigned h = 0; h < HASH_SIZE; ++h)
            for (Symbol *s = table_[h]; s; s = s->next)
                if (!s->module && (s->kind == SYM_PUBLIC || s->kind == SYM_ABS))
                    v[k++] = s;
        qsort(v, count, sizeof(Symbol *), cmpSym);
        fprintf(f, "\n  Address         Publics by Value\n\n");
        for (k = 0; k < count; ++k) {
            const Symbol *s = v[k];
            unsigned long fr, lin;
            if (s->kind == SYM_PUBLIC) {
                fr = s->group ? s->group->frame : segFrame(s->seg);
                lin = s->seg->addr + s->off;
                fprintf(f, " %04lX:%04lX       %s\n", fr, lin - (fr << 4),
                        s->name);
            } else {
                fprintf(f, " %04X:%04lX  %s  %s\n", s->frame, s->off,
                        s->strong == 2 ? "   " : "Abs", s->name);
            }
        }
        free(v);
    }
    fprintf(f, "\nProgram entry point at %04lX:%04lX\n", csip_ >> 16,
            csip_ & 0xFFFF);
    return fclose(f) == 0;
}

} // namespace b16
