/*
 * DBG16 - the statements, files and procedures of a program, from its
 * debugging information (common/dbginfo.h). Kept in memory while the
 * program runs. Segments are relative to the start of the program.
 */
#ifndef B16_SRCMAP_H
#define B16_SRCMAP_H

#include "../common/dbginfo.h"

namespace b16 {

typedef unsigned short U16;
typedef unsigned char U8;

enum { BP_OPCODE = 0xCC };              /* INT 3 */

struct Stmt {
    U16 off, line;
    U8 col;                             /* 0: over 255 */
    U8 orig;                            /* the byte under INT 3, when the
                                           engine has written it there, else
                                           BP_OPCODE */
};

struct SrcFile {
    SrcFile *next;
    char name[1];
};

struct Module {
    Module *next;
    U16 seg, off, size;
    char name[1];
};

/* A few statements of one file and module, in the order of the code */
struct StmtRun {
    StmtRun *next;
    SrcFile *file;
    U16 seg, min, max;                  /* offsets */
    U16 count;
    Stmt s[1];
};

struct Proc {
    Proc *next;
    U16 seg, off, size;
    U8 kind, flags;                     /* DPK_, DPF_ */
    char name[1];                       /* CLASS.NAME for a method */
};

/* A statement; run 0: none */
struct Place {
    StmtRun *run;
    unsigned i;

    Place() : run(0), i(0) {}
    Stmt &stmt() const { return run->s[i]; }
};

class SrcMap {
public:
    SrcMap() : files_(0), mods_(0), runs_(0), procs_(0) {}
    ~SrcMap() { clear(); }

    /* False: out of memory */
    bool load(DbgFile &f);
    void clear();

    StmtRun *runs() const { return runs_; }
    const SrcFile *files() const { return files_; }
    const Proc *procs() const { return procs_; }

    /* The statement that starts at an address */
    bool exact(U16 seg, U16 off, Place &p) const;
    /* The one whose code holds it; after: off is a return address */
    bool at(U16 seg, U16 off, bool after, Place &p) const;
    /* The first one of a line from column col, or of the next line that
       has one */
    bool line(const SrcFile *f, unsigned line, unsigned col, Place &p) const;
    /* True if another statement of its line is to its left */
    bool notFirst(const Place &p) const;
    /* The first one of a procedure; the last one, its END */
    bool first(const Proc *q, Place &p) const;
    bool last(const Proc *q, Place &p) const;

    /* By name, without its directory and possibly its extension */
    const SrcFile *file(const char *name) const;
    /* With or without its class, a type suffix and GET, LET, SET */
    const Proc *proc(const char *name) const;
    const Proc *procAt(U16 seg, U16 off) const;
    const Module *moduleAt(U16 seg, U16 off) const;
    /* Its number in the debugging information */
    unsigned number(const Module *m) const;

private:
    SrcMap(const SrcMap &);
    SrcMap &operator=(const SrcMap &);
    bool load(DbgFile &f, DbgRecord &r, SrcFile **byNumber);
    SrcFile *addFile(const char *name);

    SrcFile *files_;
    Module *mods_;
    StmtRun *runs_;
    Proc *procs_;
};

/* The name without its directory */
const char *baseName(const char *path);

} // namespace b16

#endif
