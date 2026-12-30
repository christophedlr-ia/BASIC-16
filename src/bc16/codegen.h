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
 * Procedures are BC's too: a SUB or FUNCTION is a public far routine,
 * entered with B$ENRA (B$ENSA if STATIC; CX = size of the locals, which
 * the runtime clears) and left with B$EXSA and RETF n. Arguments are the
 * near addresses of the variables passed (expressions are copied to
 * temporaries first), or their value with BYVAL. Locals are below
 * [bp-12h]; local strings are freed with B$STDL on exit. A DEF FN is a
 * near routine called with push cs / call (B$ENFA, B$EXFA), its
 * parameters are static variables set by the caller.
 *
 * Arrays are BC's too. A static array is in BC_DATA (or COMMON) and its
 * elements are addressed inline; it gets a descriptor in BC_CN only when
 * the runtime needs one (ERASE, passed as A()). A dynamic array ($DYNAMIC,
 * variable bounds, REDIM, local to a non-STATIC procedure, in COMMON
 * before its DIM) has a descriptor that B$DDIM / B$RDIM fill: numeric
 * arrays are far (es:[bx]), string arrays near. Descriptor layout:
 *   +0 far pointer to the data   +4, +6 0
 *   +8 byte: dimensions          +9 byte: 01h far, 40h static, 80h string
 *   +0Ah offset of element (0, 0, ...): data - lower bounds * size
 *   +0Ch element size
 *   +0Eh per dimension, from the last one: element count, lower bound
 *
 * DATA statements are copied to BC_DS (code offset of a NOP, text, 0),
 * READ / INPUT go through B$RDxx with a far pointer to the variable.
 *
 * Floating point is BC's too: 8087 instructions written as the emulator
 * interrupts INT 34h-3Dh (see CodeBuf::fpuMem), the value of a SINGLE or
 * DOUBLE expression in ST0. A CURRENCY value (a 64-bit integer, 10000
 * times the number) is computed on the CPU stack by the __aFcy routines
 * (__aFcyld pushes [bx], __aFcyst pops into [bx], __aFcyadd...);
 * B$CYFP / B$FPCY convert between ST0 and the CPU stack. Calls of
 * FUNCTIONs and DEF FNs are made before the expression that uses them
 * (results in temporaries), so the FPU stack is empty during a call. A
 * SINGLE, DOUBLE or CURRENCY FUNCTION gets the address of its result as
 * a hidden last argument, and returns it in AX.
 *
 * A fixed-length string is its bytes (no descriptor): B$LDFS(far address,
 * length) makes a temporary string of it, B$ASSN(far source, length, far
 * target, length) assigns (length 0: a variable-length string; also
 * whole records), and as an argument it is passed as a temporary string
 * copied back after the call.
 *
 * SEG in a SUB or FUNCTION definition is ignored, as by BC 7.1 (the
 * parameter is near); CALLS passes every argument by far address (the
 * real one for a dynamic array element). Not supported yet (reported as
 * such): only limits (very deep nesting...). /Ah and /D: elements are found
 * and checked by B$HARY, see CodeGen::hary().
 */
#ifndef B16_CODEGEN_H
#define B16_CODEGEN_H

#include "../common/omf.h"
#include "diag.h"
#include "sema.h"
#include "x86.h"

namespace b16 {

/* Words of a 32-bit value */
inline unsigned lo16(long n)
{
    return (unsigned)(n & 0xFFFFL);
}

inline unsigned hi16(long n)
{
    return (unsigned)((n >> 16) & 0xFFFFL);
}

class CodeGen : public StmtSink {
public:
    CodeGen(Diag &diag, Sema &sema, OmfOut &out);
    ~CodeGen();

    /* Error handling switches, before begin(): ERR_E for /E (ON ERROR),
       ERR_X for /X (RESUME too) */
    enum { ERR_NONE, ERR_E, ERR_X };
    void setErrorMode(int mode) { errMode_ = mode; }
    /* Event trapping switches, before begin(): EV_W for /W (a check at
       each label), EV_V for /V (after each statement) */
    enum { EV_NONE, EV_W, EV_V };
    void setEventMode(int mode) { evMode_ = mode; }

    /* The other switches, before begin() */
    struct Options {
        bool hugeArr;             /* /Ah: dynamic arrays over 64 KB */
        bool debug;             /* /D: run-time checks */
        bool rowMajor;          /* /R: the last subscript varies fastest */
        bool mbf;               /* /MBF: CVS, MKS$... are CVSMBF, MKSMBF$... */
        bool farStrings;        /* /Fs */
        bool noPacking;         /* /S */
        bool shareEms;          /* /Es */
        bool info;              /* /ZI: debugging information */
        unsigned comBuffer;     /* /C:n, or FFFFh */
        unsigned isamBuffers;   /* /Ib:n */
        unsigned isamIndexes;   /* /Ii:n */
        unsigned isamEms;       /* /Ie:n */
    };
    Options &options() { return opt_; }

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
        LABEL_BUCKETS = 64,
        FRAME_RESERVED = 0x12,  /* below BP, used by B$ENRA */
        MAX_PARAMS = 60,
        MAX_FREE = 64,          /* local strings of a procedure */
        MAX_ARGS = 60,
        MAX_DIMS = 60,          /* as BC (checked by Sema) */
        /* dimensions that the descriptor of an array in COMMON has room
           for when their number is not known */
        BIG_DIMS = 8
    };

    /* Kinds of values the generator handles: in AX, DX:AX, AX (address
       of a descriptor), ST0 (K_SNG, K_DBL), the CPU stack (K_CY) */
    enum { K_INT, K_LONG, K_STR, K_SNG, K_DBL, K_CY,
           K_OBJ, K_BAD };  /* K_OBJ: the address of an object in AX */
    enum { MAX_HOIST = 64, FPU_DEPTH = 7 };

    /* An operand of a two-operand instruction */
    struct Opnd {
        enum { IMM, MEM, REG };
        unsigned char kind;
        unsigned char reg;      /* REG: low word; high word in BX */
        long imm;
        Mem mem;
    };

    enum BlockKind { B_IF, B_FOR, B_DO, B_WHILE, B_SELECT, B_TRY };

    struct Block {
        unsigned char kind;
        unsigned char vk;       /* FOR, SELECT: kind of the value */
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
        /* TRY: var = the state of the error (struct Try of the runtime),
           limMem = SP, stepMem = where FINALLY goes on, top = start of the
           code of TRY, test = FINALLY, next = next CATCH, exit = end
           without an error */
        unsigned char part;     /* 0 TRY, 1 CATCH, 2 FINALLY */
        bool open;              /* some errors are not caught */
        bool left;              /* an EXIT goes through FINALLY */
        unsigned catches;       /* start of the code of the CATCHes */
        unsigned after;         /* after END TRY */
        unsigned rethrow;
    };

    /* Ranges of code, for the runtime: those of TRY and CATCH with the
       address that takes their errors, and those of the procedures with
       the address that releases their variables */
    struct Range {
        Range *next;
        unsigned short from;
        unsigned short to;
        unsigned short pad;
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

    /* DEF FN: its code and its static parameters and result */
    struct FnInfo {
        FnInfo *next;
        Symbol *fn;
        unsigned label;
        unsigned params;        /* BC_DATA offset of the parameters */
        Mem result;
    };

    /* An array of the module or of the procedure being generated */
    struct ArrInfo {
        ArrInfo *next;
        Symbol *sym;
        const Expr *at;         /* array field: its expression, else 0 */
        unsigned char dims;
        bool isStatic;          /* else dynamic: through desc */
        bool placed;            /* static: data allocated */
        bool local;             /* freed at the end of the procedure */
        bool isString;
        unsigned elem;          /* element size */
        unsigned seg;           /* static: segment of the data */
        unsigned data;          /* static: offset of the first element */
        long cnDesc;            /* static: descriptor in BC_CN, or -1 */
        Mem desc;               /* dynamic: the descriptor */
        long *lb;               /* static: bounds, in the order of storage */
        unsigned *cnt;
    };

    /* COMMON /name/ */
    struct CommonBlock {
        CommonBlock *next;
        unsigned seg;
        unsigned size;
        char name[1];
    };

    /* An element passed by reference, copied back after the call */
    struct CopyBack {
        Expr *elem;             /* the E_INDEX */
        ArrInfo *arr;
        int off;                /* record element offset */
        int k;
        unsigned size;          /* a record: its size, else 0 */
        Mem rel;                /* saved offset or subscripts of the element */
        Mem tmp;
        Expr *var;              /* a fixed-length string argument */
        unsigned fix;           /* its length, 0 for the other copies */
        bool saved;             /* its near address is in rel */
    };

    /* DECLARE ... ALIAS "name" */
    struct Alias {
        Alias *next;
        char *alias;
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
    /* A far call to the runtime (after an FWAIT if the FPU was used) */
    void callRt(const char *name);
    unsigned strConst(const char *text, unsigned len);
    unsigned emptyStr();
    Mem dataMem(unsigned addr) const;
    unsigned temp(unsigned size);
    /* A hidden variable: in the frame of a (non-STATIC) procedure, else
       in BC_DATA. A string one is freed when the procedure exits. */
    Mem tempMem(unsigned size, bool isString);
    Mem frameMem(unsigned size, bool isString);
    bool varMem(const Expr *e, Mem &m);
    unsigned paramOffset(const Symbol *p, unsigned i) const;
    unsigned paramSize(const Param &p) const;
    void publicName(const Symbol *p, char *out, int size) const;
    FnInfo *fnInfo(const Symbol *fn) const;
    unsigned basicLabel(const char *name);

    /* Arrays */
    ArrInfo *arrInfo(Symbol *s, const Expr *at);
    ArrInfo *newArr(Symbol *s, int dims);
    bool placeStatic(ArrInfo *a, unsigned seg, unsigned &size);
    long staticDesc(ArrInfo *a);
    void descAddr(ArrInfo *a, int reg);
    unsigned elemSize(TypeRef t, const Expr *at);
    /* Element address: static arrays give the final operand; for dynamic
       ones BX = offset of the element, see elemFinish() */
    bool elemRel(Expr *e, ArrInfo *a, Mem &m, bool &dyn);
    Mem elemFinish(ArrInfo *a, int off);
    void scale(unsigned size);
    int subscripts(const Expr *e, ArrInfo *a);
    Expr *subscript(Expr *list, int n, int i) const;
    bool byRuntime(const ArrInfo *a) const;
    Mem hary(ArrInfo *a, int n, int off);
    bool element(Expr *e, ArrInfo *a, int off, Mem &m);
    bool elemSave(CopyBack &c, Mem &m);
    Mem elemAgain(const CopyBack &c);
    /* Any variable or element: code may be emitted (BX, ES, SI), so m must
       be used right away; stable() tells when no code is needed. */
    bool lval(Expr *e, Mem &m);
    static const Expr *recordFn(const Expr *e);
    bool memResult(const Symbol *f) const;
    void clearResult(unsigned size);
    bool stable(const Expr *e);
    bool simpleStr(Expr *e);
    ArrInfo *elemArray(Expr *e, Expr **index, int *off);
    void storeVolatile(Expr *target, int k, Expr *v);
    void dimStmt(Stmt *s);
    void eraseStmt(Stmt *s);
    void boundFn(Expr *e, bool upper);
    void wholeArray(Expr *a);
    void endArrays();

    /* DATA, READ, INPUT, COMMON */
    void dataStmt(Stmt *s);
    void readStmt(Stmt *s);
    void restoreStmt(Stmt *s);
    void inputStmt(Stmt *s);
    void lineInput(Stmt *s);
    void deviceName(Expr *e);
    void openStmt(Stmt *s);
    void getPut(Stmt *s);
    unsigned isamDesc(const Symbol *r);
    void openIsam(Stmt *s);
    void isamStmt(Stmt *s);
    void lockStmt(Stmt *s);
    void midStmt(Stmt *s);
    void loadBSeg();
    void eventStmt(Stmt *s);
    /* /V: a check is due (after a statement) / emit the one due */
    void evMark()
    {
        if (evMode_ == EV_V)
            evPending_ = true;
    }
    /* as BC: in EVENT OFF the check stays due (for after EVENT ON) */
    void evFlush()
    {
        if (evPending_ && !evOff_) {
            code_->call(evCheck_);
            evPending_ = false;
        }
    }
    bool rtGosub() const
    {
        return errMode_ != ERR_NONE || evMode_ != EV_NONE || opt_.debug;
    }
    /* The module has a statement table */
    bool stmtTable() const { return errMode_ != ERR_NONE || opt_.debug; }
    void lineCheck(const Stmt *s);
    void into();
    void forceOverflow();
    void address(Expr *e);
    void graph(Stmt *s);
    void point(Expr *p, int which, const char *routine = 0);
    void pushAttr(Expr *e);
    void graphArray(Expr *e);
    void lsetStmt(Stmt *s);
    bool fileStmt(Stmt *s);
    void pushInt(Expr *e);
    void pushLong(Expr *e);
    void pushLongConst(long v);
    void pushStr(Expr *e);
    bool readItem(Expr *e);
    bool pushFar(Expr *e);
    void pushFarMem(Mem m);
    bool fixVar(const Expr *e) const;
    void pushStrRef(Expr *e);
    bool fixArg(Expr *a, CopyBack *copies, int &ncopies, int max,
                bool farAddr = false);
    void fixBack(CopyBack &c);
    void commonStmt(Stmt *s);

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
    void onError(Stmt *s);
    void resume(Stmt *s);
    /* mov ax, offset of a label */
    void movAxLabel(unsigned label);
    /* An entry of the statement table at pc() (see finish) */
    void stmtEntry(unsigned line);
    void endStmt(Stmt *s);
    void generic(Stmt *s);
    void procStmt(Stmt *s);
    void endProc(Stmt *s);
    void defFn(Stmt *s);
    void endDef(Stmt *s);
    void declare(Stmt *s);
    void callStmt(Stmt *s);
    /* Calls procedure p; a FUNCTION leaves its result as value() does */
    void call(Symbol *p, Expr *args, int line, int col, bool farAddr = false,
              const Mem *self = 0, bool overridden = false);
    void pushClass(const Symbol *c);
    void objTypeOf(Expr *e);

    /* TRY (cgtry.cpp) */
    void addRange(Range **list, unsigned from, unsigned to, unsigned pad);
    void tryStmt(Stmt *s);
    void endPart(Block *b);
    void catchStmt(Stmt *s);
    void finallyStmt(Stmt *s);
    void endTry(Stmt *s);
    void throwStmt(Stmt *s);
    void leaveTry(Block *b);
    void tryCall(const Block *b, const char *routine);
    void setNext(const Block *b, unsigned label);
    void runNext(const Block *b);
    void writeRanges();

    /* Debugging information (cgdbg.cpp) */
    struct Debug;
    void dbgByte(unsigned v);
    void dbgWord(unsigned v);
    void dbgText(const char *s);
    void dbgType(TypeRef t);
    void dbgBegin(int tag);
    void dbgAt(int tag, unsigned seg, unsigned off);
    void dbgEnd();
    void dbgFlush();
    void dbgStart(const char *module);
    void dbgFree();
    void dbgLines();
    void dbgStmt(const Stmt *s);
    void dbgBefore(const Stmt *s);
    void dbgAfter(unsigned pc0);
    void dbgVar(const char *name, TypeRef t, unsigned flags, const Mem *m,
                int dims);
    void dbgSymbol(Symbol *s);
    void dbgSymbols(const SymTable &t);
    void dbgProc(const Symbol *p, unsigned start, const Mem *result);
    void dbgClassAt(const Symbol *c, unsigned off);
    void dbgFinish(unsigned codeSize);

    /* Classes (cgobj.cpp) */
    static bool isMe(const Expr *e) { return !e || e->kind == E_ME; }
    static const Expr *fieldRoot(const Expr *e);
    static bool isCall(const Expr *e);
    void callFn(Expr *e);
    Mem meMem() const;
    Mem objVar();
    Mem objSlot();
    void slotDone(const Mem &m);
    void dropSlots();
    static bool makesObject(const Expr *e);
    static Mem through(const Mem &pointer);
    void objValue(Expr *e, bool &owned);
    void objStore(const Mem &m, Expr *e);
    void objSet(const Mem &m, bool owned);
    bool objBase(Expr *obj, Mem &m);
    void objCheck(const Mem &pointer);
    void objNew(Expr *e);
    void objCompare(Expr *e);
    void objLet(Expr *target, Expr *v);
    void methodCall(Expr *e);
    void methodStmt(Stmt *s);
    void classEnd(Stmt *s);
    void freeFieldArrays();
    void fnCall(Symbol *fn, Expr *args, int line, int col);
    void loadResult(int k, const Mem &m);
    void swapStmt(Stmt *s);
    bool inputType(TypeRef t, unsigned char &code);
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
    static long fistp16(long n, int k);
    void loadImm(long n, int k);

    /* Floating point and currency */
    void fpu();
    void fpPush();
    void fpLoad(const Mem &m, int k);
    void fpStore(const Mem &m, int k);
    void cyAddr(const Mem &m);
    bool numConst(Expr *e, Value &v);
    Mem constMem(const Value &v, int k);
    void constWords(const Value &v, int k, unsigned short *w);
    void fpConst(const Value &v, int k);
    void convert(int from, int to);
    bool fpOperand(Expr *x, int k, Mem &m, int &esc);
    void fpBinary(Expr *e, int k);
    void cyBinary(Expr *e);
    void fpBuiltin(Expr *e, int k, bool &done);
    void pushValue(Expr *e, int k);
    void stackTop(unsigned size, Mem &m);
    void copyWords(const Mem &dst, const Mem &src, unsigned size);
    void hoistCalls(Expr *e);
    void closeForFp(const Block &b);
    static bool onFpu(int k) { return k == K_SNG || k == K_DBL || k == K_CY; }
    static bool isFloat(int k) { return k == K_SNG || k == K_DBL; }
    static unsigned kindSize(int k)
    {
        return k == K_INT || k == K_OBJ ? 2 : (k == K_DBL || k == K_CY) ? 8 : 4;
    }
    /* Compared with unsigned conditions (B$SCMP, B$FCMP) */
    static bool unsignedCmp(int k) { return k == K_STR || isFloat(k); }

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
    FnInfo *fns_;
    Alias *aliases_;
    /* Procedure being generated */
    Symbol *proc_;
    bool procStatic_;
    unsigned frame_;            /* bytes of locals below FRAME_RESERVED */
    unsigned frameSite_;        /* the word of mov cx,frame */
    unsigned procExit_;
    unsigned procAfter_;
    unsigned paramBytes_;
    Mem result_;                /* FUNCTION result */
    int nfree_;
    int free_[MAX_FREE];        /* BP offsets of the local strings */
    int nerase_;
    int erase_[MAX_FREE];       /* BP offsets of local dynamic arrays */
    bool eraseObj_[MAX_FREE];   /* ... of objects */
    int nobj_;
    int obj_[MAX_FREE];         /* BP offsets of local objects */
    /* Hidden references: used once in a statement, released at its end.
       Those of the current procedure start at procSlot_. */
    struct Slot {
        Mem m;
        bool busy;
        bool held;              /* to be released */
    };
    enum { MAX_SLOTS = 32 };
    int nslots_;
    int procSlot_;
    Slot slots_[MAX_SLOTS];
    Range *tries_;
    Range *procs_;
    bool usesTry_;              /* the module has a TRY or a CLASS */
    unsigned procStart_;
    unsigned headerFlags_;
    bool condValue_;            /* cond(): the value is being computed */
    bool keepBase_;             /* objBase(): the object must outlive the
                                   use of its field (arguments) */
    FnInfo *fn_;                /* DEF FN being generated */
    unsigned fnExit_;
    unsigned fnAfter_;
    ArrInfo *arrays_;
    long optionBase_;
    unsigned dsSize_;           /* BC_DS: DATA statements so far */
    unsigned commonSize_;       /* blank COMMON */
    CommonBlock *blocks2_;
    unsigned lnVars_;           /* LNAMES: BC_VARS, DGROUP */
    unsigned lnDgroup_;
    int fdepth_;                /* values on the FPU stack */
    bool fpDirty_;              /* an FPU instruction since the last FWAIT */
    bool fidrqq_;               /* FIDRQQ declared (pulls in the emulator) */
    Mem callResult_;            /* result of the last SINGLE... FUNCTION */
    int nhoist_;
    Mem hoist_[MAX_HOIST];
    /* Error handling: statement table (code offset, line number) */
    struct StmtEntry {
        unsigned short pc;
        unsigned short line;
    };
    enum { ENTRY_BLOCK = 256 };
    struct EntryBlock {
        EntryBlock *next;
        unsigned n;
        StmtEntry e[ENTRY_BLOCK];
    };
    int errMode_;
    int evMode_;
    unsigned evCheck_;        /* the event check routine (near call) */
    unsigned codeStart_;      /* offset of the first statement's code */
    bool evPending_;          /* /V: a check is due before the next one */
    bool evOff_;              /* EVENT OFF in effect */
    Options opt_;
    int checkedLine_;         /* /D: the line of the last B$LINA */
    unsigned curLine_;          /* last line number seen */
    EntryBlock *entries_;
    EntryBlock *lastEntries_;
    Debug *dbg_;                /* 0 without /ZI */
    unsigned fnStart_;
};

} // namespace b16

#endif
