/*
 * BASIC-16 - symbol table.
 *
 * Symbols live for the whole module (module-level names, procedures,
 * TYPEs, labels) or for one procedure (its local names, freed at END SUB /
 * END FUNCTION / END DEF). They are allocated one by one on the heap, with
 * the exact size of their name: in the DOS large model that is the far
 * heap, outside DGROUP.
 *
 * Names are stored in upper case, without type suffix. Variables of the
 * same name and different types are different symbols (A%, A!, A$), and
 * so are a scalar and an array of the same name.
 */
#ifndef B16_SYMTAB_H
#define B16_SYMTAB_H

#include "types.h"

namespace b16 {

enum SymKind {
    SK_VAR,         /* scalar variable */
    SK_ARRAY,
    SK_CONST,
    SK_SUB,
    SK_FUNCTION,
    SK_DEFFN,
    SK_RECORD,      /* TYPE ... END TYPE */
    SK_ELEMENT,     /* element of a record (not in the hash tables), field
                       of a class (an SK_ARRAY if it is an array) */
    SK_CLASS        /* CLASS; its methods are the procedures CLASS@NAME,
                       CLASS@GET@NAME, CLASS@SET@NAME */
};

enum {
    SYF_AS = 1,         /* declared with AS type: the name has no suffix */
    SYF_SHARED = 2,     /* module variable visible in procedures */
    SYF_STATIC = 4,     /* STATIC local */
    SYF_PARAM = 8,
    SYF_ALIAS = 16,     /* SHARED in a procedure: see target */
    SYF_IMPLICIT = 32,  /* array used without DIM (bounds 0 TO 10) */
    SYF_DYNAMIC = 64,   /* $DYNAMIC array, or REDIM */
    SYF_DEFINED = 128,  /* procedure: body seen */
    SYF_PARAMS = 256,   /* procedure: parameter list known */
    SYF_CDECL = 512,
    SYF_COMMON = 1024,
    SYF_ALLOC = 2048,   /* code generation: addr is set */
    SYF_LOCAL = 4096,   /* local variable of a SUB or FUNCTION */
    SYF_PRIVATE = 8192,
    SYF_FIELD = 16384,  /* field of a class: number = its offset; params =
                           the constant bounds of an array (Bounds) or 0 */
    SYF_PROTECTED = SYF_SHARED,             /* members of a class */
    SYF_METHOD = 32768U
    /* A class (SK_CLASS): target = its base class, seg = number of virtual
       methods, dims = CF_ bits. A method: number = its place among them,
       from 1, or 0; dims = 1 if it is MUSTOVERRIDE. */
};

/* Parameter of a procedure: DF_ARRAY, DF_BYVAL, DF_SEG flags (ast.h). */
struct Param {
    TypeRef type;
    unsigned char flags;
    unsigned char dims;
};

/* Bounds of an array field, one per dimension */
struct Bounds {
    int lo;
    int hi;
};

struct Symbol {
    Symbol *next;           /* hash chain, or element list */
    unsigned char kind;
    unsigned char dims;     /* arrays: number of dimensions */
    unsigned short flags;
    TypeRef type;           /* variable, constant, function result */
    unsigned short count;   /* procedures: params; records: elements */
    unsigned short number;  /* records: record number; elements: offset;
                               parameters: position, from 0 */
    unsigned size;          /* records: size in bytes */
    Param *params;          /* procedures */
    Symbol *target;         /* SYF_ALIAS: the module variable */
    Symbol *elems;          /* records: first element */
    Value *value;           /* constants (strings: copied) */
    unsigned addr;          /* code generation: offset in BC_DATA, or
                               BP offset of a local (as unsigned) */
    unsigned short seg;     /* code generation: OMF segment of addr when
                               not BC_DATA (COMMON), else 0 */
    char name[1];           /* upper case, NUL-terminated */
};

class SymTable {
public:
    enum { BUCKETS = 128 };

    SymTable();
    ~SymTable();
    void clear();

    /* A new symbol, added to the table (0 if out of memory). */
    Symbol *add(const char *name, SymKind kind);
    /* First symbol of that name and kind, then the following ones. */
    Symbol *find(const char *name, SymKind kind) const;
    static Symbol *findNext(Symbol *s);

    /* Every symbol, in no particular order (tests, dumps). */
    Symbol *bucket(int i) const { return buckets_[i]; }

    /* A symbol outside any table (record elements). */
    static Symbol *create(const char *name, SymKind kind);
    static void destroy(Symbol *s);

private:
    SymTable(const SymTable &);
    SymTable &operator=(const SymTable &);

    Symbol *buckets_[BUCKETS];
};

/* Case-insensitive hash and comparison of names (upper-cased copies). */
unsigned hashName(const char *name);
bool equalNames(const char *a, const char *b);
/* Upper-case copy of text[0..len) into out (size bytes). */
void upperName(char *out, int size, const char *text, int len);

} // namespace b16

#endif
