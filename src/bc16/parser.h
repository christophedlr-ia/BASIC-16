/*
 * BASIC-16 - QBX parser.
 *
 * parseLine() reads one logical line and returns its statements (see
 * ast.h). Block nesting (FOR/NEXT, DO/LOOP, IF/END IF, SELECT, SUB,
 * FUNCTION, DEF FN, TYPE) is checked here, with the messages of BC 7.1.
 *
 * Like BC, the parser is one-pass: a statement that starts with a name is a
 * SUB call without CALL only if that SUB was declared (DECLARE SUB) or
 * defined earlier in the module. Otherwise it is an assignment.
 */
#ifndef B16_PARSER_H
#define B16_PARSER_H

#include "ast.h"
#include "diag.h"
#include "lexer.h"

namespace b16 {

/* Opens $INCLUDE files for the parser (file search is the driver's job). */
class IncludeHandler {
public:
    virtual ~IncludeHandler() {}
    /* Returns a new Source for name (the lexer deletes it), or 0. */
    virtual Source *open(const char *name) = 0;
};

class Parser {
public:
    Parser(Lexer &lx, Diag &diag);
    ~Parser();

    /* Without a handler, $INCLUDE metacommands are returned but not read. */
    void setIncludeHandler(IncludeHandler *h) { include_ = h; }

    /*
     * Parses the next logical line into *out (0 for an empty line). The
     * statements live until the next call. Returns false at end of file,
     * after reporting the blocks left open.
     */
    bool parseLine(Stmt **out);

    /* True if name was declared or defined as a SUB (case-insensitive). */
    bool isSub(const char *name, int len) const;

private:
    enum BlockKind {
        B_FOR, B_DO, B_WHILE, B_IF, B_SELECT, B_SUB, B_FUNCTION, B_DEF,
        B_CLASS, B_PROP, B_TRY
    };
    enum { MAX_BLOCKS = 64, NAME_SIZE = 42 };

    struct Block {
        BlockKind kind;
        bool sawElse;          /* B_SUB, B_FUNCTION: SET, GET of a PROPERTY */
        unsigned char part;    /* TRY: 0 TRY, 1 CATCH, 2 FINALLY */
        char var[NAME_SIZE];   /* FOR variable, without suffix */
        char suffix;
    };

    /* METHOD: a SUB of a class, only seen from it and derived ones */
    enum NameKind { N_SUB, N_CLASS, N_METHOD };
    struct SubName {
        SubName *next;
        unsigned char kind;
        bool hidden;           /* a PRIVATE method */
        unsigned char cls;     /* CLASS: its number; METHOD: its class */
        unsigned char base;    /* CLASS: the number of its base or 0 */
        char name[NAME_SIZE];
    };

    Parser(const Parser &);
    Parser &operator=(const Parser &);

    /* Tokens */
    const Token &tok() const { return lx_.current(); }
    void advance() { lx_.next(); }
    bool is(TokKind k) const { return tok().kind == k; }
    bool isKw(Keyword k) const { return tok().kind == T_KEYWORD && tok().keyword == k; }
    bool accept(TokKind k);
    bool acceptKw(Keyword k);
    bool atEndOfStatement() const;

    /* Diagnostics */
    void error(DiagCode code);
    void errorAt(int line, int col, DiagCode code);

    /* Allocation */
    Expr *newExpr(ExprKind kind);
    Stmt *newStmt(StmtKind kind);
    const char *copyText(const Token &t);
    void append(Expr *&head, Expr *&tail, Expr *e);

    /* Lines and statements */
    void comment(Stmt *&head, Stmt *&tail);
    void typeLine(Stmt *&head, Stmt *&tail);
    Stmt *statementList(bool inLineIf);
    Stmt *statement();
    Stmt *keywordStatement();
    Stmt *assignment(unsigned flags);
    Stmt *implicitCall();
    Stmt *printStmt();
    Stmt *inputStmt(Keyword kw);
    Stmt *dataStmt();
    Stmt *openStmt();
    Stmt *openIsam(Stmt *s);
    Stmt *getPutStmt();
    Stmt *lockStmt();
    Stmt *isamStmt();
    bool needComma();
    Stmt *midStmt();
    Stmt *graphStmt();
    Stmt *eventStmt();
    bool eventSpec(Stmt *s, bool gosub);
    Expr *coord();
    Expr *optArgs(int max);
    bool twoPoints(Stmt *s);
    Stmt *fieldStmt();
    Expr *fileNumber();
    Stmt *ifStmt();
    Stmt *lineIfBranch();
    Stmt *forStmt();
    Stmt *nextStmt();
    Stmt *doLoop(StmtKind kind);
    Stmt *selectStmt();
    Stmt *caseStmt();
    Stmt *jumpStmt(StmtKind kind);
    Stmt *onStmt();
    Stmt *exitStmt();
    Stmt *endStmt();
    Stmt *dimStmt();
    Stmt *constStmt();
    Stmt *defTypeStmt();
    Stmt *declListStmt(StmtKind kind);
    Stmt *commonStmt();
    Stmt *typeStmt();
    Stmt *procStmt(StmtKind kind, unsigned flags = 0);
    Stmt *declareStmt();
    void resultType(Stmt *s);
    Stmt *defFnStmt();
    Stmt *callStmt();
    Stmt *genericStmt();
    Stmt *optionStmt();

    /* TRY (parsecls.cpp) */
    bool tryStmt(Stmt **out);
    Stmt *catchStmt();
    Stmt *throwStmt();
    bool leavesFinally(int block) const;

    /* Classes (parsecls.cpp) */
    bool word(const char *w) const;
    static bool isWord(const Token &t, const char *w);
    bool isClass(const Token &t) const;
    bool inClassBody() const;
    int accessor() const;
    Stmt *classStmt(bool declare);
    bool classHeading();
    void classLine(Stmt *&head, Stmt *&tail);
    Stmt *member();
    Stmt *memberList(unsigned flags);
    Stmt *endMember();
    Stmt *propertyStmt(unsigned flags);
    Stmt *accessorStmt(bool set);
    Stmt *accessorDecl(bool set);
    Expr *cloneDecls(Arena &to, const Expr *list);
    void skipBody();
    SubName *findName(const char *name, int len, int kinds) const;
    SubName *classNumber(int number) const;
    bool knowsMethod(const SubName *m) const;
    Stmt *inheritsStmt();
    Expr *typeOf();
    Expr *newObject();
    Stmt *methodCall(Stmt *s);

    /* Pieces */
    const char *label();
    Expr *lvalue();
    Expr *lvalueList();
    Expr *declItem(bool param, bool dims);
    Expr *paramList();
    bool typeClause(Expr *d, bool allowAny);
    Expr *argList(bool allowHash);

    /* Expressions */
    Expr *expr();
    Expr *binaryKw(int level);
    Expr *notLevel();
    Expr *relational();
    Expr *additive();
    Expr *modLevel();
    Expr *idivLevel();
    Expr *multiplicative();
    Expr *negation();
    Expr *power();
    Expr *primary();
    Expr *primaryItem();
    void finish(Expr *e);
    Expr *postfix(Expr *e);
    Expr *binary(int op, Keyword kw, Expr *a, Expr *b);

    /* Blocks */
    void push(BlockKind kind);
    bool popIf(BlockKind kind);
    int findBlock(BlockKind kind, bool stopAtProc) const;
    bool inProc() const;
    void closeProc(BlockKind kind, DiagCode without);
    void reportOpen(const Block &b);
    void addSub(const char *name, NameKind kind = N_SUB,
                bool hidden = false);
    bool isName(const char *name, int len, int kinds) const;

    Lexer &lx_;
    Diag &diag_;
    Arena arena_;
    bool err_;
    int lineIf_;              /* depth of single-line IF being parsed */
    bool selectPending_;      /* SELECT CASE seen, first CASE not yet */
    bool inType_;
    bool typeSkip_;           /* skipping to END TYPE after an error */
    Block blocks_[MAX_BLOCKS];
    int depth_;
    SubName *subs_;
    IncludeHandler *include_;
    Expr *pending_;           /* operand already parsed, see methodCall() */
    enum { SCAN_NONE, SCAN_START, SCAN_ON, SCAN_BACK, SCAN_DECLARE };
    int scan_;                /* first reading of a CLASS, DECLARE CLASS */
    bool scanBody_;           /* ... in the body of a method */
    bool inClass_;
    int class_;               /* its number (SubName::cls) */
    int nclasses_;
    /* PROPERTY being parsed, in its own arena (its line is gone when GET
       and SET come) */
    Arena *propArena_;
    const char *propName_;
    Expr *propList_;
    Expr *propType_;
    unsigned propFlags_;
};

} // namespace b16

#endif
