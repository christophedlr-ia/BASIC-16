/*
 * LINK16 - BASIC-16 linker: OMF objects and libraries to an MZ .EXE.
 *
 * Two passes, so that the program is never held in memory (the linker
 * runs under DOS):
 *
 *   1. the objects, then the library modules that define what is still
 *      undefined, are read: segments (combined by name and class),
 *      groups, public and external symbols, the extent of initialized
 *      data and the number of fixups that may need a relocation;
 *   2. the segments are laid out (DOSSEG order when asked) and each module
 *      is read again: its data, with its fixups applied, is written to its
 *      place in the .EXE, and the relocations to the header.
 *
 * See the wiki page "Linker".
 */
#ifndef B16_LINK_H
#define B16_LINK_H

#include <stdio.h>

#include "../common/omf.h"

namespace b16 {

enum { LINK_NAME_MAX = 128, HASH_SIZE = 1024 };

/* Library dictionary hashes of a name (MS LIB / wlib): starting block and
   its step (modulo nblocks), starting bucket and its step (modulo 37) */
struct LibHash {
    unsigned block, blockStep, bucket, bucketStep;
};
void libHash(const char *name, unsigned len, unsigned nblocks, LibHash &h);

/* Size of the LIDATA block at p[i] (advances i); false if malformed */
bool lidataBlockSize(const unsigned char *p, unsigned len, bool is32,
                     unsigned &i, unsigned long &size, int depth);

/* Number of times the byte at p[at] appears in the expanded LIDATA block
   at p[i] (advances i) */
unsigned long lidataCopies(const unsigned char *p, unsigned len, bool is32,
                           unsigned &i, unsigned at, int depth);

struct Group;

/* A class that ends in CODE */
bool isCodeClass(const char *cls);

struct Segment {
    Segment *next;              /* in order of first appearance */
    const char *name;
    const char *cls;
    unsigned char align;        /* OMF_ALIGN_... (the strictest one) */
    unsigned char combine;      /* OMF_COMB_... */
    Group *group;
    unsigned long size;
    unsigned long addr;         /* in the image */
    unsigned long initEnd;      /* end of the initialized bytes */
    unsigned classOrder;        /* order of first appearance of its class */
    Segment *ordered;           /* next in the final order */
};

struct Group {
    Group *next;
    const char *name;
    unsigned long frame;        /* paragraph of its lowest segment */
    bool placed;
};

/* A module's part of a segment; an absolute segment (SEGMENT AT) has no
   seg, and its linear address in off; CodeView's segments (classes DEBSYM,
   DEBTYP) are not linked: DEBUG_SEG in off */
static const unsigned long DEBUG_SEG = 0xFFFFFFFFUL;
struct Contrib {
    Segment *seg;
    unsigned long off;
};

enum SymKind {
    SYM_UNDEF,
    SYM_PUBLIC,                 /* seg + off, group or 0 */
    SYM_ABS,                    /* frame:off */
    SYM_COMMUNAL,               /* COMDEF: off = size, until placeCommunals */
    SYM_COMDAT                  /* until placeComdats */
};

struct Symbol {
    Symbol *next;               /* hash chain */
    Symbol *nextUndef;          /* list of references, in order */
    const char *name;
    unsigned module;            /* 0, or the module of a local symbol */
    unsigned char kind;
    unsigned char strong;       /* referenced by a (non-weak) EXTDEF */
    unsigned char farData;      /* SYM_COMMUNAL: outside DGROUP */
    Segment *seg;
    Group *group;
    unsigned long off;
    unsigned frame;             /* SYM_ABS */
    Symbol *weakDefault;        /* COMENT A8h: used when left undefined */
    unsigned refModule;         /* first module that referred to it */
    unsigned long triedLibs;    /* libraries (bit = index) without it */
};

/* A COMDAT (communal code or data: inline functions, templates...): the
   first definition is kept, by module and rank in it */
struct Comdat {
    Comdat *next;
    Symbol *sym;
    unsigned module;            /* 0: replaced by a public */
    unsigned rank;
    unsigned char select;       /* 0 one only, 1 any, 2 same size, 3 same */
    unsigned char alloc;        /* 0 seg, 1 far code, 2 far data */
    unsigned char align;
    unsigned long size;
    unsigned long sum;          /* of its bytes, to compare */
};

struct Module {
    Module *next;
    const char *path;           /* object or library file */
    const char *shown;          /* in messages: "A.obj", "X.LIB" */
    long pos;                   /* of the module in it */
    const char *name;           /* THEADR */
    unsigned id;                /* 1, 2... */
    unsigned firstContrib;
    unsigned ncontrib;
    unsigned long dbgPos;       /* debugging information in the .EXE */
    unsigned long dbgLen;
};

/* An OMF library: page size and dictionary (MS LIB / wlib format) */
struct Library {
    Library *next;
    const char *path;
    unsigned pageSize;
    unsigned long dictPos;
    unsigned dictBlocks;
    unsigned index;             /* 0, 1... */
};

class Linker {
public:
    Linker();
    ~Linker();

    /* options */
    bool ignoreCase;            /* default, as MS LINK; /NOI clears it */
    bool noDefaultLibs;         /* /NOD */
    bool dosseg;                /* /DOSSEG (also a COMENT 9Eh) */
    bool quick;                 /* /QU: a Quick Library, for QBX.EXE */
    bool debugInfo;             /* /CO: copy BC16's debugging information */
    long stackSize;             /* /STACK:n, -1 if not given */
    bool askLibraries;          /* ask for a library not found (not /BATCH) */

    bool addObject(const char *path);
    bool addLibrary(const char *path, bool fromObject);
    /* pass 1 for the objects given, then the libraries */
    bool load();
    bool layout();
    bool writeExe(const char *path);
    bool writeMap(const char *path);

    int errors() const { return errors_; }

private:
    Linker(const Linker &);
    Linker &operator=(const Linker &);

    /* memory */
    void *alloc(unsigned n);
    const char *intern(const char *s);

    /* symbols */
    unsigned hash(const char *s) const;
    bool sameName(const char *a, const char *b) const;
    Symbol *lookup(const char *name, unsigned module, bool create);
    void reference(Symbol *s, unsigned module);

    Segment *findSegment(const char *name, const char *cls, int combine);
    Group *findGroup(const char *name);

    /* modules */
    Module *newModule(const char *path, long pos);
    bool readModule(Module *m, bool pass2);
    bool libraryLookup(Library *lib, const char *name, long &pos);
    bool searchLibraries();
    void communal(const char *name, unsigned module, bool isFar,
                  unsigned long size);
    bool placeCommunals();
    bool placeComdats();
    bool comdat(OmfReader &r, Module *m, bool pass2);
    bool endComdat(Module *m);
    bool setData(const Contrib &c, unsigned long off, const unsigned char *p,
                 unsigned n, bool iterated, bool is32);
    bool backpatch(OmfReader &r, Module *m, bool named);
    bool dataSize(const unsigned char *p, unsigned n, bool iterated,
                  bool is32, unsigned long &size);
    bool findFile(const char *name, const char *ext, char *out);

    /* Quick Libraries (quick.cpp) */
    bool quickLayout();
    bool quickSymbols();
    bool quickPack(const char *path);
    bool quickReloc(unsigned long at);
    bool quickEntry(unsigned long &at, unsigned long &name, int type,
                    const char *text, unsigned long seg, unsigned long off);
    const Group *dgroup() const;

    /* pass 2 */
    bool flushData();
    bool addFixup(const OmfFixup &f, unsigned at);
    bool applyFixup(const OmfFixup &f, unsigned char *p, unsigned room,
                    unsigned long loc);
    bool debugRecords(OmfReader &r, Module *m);
    bool debugEnd();
    bool append(const unsigned char *p, unsigned n);
    bool target(const OmfFixup &f, unsigned long &linear,
                unsigned long &frame, bool &absolute);
    unsigned long segFrame(const Segment *s) const { return s->addr >> 4; }
    bool symAddr(const Symbol *s, unsigned long &linear,
                 unsigned long &frame, bool &absolute);
    bool writeAt(unsigned long imageOff, const unsigned char *p, unsigned n);
    /* one LIDATA block of p[0..len) at p[i]: written at 'at'; both
       advance */
    bool lidata(const unsigned char *p, unsigned len, bool is32,
                unsigned &i, unsigned long &at, int depth);

    void error(const Module *m, const char *fmt, const char *arg = 0);

    int errors_;
    /* pool */
    char *pools_;
    char *pool_;
    unsigned poolLeft_;

    Symbol **table_;
    Symbol *undefFirst_, *undefLast_;
    Segment *segs_, *segsLast_;
    unsigned nsegs_;
    unsigned nclasses_;
    const char *classes_[64];
    Group *groups_;
    Module *modules_, *modulesLast_;
    unsigned nmodules_, nobjects_;
    Library *libs_, *libsLast_;
    Contrib *contribs_;
    unsigned ncontribs_, capContribs_;
    unsigned long maxRelocs_;
    unsigned long *relocs_;     /* pass 2: seg << 16 | off */

    /* per-module state (pass 1 and 2) */
    Module *cur_;
    enum { MAX_LNAMES = 512, MAX_LOCAL = 1024, NAMEBUF = 8192 };
    char *nameBuf_;
    unsigned nameUsed_;
    const char **lnames_;
    unsigned nlnames_;
    unsigned nsegdefs_;
    Group **lgroups_;
    unsigned nlgroups_;
    Symbol **lexterns_;
    unsigned char *lweak_;
    unsigned nlexterns_;

    /* start address (MODEND of the main module) */
    bool hasStart_;
    Contrib startContrib_;
    Symbol *startSym_;
    unsigned long startDisp_;
    Group *startGroup_;

    /* layout results */
    Segment *order_;
    Segment *stackSeg_;
    unsigned long imageEnd_;    /* end of initialized data */
    unsigned long total_;       /* end of all segments */
    unsigned long csip_, sssp_;

    /* pass 2 */
    FILE *out_;
    unsigned long headerSize_;
    unsigned long nrelocs_, relocRoom_;
    unsigned long dbgEnd_;      /* where the next debugging record goes */
    unsigned long quickAddr_, quickSize_;   /* SYMBOL, its tables */
    unsigned long quickCode_, quickData_, quickSegs_, quickNames_;
    enum { MAX_DATA = 8192 };
    unsigned char *data_;       /* the last LEDATA, LIDATA or COMDAT */
    unsigned dataLen_;
    bool dataIter_, dataIs32_;  /* it is iterated: LIDATA blocks */
    struct IterFix {
        unsigned at;
        OmfFixup fix;
    };
    IterFix *iterFix_;          /* its fixups, applied to each copy */
    unsigned niterFix_, capIterFix_;
    Contrib dataContrib_;
    unsigned long dataOff_;
    bool dataPending_;
    bool dataSkipped_;          /* a COMDAT not kept: no fixups */

    /* COMDATs */
    Comdat *comdats_, *comdatsLast_;
    unsigned comdatRank_;       /* in the module */
    Comdat *curComdat_;         /* pass 1: the last one; pass 2: if kept */
    bool comdatDup_;            /* pass 1: already defined, being compared */
    unsigned char dupSelect_;
    unsigned long dupSize_, dupSum_;
};

} // namespace b16

#endif
