/*
 * BASIC-16 - code generation.
 *
 * Writes one OMF object module, laid out as BC 7.1 does it so that it
 * links with the QBX runtime (BCL71ENR.LIB) and with QBX objects:
 *
 *   NAME_CODE  (class BC_CODE)  a 30h-byte module header, then the code
 *                               of the module level
 *   DGROUP     BR_DATA, BR_SKYS, COMMON (class BLANK), BC_DATA (the
 *              variables, after 6 reserved bytes), NMALLOC, ENMALLOC
 *              (BC_VARS), BC_FT, BC_CN (string constants), BC_DS (DATA),
 *              BC_SAB, BC_SA (a far pointer to the module header: the
 *              runtime finds and starts the modules through it)
 *
 * Code is generated statement by statement right after the semantic
 * analysis (see StmtSink), into a CodeBuf: nothing of the program is kept
 * in memory but the symbols, the labels and the open blocks.
 *
 * Calls into the runtime follow the BASIC convention of BC: arguments
 * pushed left to right, removed by the callee (RETF n); a string is passed
 * as the near address of its 4-byte descriptor (length, offset); string
 * functions return the address of a temporary descriptor in AX, which the
 * runtime frees when it is consumed. Integers are returned in AX, longs in
 * DX:AX.
 *
 * Not supported yet (reported as such): floating point and currency
 * arithmetic, arrays, procedures, DEF FN, files, INPUT, DATA/READ,
 * fixed-length strings.
 */
#ifndef B16_CODEGEN_H
#define B16_CODEGEN_H

#include "../common/omf.h"
#include "diag.h"
#include "sema.h"
#include "x86.h"

namespace b16 {

class CodeGen : public StmtSink {
public:
    CodeGen(Diag &diag, Sema &sema, OmfOut &out);
    ~CodeGen();

    /* Module start: source is the source file name (the module name is
       its base name). */
    void begin(const char *source);
    /* One analyzed statement (from Sema) */
    virtual void statement(Stmt *s);
    /* Module end. Returns false if no valid object was written. */
    bool finish();

private:
    enum {
        /* Segments, in the order of their SEGDEF records */
        SEG_CODE = 1, SEG_BR_DATA, SEG_BR_SKYS, SEG_COMMON, SEG_DATA,
        SEG_NMALLOC, SEG_ENMALLOC, SEG_FT, SEG_CN, SEG_DS, SEG_SAB, SEG_SA,
        GRP_DGROUP = 1,
        HEADER_SIZE = 0x30,
        DATA_RESERVED = 6,
        MAX_BLOCKS = 64,
        LABEL_BUCKETS = 64
    };

    /* Kinds of values the generator handles */
    enum { K_INT, K_LONG, K_STR, K_BAD };

    /* An operand of a two-operand instruction */
    struct Opnd {
        enum { IMM, MEM, REG };
        unsigned char kind;
        unsigned char reg;      /* REG: low word; high word in BX */
        long imm;
        Mem mem;
    };

    enum BlockKind { B_IF, B_FOR, B_DO, B_WHILE, B_SELECT };

    struct Block {
        unsigned char kind;
        unsigned char vk;       /* FOR, SELECT: K_INT, K_LONG, K_STR */
        bool limImm;            /* FOR: the limit is a constant */
        bool stepImm;
        bool caseSeen;          /* SELECT: a CASE was generated */
        unsigned top;           /* FOR, DO, WHILE: start of the body */
        unsigned test;          /* FOR: the test, at NEXT */
        unsigned next;          /* IF: next branch; SELECT: next CASE */
        unsigned exit;          /* end of the block (0 = not needed yet) */
        Mem var;                /* FOR: the variable; SELECT: the value */
        long lim;               /* FOR: constant limit, or 0 */
        long step;
        Mem limMem;
        Mem stepMem;
    };

    struct BasicLabel {
        BasicLabel *next;
        unsigned id;
        char name[1];
    };

    struct Extern {
        Extern *next;
        unsigned index;
        char name[1];
    };

    CodeGen(const CodeGen &);
    CodeGen &operator=(const CodeGen &);

    bool active() const;
    void unsupported(int line, int col, const char *what);
    void unsupported(const Expr *e, const char *what);
    void internal(int line, int col);

    /* Module layout */
    void moduleHeader(const char *name);
    unsigned ext(const char *name);
    void callRt(const char *name) { code_->callFar(ext(name)); }
    unsigned strConst(const char *text, unsigned len);
    unsigned emptyStr();
    Mem dataMem(unsigned addr) const;
    unsigned temp(unsigned size);
    bool varMem(const Expr *e, Mem &m);
    unsigned basicLabel(const char *name);

    /* Statements */
    void statements(Stmt *s);
    void let(Stmt *s);
    void store(const Expr *target, int k, const Mem &m, Expr *value);
    void print(Stmt *s);
    void printItem(Expr *e, int sep);
    void ifStmt(Stmt *s);
    void elseIf(Stmt *s, bool isElse);
    void endIf(Stmt *s);
    void forStmt(Stmt *s);
    void nextStmt(Stmt *s);
    void closeFor(const Block &b);
    void doStmt(Stmt *s);
    void loopStmt(Stmt *s);
    void whileStmt(Stmt *s);
    void wendStmt(Stmt *s);
    void selectStmt(Stmt *s);
    void caseStmt(Stmt *s);
    void endSelect(Stmt *s);
    void caseTest(const Block &b, Expr *item, unsigned body);
    void compareSel(const Block &b, Expr *x, int &kind);
    void onGoto(Stmt *s);
    void exitStmt(Stmt *s);
    void endStmt(Stmt *s);
    void generic(Stmt *s);
    void swapStmt(Stmt *s);
    void argsCall(Stmt *s, const char *routine);
    Block *push(int kind, int line, int col);
    Block *top(int kind, int line, int col);

    /* Expressions: the value of e, of kind want, in AX (K_INT, and the
       address of a string descriptor) or DX:AX (K_LONG). */
    void value(Expr *e, int want);
    void gen(Expr *e, int k);
    void binary(Expr *e, int k);
    void intBinary(Expr *e);
    void longBinary(Expr *e);
    int compare(Expr *e);
    void builtin(Expr *e, int k);
    void cond(Expr *e, bool jumpIf, unsigned label);
    void setBool(int cc);
    bool simple(Expr *e, int k, Opnd &o);
    void alu(int op, const Opnd &o, bool high);
    int kindOf(TypeRef t) const;
    bool intConst(Expr *e, long &n);
    void loadImm(long n, int k);

    Diag &diag_;
    Sema &sema_;
    OmfWriter *w_;
    CodeBuf *code_;
    bool ok_;
    unsigned dataSize_;
    unsigned cnSize_;
    long empty_;                /* offset of "" in BC_CN, or -1 */
    Extern *externs_;
    unsigned nexterns_;
    BasicLabel *labels_[LABEL_BUCKETS];
    Block blocks_[MAX_BLOCKS];
    int nblocks_;
};

} // namespace b16

#endif
