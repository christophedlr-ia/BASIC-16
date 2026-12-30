/*
 * BASIC-16 - semantic analysis.
 *
 * Like the parser, the analysis is one-pass and works one line at a time:
 * analyze() takes the statements of a line (from Parser::parseLine) right
 * after they are parsed, gives every expression its type (Expr::type) and
 * its symbol (Expr::sym), and reports the errors of BC 7.1 (Type mismatch,
 * Duplicate definition, Array not dimensioned...). The symbol table and the
 * labels are kept from line to line; local names are freed at the end of
 * each procedure.
 *
 * As in BC, a name means what the lines before it made of it: DEFxxx
 * applies from where it is written on (also across procedures), and a
 * FUNCTION that is neither declared nor defined yet is an array.
 */
#ifndef B16_SEMA_H
#define B16_SEMA_H

#include "ast.h"
#include "diag.h"
#include "symtab.h"

namespace b16 {

/*
 * Receives each top-level statement right after its analysis (code
 * generation), while its symbols are still alive: the locals of a
 * procedure are freed only after its END SUB / END FUNCTION was passed on.
 */
class StmtSink {
public:
    virtual ~StmtSink() {}
    virtual void statement(Stmt *s) = 0;
};

class Sema {
public:
    explicit Sema(Diag &diag);
    ~Sema();

    /* Analyzes the statements of one line. */
    void analyze(Stmt *line);
    /* /E (ON ERROR) and /X (also RESUME, RESUME NEXT, RESUME 0) */
    void setErrorOptions(bool e, bool x) { optE_ = e || x; optX_ = x; }
    /* /V or /W (ON event GOSUB) */
    void setEventOptions(bool v) { optV_ = v; }
    /* Statements analyzed from now on are passed to sink (0: none). */
    void setSink(StmtSink *sink) { sink_ = sink; }
    /* End of the module: reports the labels that were never defined. */
    void finish();

    /* Module-level symbol (tests). */
    Symbol *global(const char *name, SymKind kind) const;
    /* The symbols of the module, and of the procedure being analyzed */
    const SymTable &globalTable() const { return *globals_; }
    const SymTable &localTable() const { return *locals_; }
    /* Default type of names starting with letter (DEFxxx). */
    TypeBase defType(char letter) const;
    /* Size in bytes of a variable of type t (records included). */
    unsigned typeSize(TypeRef t) const;
    /* Record (TYPE) of a TB_RECORD type. */
    Symbol *record(unsigned number) const;

    /*
     * Value of a constant expression: literals, CONST names and operators
     * (BC accepts nothing else in CONST). Returns false, without message,
     * if e is not constant.
     */
    bool constant(Expr *e, Value &v);

    /* The class of an object type, 0 for that of NOTHING */
    Symbol *classType(TypeRef t) const { return classOf(t); }
    /* The virtual methods of a class: cls->seg entries */
    Symbol **slots(const Symbol *cls) const { return slots_[cls->number]; }

private:
    enum {
        NAME_SIZE = 96,         /* dotted names: A.B.C; CLASS@GET@NAME */
        MAX_CLASSES = 127,
        OBJ_HEADER = 4,         /* object: its class, reference count */
        MAX_FIELD_DIMS = 8,
        MAX_RECORDS = 255,
        MAX_SELECT = 32,
        LABEL_BUCKETS = 64,
        ANY_PROC = 0xFFFF       /* RESTORE: label of any procedure */
    };

    struct Label {
        Label *next;
        unsigned short proc;
        unsigned short region;
        char name[1];
    };

    /* What a reference to a label does: RESTORE; GOSUB or a handler, which
       enter the code; GOTO, which also leaves its place */
    enum JumpKind { J_DATA, J_ENTER, J_GOTO };

    struct LabelRef {
        LabelRef *next;
        unsigned short proc;
        unsigned short region;
        unsigned char jump;
        int line;
        int col;
        char name[1];
    };

    /* The parts of the TRY blocks (TRY, CATCH, FINALLY), from 1; 0 is the
       code outside of them. */
    struct Region {
        unsigned short parent;
        unsigned short group;       /* the part TRY of the same block */
        bool finally;               /* of the group: it has a FINALLY */
    };
    /* A GOTO that leaves a TRY: allowed if the TRY has no FINALLY */
    struct Leave {
        Leave *next;
        unsigned short from;
        unsigned short to;
        int line;
        int col;
    };

    Sema(const Sema &);
    Sema &operator=(const Sema &);

    /* Diagnostics: one severe error per statement, as BC. */
    void error(int line, int col, DiagCode code);
    void error(const Expr *e, DiagCode code);
    void warning(const Expr *e, DiagCode code);

    /* Statements */
    void statements(Stmt *s);
    void statement(Stmt *s);
    void assignment(Stmt *s);
    void printStmt(Stmt *s);
    void inputStmt(Stmt *s);
    void strExpr(Expr *e);
    void openIsam(Stmt *s);
    void isamStmt(Stmt *s);
    void fileArgs(Stmt *s, const char *spec);
    void forStmt(Stmt *s);
    void selectStmt(Stmt *s);
    void caseStmt(Stmt *s);
    void dimStmt(Stmt *s);
    void constStmt(Stmt *s);
    void defTypeStmt(Stmt *s);
    void sharedStmt(Stmt *s);
    void staticStmt(Stmt *s);
    void commonStmt(Stmt *s);
    void typeStmt(Stmt *s);
    void typeElement(Stmt *s);
    void endType();
    void declareStmt(Stmt *s);
    bool resultType(Stmt *s, const char *name, TypeRef &t);
    void procStmt(Stmt *s);
    void defFnStmt(Stmt *s);
    void callStmt(Stmt *s);
    void genericStmt(Stmt *s);
    void graphStmt(Stmt *s);
    void graphArray(Expr *e);
    void endProc();

    /* Expressions */
    TypeRef operand(Expr *e);
    TypeRef value(Expr *e);
    TypeRef numeric(Expr *e);
    TypeRef stringValue(Expr *e);
    void condition(Expr *e);
    TypeRef variableRef(Expr *e, bool index);
    TypeRef fieldRef(Expr *e);
    TypeRef dottedRef(Expr *e, const char *name);
    TypeRef elementPath(Expr *e, Symbol *var, char *path, bool index);
    Symbol *findElement(Symbol *rec, const char *name) const;
    TypeRef walkPath(Expr *e, TypeRef t, char *path, unsigned &offset);
    void addParamLocals(Expr *list, const Param *p);
    TypeRef arrayElement(Expr *e, const char *name);
    TypeRef unary(Expr *e);
    TypeRef binaryOp(Expr *e);
    TypeRef builtin(Expr *e);
    TypeRef fnCall(Expr *e, const char *name);
    bool isFunction(const Expr *e) const;
    TypeRef lvalue(Expr *e, bool simpleOnly);
    TypeRef lvalueDone(Expr *e, TypeRef t, bool simpleOnly, int how);
    void callArgs(Symbol *proc, Expr *args, int line, int col,
                  bool calls = false);
    void subscripts(Expr *args);
    bool literal(Expr *e, Value &v);
    bool fold(Expr *e, Value &v);
    void checkAssign(TypeRef to, Expr *from, TypeRef ft);

    /* Classes (semacls.cpp) */
    void classStmt(Stmt *s);
    Symbol *newClass(const char *name);
    Symbol *knownClass(const char *name);
    void inheritsStmt(Stmt *s);
    void endClass(Stmt *s);
    void membersStmt(Stmt *s);
    void addField(Expr *d, unsigned flags);
    void methodDecl(Stmt *s);
    bool addSlot(Symbol *cls, Symbol *m);
    void checkOverride(const Stmt *s, const char *name, SymKind kind,
                       TypeRef t, const Param *p, unsigned count,
                       Symbol *&base);
    bool isBaseNew(const Stmt *s) const;
    void baseNew(Stmt *s);
    void methodStmt(Stmt *s);
    bool methodCall(Stmt *s);
    /* the name of a procedure: CLASS@NAME in a class */
    void procName(char *out, const char *name) const;
    bool inMethod() const { return class_ != 0 && proc_ != 0; }
    bool isResult(const char *name) const;
    Symbol *classOf(TypeRef t) const;
    Symbol *method(const Symbol *cls, const char *prefix,
                   const char *name) const;
    Symbol *field(const Symbol *cls, const char *name) const;
    Symbol *member(Symbol *cls, const char *name, int how, bool hide,
                   Symbol *&owner) const;
    Symbol *inherited(const char *name) const;
    Symbol *ownField(const char *name) const;
    bool visible(const Symbol *m, const Symbol *owner) const;
    static bool derives(const Symbol *cls, const Symbol *base);
    static bool compatible(TypeRef to, TypeRef from);
    bool fits(TypeRef to, Expr *from, TypeRef ft);
    bool isMember(const char *name) const;
    bool isLocal(const char *name) const;
    bool objectRoot(const char *name);
    bool objectRef(Expr *e, char *name, bool index, TypeRef &t);
    TypeRef memberRef(Expr *e, Expr *obj, Symbol *cls, const char *name,
                      int how);
    TypeRef newObject(Expr *e);
    Expr *node(ExprKind kind, const Expr *at);

    /* Symbols */
    Symbol *findIn(const SymTable &t, const char *name, SymKind kind,
                   bool asOnly, int type, bool sharedOnly) const;
    Symbol *lookup(const char *name, SymKind kind, bool asOnly, int type) const;
    Symbol *variable(const char *name, char suffix, SymKind kind,
                     const Expr *at, bool create);
    Symbol *findConst(const char *name) const;
    Symbol *findProc(const char *name) const;
    bool findAnyArray(SymTable &tab, const char *name) const;
    SymTable &scope() { return proc_ ? *locals_ : *globals_; }
    bool declType(Expr *d, TypeRef &t, bool &as, bool param);
    Param *params(Expr *list, unsigned &count, bool &ok);
    bool sameParams(Symbol *proc, const Param *p, unsigned count,
                    int line, int col);

    /* Labels */
    void defineLabel(const char *name, int line, int col);
    /* proc: the procedure the label must be in (ANY_PROC: any) */
    void referLabel(const char *name, int line, int col, unsigned proc,
                    JumpKind jump = J_GOTO);
    void checkJump(unsigned from, unsigned to, JumpKind jump, int line,
                   int col);
    unsigned newRegion(unsigned parent, unsigned group);
    void tryStmt(Stmt *s);
    void catchStmt(Stmt *s);

    Diag &diag_;
    StmtSink *sink_;
    int depth_;                 /* statements() nesting (single-line IF) */
    bool endPending_;           /* END SUB seen: free the locals after
                                   the sink got the statement */
    SymTable *globals_;
    SymTable *locals_;
    Symbol *proc_;              /* SUB or FUNCTION being analyzed */
    Symbol *fn_;                /* DEF FN being analyzed */
    Symbol *dummy_;             /* procedure in error, not in a table */
    unsigned short procId_;     /* for labels: 0 = module level */
    bool optE_;
    bool optX_;
    bool optV_;
    unsigned short nextProcId_;
    unsigned char defTypes_[26];
    bool dynamic_;              /* $DYNAMIC */
    bool err_;                  /* severe error in this statement */
    bool allowNew_;             /* DIM: AS NEW class */
    bool lhsField_;             /* analyzing the left side of = */
    Symbol *record_;            /* TYPE being declared */
    bool recordSkip_;
    unsigned nrecords_;
    Symbol *records_[MAX_RECORDS + 1];
    Symbol *class_;             /* CLASS being analyzed */
    bool classScan_;            /* its first reading, or DECLARE CLASS */
    unsigned nclasses_;
    Symbol *classes_[MAX_CLASSES + 1];
    Symbol **slots_[MAX_CLASSES + 1];
    bool needBase_;             /* SUB NEW: MYBASE.NEW comes first */
    bool inBaseNew_;
    Arena *nodes_;              /* expressions made here, for one line */
    enum { REF_VALUE, REF_SET, REF_CALL };
    int how_;                   /* what the next member is wanted for */
    TypeRef selects_[MAX_SELECT];
    int nselect_;
    Label *labels_[LABEL_BUCKETS];
    LabelRef *refs_[LABEL_BUCKETS];
    Region *regions_;
    unsigned nregions_;
    unsigned maxRegions_;
    unsigned region_;           /* the current one */
    Leave *leaves_;
};

} // namespace b16

#endif
