/*
 * LINK16 - pass 1 (modules, symbols, libraries) and layout.
 */
#include <stdlib.h>
#include <string.h>

#include "link.h"
#include "../common/dbginfo.h"
#include "linkcmd.h"
#include "../common/platform.h"

namespace b16 {

enum { POOL_CHUNK = 4096 };

static char upc(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

static bool eqNoCase(const char *a, const char *b)
{
    while (*a && upc(*a) == upc(*b)) {
        ++a;
        ++b;
    }
    return upc(*a) == upc(*b);
}

static unsigned long alignUp(unsigned long v, int align)
{
    unsigned long a;
    switch (align) {
    case OMF_ALIGN_WORD: a = 2; break;
    case OMF_ALIGN_PARA: a = 16; break;
    case OMF_ALIGN_PAGE: a = 256; break;
    case OMF_ALIGN_DWORD: a = 4; break;
    default: a = 1; break;
    }
    return (v + a - 1) & ~(a - 1);
}

static int alignRank(int align)
{
    switch (align) {
    case OMF_ALIGN_WORD: return 1;
    case OMF_ALIGN_DWORD: return 2;
    case OMF_ALIGN_PARA: return 3;
    case OMF_ALIGN_PAGE: return 4;
    default: return 0;
    }
}

static bool endsWith(const char *s, const char *tail)
{
    size_t n = strlen(s), m = strlen(tail);
    return n >= m && eqNoCase(s + n - m, tail);
}

bool isCodeClass(const char *cls)
{
    return endsWith(cls, "CODE");
}

const Group *Linker::dgroup() const
{
    const Group *g = groups_;
    while (g && !eqNoCase(g->name, "DGROUP"))
        g = g->next;
    return g;
}

Linker::Linker()
    : ignoreCase(true), noDefaultLibs(false), dosseg(false), quick(false), debugInfo(false), stackSize(-1),
      askLibraries(false),
      errors_(0), pools_(0), pool_(0), poolLeft_(0), undefFirst_(0), undefLast_(0),
      segs_(0), segsLast_(0), nsegs_(0), nclasses_(0), groups_(0),
      modules_(0), modulesLast_(0), nmodules_(0), nobjects_(0), libs_(0), libsLast_(0),
      contribs_(0), ncontribs_(0), capContribs_(0), maxRelocs_(0), relocs_(0), cur_(0),
      nameUsed_(0), nlnames_(0), nsegdefs_(0), nlgroups_(0), nlexterns_(0),
      hasStart_(false), startSym_(0), startDisp_(0), startGroup_(0),
      order_(0), stackSeg_(0), imageEnd_(0), total_(0), csip_(0), sssp_(0),
      out_(0), headerSize_(0), nrelocs_(0), relocRoom_(0), dbgEnd_(0), quickAddr_(0),
      quickSize_(0), quickCode_(0), quickData_(0), quickSegs_(0),
      quickNames_(0), dataLen_(0), dataOff_(0),
      dataPending_(false), dataIter_(false),
      dataIs32_(false), iterFix_(0), niterFix_(0), capIterFix_(0),
      dataSkipped_(false), comdats_(0), comdatsLast_(0), comdatRank_(0),
      curComdat_(0), comdatDup_(false), dupSelect_(0), dupSize_(0), dupSum_(0)
{
    table_ = (Symbol **)calloc(HASH_SIZE, sizeof(Symbol *));
    nameBuf_ = (char *)malloc(NAMEBUF);
    lnames_ = (const char **)malloc(MAX_LNAMES * sizeof(const char *));
    lgroups_ = (Group **)malloc(MAX_LNAMES * sizeof(Group *));
    lexterns_ = (Symbol **)malloc(MAX_LOCAL * sizeof(Symbol *));
    lweak_ = (unsigned char *)malloc(MAX_LOCAL);
    data_ = (unsigned char *)malloc(MAX_DATA);
    startContrib_.seg = 0;
    startContrib_.off = 0;
    dataContrib_.seg = 0;
    dataContrib_.off = 0;
    if (!table_ || !nameBuf_ || !lnames_ || !lgroups_ || !lexterns_ ||
        !lweak_ || !data_) {
        printf("LINK16 : fatal error L1102: out of memory\n");
        exit(2);
    }
}

Linker::~Linker()
{
    while (pools_) {
        char *next = *(char **)pools_;
        free(pools_);
        pools_ = next;
    }
    free(table_);
    free(nameBuf_);
    free(lnames_);
    free(lgroups_);
    free(lexterns_);
    free(lweak_);
    free(data_);
    free(contribs_);
    free(iterFix_);
    free(relocs_);
}

void *Linker::alloc(unsigned n)
{
    n = (n + 3) & ~3u;
    if (n > poolLeft_) {
        unsigned size = n > POOL_CHUNK ? n : POOL_CHUNK;
        /* the pools are chained by their first bytes */
        char *p = (char *)malloc(size + sizeof(char *));
        if (!p) {
            printf("LINK16 : fatal error L1102: out of memory\n");
            exit(2);
        }
        *(char **)p = pools_;
        pools_ = p;
        pool_ = p + sizeof(char *);
        poolLeft_ = size;
    }
    void *p = pool_;
    pool_ += n;
    poolLeft_ -= n;
    memset(p, 0, n);
    return p;
}

const char *Linker::intern(const char *s)
{
    char *p = (char *)alloc((unsigned)strlen(s) + 1);
    strcpy(p, s);
    return p;
}

void Linker::error(const Module *m, const char *fmt, const char *arg)
{
    if (m) {
        const char *base = m->shown ? m->shown : m->path;
        if (!m->shown)
            for (const char *p = m->path; *p; ++p)
                if (*p == '/' || *p == '\\' || *p == ':')
                    base = p + 1;
        printf("%s(%s) : ", base, m->name ? m->name : "");
    } else {
        printf("LINK16 : ");
    }
    printf(fmt, arg);
    printf("\n");
    ++errors_;
}

/* ------------------------------------------------------------------ */
/* Symbols */

unsigned Linker::hash(const char *s) const
{
    unsigned h = 0;
    while (*s)
        h = h * 31 + (unsigned char)(ignoreCase ? upc(*s++) : *s++);
    return h % HASH_SIZE;
}

bool Linker::sameName(const char *a, const char *b) const
{
    return ignoreCase ? eqNoCase(a, b) : strcmp(a, b) == 0;
}

Symbol *Linker::lookup(const char *name, unsigned module, bool create)
{
    unsigned h = (hash(name) + module) % HASH_SIZE;
    for (Symbol *s = table_[h]; s; s = s->next)
        if (s->module == module && sameName(s->name, name))
            return s;
    if (!create)
        return 0;
    Symbol *s = (Symbol *)alloc(sizeof(Symbol));
    s->name = intern(name);
    s->module = module;
    s->kind = SYM_UNDEF;
    s->next = table_[h];
    table_[h] = s;
    return s;
}

void Linker::reference(Symbol *s, unsigned module)
{
    if (!s->refModule) {
        s->refModule = module;
        if (undefLast_)
            undefLast_->nextUndef = s;
        else
            undefFirst_ = s;
        undefLast_ = s;
    }
}

/*
 * A communal variable (COMDEF, an uninitialized global of a C module): the
 * largest size wins, and a public definition wins over all of them.
 */
void Linker::communal(const char *name, unsigned module, bool isFar,
                      unsigned long size)
{
    Symbol *s = lookup(name, module, true);
    if (s->kind == SYM_UNDEF) {
        s->kind = SYM_COMMUNAL;
        s->off = size;
        s->farData = isFar;
    } else if (s->kind == SYM_COMMUNAL) {
        if (size > s->off)
            s->off = size;
        if (!isFar)
            s->farData = 0;
    }
}

/*
 * Allocates the communal variables, in order of reference: the near ones
 * in segment c_common, class BSS, of DGROUP, the far ones in FAR_BSS (names
 * of MS LINK). A far one that would cross the end of a 64 KB segment
 * starts another segment.
 */
bool Linker::placeCommunals()
{
    Segment *nearSeg = 0, *farSeg = 0;
    for (Symbol *s = undefFirst_; s; s = s->nextUndef) {
        if (s->kind != SYM_COMMUNAL)
            continue;
        unsigned long size = s->off;
        Segment *seg;
        if (size > 0x10000UL) {
            error(0, "error L2041: '%s' : communal variable over 64 KB",
                  s->name);
            return false;
        }
        if (s->farData) {
            if (!farSeg || alignUp(farSeg->size, OMF_ALIGN_WORD) + size >
                               0x10000UL) {
                farSeg = findSegment("FAR_BSS", "FAR_BSS", OMF_COMB_PRIVATE);
                farSeg->align = OMF_ALIGN_PARA;
            }
            seg = farSeg;
        } else {
            if (!nearSeg) {
                nearSeg = findSegment("c_common", "BSS", OMF_COMB_PUBLIC);
                if (nearSeg->align == OMF_ALIGN_BYTE)
                    nearSeg->align = OMF_ALIGN_WORD;
                if (!nearSeg->group)
                    nearSeg->group = findGroup("DGROUP");
            }
            seg = nearSeg;
        }
        s->kind = SYM_PUBLIC;
        s->seg = seg;
        s->group = seg->group;
        s->off = alignUp(seg->size, OMF_ALIGN_WORD);
        seg->size = s->off + size;
    }
    return true;
}

/* Size of data, as it is or iterated */
bool Linker::dataSize(const unsigned char *p, unsigned n, bool iterated,
                      bool is32, unsigned long &size)
{
    size = n;
    if (!iterated)
        return true;
    size = 0;
    unsigned i = 0;
    while (i < n) {
        unsigned long sz;
        if (!lidataBlockSize(p, n, is32, i, sz, 0)) {
            error(cur_, "fatal error L1101: invalid object module", 0);
            return false;
        }
        size += sz;
    }
    return true;
}

/*
 * A COMDAT record: flags (1: continues the last one, 2: iterated data, 4:
 * local), selection and allocation, alignment, offset, type, group and
 * segment (allocation 0), name, data. In pass 1 the first definition of
 * the name is kept and the others are compared with it, as their selection
 * says; pass 2 writes the one kept. A public replaces a COMDAT.
 */
bool Linker::comdat(OmfReader &r, Module *m, bool pass2)
{
    unsigned flags = r.getByte(), attr = r.getByte(), align = r.getByte();
    unsigned long off = r.getOffset(), size;
    r.getIndex();                           /* type */
    unsigned where = attr & 15, gi = 0, si = 0;
    if (!where) {
        gi = r.getIndex();
        si = r.getIndex();
        if (!si)
            r.getWord();
    }
    unsigned ni = r.getIndex();
    if (r.bad() || !ni || ni > nlnames_ || where > 4 || (attr >> 4) > 3 ||
        align > OMF_ALIGN_DWORD || gi > nlgroups_ ||
        (!where && (!si || si > nsegdefs_))) {
        error(m, "fatal error L1101: invalid object module", 0);
        return false;
    }
    const unsigned char *p = r.contents() + r.offset();
    unsigned n = r.remaining();
    bool iterated = (flags & 2) != 0;
    if (!dataSize(p, n, iterated, r.is32(), size))
        return false;

    Contrib none;
    none.seg = 0;
    none.off = 0;
    if (pass2) {
        if (!flushData())
            return false;
        if (!(flags & 1)) {
            ++comdatRank_;
            curComdat_ = comdats_;
            while (curComdat_ && (curComdat_->module != m->id ||
                                  curComdat_->rank != comdatRank_))
                curComdat_ = curComdat_->next;
        }
        dataSkipped_ = !curComdat_;
        if (dataSkipped_)
            return true;
        none.seg = curComdat_->sym->seg;
        none.off = curComdat_->sym->off;
        return setData(none, off, p, n, iterated, r.is32());
    }

    if (!(flags & 1)) {
        if (!endComdat(m))
            return false;
        ++comdatRank_;
        Symbol *s = lookup(lnames_[ni - 1], (flags & 4) ? m->id : 0, true);
        curComdat_ = 0;
        if (s->kind == SYM_UNDEF || s->kind == SYM_COMMUNAL) {
            Comdat *d = (Comdat *)alloc(sizeof(Comdat));
            d->sym = s;
            d->module = m->id;
            d->rank = comdatRank_;
            d->select = (unsigned char)(attr >> 4);
            /* 3, 4: 32-bit code and data */
            d->alloc = (unsigned char)(where > 2 ? where - 2 : where);
            d->align = (unsigned char)align;
            s->kind = SYM_COMDAT;
            s->seg = 0;
            s->group = gi ? lgroups_[gi - 1] : 0;
            if (si) {
                const Contrib &c = contribs_[m->firstContrib + si - 1];
                if (!c.seg) {
                    error(m, "error L2000: data in an absolute segment", 0);
                    return false;
                }
                s->seg = c.seg;
                /* no alignment given: the segment's */
                if (!align)
                    d->align = c.seg->align;
            }
            if (comdatsLast_)
                comdatsLast_->next = d;
            else
                comdats_ = d;
            comdatsLast_ = d;
            curComdat_ = d;
        } else if (s->kind == SYM_COMDAT) {
            curComdat_ = comdats_;
            while (curComdat_->sym != s)
                curComdat_ = curComdat_->next;
            comdatDup_ = true;
            dupSelect_ = (unsigned char)(attr >> 4);
            dupSize_ = dupSum_ = 0;
        }
    }
    dataSkipped_ = !curComdat_ || comdatDup_;
    if (!curComdat_)
        return true;
    unsigned long &total = comdatDup_ ? dupSize_ : curComdat_->size;
    unsigned long &sum = comdatDup_ ? dupSum_ : curComdat_->sum;
    if (off + size > total)
        total = off + size;
    if (total > 0x10000UL) {
        error(m, "error L2041: '%s' : communal variable over 64 KB",
              curComdat_->sym->name);
        return false;
    }
    for (unsigned i = 0; i < n; ++i)
        sum = sum * 31 + p[i];
    if (dataSkipped_)
        return true;
    return setData(none, off, p, n, iterated, r.is32());
}

/* Pass 1: the end of a COMDAT; a second definition must be allowed */
bool Linker::endComdat(Module *m)
{
    if (!comdatDup_)
        return true;
    comdatDup_ = false;
    const Comdat *d = curComdat_;
    int a = d->select, b = dupSelect_;
    if (!a || !b || ((a > 1 || b > 1) && d->size != dupSize_) ||
        ((a > 2 || b > 2) && d->sum != dupSum_)) {
        error(m, "error L2025: '%s' : symbol defined more than once",
              d->sym->name);
        /* go on: other errors may follow */
    }
    return true;
}

/*
 * Allocates the COMDATs kept: at the end of their segment, or in
 * COMDAT_SEG1 (class CODE) or FAR_DATA, each of 64 KB at most.
 */
bool Linker::placeComdats()
{
    Segment *far_[2];
    far_[0] = far_[1] = 0;
    for (Comdat *d = comdats_; d; d = d->next) {
        if (!d->module)
            continue;
        Symbol *s = d->sym;
        Segment *seg = s->seg;
        if (!seg) {
            Segment *&fs = far_[d->alloc - 1];
            if (!d->align)
                d->align = OMF_ALIGN_WORD;
            if (!fs || alignUp(fs->size, d->align) + d->size > 0x10000UL) {
                fs = d->alloc == 1
                         ? findSegment("COMDAT_SEG1", "CODE", OMF_COMB_PRIVATE)
                         : findSegment("FAR_DATA", "FAR_DATA",
                                       OMF_COMB_PRIVATE);
                fs->align = OMF_ALIGN_PARA;
            }
            seg = fs;
        }
        if (alignRank(d->align) > alignRank(seg->align))
            seg->align = d->align;
        s->kind = SYM_PUBLIC;
        s->seg = seg;
        s->off = alignUp(seg->size, d->align);
        seg->size = s->off + d->size;
        if (d->size)
            seg->initEnd = seg->size;
    }
    return errors_ == 0;
}

Segment *Linker::findSegment(const char *name, const char *cls, int combine)
{
    if (combine != OMF_COMB_PRIVATE)
        for (Segment *s = segs_; s; s = s->next)
            if (s->combine != OMF_COMB_PRIVATE && eqNoCase(s->name, name) &&
                eqNoCase(s->cls, cls))
                return s;
    Segment *s = (Segment *)alloc(sizeof(Segment));
    s->name = intern(name);
    s->cls = intern(cls);
    s->combine = (unsigned char)combine;
    s->align = OMF_ALIGN_BYTE;
    /* MS LINK: with /DOSSEG, 16 zero bytes start _TEXT */
    if (quick && eqNoCase(name, "_TEXT"))
        s->size = 16;
    unsigned i;
    for (i = 0; i < nclasses_; ++i)
        if (eqNoCase(classes_[i], cls))
            break;
    if (i == nclasses_ && nclasses_ < 64)
        classes_[nclasses_++] = s->cls;
    s->classOrder = i;
    if (segsLast_)
        segsLast_->next = s;
    else
        segs_ = s;
    segsLast_ = s;
    ++nsegs_;
    return s;
}

Group *Linker::findGroup(const char *name)
{
    Group *last = 0;
    for (Group *g = groups_; g; g = g->next) {
        if (eqNoCase(g->name, name))
            return g;
        last = g;
    }
    Group *g = (Group *)alloc(sizeof(Group));
    g->name = intern(name);
    if (last)
        last->next = g;
    else
        groups_ = g;
    return g;
}

/* ------------------------------------------------------------------ */
/* Files */

static bool exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f)
        fclose(f);
    return f != 0;
}

/* tries path, then (on a case-sensitive host) its name in upper case */
static bool tryPath(char *path)
{
    if (exists(path))
        return true;
#ifdef B16_HOST_UNIX
    char *base = path;
    for (char *p = path; *p; ++p)
        if (*p == '/')
            base = p + 1;
    for (char *p = base; *p; ++p)
        *p = upc(*p);
    return exists(path);
#else
    return false;
#endif
}

bool Linker::findFile(const char *name, const char *ext, char *out)
{
    char base[LINK_NAME_MAX];
    size_t n = strlen(name);
    if (n + 5 >= sizeof base)
        return false;
    strcpy(base, name);
    /* default extension: none after the last path separator's dot */
    const char *dot = 0;
    for (const char *p = base; *p; ++p) {
        if (*p == '.')
            dot = p;
        else if (*p == '/' || *p == '\\' || *p == ':')
            dot = 0;
    }
    if (!dot)
        strcat(base, ext);
    strcpy(out, base);
    if (tryPath(out))
        return true;
    /* the LIB environment variable: directories separated by ';' */
    bool hasDir = false;
    for (const char *p = base; *p; ++p)
        if (*p == '/' || *p == '\\' || *p == ':')
            hasDir = true;
    const char *env = getenv("LIB");
    while (env && *env && !hasDir) {
        const char *e = strchr(env, ';');
        size_t len = e ? (size_t)(e - env) : strlen(env);
        if (len && len + strlen(base) + 2 < LINK_NAME_MAX) {
            memcpy(out, env, len);
            out[len] = 0;
            if (out[len - 1] != '\\' && out[len - 1] != '/') {
                out[len] = B16_PATH_SEP;
                out[len + 1] = 0;
            }
            strcat(out, base);
            if (tryPath(out))
                return true;
        }
        env = e ? e + 1 : 0;
    }
    return false;
}

/* a file name as MS LINK shows it: with its default extension, in lower
   case ("A.obj") */
static const char *shownName(const char *name, const char *ext, char *buf)
{
    size_t n = strlen(name);
    if (n + 5 >= LINK_NAME_MAX)
        return name;
    strcpy(buf, name);
    const char *dot = 0;
    for (const char *p = buf; *p; ++p) {
        if (*p == '.')
            dot = p;
        else if (*p == '/' || *p == '\\' || *p == ':')
            dot = 0;
    }
    if (!dot)
        strcat(buf, ext);
    return buf;
}

Module *Linker::newModule(const char *path, long pos)
{
    Module *m = (Module *)alloc(sizeof(Module));
    m->path = path;
    m->pos = pos;
    m->dbgPos = m->dbgLen = 0;
    m->id = ++nmodules_;
    if (modulesLast_)
        modulesLast_->next = m;
    else
        modules_ = m;
    modulesLast_ = m;
    return m;
}

bool Linker::addObject(const char *name)
{
    char path[LINK_NAME_MAX];
    if (!findFile(name, ".OBJ", path)) {
        printf("LINK16 : fatal error L1093: %s : object not found\n",
               shownName(name, ".obj", path));
        ++errors_;
        return false;
    }
    const char *file = intern(path);
    const char *shown = intern(shownName(name, ".obj", path));
    FILE *f = fopen(file, "rb");
    if (f && getc(f) == OMF_LIBHDR) {
        /* a library: all its modules */
        OmfFileIn in(f);
        in.seek(0);
        OmfReader r(in);
        r.next();
        long page = (long)r.length() + 4;
        bool first = true;
        while (r.next() && r.type() != OMF_LIBEND) {
            if (first)
                newModule(file, r.position())->shown = shown;
            first = r.baseType() == OMF_MODEND;
            if (first) {
                long end = in.tell();
                in.seek((end + page - 1) / page * page);
            }
        }
    } else {
        newModule(file, 0)->shown = shown;
    }
    if (f)
        fclose(f);
    nobjects_ = nmodules_;
    return true;
}

bool Linker::addLibrary(const char *name, bool fromObject)
{
    char path[LINK_NAME_MAX];
    static char answer[LINK_NAME_MAX];
    (void)fromObject;
    while (!findFile(name, ".LIB", path)) {
        /* as MS LINK, asks for another path; without an answer, LINK16
           goes on (the externals it should have defined are reported) */
        printf("LINK16 : warning L4051: %s : cannot find library\n",
               shownName(name, ".lib", path));
        if (!askLibraries)
            return true;
        printf("Enter new file spec: ");
        if (!readLine(stdin, answer, sizeof answer))
            return true;
        char *p = answer;
        while (*p == ' ')
            ++p;
        char *e = p + strlen(p);
        while (e > p && e[-1] == ' ')
            *--e = 0;
        if (!*p)
            return true;
        name = p;
    }
    for (Library *l = libs_; l; l = l->next)
        if (eqNoCase(l->path, path))
            return true;
    FILE *f = fopen(path, "rb");
    unsigned char h[10];
    h[0] = 0;
    if (!f || fread(h, 1, 10, f) != 10 || h[0] != OMF_LIBHDR) {
        if (f)
            fclose(f);
        printf("LINK16 : fatal error L1104: %s : not valid library\n", path);
        if (h[0] == 'M' && h[1] == 'Z')
            printf("(a Quick Library is only for QBX.EXE: use its .LIB)\n");
        ++errors_;
        return false;
    }
    fclose(f);
    Library *l = (Library *)alloc(sizeof(Library));
    l->path = intern(path);
    l->pageSize = (unsigned)(h[1] | h[2] << 8) + 3;
    l->dictPos = (unsigned long)h[3] | (unsigned long)h[4] << 8 |
                 (unsigned long)h[5] << 16 | (unsigned long)h[6] << 24;
    l->dictBlocks = h[7] | h[8] << 8;
    l->index = libsLast_ ? libsLast_->index + 1 : 0;
    if (libsLast_)
        libsLast_->next = l;
    else
        libs_ = l;
    libsLast_ = l;
    return true;
}

/*
 * The dictionary of a library (as MS LIB and wlib write it): blocks of
 * 512 bytes, each with 37 buckets (word offsets / 2 of an entry: name,
 * then the page of its module). The name hashes give a starting block
 * and bucket, and the steps to the next ones; an empty bucket, or 37
 * tried, go on to the next block with the same bucket.
 */
static unsigned rol16(unsigned x, int n)
{
    unsigned long v = x & 0xFFFFUL;
    return (unsigned)(((v << n) | (v >> (16 - n))) & 0xFFFFUL);
}

static unsigned ror16(unsigned x, int n)
{
    unsigned long v = x & 0xFFFFUL;
    return (unsigned)(((v >> n) | (v << (16 - n))) & 0xFFFFUL);
}

void libHash(const char *name, unsigned len, unsigned nb, LibHash &h)
{
    const unsigned char *pb = (const unsigned char *)name - 1;
    const unsigned char *pe = (const unsigned char *)name + len - 1;
    unsigned blockX = len | 0x20, bucketD = len | 0x20;
    unsigned blockD = 0, bucketX = 0;
    unsigned n = len;
    for (;;) {
        unsigned cback = *pe-- | 0x20;
        bucketX = ror16(bucketX, 2) ^ cback;
        blockD = rol16(blockD, 2) ^ cback;
        if (--n == 0)
            break;
        unsigned cfront = *++pb | 0x20;
        blockX = rol16(blockX, 2) ^ cfront;
        bucketD = ror16(bucketD, 2) ^ cfront;
    }
    h.block = blockX % nb;
    h.blockStep = blockD % nb;
    h.bucket = bucketX % 37;
    h.bucketStep = bucketD % 37;
    if (!h.blockStep)
        h.blockStep = 1;
    if (!h.bucketStep)
        h.bucketStep = 1;
}

bool Linker::libraryLookup(Library *lib, const char *name, long &pos)
{
    unsigned len = (unsigned)strlen(name);
    if (!len || len > 255 || !lib->dictBlocks)
        return false;
    unsigned nb = lib->dictBlocks;
    LibHash hh;
    libHash(name, len, nb, hh);
    unsigned block = hh.block, bdelta = hh.blockStep;
    unsigned bucket = hh.bucket, udelta = hh.bucketStep;

    FILE *f = fopen(lib->path, "rb");
    if (!f)
        return false;
    unsigned char blk[512];
    bool found = false;
    for (unsigned tries = 0; tries < nb && !found; ++tries) {
        if (fseek(f, (long)(lib->dictPos + (unsigned long)block * 512),
                  SEEK_SET) != 0 || fread(blk, 1, 512, f) != 512)
            break;
        for (unsigned i = 0; i < 37; ++i) {
            unsigned e = blk[bucket] * 2u;
            if (!e)
                break;
            unsigned el = blk[e];
            if (el == len && e + 3 + el <= 512) {
                bool same = true;
                for (unsigned k = 0; k < len && same; ++k)
                    same = upc((char)blk[e + 1 + k]) == upc(name[k]);
                if (same) {
                    unsigned page = blk[e + 1 + el] | blk[e + 2 + el] << 8;
                    pos = (long)page * (long)lib->pageSize;
                    found = true;
                    break;
                }
            }
            bucket = (bucket + udelta) % 37;
        }
        block = (block + bdelta) % nb;
    }
    fclose(f);
    return found;
}

/*
 * Loads the library modules that define the symbols still undefined (and
 * referenced by a non-weak EXTDEF), library by library, until nothing
 * changes; the modules loaded may refer to more symbols.
 */
bool Linker::searchLibraries()
{
    bool changed = true;
    while (changed && !errors_) {
        changed = false;
        for (Library *lib = libs_; lib; lib = lib->next) {
            bool more = true;
            while (more) {
                more = false;
                for (Symbol *s = undefFirst_; s; s = s->nextUndef) {
                    long pos;
                    if (s->kind != SYM_UNDEF || !s->strong || s->module)
                        continue;
                    unsigned long bit = lib->index < 32 ? 1UL << lib->index
                                                        : 0;
                    if (s->triedLibs & bit)
                        continue;
                    if (!libraryLookup(lib, s->name, pos)) {
                        s->triedLibs |= bit;
                        continue;
                    }
                    bool loaded = false;
                    for (Module *m = modules_; m; m = m->next)
                        if (m->pos == pos && eqNoCase(m->path, lib->path))
                            loaded = true;
                    if (loaded)
                        continue;
                    Module *m = newModule(lib->path, pos);
                    if (!readModule(m, false))
                        return false;
                    more = changed = true;
                }
            }
        }
    }
    return errors_ == 0;
}

bool Linker::load()
{
    if (quick)
        dosseg = true;
    for (Module *m = modules_; m; m = m->next) {
        if (m->id > nobjects_)
            break;                      /* library modules follow */
        if (!readModule(m, false))
            return false;
    }
    if (quick) {
        /* the support module of QBXQLB.LIB */
        Symbol *s = lookup("__aulstart", 0, true);
        s->strong = 1;
        reference(s, modules_ ? modules_->id : 0);
    }
    if (!searchLibraries() || !placeCommunals() || !placeComdats())
        return false;
    /* weak externals left undefined take their default */
    for (Symbol *s = undefFirst_; s; s = s->nextUndef) {
        if (s->kind != SYM_UNDEF)
            continue;
        Symbol *d = s->weakDefault;
        int guard = 0;
        while (d && d->kind == SYM_UNDEF && d->weakDefault && guard++ < 16)
            d = d->weakDefault;
        if (d && d->kind != SYM_UNDEF) {
            s->kind = d->kind;
            s->seg = d->seg;
            s->group = d->group;
            s->off = d->off;
            s->frame = d->frame;
        }
    }
    /* the DOSSEG symbols are defined by the layout */
    for (Symbol *s = undefFirst_; s; s = s->nextUndef) {
        if (s->kind != SYM_UNDEF || !s->strong)
            continue;
        if (quick && sameName(s->name, "__aulstart"))
            continue;                   /* L2043, by quickLayout */
        if (dosseg && !s->module &&
            (sameName(s->name, "_edata") || sameName(s->name, "_end")))
            continue;
        Module *m = modules_;
        while (m && m->id != s->refModule)
            m = m->next;
        error(m, "error L2029: '%s' : unresolved external", s->name);
    }
    return errors_ == 0;
}

/* ------------------------------------------------------------------ */
/* Pass 1 and 2: reading a module */

static void copyName(OmfReader &r, char *out, int size)
{
    r.getName(out, size);
}

bool Linker::readModule(Module *m, bool pass2)
{
    FILE *f = fopen(m->path, "rb");
    if (!f) {
        error(m, "fatal error L1093: cannot open file", 0);
        return false;
    }
    OmfFileIn in(f);
    if (!in.seek(m->pos)) {
        fclose(f);
        error(m, "fatal error L1101: invalid object module", 0);
        return false;
    }
    OmfReader r(in);
    cur_ = m;
    nameUsed_ = 0;
    nlnames_ = 0;
    nsegdefs_ = 0;
    nlgroups_ = 0;
    nlexterns_ = 0;
    dataPending_ = false;
    dataSkipped_ = false;
    comdatRank_ = 0;
    curComdat_ = 0;
    comdatDup_ = false;
    if (!pass2) {
        m->firstContrib = ncontribs_;
        m->ncontrib = 0;
    }
    bool ok = true, ended = false;
    char name[256];

    while (ok && !ended && r.next()) {
        unsigned t = r.baseType();
        switch (t) {
        case OMF_THEADR:
        case OMF_LHEADR:
            copyName(r, name, sizeof name);
            if (!pass2)
                m->name = intern(name);
            break;
        case OMF_LNAMES:
        case OMF_LLNAMES:
            while (!r.atEnd() && !r.bad()) {
                int n = r.getName(name, sizeof name);
                if (nlnames_ >= MAX_LNAMES || nameUsed_ + n + 1 > NAMEBUF) {
                    error(m, "fatal error L1050: too many names", 0);
                    ok = false;
                    break;
                }
                char *p = nameBuf_ + nameUsed_;
                memcpy(p, name, (size_t)n + 1);
                nameUsed_ += n + 1;
                lnames_[nlnames_++] = p;
            }
            break;
        case OMF_SEGDEF: {
            unsigned acbp = r.getByte();
            int align = acbp >> 5, comb = (acbp >> 2) & 7;
            unsigned long at = 0;
            if (align == OMF_ALIGN_ABS) {
                at = (unsigned long)r.getWord() << 4;
                at += r.getByte();
            }
            unsigned long len = r.getOffset();
            if ((acbp & 2) && len == 0)
                len = r.is32() ? 0 : 0x10000UL;
            unsigned ni = r.getIndex(), ci = r.getIndex();
            r.getIndex();
            ++nsegdefs_;
            if (pass2)
                break;
            if (!ni || ni > nlnames_ || ci > nlnames_) {
                error(m, "fatal error L1101: invalid object module", 0);
                ok = false;
                break;
            }
            if (comb == 4 || comb == 7)
                comb = OMF_COMB_PUBLIC;
            bool debug = ci && (eqNoCase(lnames_[ci - 1], "DEBSYM") ||
                                eqNoCase(lnames_[ci - 1], "DEBTYP"));
            Segment *s = align == OMF_ALIGN_ABS || debug ? 0 :
                         findSegment(lnames_[ni - 1],
                                     ci ? lnames_[ci - 1] : "", comb);
            unsigned long off;
            if (s && alignRank(align) > alignRank(s->align))
                s->align = (unsigned char)align;
            if (!s) {
                off = debug ? DEBUG_SEG : at;   /* not in the program */
            } else if (comb == OMF_COMB_COMMON) {
                off = 0;
                if (len > s->size)
                    s->size = len;
            } else {
                off = alignUp(s->size, align);
                s->size = off + len;
            }
            if (ncontribs_ >= capContribs_) {
                unsigned cap = capContribs_ ? capContribs_ * 2 : 256;
                Contrib *c = (Contrib *)realloc(contribs_,
                                                cap * sizeof(Contrib));
                if (!c) {
                    error(0, "fatal error L1102: out of memory", 0);
                    ok = false;
                    break;
                }
                contribs_ = c;
                capContribs_ = cap;
            }
            contribs_[ncontribs_].seg = s;
            contribs_[ncontribs_].off = off;
            ++ncontribs_;
            ++m->ncontrib;
            break;
        }
        case OMF_GRPDEF: {
            unsigned gi = r.getIndex();
            if (!gi || gi > nlnames_) {
                error(m, "fatal error L1101: invalid object module", 0);
                ok = false;
                break;
            }
            Group *g = findGroup(lnames_[gi - 1]);
            if (nlgroups_ < MAX_LNAMES)
                lgroups_[nlgroups_++] = g;
            while (!r.atEnd() && !r.bad()) {
                unsigned type = r.getByte();
                unsigned si = r.getIndex();
                if (type != 0xFF || !si || si > nsegdefs_)
                    continue;
                Segment *s = contribs_[m->firstContrib + si - 1].seg;
                if (!pass2 && s && !s->group)
                    s->group = g;
            }
            break;
        }
        case OMF_EXTDEF:
        case OMF_LEXTDEF:
        case OMF_CEXTDEF:
            while (!r.atEnd() && !r.bad()) {
                const char *nm;
                if (t == OMF_CEXTDEF) {
                    unsigned li = r.getIndex();
                    nm = li && li <= nlnames_ ? lnames_[li - 1] : "";
                } else {
                    r.getName(name, sizeof name);
                    nm = name;
                }
                r.getIndex();               /* type */
                if (nlexterns_ >= MAX_LOCAL) {
                    error(m, "fatal error L1050: too many externals", 0);
                    ok = false;
                    break;
                }
                Symbol *s = lookup(nm, t == OMF_LEXTDEF ? m->id : 0, true);
                lweak_[nlexterns_] = 0;
                lexterns_[nlexterns_++] = s;
            }
            break;
        case OMF_PUBDEF:
        case OMF_LPUBDEF: {
            unsigned gi = r.getIndex(), si = r.getIndex();
            unsigned frame = 0;
            if (!si)
                frame = r.getWord();
            while (!r.atEnd() && !r.bad()) {
                r.getName(name, sizeof name);
                unsigned long off = r.getOffset();
                r.getIndex();
                if (pass2)
                    continue;
                Symbol *s = lookup(name, t == OMF_LPUBDEF ? m->id : 0, true);
                if (s->kind == SYM_COMDAT) {
                    /* the public replaces the COMDAT */
                    for (Comdat *d = comdats_; d; d = d->next)
                        if (d->sym == s)
                            d->module = 0;
                } else if (s->kind != SYM_UNDEF && s->kind != SYM_COMMUNAL) {
                    error(m, "error L2025: '%s' : symbol defined more than once",
                          name);
                    continue;
                }
                if (si) {
                    if (si > nsegdefs_) {
                        error(m, "fatal error L1101: invalid object module", 0);
                        ok = false;
                        break;
                    }
                    const Contrib &c = contribs_[m->firstContrib + si - 1];
                    if (!c.seg) {
                        s->kind = SYM_ABS;
                        s->frame = (unsigned)(c.off >> 4);
                        s->off = (c.off & 15) + off;
                        continue;
                    }
                    s->kind = SYM_PUBLIC;
                    s->seg = c.seg;
                    s->off = c.off + off;
                    s->group = gi && gi <= nlgroups_ ? lgroups_[gi - 1] : 0;
                } else {
                    s->kind = SYM_ABS;
                    s->frame = frame;
                    s->off = off;
                }
            }
            break;
        }
        case OMF_COMDEF:
        case OMF_LCOMDEF:
            while (!r.atEnd() && !r.bad()) {
                r.getName(name, sizeof name);
                r.getIndex();               /* type */
                unsigned kind = r.getByte();
                unsigned long size = r.getComLength();
                if (kind == 0x61)           /* far: count, element size */
                    size *= r.getComLength();
                else if (kind != 0x62) {
                    error(m, "fatal error L1101: invalid object module", 0);
                    ok = false;
                    break;
                }
                if (nlexterns_ >= MAX_LOCAL) {
                    error(m, "fatal error L1050: too many externals", 0);
                    ok = false;
                    break;
                }
                unsigned id = t == OMF_LCOMDEF ? m->id : 0;
                if (!pass2)
                    communal(name, id, kind == 0x61, size);
                /* it has an external index too */
                lweak_[nlexterns_] = 0;
                lexterns_[nlexterns_++] = lookup(name, id, true);
            }
            break;
        case OMF_COMENT: {
            r.getByte();
            unsigned cls = r.getByte();
            if (pass2) {
                if (cls == DBG_COMENT && debugInfo && !quick)
                    ok = debugRecords(r, m);
                break;
            }
            if (cls == OMF_CC_DEFLIB && !noDefaultLibs) {
                unsigned n = r.remaining();
                if (n >= sizeof name)
                    n = sizeof name - 1;
                memcpy(name, r.contents() + r.offset(), n);
                name[n] = 0;
                if (n)
                    addLibrary(name, true);
            } else if (cls == 0x9E) {
                dosseg = true;
            } else if (cls == 0xA8) {
                /* weak externals: (extern, default extern) pairs */
                while (!r.atEnd() && !r.bad()) {
                    unsigned w = r.getIndex(), d = r.getIndex();
                    if (w && w <= nlexterns_ && d && d <= nlexterns_) {
                        lweak_[w - 1] = 1;
                        lexterns_[w - 1]->weakDefault = lexterns_[d - 1];
                    }
                }
            }
            break;
        }
        case OMF_LEDATA:
        case OMF_LIDATA: {
            unsigned si = r.getIndex();
            unsigned long off = r.getOffset(), size;
            const unsigned char *p = r.contents() + r.offset();
            unsigned n = r.remaining();
            if (!si || si > nsegdefs_) {
                error(m, "fatal error L1101: invalid object module", 0);
                ok = false;
                break;
            }
            const Contrib &c = contribs_[m->firstContrib + si - 1];
            if (!c.seg && c.off == DEBUG_SEG) {
                ok = !pass2 || flushData();
                dataPending_ = false;
                dataSkipped_ = true;
                break;
            }
            if (!c.seg) {
                error(m, "error L2000: data in an absolute segment", 0);
                ok = false;
                break;
            }
            ok = pass2 ? flushData()
                       : dataSize(p, n, t == OMF_LIDATA, r.is32(), size);
            if (!ok)
                break;
            if (!pass2) {
                unsigned long end = c.off + off + size;
                if (end > c.seg->initEnd)
                    c.seg->initEnd = end;
            }
            ok = setData(c, off, p, n, t == OMF_LIDATA, r.is32());
            break;
        }
        case OMF_COMDAT:
            ok = comdat(r, m, pass2);
            break;
        case OMF_FIXUPP:
            while (!r.atEnd() && !r.bad()) {
                OmfFixup fx;
                unsigned at;
                bool thread;
                if (!r.getFixup(fx, at, thread))
                    break;
                if (thread || dataSkipped_)
                    continue;
                if (!dataPending_) {
                    error(m, "error L2000: fixup without LEDATA", 0);
                    ok = false;
                    break;
                }
                if (pass2) {
                    if (!addFixup(fx, at))
                        ok = false;
                } else if (fx.loc == OMF_LOC_BASE ||
                           fx.loc == OMF_LOC_POINTER) {
                    if (!dataIter_)
                        ++maxRelocs_;
                    for (unsigned i = 0; dataIter_ && i < dataLen_; )
                        maxRelocs_ += lidataCopies(data_, dataLen_, dataIs32_,
                                                   i, at, 0);
                }
            }
            break;
        case OMF_MODEND: {
            ended = true;
            unsigned type = r.getByte();
            if (pass2)
                break;
            if ((type & 0x40) && (type & 0x80) == 0x80) {
                /* start address: Fix Data, frame, target, displacement */
                unsigned fixdat = r.getByte();
                unsigned fm = (fixdat >> 4) & 7, tm = fixdat & 3;
                if (fm < OMF_M_FRAMENUM)
                    r.getIndex();
                else if (fm == OMF_M_FRAMENUM)
                    r.getWord();
                unsigned ti = tm < OMF_M_FRAMENUM ? r.getIndex() : r.getWord();
                unsigned long disp = (fixdat & 4) ? 0 : r.getOffset();
                if (hasStart_) {
                    error(m, "warning L4055: start address superseded", 0);
                    --errors_;
                }
                hasStart_ = true;
                startSym_ = 0;
                startGroup_ = 0;
                startContrib_.seg = 0;
                startDisp_ = disp;
                if (tm == OMF_M_SEGMENT && ti && ti <= nsegdefs_)
                    startContrib_ = contribs_[m->firstContrib + ti - 1];
                else if (tm == OMF_M_EXTERNAL && ti && ti <= nlexterns_)
                    startSym_ = lexterns_[ti - 1];
                else if (tm == OMF_M_GROUP && ti && ti <= nlgroups_)
                    startGroup_ = lgroups_[ti - 1];
                else
                    hasStart_ = false;
            }
            break;
        }
        case OMF_BAKPAT:
        case OMF_NBKPAT:
            if (pass2)
                ok = backpatch(r, m, t == OMF_NBKPAT);
            break;
        default:
            break;
        }
        if (r.bad()) {
            error(m, "fatal error L1101: invalid object module", 0);
            ok = false;
        }
    }
    if (ok && !ended) {
        error(m, "fatal error L1101: invalid object module", 0);
        ok = false;
    }
    if (ok && pass2)
        ok = flushData();
    if (ok && !pass2)
        ok = endComdat(m);
    if (ok && !pass2) {
        /* references: weak ones do not search libraries */
        for (unsigned i = 0; i < nlexterns_; ++i) {
            Symbol *s = lexterns_[i];
            if (!lweak_[i])
                s->strong = 1;
            reference(s, m->id);
        }
    }
    fclose(f);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Layout */

static Segment *appendOrder(Segment *last, Segment *s, Segment **first)
{
    s->ordered = 0;
    if (last)
        last->ordered = s;
    else
        *first = s;
    return s;
}

bool Linker::layout()
{
    /* the order: by class (order of first appearance), or DOSSEG */
    Segment *last = 0;
    Group *dgroup = 0;
    for (Group *g = groups_; g; g = g->next)
        if (eqNoCase(g->name, "DGROUP"))
            dgroup = g;
    if (dosseg) {
        /* 1. classes ending in CODE; 2. other segments outside DGROUP;
           3. DGROUP: BEGDATA, the others, BSS, STACK */
        for (int phase = 0; phase < 6; ++phase) {
            for (unsigned c = 0; c < nclasses_; ++c)
                for (Segment *s = segs_; s; s = s->next) {
                    if (s->classOrder != c)
                        continue;
                    bool code = endsWith(s->cls, "CODE");
                    bool dg = dgroup && s->group == dgroup;
                    bool take;
                    switch (phase) {
                    case 0: take = code && !dg; break;
                    case 1: take = !code && !dg; break;
                    case 2: take = dg && eqNoCase(s->cls, "BEGDATA"); break;
                    case 3: take = dg && !eqNoCase(s->cls, "BEGDATA") &&
                                   !eqNoCase(s->cls, "BSS") &&
                                   !eqNoCase(s->cls, "STACK");
                            break;
                    case 4: take = dg && eqNoCase(s->cls, "BSS"); break;
                    default: take = dg && eqNoCase(s->cls, "STACK"); break;
                    }
                    if (take)
                        last = appendOrder(last, s, &order_);
                }
        }
    } else {
        for (unsigned c = 0; c < nclasses_; ++c)
            for (Segment *s = segs_; s; s = s->next)
                if (s->classOrder == c)
                    last = appendOrder(last, s, &order_);
    }

    /* the stack */
    for (Segment *s = order_; s; s = s->ordered)
        if (s->combine == OMF_COMB_STACK && !stackSeg_)
            stackSeg_ = s;
    if (stackSize >= 0 && stackSeg_)
        stackSeg_->size = (unsigned long)stackSize;

    /* addresses */
    unsigned long addr = 0;
    for (Segment *s = order_; s; s = s->ordered) {
        addr = alignUp(addr, s->align);
        s->addr = addr;
        addr += s->size;
        if (s->initEnd && s->addr + s->initEnd > imageEnd_)
            imageEnd_ = s->addr + s->initEnd;
    }
    total_ = addr;
    if (total_ > 0xA0000UL) {
        error(0, "fatal error L1072: program too large", 0);
        return false;
    }

    /* groups: the frame of their lowest segment; 64 KB at most */
    for (Group *g = groups_; g; g = g->next) {
        unsigned long lo = 0, hi = 0;
        bool any = false;
        for (Segment *s = order_; s; s = s->ordered) {
            if (s->group != g)
                continue;
            if (!any || s->addr < lo)
                lo = s->addr;
            if (!any || s->addr + s->size > hi)
                hi = s->addr + s->size;
            any = true;
        }
        g->frame = lo >> 4;
        g->placed = any;
        if (any && hi - (g->frame << 4) > 0x10000UL)
            error(0, "fatal error L1070: %s : group larger than 64K", g->name);
    }

    /* _edata, _end (DOSSEG): the start of BSS and of STACK in DGROUP */
    if (dosseg && dgroup) {
        unsigned long edata = 0, end = 0;
        bool hasEdata = false, hasEnd = false;
        for (Segment *s = order_; s; s = s->ordered) {
            if (s->group != dgroup)
                continue;
            if (!hasEdata && (eqNoCase(s->cls, "BSS") ||
                              eqNoCase(s->cls, "STACK"))) {
                edata = s->addr;
                hasEdata = true;
            }
            if (!hasEnd && eqNoCase(s->cls, "STACK")) {
                end = s->addr;
                hasEnd = true;
            }
            if (!hasEdata)
                edata = s->addr + s->size;
            if (!hasEnd)
                end = s->addr + s->size;
        }
        const char *names[2] = { "_edata", "_end" };
        unsigned long vals[2] = { edata, end };
        for (int i = 0; i < 2; ++i) {
            Symbol *s = lookup(names[i], 0, false);
            if (s && s->kind == SYM_UNDEF) {
                s->kind = SYM_ABS;          /* group-relative, below */
                s->group = dgroup;
                s->seg = 0;
                s->frame = (unsigned)dgroup->frame;
                s->off = vals[i] - (dgroup->frame << 4);
                s->strong = 2;              /* relocatable: in DGROUP */
            }
        }
    }

    /* start address and stack */
    if (hasStart_) {
        unsigned long linear = 0, frame = 0;
        bool abs = false;
        if (startContrib_.seg) {
            linear = startContrib_.seg->addr + startContrib_.off + startDisp_;
            frame = segFrame(startContrib_.seg);
        } else if (startSym_) {
            if (!symAddr(startSym_, linear, frame, abs))
                return false;
            linear += startDisp_;
        } else if (startGroup_) {
            frame = startGroup_->frame;
            linear = (frame << 4) + startDisp_;
        }
        csip_ = (frame << 16) | ((linear - (frame << 4)) & 0xFFFF);
    } else if (!quick) {
        error(0, "warning L4038: program has no starting address", 0);
        --errors_;
    }
    if (stackSeg_) {
        unsigned long f = segFrame(stackSeg_);
        unsigned long sp = stackSeg_->addr + stackSeg_->size - (f << 4);
        if (sp > 0xFFFF) {
            f = (stackSeg_->addr + stackSeg_->size - 0xFFF0UL) >> 4;
            sp = stackSeg_->addr + stackSeg_->size - (f << 4);
        }
        sssp_ = (f << 16) | (sp & 0xFFFF);
    } else {
        error(0, "warning L4021: no stack segment", 0);
        --errors_;
    }
    return errors_ == 0 && (!quick || quickLayout());
}

/* linear address and frame of a defined symbol */
bool Linker::symAddr(const Symbol *s, unsigned long &linear,
                     unsigned long &frame, bool &absolute)
{
    absolute = false;
    switch (s->kind) {
    case SYM_PUBLIC:
        linear = s->seg->addr + s->off;
        frame = s->group ? s->group->frame : segFrame(s->seg);
        return true;
    case SYM_ABS:
        frame = s->frame;
        linear = ((unsigned long)s->frame << 4) + s->off;
        absolute = s->strong != 2;
        return true;
    default:
        error(0, "error L2029: '%s' : unresolved external", s->name);
        return false;
    }
}

} // namespace b16
