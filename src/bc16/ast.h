/*
 * BASIC-16 - syntax tree.
 *
 * The parser works one logical line at a time (BC 7.1 is a one-pass
 * compiler, and DOS memory is tight): it returns the statements of a line,
 * allocated in an Arena that is reset before the next line. Block statements
 * (FOR ... NEXT, IF ... END IF, SUB ... END SUB) are therefore separate
 * statements: S_FOR opens a block and S_NEXT closes it. The parser checks
 * that blocks are well nested.
 *
 * Names are NUL-terminated copies in the arena, as written in the source
 * (case is kept; the suffix is stored apart).
 */
#ifndef B16_AST_H
#define B16_AST_H

#include "keywords.h"
#include "lexer.h"
#include "types.h"

namespace b16 {

struct Symbol;

/*
 * Bump allocator over a fixed buffer, reset for each line. The buffer comes
 * from the heap: in the DOS large model it is then outside DGROUP, whose
 * 64 KB also hold the stack and the static data.
 */
class Arena {
public:
    enum { SIZE = 16384 };

    explicit Arena(unsigned size = SIZE);
    ~Arena();
    void reset() { used_ = 0; failed_ = false; }
    /* Zero-filled memory, or 0 when the arena is full. */
    void *alloc(unsigned size);
    /* Copy of text[0..len) with a NUL. */
    char *copy(const char *text, int len);
    bool failed() const { return failed_; }

private:
    Arena(const Arena &);
    Arena &operator=(const Arena &);

    char *bytes_;
    unsigned size_;
    unsigned used_;
    bool failed_;
};

/* ---------------------------------------------------------------- */

enum ExprKind {
    E_NONE,       /* omitted argument: COLOR , 2 */
    E_INT,        /* ival, ntype (NT_INTEGER or NT_LONG) */
    E_FLOAT,      /* name: literal text, ntype */
    E_STRING,     /* name: text, ival: length */
    E_VAR,        /* name, suffix */
    E_INDEX,      /* name(args): array element or function call */
    E_FIELD,      /* a.name, optional args (array element in a TYPE) */
    E_BUILTIN,    /* kw [ (args) ] */
    E_PAREN,      /* ( a ) */
    E_UNARY,      /* op (T_MINUS, T_PLUS or KW_NOT in kw) a */
    E_BINARY,     /* a op b; op is a TokKind, or kw for AND, MOD, ... */
    E_SEP,        /* PRINT separator: op is T_SEMICOLON or T_COMMA */
    E_RANGE,      /* a TO b (a may be 0 in DIM bounds) */
    E_CASE_IS,    /* IS op a */
    E_DECL,       /* declaration of name (see below) */
    E_CONST,      /* name = a */
    E_LABEL,      /* name: line number or label */
    E_LETTERS,    /* DEFxxx range: ival = first letter, op = last */
    E_COORD,      /* graphics point (a, b); flags & 1: STEP */
    E_TYPEOF,     /* TYPEOF a IS typeName */
    E_NEW,        /* NEW typeName(args); sym: its SUB NEW or 0 */
    /* Made by semantic analysis (classes); a = the object, 0 for ME */
    E_ME,
    E_NOTHING,
    E_CAST,       /* a, checked when it runs to be of class type */
    E_OBJFLD,     /* a field of an object: ival = offset (sym) */
    E_METHOD      /* a call of method sym with args */
};

/*
 * Set by semantic analysis on an E_VAR whose dotted name is a path into a
 * record variable (V.A.X): sym = the variable, ival = byte offset of the
 * element, type = its type. The variable may also be a FUNCTION that
 * returns a record: a call, or, with EF_RESULT, the result of the function
 * being defined (F = r, F.X = 1 inside F).
 */
enum { EF_ELEMENT = 0x40, EF_RESULT = 0x20,
       EF_BASE = 0x10 };    /* E_ME, E_METHOD: MYBASE, not overridden */

/* E_DECL flags */
enum {
    DF_ARRAY = 1,     /* name() in parameter lists */
    DF_BYVAL = 2,
    DF_SEG = 4,
    DF_HAS_AS = 8,    /* AS type given */
    DF_NEW = 16       /* AS NEW class: a = the E_NEW */
};

/*
 * E_DECL: name, suffix, args = dimensions (E_RANGE list, DIM only),
 * typeKw = INTEGER, LONG, SINGLE, DOUBLE, STRING, ANY or KW_NONE,
 * typeName = user type name (also "CURRENCY", which is not reserved),
 * b = string length for STRING * n. An array field of a class is an E_INDEX
 * with a = the object, 0 for ME.
 */
struct Expr {
    ExprKind kind;
    int op;
    Keyword kw;
    char suffix;
    NumType ntype;
    unsigned char hash;   /* argument written with '#' (file number) */
    unsigned char flags;
    int line;
    int col;
    /* the token after the expression (0 if not known): BC 7.1 reports
       type errors there */
    int eline;
    int ecol;
    long ival;
    const char *name;
    Keyword typeKw;
    const char *typeName;
    Expr *a;
    Expr *b;
    Expr *args;
    Expr *next;           /* next item of a list */
    /* Set by semantic analysis */
    TypeRef type;
    struct Symbol *sym;   /* variable, array, constant, procedure */
    /* Set by code generation: a call evaluated before its expression
       (number of its temporary + 1) */
    unsigned char hoist;
};

/* ---------------------------------------------------------------- */

enum StmtKind {
    S_LABEL,        /* name: line number or label at the start of a line */
    S_LET,          /* a = b (explicit LET: flags & SF_LET) */
    S_CALL,         /* name, list = args; SF_CALL for the CALL form,
                       SF_CALLS too for CALLS */
    S_PRINT,        /* kw PRINT/LPRINT/WRITE, a = file number, b = USING
                       format, list = items and E_SEP separators */
    S_INPUT,        /* kw INPUT or LINE, a = file number, b = prompt,
                       op = separator after prompt, SF_SEMI = "INPUT ;",
                       list = variables */
    S_DATA,         /* list = E_STRING items (flags & 1: was quoted),
                       name = the raw text after DATA */
    S_READ,         /* list = variables */
    S_RESTORE,      /* name = label or 0 */
    S_IF,           /* a = condition; single-line: body, elseBody;
                       block form when SF_BLOCK */
    S_ELSEIF,       /* a */
    S_ELSE,
    S_END_IF,
    S_FOR,          /* a = variable, b = start, c = end, d = step or 0 */
    S_NEXT,         /* list = variables (may be empty) */
    S_DO,           /* op = KW_WHILE/KW_UNTIL or 0, a */
    S_LOOP,         /* op = KW_WHILE/KW_UNTIL or 0, a */
    S_WHILE,        /* a */
    S_WEND,
    S_SELECT,       /* a */
    S_CASE,         /* list = items; SF_ELSE for CASE ELSE */
    S_END_SELECT,
    S_GOTO,         /* name */
    S_GOSUB,        /* name */
    S_RETURN,       /* name or 0 */
    S_ON_GOTO,      /* a, kw GOTO/GOSUB, list = E_LABEL */
    S_EXIT,         /* kw FOR, DO, SUB, FUNCTION, DEF */
    S_END,          /* a = exit code or 0 */
    S_DIM,          /* kw DIM/REDIM, SF_SHARED, SF_PRESERVE, list = E_DECL */
    S_CONST,        /* list = E_CONST */
    S_DEFTYPE,      /* kw DEFINT..., list = E_LETTERS */
    S_SHARED,       /* list = E_DECL */
    S_STATIC,       /* list = E_DECL */
    S_COMMON,       /* SF_SHARED, name = block name or 0, list = E_DECL */
    S_TYPE,         /* name */
    S_TYPE_ELEM,    /* list = one E_DECL */
    S_END_TYPE,
    S_SUB,          /* name, list = params, SF_STATIC */
    S_FUNCTION,     /* name, suffix, list = params, SF_STATIC; b = E_DECL
                       with the type of the result (AS type) or 0 */
    S_END_SUB,
    S_END_FUNCTION,
    S_DECLARE,      /* kw SUB/FUNCTION, name, suffix, list = params,
                       SF_CDECL, alias, SF_PARAMS if a list was given; b
                       as S_FUNCTION */
    S_DEF_FN,       /* name, suffix, list = params, a = expression or 0
                       (block DEF FN) */
    S_END_DEF,
    S_ON_ERROR,     /* ON [LOCAL] ERROR: SF_LOCAL; kw GOTO (name = label,
                       "0" to disable) or RESUME (RESUME NEXT) */
    S_RESUME,       /* kw NEXT, or name = label, or neither (RESUME, RESUME 0) */
    S_OPEN,         /* a = file name, b = file number, c = LEN / record
                       length or 0; d = mode string (old form OPEN m$, n,
                       f$) or 0 (then op = mode | access << 8 | lock << 12,
                       as B$OPEN takes them); OPEN FOR ISAM: kw = KW_ISAM,
                       c = table name, d = E_VAR naming the TYPE (ival,
                       op: line, column of the end of the statement) */
    S_GET_PUT,      /* kw GET/PUT, a = file number, b = record or 0,
                       c = variable or 0 */
    S_LOCK,         /* kw LOCK/UNLOCK, a = file number, b = first record
                       or 0, c = last record (TO) or 0 */
    S_NAME,         /* NAME a AS b */
    S_MID,          /* MID$(a, b [, c]) = d */
    S_LSET,         /* kw LSET/RSET, a = b */
    S_FIELD,        /* FIELD a, list = E_RANGE items (a = width,
                       b = variable) */
    S_GRAPH,        /* kw PSET, PRESET, LINE, CIRCLE, PAINT, VIEW, WINDOW,
                       PALETTE, GET, PUT: a, b = E_COORD points or 0,
                       c = array (GET, PUT, PALETTE USING), list =
                       other arguments (E_NONE if omitted); op: LINE 1 = B,
                       2 = BF; PUT action (0 OR, 1 AND, 2 PRESET, 3 PSET,
                       4 XOR); VIEW/WINDOW 1 = SCREEN; VIEW PRINT and
                       PALETTE USING: KW_PRINT, KW_USING */
    S_EVENT,        /* kw KEY, TIMER, COM, PEN, PLAY, STRIG, UEVENT, EVENT;
                       a = event number or 0; op = KW_ON, KW_OFF, KW_STOP,
                       KW_LIST (KEY LIST) or KW_GOSUB (ON event GOSUB
                       name) */
    S_ISAM,         /* kw INSERT, UPDATE, RETRIEVE, DELETE, MOVEFIRST..,
                       SEEKEQ.., CREATEINDEX, DELETEINDEX, SETINDEX,
                       DELETETABLE, BEGINTRANS, COMMITTRANS, ROLLBACK,
                       CHECKPOINT: a = file number (DELETETABLE: database,
                       ROLLBACK: savepoint or 0), b = record variable or
                       index / table name or 0, c = CREATEINDEX unique,
                       list = keys (SEEKxx) or columns (CREATEINDEX);
                       ROLLBACK ALL: op = 1 */
    S_METHOD,       /* a = call of a method; line, col: where BC would want
                       the = of an assignment */
    S_CLASS,        /* name; op = 1: DECLARE CLASS; SF_MUSTOVERRIDE for
                       MUSTINHERIT */
    S_INHERITS,     /* name; op = 1: on the line of CLASS */
    S_MEMBERS,      /* fields of a class: list = E_DECL, SF_PRIVATE */
    S_END_CLASS,    /* op as S_CLASS */
    S_TRY,
    S_CATCH,        /* list = E_DECL of the variable (a: made by the
                       analysis) or 0; b = WHEN condition or 0 */
    S_FINALLY,
    S_END_TRY,
    S_THROW,        /* a = error number, object, or 0 */
    S_META,         /* name = "$DYNAMIC", "$STATIC", "$INCLUDE"; alias = file */
    S_GENERIC       /* kw, list = arguments (E_NONE for omitted ones);
                       WIDTH LPRINT n: op = KW_LPRINT */
};

enum {
    SF_LET = 1,
    SF_CALL = 2,
    SF_SEMI = 4,
    SF_BLOCK = 8,
    SF_ELSE = 16,
    SF_SHARED = 32,
    SF_PRESERVE = 64,
    SF_STATIC = 128,
    SF_CDECL = 256,
    SF_PARAMS = 512,
    SF_LOCAL = 1024,
    SF_CALLS = 2048,    /* CALLS: every argument passed as a far address */
    SF_SCAN = 4096,     /* classes: a declaration only (first reading of the
                           class, or DECLARE CLASS) */
    SF_PRIVATE = 8192,
    SF_SET = 16384,     /* SET a = b */
    /* S_SUB, S_FUNCTION, S_MEMBERS in a class */
    SF_OVERRIDABLE = 1,
    SF_OVERRIDES = 2,
    SF_MUSTOVERRIDE = 4,
    SF_PROTECTED = 8,
    SF_VIRTUAL = 7
};

struct Stmt {
    StmtKind kind;
    Keyword kw;
    int op;
    unsigned flags;
    int line;
    int col;
    const char *name;
    char suffix;
    const char *alias;
    Expr *a;
    Expr *b;
    Expr *c;
    Expr *d;
    Expr *list;
    Stmt *body;
    Stmt *elseBody;
    Stmt *next;
};

/*
 * Writes a compact S-expression form of a statement list (tests, /ZA).
 * Returns false if out (size bytes) was too small; the text is truncated.
 */
bool dumpStmts(const Stmt *s, char *out, int size);

} // namespace b16

#endif
