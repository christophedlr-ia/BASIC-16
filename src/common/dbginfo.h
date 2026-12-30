/*
 * BASIC-16 - debugging information (see the wiki page "File Formats").
 *
 * BC16 /ZI writes it in the object as COMENT records of class DBG_COMENT,
 * which every linker ignores; LINK16 /CO copies it after the image of the
 * .EXE, where DOS does not load it, with the addresses of the program.
 *
 * It is a list of records: length of the contents (a byte), tag (a byte),
 * contents. When bit 7 of the tag is set, the contents start with an
 * address of two words: segment index and offset in the object, segment
 * (relative to the start of the program) and offset in the .EXE. Data are
 * addressed from DGROUP. Numbers are little-endian; a name takes the rest
 * of the record. A type is a byte (TypeBase, bc16/types.h) and a word:
 * length of a STRING * n, number of a TYPE or CLASS of the module.
 */
#ifndef B16_DBGINFO_H
#define B16_DBGINFO_H

#include <stdio.h>

namespace b16 {

enum { DBG_COMENT = 0xDB, DBG_VERSION = 1, DBG_ADDR = 0x80 };

enum DbgTag {
    /* start of the code segment; version (byte), DMF_ (word), name */
    DBG_MODULE = 0x81,
    /* size of the code (word) */
    DBG_END = 0x02,
    /* number (byte), name as in the source or on the command line */
    DBG_FILE = 0x03,
    /* start of the code segment; file number (byte); for each statement:
       offset (word), line (word), column (byte, 0 if over 255) */
    DBG_LINES = 0x84,
    /* TYPE: number (word), size (word), name; its elements follow */
    DBG_TYPE = 0x05,
    /* type, offset (word), name */
    DBG_ELEM = 0x06,
    /* CLASS: number (word), number of its base or 0 (word), size of an
       object (word), name; its own fields follow */
    DBG_CLASS = 0x07,
    /* type, offset (word), dimensions (byte, 0: not an array; else a
       descriptor is there), name */
    DBG_FIELD = 0x08,
    /* where the objects of a class point to; number (word) */
    DBG_CLASSAT = 0x89,
    /* type, name, 0, value: 8 bytes (integer, scaled by 10000 for a
       CURRENCY; or a double), or the text */
    DBG_CONST = 0x0A,
    /* type, DVF_ (byte), DST_ (byte), offset from BP (word), name */
    DBG_VAR = 0x0B,
    DBG_VARAT = 0x8B,               /* the same after its address */
    /* type, DVF_, DST_, offset from BP (word), dimensions (byte), name */
    DBG_ARRAY = 0x0C,
    DBG_ARRAYAT = 0x8C,             /* address of the descriptor first */
    /* address of the first element; type, DVF_, dimensions, for each one
       in the order of storage: lower bound, count (words); name */
    DBG_STATICARRAY = 0x8D,
    /* in a procedure: a module variable that SHARED makes visible: type,
       array (byte, 0 or 1), name */
    DBG_SHARED = 0x0E,
    /* address; size (word), DPK_ (byte), DPF_ (byte), type of the result,
       name; its variables follow, up to DBG_ENDPROC */
    DBG_PROC = 0x8F,
    DBG_ENDPROC = 0x10
};

/* Switches of the module */
enum {
    DMF_E = 1, DMF_X = 2, DMF_D = 4, DMF_ROWMAJOR = 8, DMF_HUGE = 16,
    DMF_FARSTR = 32, DMF_MBF = 64
};
/* Variables */
enum {
    DVF_AS = 1,                     /* no type suffix */
    DVF_SHARED = 2,                 /* visible in procedures */
    DVF_STATIC = 4,
    DVF_PARAM = 8,
    DVF_RESULT = 16,                /* of the FUNCTION */
    DVF_BYVAL = 32                  /* parameter: a copy */
};
enum DbgStorage {
    DST_NONE,                       /* never used: it has no place */
    DST_STATIC,                     /* at the address */
    DST_FRAME,                      /* at BP + offset */
    DST_POINTER                     /* its near address is there */
};
enum DbgProcKind { DPK_SUB, DPK_FUNCTION, DPK_DEFFN };
enum { DPF_STATIC = 1, DPF_METHOD = 2 };

/*
 * End of the .EXE: the records of each module, the publics (segment and
 * offset, words; length of the name, a byte; name), the directory (for
 * each module: position in the file and length, dwords), then DBG_TRAILER
 * bytes: position of the directory, position of the publics (dwords),
 * number of modules, number of publics, segment of DGROUP, version
 * (words), size of all this (dword), "B16D".
 */
enum { DBG_TRAILER = 24 };

struct DbgRecord {
    unsigned char tag;
    unsigned char len;
    unsigned char data[256];        /* and a 0 */
    unsigned pos;                   /* cursor */

    unsigned byte();
    unsigned word();
    int sword() { return (short)word(); }
    const char *rest() const { return (const char *)data + pos; }
};

class DbgFile {
public:
    /* f stays open, and is not closed here. False: no information. */
    bool open(FILE *f);
    unsigned modules() const { return modules_; }
    unsigned publics() const { return publics_; }
    unsigned dgroup() const { return dgroup_; }
    unsigned long size() const { return size_; }

    /* The records of module i (from 0), then next() until false */
    bool module(unsigned i);
    bool next(DbgRecord &r);
    /* Where next() reads, to come back there; the module stays the same */
    unsigned long mark() const { return at_; }
    void back(unsigned long mark) { at_ = mark; }
    /* The publics: rewindPublics(), then nextPublic() */
    bool rewindPublics();
    bool nextPublic(unsigned &seg, unsigned &off, char *name, int size);

private:
    FILE *f_;
    unsigned modules_, publics_, dgroup_, left_;
    unsigned long dir_, pub_, size_, at_, end_;
};

} // namespace b16

#endif
