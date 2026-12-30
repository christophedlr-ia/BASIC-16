/*
 * LINK16 - pass 2: data, fixups, the MZ .EXE and the map file.
 */
#include <stdlib.h>
#include <string.h>

#include "link.h"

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
            if (!writeAt(at, p + q + 1, p[q]))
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
    return writeAt(dataContrib_.seg->addr + dataContrib_.off + dataOff_,
                   data_, dataLen_);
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

bool Linker::applyFixup(const OmfFixup &f, unsigned at)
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
        if (at + size > dataLen_)
            goto bad;
        unsigned char *p = data_ + at;
        unsigned long loc = dataContrib_.seg->addr + dataContrib_.off +
                            dataOff_ + at;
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
                if (nrelocs_ >= MAX_RELOCS) {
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
/* The .EXE */

bool Linker::writeExe(const char *path)
{
    unsigned long nr = maxRelocs_ < MAX_RELOCS ? maxRelocs_ : MAX_RELOCS;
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

    for (Module *m = modules_; m && ok; m = m->next)
        ok = readModule(m, true);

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
    if (fclose(out_) != 0 && ok) {
        error(0, "fatal error L1085: cannot write the executable", 0);
        ok = false;
    }
    out_ = 0;
    if (!ok)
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
    for (unsigned h = 0; h < 1024; ++h)
        for (Symbol *s = table_[h]; s; s = s->next)
            if (!s->module && (s->kind == SYM_PUBLIC || s->kind == SYM_ABS))
                ++count;
    Symbol **v = (Symbol **)malloc((size_t)(count ? count : 1) *
                                   sizeof(Symbol *));
    if (v) {
        unsigned k = 0;
        for (unsigned h = 0; h < 1024; ++h)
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
