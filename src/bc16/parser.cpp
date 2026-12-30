#include <stdlib.h>
#include <string.h>

#include "parser.h"

namespace b16 {

/* ---------------------------------------------------------------- */
/* Keyword classes                                                    */
/* ---------------------------------------------------------------- */

static bool inList(Keyword k, const Keyword *list)
{
    for (; *list != KW_NONE; ++list)
        if (*list == k)
            return true;
    return false;
}

/* Reserved words usable as functions in expressions. */
static const Keyword functionKws[] = {
    KW_ABS, KW_ASC, KW_ATN, KW_BOF, KW_CCUR, KW_CDBL, KW_CHR_S, KW_CINT,
    KW_CLNG, KW_COMMAND_S, KW_COS, KW_CSNG, KW_CSRLIN, KW_CURDIR_S, KW_CVC,
    KW_CVD, KW_CVDMBF, KW_CVI, KW_CVL, KW_CVS, KW_CVSMBF, KW_DATE_S,
    KW_DIR_S, KW_ENVIRON_S, KW_EOF, KW_ERDEV, KW_ERDEV_S, KW_ERL, KW_ERR,
    KW_EXP, KW_FILEATTR, KW_FIX, KW_FRE, KW_FREEFILE, KW_GETINDEX_S,
    KW_HEX_S, KW_INKEY_S, KW_INP, KW_INPUT_S, KW_INSTR, KW_INT, KW_IOCTL_S,
    KW_LBOUND, KW_LCASE_S, KW_LEFT_S, KW_LEN, KW_LOC, KW_LOF, KW_LOG,
    KW_LPOS, KW_LTRIM_S, KW_MID_S, KW_MKC_S, KW_MKD_S, KW_MKDMBF_S,
    KW_MKI_S, KW_MKL_S, KW_MKS_S, KW_MKSMBF_S, KW_OCT_S, KW_PEEK, KW_PEN,
    KW_PLAY, KW_PMAP, KW_POINT, KW_POS, KW_RIGHT_S, KW_RND, KW_RTRIM_S,
    KW_SADD, KW_SAVEPOINT, KW_SCREEN, KW_SEEK, KW_SETMEM, KW_SGN, KW_SIN,
    KW_SPACE_S, KW_SPC, KW_SQR, KW_SSEG, KW_SSEGADD, KW_STACK, KW_STICK, KW_STR_S,
    KW_STRIG, KW_STRING_S, KW_TAB, KW_TAN, KW_TEXTCOMP, KW_TIME_S, KW_TIMER,
    KW_UBOUND, KW_UCASE_S, KW_VAL, KW_VARPTR, KW_VARPTR_S, KW_VARSEG,
    KW_NONE
};

/* Functions without arguments: BC 7.1 does not take parentheses after
   them (FREEFILE(1) and FREEFILE() are Syntax errors at the '(') */
static const Keyword noArgKws[] = {
    KW_COMMAND_S, KW_CSRLIN, KW_DATE_S, KW_ERDEV, KW_ERDEV_S, KW_ERL,
    KW_ERR, KW_FREEFILE, KW_INKEY_S, KW_SAVEPOINT, KW_STACK, KW_TIME_S,
    KW_TIMER,
    KW_NONE
};

/* Statements with the plain syntax KW [[#]arg] {, [[#]arg]}. */
static const Keyword genericKws[] = {
    KW_BEEP, KW_BLOAD, KW_BSAVE, KW_CHAIN, KW_CHDIR, KW_CHDRIVE, KW_CLEAR,
    KW_CLOSE, KW_CLS, KW_COLOR, KW_DRAW, KW_ENVIRON, KW_ERASE, KW_ERROR,
    KW_FILES, KW_KILL, KW_LOCATE, KW_MKDIR, KW_OUT, KW_PCOPY, KW_POKE,
    KW_RANDOMIZE, KW_RESET, KW_RMDIR, KW_RUN, KW_SCREEN, KW_SEEK, KW_SHELL,
    KW_SLEEP, KW_SOUND, KW_STACK, KW_STOP, KW_SWAP, KW_SYSTEM, KW_TROFF, KW_TRON,
    KW_WAIT, KW_WIDTH, KW_IOCTL,
    KW_NONE
};

/* ISAM statements (step 1.13), see isamStmt() */
static const Keyword isamKws[] = {
    KW_BEGINTRANS, KW_CHECKPOINT, KW_COMMITTRANS, KW_CREATEINDEX,
    KW_DELETE, KW_DELETEINDEX, KW_DELETETABLE, KW_INSERT, KW_MOVEFIRST,
    KW_MOVELAST, KW_MOVENEXT, KW_MOVEPREVIOUS, KW_RETRIEVE, KW_ROLLBACK,
    KW_SEEKEQ, KW_SEEKGE, KW_SEEKGT, KW_SETINDEX, KW_UPDATE,
    KW_NONE
};

static char upper(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

static bool sameName(const char *a, const char *b)
{
    for (; *a && *b; ++a, ++b)
        if (upper(*a) != upper(*b))
            return false;
    return *a == *b;
}

static bool startsWithFn(const char *name)
{
    return upper(name[0]) == 'F' && upper(name[1]) == 'N';
}

/* ---------------------------------------------------------------- */
/* Basics                                                             */
/* ---------------------------------------------------------------- */

Parser::Parser(Lexer &lx, Diag &diag)
    : lx_(lx), diag_(diag), err_(false), lineIf_(0), selectPending_(false),
      inType_(false), typeSkip_(false), depth_(0), subs_(0), include_(0),
      pending_(0), scan_(SCAN_NONE), scanBody_(false), inClass_(false),
      class_(0), nclasses_(0),
      propArena_(0), propName_(0), propList_(0), propType_(0), propFlags_(0)
{
}

Parser::~Parser()
{
    while (subs_) {
        SubName *n = subs_->next;
        free(subs_);
        subs_ = n;
    }
    delete propArena_;
}

bool Parser::accept(TokKind k)
{
    if (!is(k))
        return false;
    advance();
    return true;
}

bool Parser::acceptKw(Keyword k)
{
    if (!isKw(k))
        return false;
    advance();
    return true;
}

bool Parser::atEndOfStatement() const
{
    TokKind k = tok().kind;
    if (k == T_EOL || k == T_EOF || k == T_COLON || k == T_COMMENT)
        return true;
    return lineIf_ > 0 && isKw(KW_ELSE);
}

void Parser::error(DiagCode code)
{
    errorAt(tok().line, tok().col, code);
}

void Parser::errorAt(int line, int col, DiagCode code)
{
    if (!err_)
        diag_.report(line, col, code);
    err_ = true;
}

Expr *Parser::newExpr(ExprKind kind)
{
    static Expr dummy;
    Expr *e = (Expr *)arena_.alloc(sizeof(Expr));
    if (!e) {
        error(D_OUT_OF_MEMORY);
        memset(&dummy, 0, sizeof dummy);
        return &dummy;
    }
    e->kind = kind;
    e->line = tok().line;
    e->col = tok().col;
    return e;
}

Stmt *Parser::newStmt(StmtKind kind)
{
    static Stmt dummy;
    Stmt *s = (Stmt *)arena_.alloc(sizeof(Stmt));
    if (!s) {
        error(D_OUT_OF_MEMORY);
        memset(&dummy, 0, sizeof dummy);
        return &dummy;
    }
    s->kind = kind;
    s->line = tok().line;
    s->col = tok().col;
    return s;
}

const char *Parser::copyText(const Token &t)
{
    const char *p = arena_.copy(t.text, t.len);
    if (!p) {
        error(D_OUT_OF_MEMORY);
        return "";
    }
    return p;
}

void Parser::append(Expr *&head, Expr *&tail, Expr *e)
{
    if (!e)
        return;
    if (tail)
        tail->next = e;
    else
        head = e;
    tail = e;
}

/* ---------------------------------------------------------------- */
/* Blocks                                                             */
/* ---------------------------------------------------------------- */

void Parser::push(BlockKind kind)
{
    if (depth_ == MAX_BLOCKS) {
        error(D_OUT_OF_MEMORY);
        return;
    }
    Block &b = blocks_[depth_++];
    b.kind = kind;
    b.sawElse = false;
    b.part = 0;
    b.var[0] = '\0';
    b.suffix = 0;
}

bool Parser::popIf(BlockKind kind)
{
    if (depth_ == 0 || blocks_[depth_ - 1].kind != kind)
        return false;
    --depth_;
    return true;
}

int Parser::findBlock(BlockKind kind, bool stopAtProc) const
{
    for (int i = depth_ - 1; i >= 0; --i) {
        BlockKind k = blocks_[i].kind;
        if (k == kind)
            return i;
        if (stopAtProc && (k == B_SUB || k == B_FUNCTION || k == B_DEF))
            return -1;
    }
    return -1;
}

bool Parser::inProc() const
{
    return findBlock(B_SUB, false) >= 0 || findBlock(B_FUNCTION, false) >= 0 ||
           findBlock(B_DEF, false) >= 0;
}

void Parser::reportOpen(const Block &b)
{
    static const DiagCode codes[] = {
        D_FOR_WITHOUT_NEXT, D_DO_WITHOUT_LOOP, D_WHILE_WITHOUT_WEND,
        D_IF_WITHOUT_ENDIF, D_SELECT_WITHOUT_END, D_SUB_WITHOUT_END,
        D_SUB_WITHOUT_END, D_DEF_WITHOUT_END, D_CLASS_WITHOUT_END,
        D_PROP_WITHOUT_END, D_TRY_WITHOUT_END
    };
    diag_.report(tok().line, tok().col, codes[b.kind]);
}

/*
 * END SUB / END FUNCTION / END DEF: blocks still open inside the procedure
 * are reported and closed.
 */
void Parser::closeProc(BlockKind kind, DiagCode without)
{
    int i = depth_ - 1;
    while (i >= 0 && blocks_[i].kind != B_SUB && blocks_[i].kind != B_FUNCTION &&
           blocks_[i].kind != B_DEF)
        --i;
    bool match = i >= 0 && (blocks_[i].kind == kind ||
                            (kind != B_DEF && blocks_[i].kind != B_DEF));
    if (!match) {
        error(without);
        return;
    }
    while (depth_ - 1 > i)
        reportOpen(blocks_[--depth_]);
    --depth_;
}

void Parser::addSub(const char *name, NameKind kind, bool hidden)
{
    if (isName(name, (int)strlen(name), 1 << kind))
        return;
    SubName *n = (SubName *)malloc(sizeof(SubName));
    if (!n) {
        error(D_OUT_OF_MEMORY);
        return;
    }
    strncpy(n->name, name, NAME_SIZE - 1);
    n->name[NAME_SIZE - 1] = '\0';
    n->kind = (unsigned char)kind;
    n->hidden = hidden;
    n->cls = (unsigned char)(kind == N_CLASS ? ++nclasses_ :
                             kind == N_METHOD ? class_ : 0);
    n->base = 0;
    n->next = subs_;
    subs_ = n;
}

bool Parser::isSub(const char *name, int len) const
{
    return isName(name, len, (1 << N_SUB) | (1 << N_METHOD));
}

/* A name of one of the kinds (bits 1 << NameKind) */
bool Parser::isName(const char *name, int len, int kinds) const
{
    return findName(name, len, kinds) != 0;
}

Parser::SubName *Parser::findName(const char *name, int len, int kinds) const
{
    for (SubName *n = subs_; n; n = n->next) {
        if (!(kinds & (1 << n->kind)))
            continue;
        int i = 0;
        while (i < len && n->name[i] && upper(n->name[i]) == upper(name[i]))
            ++i;
        if (i == len && n->name[i] == '\0' &&
            (n->kind != N_METHOD || knowsMethod(n)))
            return n;
    }
    return 0;
}

/* ---------------------------------------------------------------- */
/* Lines                                                              */
/* ---------------------------------------------------------------- */

static void link(Stmt *&head, Stmt *&tail, Stmt *s)
{
    if (!s)
        return;
    if (tail)
        tail->next = s;
    else
        head = s;
    while (s->next)
        s = s->next;
    tail = s;
}

bool Parser::parseLine(Stmt **out)
{
    *out = 0;
    arena_.reset();
    err_ = false;
    pending_ = 0;
    if (scan_ == SCAN_START) {
        /* the lines of the class are read twice */
        lx_.mark();
        diag_.mute(true);
        scan_ = SCAN_ON;
    } else if (scan_ == SCAN_BACK) {
        lx_.rewind();
        diag_.mute(false);
        scan_ = SCAN_NONE;
    }
    advance();
    if (scan_ == SCAN_ON && is(T_EOF)) {
        /* no END CLASS: reported by the second reading */
        scan_ = SCAN_BACK;
        scanBody_ = false;
        Stmt *end = newStmt(S_END_CLASS);
        end->flags = SF_SCAN;
        *out = err_ ? 0 : end;
        return true;
    }

    if (is(T_EOF)) {
        if (inType_)
            error(D_TYPE_EOF);
        while (depth_ > 0)
            reportOpen(blocks_[--depth_]);
        return false;
    }

    Stmt *head = 0, *tail = 0;

    if (inType_) {
        typeLine(head, tail);
        *out = head;
        return true;
    }

    if (inClassBody()) {
        classLine(head, tail);
        *out = head;
        return true;
    }

    /* Line number or label */
    if (tok().bol && (is(T_NUMBER) || (is(T_IDENT) && lx_.peek().kind == T_COLON))) {
        if (selectPending_)
            error(D_STMTS_BEFORE_CASE);
        Stmt *s = newStmt(S_LABEL);
        s->name = copyText(tok());
        if (is(T_IDENT) && tok().suffix) {
            /* "A$:" is not a label: let the statement parser complain. */
            error(D_SYNTAX);
        }
        link(head, tail, s);
        advance();
    }

    if (!err_)
        link(head, tail, statementList(false));

    if (err_) {
        while (!is(T_EOL) && !is(T_EOF))
            advance();
    }
    *out = head;
    return true;
}

/*
 * Statements separated by ':' up to the end of the line (or, in a
 * single-line IF, up to its ELSE).
 */
Stmt *Parser::statementList(bool inLineIf)
{
    Stmt *head = 0, *tail = 0;

    while (!err_) {
        if (is(T_EOL) || is(T_EOF))
            break;
        if (inLineIf && isKw(KW_ELSE))
            break;
        if (accept(T_COLON))
            continue;
        if (is(T_COMMENT)) {
            comment(head, tail);
            continue;
        }

        if (selectPending_ && !isKw(KW_CASE) && !isKw(KW_END)) {
            error(D_STMTS_BEFORE_CASE);
            break;
        }

        Stmt *s = statement();
        if (err_)
            break;
        link(head, tail, s);

        /* ELSE in a block IF may be followed by a statement directly. */
        if (s && s->kind == S_ELSE && !atEndOfStatement())
            continue;
        if (s && s->kind == S_TYPE)
            break;
        if (!atEndOfStatement()) {
            error(D_SYNTAX);
            break;
        }
    }
    return head;
}

/* Metacommands live in comments: REM $INCLUDE: 'file', ' $DYNAMIC */
void Parser::comment(Stmt *&head, Stmt *&tail)
{
    const char *p = tok().text;
    const char *end = p + tok().len;
    int line = tok().line, col = tok().col;
    advance();

    while (p < end && (*p == ' ' || *p == '\t'))
        ++p;
    if (p >= end || *p != '$')
        return;
    const char *name = p++;
    while (p < end && ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')))
        ++p;
    int n = (int)(p - name);

    static const char *const metas[] = { "$DYNAMIC", "$STATIC", "$INCLUDE" };
    int which = -1;
    for (int i = 0; i < 3; ++i) {
        const char *m = metas[i];
        int j = 0;
        while (j < n && m[j] && upper(name[j]) == m[j])
            ++j;
        if (j == n && m[j] == '\0')
            which = i;
    }
    if (which < 0)
        return;

    Stmt *s = (Stmt *)arena_.alloc(sizeof(Stmt));
    if (!s) {
        error(D_OUT_OF_MEMORY);
        return;
    }
    s->kind = S_META;
    s->line = line;
    s->col = col;
    s->name = metas[which];

    if (which == 2) {
        /* $INCLUDE: 'file' */
        while (p < end && (*p == ' ' || *p == '\t'))
            ++p;
        if (p < end && *p == ':')
            ++p;
        while (p < end && (*p == ' ' || *p == '\t'))
            ++p;
        if (p >= end || *p != '\'') {
            errorAt(line, col, D_SYNTAX);
            return;
        }
        const char *f = ++p;
        while (p < end && *p != '\'')
            ++p;
        s->alias = arena_.copy(f, (int)(p - f));
        if (s->alias && include_) {
            /* The file is read from the next line on. */
            Source *src = include_->open(s->alias);
            if (!src) {
                errorAt(line, col, D_INCLUDE_ACCESS);
                return;
            }
            if (!lx_.pushSource(src, s->alias)) {
                errorAt(line, col, D_INCLUDE_NESTING);
                return;
            }
        }
    }
    link(head, tail, s);
}

/* A line inside TYPE ... END TYPE: "name AS type" or END TYPE. */
void Parser::typeLine(Stmt *&head, Stmt *&tail)
{
    while (!is(T_EOL) && !is(T_EOF)) {
        if (accept(T_COLON))
            continue;
        if (is(T_COMMENT)) {
            comment(head, tail);
            continue;
        }
        if (isKw(KW_END) && lx_.peek().kind == T_KEYWORD &&
            lx_.peek().keyword == KW_TYPE) {
            link(head, tail, newStmt(S_END_TYPE));
            advance();
            advance();
            inType_ = false;
            typeSkip_ = false;
            break;
        }
        if (typeSkip_) {
            advance();
            continue;
        }
        if (!is(T_IDENT) && !is(T_KEYWORD)) {
            error(D_IDENT_EXPECTED);
        } else {
            Expr *d = newExpr(E_DECL);
            d->name = copyText(tok());
            d->suffix = tok().suffix;
            advance();
            if (!isKw(KW_AS)) {
                error(D_AS_MISSING);
                diag_.report(tok().line, tok().col, D_TYPE_SKIPPING);
                typeSkip_ = true;
                err_ = false;
                continue;
            }
            typeClause(d, false);
            Stmt *s = newStmt(S_TYPE_ELEM);
            s->list = d;
            if (!err_)
                link(head, tail, s);
            if (!err_ && !is(T_EOL) && !is(T_EOF) && !is(T_COLON) &&
                !is(T_COMMENT))
                error(D_SYNTAX);
        }
        if (err_)
            break;
    }
    if (err_) {
        while (!is(T_EOL) && !is(T_EOF))
            advance();
    }
}

/* ---------------------------------------------------------------- */
/* Statements                                                         */
/* ---------------------------------------------------------------- */

Stmt *Parser::statement()
{
    if (is(T_IDENT)) {
        if (isSub(tok().text, tok().len) && !tok().suffix &&
            lx_.peek().kind != T_EQ)
            return implicitCall();
        /* new words, only where BC gives an error */
        if (lineIf_ == 0 && classHeading())
            return classStmt(false);
        if (word("SET") && lx_.peek().kind == T_IDENT) {
            advance();
            return assignment(SF_SET);
        }
        Stmt *t;
        if (tryStmt(&t))
            return t;
        return assignment(0);
    }
    if (is(T_KEYWORD))
        return keywordStatement();
    error(D_STMT_UNRECOGNIZABLE);
    return 0;
}

Stmt *Parser::keywordStatement()
{
    Keyword kw = tok().keyword;

    if (lineIf_ > 0 && kw == KW_ELSEIF) {
        error(D_SYNTAX);
        return 0;
    }

    switch (kw) {
    case KW_LET:
        advance();
        return assignment(SF_LET);
    case KW_PRINT:
    case KW_LPRINT:
    case KW_WRITE:
        return printStmt();
    case KW_OPEN:
        return openStmt();
    case KW_WIDTH:
        if (lx_.peek().kind == T_KEYWORD && lx_.peek().keyword == KW_LPRINT) {
            /* WIDTH LPRINT n: op = KW_LPRINT */
            Stmt *s = newStmt(S_GENERIC);
            s->kw = KW_WIDTH;
            s->op = KW_LPRINT;
            advance();
            advance();
            s->list = expr();
            return err_ ? 0 : s;
        }
        return genericStmt();
    case KW_GET:
    case KW_PUT:
        return getPutStmt();
    case KW_LOCK:
    case KW_UNLOCK:
        return lockStmt();
    case KW_MID_S:
        return midStmt();
    case KW_PLAY: {
        /* PLAY ON / OFF / STOP: event trapping */
        const Token &n = lx_.peek();
        if (n.kind == T_KEYWORD && (n.keyword == KW_ON ||
                                    n.keyword == KW_OFF ||
                                    n.keyword == KW_STOP))
            return eventStmt();
        return genericStmt();
    }
    case KW_KEY: {
        /* KEY n, s$ (a function key), else an event statement */
        const Token &n = lx_.peek();
        if (n.kind != T_LPAREN && !(n.kind == T_KEYWORD &&
                                    (n.keyword == KW_ON ||
                                     n.keyword == KW_OFF ||
                                     n.keyword == KW_LIST)))
            return genericStmt();
        return eventStmt();
    }
    case KW_TIMER:
    case KW_COM:
    case KW_PEN:
    case KW_STRIG:
    case KW_UEVENT:
    case KW_EVENT:
        return eventStmt();
    case KW_RUN:
        if (lx_.peek().kind == T_NUMBER) {
            /* RUN line: name = the line number */
            Stmt *s = newStmt(S_GENERIC);
            s->kw = KW_RUN;
            advance();
            s->name = label();
            return err_ ? 0 : s;
        }
        return genericStmt();
    case KW_LSET:
    case KW_RSET: {
        /* LSET|RSET variable = expr */
        Stmt *s = newStmt(S_LSET);
        s->kw = kw;
        advance();
        s->a = lvalue();
        if (err_)
            return 0;
        if (!accept(T_EQ)) {
            error(D_EQUAL_MISSING);
            return 0;
        }
        s->b = expr();
        return err_ ? 0 : s;
    }
    case KW_FIELD:
        return fieldStmt();
    case KW_NAME: {
        /* NAME old AS new */
        Stmt *s = newStmt(S_NAME);
        advance();
        s->a = expr();
        if (err_)
            return 0;
        if (!acceptKw(KW_AS)) {
            error(D_AS_MISSING);
            return 0;
        }
        s->b = expr();
        return err_ ? 0 : s;
    }
    case KW_INPUT:
        return inputStmt(KW_INPUT);
    case KW_LINE:
        if (lx_.peek().kind == T_KEYWORD && lx_.peek().keyword == KW_INPUT) {
            advance();
            return inputStmt(KW_LINE);
        }
        return graphStmt();
    case KW_PSET:
    case KW_PRESET:
    case KW_CIRCLE:
    case KW_PAINT:
    case KW_VIEW:
    case KW_WINDOW:
    case KW_PALETTE:
        return graphStmt();
    case KW_DATA:
        return dataStmt();
    case KW_READ: {
        Stmt *s = newStmt(S_READ);
        advance();
        s->list = lvalueList();
        return s;
    }
    case KW_RESTORE: {
        Stmt *s = newStmt(S_RESTORE);
        advance();
        if (!atEndOfStatement())
            s->name = label();
        return s;
    }
    case KW_IF:
        return ifStmt();
    case KW_ELSEIF: {
        Stmt *s = newStmt(S_ELSEIF);
        if (depth_ == 0 || blocks_[depth_ - 1].kind != B_IF ||
            blocks_[depth_ - 1].sawElse) {
            error(D_ELSEIF_WITHOUT_IF);
            return 0;
        }
        advance();
        s->a = expr();
        if (!err_ && !acceptKw(KW_THEN))
            error(D_THEN_MISSING);
        return s;
    }
    case KW_ELSE: {
        Stmt *s = newStmt(S_ELSE);
        if (depth_ == 0 || blocks_[depth_ - 1].kind != B_IF ||
            blocks_[depth_ - 1].sawElse) {
            error(D_ELSE_WITHOUT_IF);
            return 0;
        }
        blocks_[depth_ - 1].sawElse = true;
        advance();
        return s;
    }
    case KW_ENDIF: {
        /* BC 7.1 reads ENDIF as END IF. */
        Stmt *s = newStmt(S_END_IF);
        if (!popIf(B_IF)) {
            error(D_ENDIF_WITHOUT_IF);
            return 0;
        }
        advance();
        return s;
    }
    case KW_END:
        return endStmt();
    case KW_FOR:
        return forStmt();
    case KW_NEXT:
        return nextStmt();
    case KW_DO:
        return doLoop(S_DO);
    case KW_LOOP:
        return doLoop(S_LOOP);
    case KW_WHILE: {
        Stmt *s = newStmt(S_WHILE);
        advance();
        s->a = expr();
        push(B_WHILE);
        return s;
    }
    case KW_WEND: {
        Stmt *s = newStmt(S_WEND);
        if (!popIf(B_WHILE)) {
            error(D_WEND_WITHOUT_WHILE);
            return 0;
        }
        advance();
        return s;
    }
    case KW_SELECT:
        return selectStmt();
    case KW_CASE:
        return caseStmt();
    case KW_GOTO:
        return jumpStmt(S_GOTO);
    case KW_GOSUB:
        return jumpStmt(S_GOSUB);
    case KW_RETURN: {
        Stmt *s = newStmt(S_RETURN);
        advance();
        if (!atEndOfStatement())
            s->name = label();
        return s;
    }
    case KW_ON:
        return onStmt();
    case KW_RESUME: {
        /* RESUME [0 | NEXT | label] */
        Stmt *s = newStmt(S_RESUME);
        advance();
        if (isKw(KW_NEXT)) {
            s->kw = KW_NEXT;
            advance();
        } else if (!atEndOfStatement()) {
            s->name = label();
            if (err_)
                return 0;
            if (strcmp(s->name, "0") == 0)
                s->name = 0;
        }
        return s;
    }
    case KW_EXIT:
        return exitStmt();
    case KW_DIM:
    case KW_REDIM:
        return dimStmt();
    case KW_CONST:
        return constStmt();
    case KW_DEFCUR:
    case KW_DEFDBL:
    case KW_DEFINT:
    case KW_DEFLNG:
    case KW_DEFSNG:
    case KW_DEFSTR:
        return defTypeStmt();
    case KW_SHARED:
        if (findBlock(B_SUB, false) < 0 && findBlock(B_FUNCTION, false) < 0) {
            error(D_SUBPROGRAM_ERROR);
            return 0;
        }
        return declListStmt(S_SHARED);
    case KW_STATIC:
        if (!inProc()) {
            error(D_SUBPROGRAM_ERROR);
            return 0;
        }
        return declListStmt(S_STATIC);
    case KW_COMMON:
        return commonStmt();
    case KW_TYPE:
        return typeStmt();
    case KW_SUB:
        return procStmt(S_SUB);
    case KW_FUNCTION:
        return procStmt(S_FUNCTION);
    case KW_DECLARE:
        return declareStmt();
    case KW_DEF:
        return defFnStmt();
    case KW_CALL:
    case KW_CALLS:
        return callStmt();
    case KW_OPTION:
        return optionStmt();
    case KW_ERR:
    case KW_DATE_S:
    case KW_TIME_S: {
        /* ERR = n, DATE$ = d$, TIME$ = t$ */
        Stmt *s = newStmt(S_LET);
        Expr *e = newExpr(E_BUILTIN);
        e->kw = kw;
        advance();
        s->a = e;
        if (!accept(T_EQ)) {
            error(D_EQUAL_MISSING);
            return 0;
        }
        s->b = expr();
        return s;
    }
    default:
        break;
    }

    if (inList(kw, genericKws))
        return genericStmt();
    if (inList(kw, isamKws))
        return isamStmt();
    if (kw == KW_SIGNAL) {
        /* SIGNAL(n) ON|OFF|STOP: OS/2 only, rejected by BC 7.1 for DOS */
        error(D_FEATURE_UNAVAILABLE);
        return 0;
    }
    error(D_STMT_UNRECOGNIZABLE);
    return 0;
}

Stmt *Parser::assignment(unsigned flags)
{
    Stmt *s = newStmt(S_LET);
    s->flags = flags;
    s->a = lvalue();
    if (err_)
        return 0;
    if (!accept(T_EQ)) {
        if (!flags && s->a && (s->a->kind == E_FIELD ||
                               strchr(s->a->name, '.')))
            return methodCall(s);
        Token name;
        name.kind = T_IDENT;
        name.suffix = s->a ? s->a->suffix : 0;
        name.text = s->a ? s->a->name : 0;
        name.len = name.text ? (int)strlen(name.text) : 0;
        if (!flags && s->a && s->a->kind == E_INDEX && s->a->args &&
            !s->a->args->next && isWord(name, "THROW")) {
            /* THROW (n) ... */
            Expr *p = newExpr(E_PAREN);
            p->a = s->a->args;
            finish(p);
            pending_ = p;
            s->kind = S_THROW;
            s->a = expr();
            pending_ = 0;
            return err_ ? 0 : s;
        }
        error(D_EQUAL_MISSING);
        return 0;
    }
    s->b = expr();
    return s;
}

Stmt *Parser::implicitCall()
{
    Stmt *s = newStmt(S_CALL);
    s->name = copyText(tok());
    advance();
    if (!atEndOfStatement())
        s->list = argList(false);
    return s;
}

/*
 * CALL name [(args)] and CALLS name [(args)]. CALLS takes neither empty
 * parentheses nor whole arrays (BC: Syntax error at the ')').
 */
Stmt *Parser::callStmt()
{
    Stmt *s = newStmt(S_CALL);
    s->flags = SF_CALL;
    bool calls = isKw(KW_CALLS);
    if (calls)
        s->flags |= SF_CALLS;
    advance();
    if (!is(T_IDENT)) {
        error(D_SUB_NAME_ILLEGAL);
        return 0;
    }
    s->name = copyText(tok());
    advance();
    if (accept(T_LPAREN)) {
        if (calls && is(T_RPAREN)) {
            error(D_SYNTAX);
            return 0;
        }
        if (!is(T_RPAREN))
            s->list = argList(false);
        for (Expr *a = s->list; calls && a && !err_; a = a->next)
            if (a->kind == E_INDEX && !a->args)
                errorAt(a->line, a->col + (int)strlen(a->name) +
                                 (a->suffix ? 1 : 0) + 1, D_SYNTAX);
        if (!err_ && !accept(T_RPAREN))
            error(D_RPAREN_MISSING);
        if (!err_ && !calls && is(T_DOT)) {
            /* CALL a(1).m(args) */
            Expr *e = newExpr(E_INDEX);
            e->name = s->name;
            e->args = s->list;
            s->kind = S_METHOD;
            s->list = 0;
            s->a = postfix(e);
        }
    }
    return err_ ? 0 : s;
}

Stmt *Parser::printStmt()
{
    Stmt *s = newStmt(S_PRINT);
    s->kw = tok().keyword;
    advance();

    if (s->kw != KW_LPRINT && is(T_HASH)) {
        advance();
        s->a = expr();
        if (err_)
            return 0;
        s->a->hash = 1;
        if (!atEndOfStatement() && !accept(T_COMMA)) {
            error(D_SYNTAX);
            return 0;
        }
    }
    if (s->kw == KW_WRITE) {
        /* WRITE [#n,] [expr {{, | ;} expr}]: no trailing separator */
        Expr *head = 0, *tail = 0;
        if (!atEndOfStatement()) {
            for (;;) {
                append(head, tail, expr());
                if (err_ || (!is(T_SEMICOLON) && !is(T_COMMA)))
                    break;
                Expr *sep = newExpr(E_SEP);
                sep->op = tok().kind;
                advance();
                append(head, tail, sep);
            }
        }
        s->list = head;
        return err_ ? 0 : s;
    }
    if (acceptKw(KW_USING)) {
        s->b = expr();
        if (err_)
            return 0;
        if (!accept(T_SEMICOLON)) {
            error(D_SYNTAX);
            return 0;
        }
        /* at least one item, one separator between items (BC 7.1) */
        Expr *head = 0, *tail = 0;
        for (;;) {
            append(head, tail, expr());
            if (err_ || (!is(T_SEMICOLON) && !is(T_COMMA)))
                break;
            Expr *sep = newExpr(E_SEP);
            sep->op = tok().kind;
            advance();
            append(head, tail, sep);
            if (atEndOfStatement())
                break;
        }
        s->list = head;
        return err_ ? 0 : s;
    }

    Expr *head = 0, *tail = 0;
    while (!err_ && !atEndOfStatement()) {
        if (is(T_SEMICOLON) || is(T_COMMA)) {
            Expr *sep = newExpr(E_SEP);
            sep->op = tok().kind;
            advance();
            append(head, tail, sep);
        } else {
            append(head, tail, expr());
        }
    }
    s->list = head;
    return s;
}

/*
 * INPUT [;] ["prompt" {; | ,}] variables
 * INPUT #n, variables
 * LINE INPUT [;] ["prompt" ;] variable / LINE INPUT #n, variable
 */
Stmt *Parser::inputStmt(Keyword kw)
{
    Stmt *s = newStmt(S_INPUT);
    s->kw = kw;
    advance();                              /* INPUT */

    if (is(T_HASH)) {
        advance();
        s->a = expr();
        if (err_)
            return 0;
        s->a->hash = 1;
        if (!accept(T_COMMA)) {
            error(D_SYNTAX);
            return 0;
        }
    } else {
        if (accept(T_SEMICOLON))
            s->flags |= SF_SEMI;
        if (is(T_STRING)) {
            TokKind after = lx_.peek().kind;
            if (after == T_SEMICOLON || after == T_COMMA) {
                s->b = primary();
                s->op = tok().kind;
                advance();
            }
        }
    }
    s->list = lvalueList();
    return s;
}

/* [#]n: a file number */
Expr *Parser::fileNumber()
{
    bool hash = accept(T_HASH);
    Expr *e = expr();
    if (e && hash)
        e->hash = 1;
    return err_ ? 0 : e;
}

/*
 * OPEN file [FOR mode] [ACCESS access] [lock] AS [#]n [LEN = reclen]
 * OPEN mode$, [#]n, file [, reclen]
 * The new form's mode, access and lock are coded as B$OPEN takes them:
 * mode INPUT 1, OUTPUT 2, RANDOM 4 (the default), APPEND 8, BINARY 32;
 * access READ 1, WRITE 2, READ WRITE 3; lock LOCK READ WRITE 1,
 * LOCK WRITE 2, LOCK READ 3, SHARED 4 (BC 7.1 output).
 */
Stmt *Parser::openStmt()
{
    Stmt *s = newStmt(S_OPEN);
    advance();
    Expr *first = expr();
    if (err_)
        return 0;
    if (accept(T_COMMA)) {
        s->d = first;
        s->b = fileNumber();
        if (err_)
            return 0;
        if (!accept(T_COMMA)) {
            error(D_COMMA_MISSING);
            return 0;
        }
        s->a = expr();
        if (!err_ && accept(T_COMMA))
            s->c = expr();
        return err_ ? 0 : s;
    }
    s->a = first;
    int mode = 4, access = 0, lock = 0;
    if (acceptKw(KW_FOR)) {
        Keyword m = is(T_KEYWORD) ? tok().keyword : KW_NONE;
        switch (m) {
        case KW_INPUT:  mode = 1; break;
        case KW_OUTPUT: mode = 2; break;
        case KW_RANDOM: mode = 4; break;
        case KW_APPEND: mode = 8; break;
        case KW_BINARY: mode = 32; break;
        case KW_ISAM:
            return openIsam(s);
        default:
            error(D_SYNTAX);
            return 0;
        }
        advance();
    }
    if (acceptKw(KW_ACCESS)) {
        if (acceptKw(KW_READ))
            access = acceptKw(KW_WRITE) ? 3 : 1;
        else if (acceptKw(KW_WRITE))
            access = 2;
        else {
            error(D_SYNTAX);
            return 0;
        }
    }
    if (acceptKw(KW_SHARED)) {
        lock = 4;
    } else if (acceptKw(KW_LOCK)) {
        if (acceptKw(KW_READ))
            lock = acceptKw(KW_WRITE) ? 1 : 3;
        else if (acceptKw(KW_WRITE))
            lock = 2;
        else {
            error(D_SYNTAX);
            return 0;
        }
    }
    if (!acceptKw(KW_AS)) {
        error(D_AS_MISSING);
        return 0;
    }
    s->b = fileNumber();
    if (err_)
        return 0;
    if (acceptKw(KW_LEN)) {
        if (!accept(T_EQ)) {
            error(D_EQUAL_MISSING);
            return 0;
        }
        s->c = expr();
    }
    s->op = mode | access << 8 | lock << 12;
    return err_ ? 0 : s;
}

/*
 * OPEN database$ FOR ISAM type table$ AS [#]n (after FOR): no ACCESS,
 * lock or LEN clause (BC: Syntax error).
 */
Stmt *Parser::openIsam(Stmt *s)
{
    s->kw = KW_ISAM;
    advance();
    if (!is(T_IDENT)) {
        error(D_IDENT_EXPECTED);
        return 0;
    }
    Expr *t = newExpr(E_VAR);
    t->name = copyText(tok());
    t->suffix = tok().suffix;
    advance();
    s->d = t;
    s->c = expr();
    if (err_)
        return 0;
    if (!acceptKw(KW_AS)) {
        error(D_AS_MISSING);
        return 0;
    }
    s->b = fileNumber();
    /* where BC reports "Type not valid for ISAM open" */
    t->ival = tok().line;
    s->op = tok().col;
    return err_ ? 0 : s;
}

/* A comma between arguments, else Comma missing */
bool Parser::needComma()
{
    if (accept(T_COMMA))
        return true;
    error(D_COMMA_MISSING);
    return false;
}

/*
 * The ISAM statements (BC 7.1 syntax):
 *   INSERT|UPDATE|RETRIEVE [#]n, record
 *   DELETE|MOVEFIRST|MOVELAST|MOVENEXT|MOVEPREVIOUS [#]n
 *   SEEKEQ|SEEKGE|SEEKGT [#]n, key {, key}
 *   CREATEINDEX [#]n, index$, unique, column$ {, column$}
 *   DELETEINDEX [#]n, index$       SETINDEX [#]n [, index$]
 *   DELETETABLE database$, table$
 *   BEGINTRANS, COMMITTRANS, CHECKPOINT, ROLLBACK [savepoint | ALL]
 * (ALL is not a reserved word: an identifier spelled ALL.)
 */
Stmt *Parser::isamStmt()
{
    Stmt *s = newStmt(S_ISAM);
    Keyword kw = tok().keyword;
    s->kw = kw;
    advance();
    switch (kw) {
    case KW_BEGINTRANS:
    case KW_COMMITTRANS:
    case KW_CHECKPOINT:
        return s;
    case KW_ROLLBACK:
        if (is(T_IDENT) && !tok().suffix && tok().len == 3 &&
            upper(tok().text[0]) == 'A' && upper(tok().text[1]) == 'L' &&
            upper(tok().text[2]) == 'L') {
            advance();
            s->op = 1;
        } else if (!atEndOfStatement()) {
            s->a = expr();
        }
        return err_ ? 0 : s;
    case KW_DELETETABLE:
        s->a = expr();
        if (!err_ && needComma())
            s->b = expr();
        return err_ ? 0 : s;
    default:
        break;
    }
    s->a = fileNumber();
    if (err_)
        return 0;
    switch (kw) {
    case KW_INSERT:
    case KW_UPDATE:
    case KW_RETRIEVE:
        if (needComma())
            s->b = lvalue();
        break;
    case KW_SEEKEQ:
    case KW_SEEKGE:
    case KW_SEEKGT:
        if (needComma())
            s->list = argList(false);
        break;
    case KW_CREATEINDEX:
        if (!needComma())
            break;
        s->b = expr();
        if (err_ || !needComma())
            break;
        s->c = expr();
        if (err_ || !needComma())
            break;
        s->list = argList(false);
        break;
    case KW_DELETEINDEX:
        if (needComma())
            s->b = expr();
        break;
    case KW_SETINDEX:
        if (accept(T_COMMA))
            s->b = expr();
        break;
    default:                                /* DELETE, MOVExxx */
        break;
    }
    return err_ ? 0 : s;
}

/* GET|PUT [#]n [, [record] [, variable]] (the file forms) */
Stmt *Parser::getPutStmt()
{
    Stmt *s = newStmt(S_GET_PUT);
    s->kw = tok().keyword;
    advance();
    if (is(T_LPAREN) || isKw(KW_STEP)) {
        /* GET (x1, y1)-(x2, y2), array / PUT (x, y), array [, action] */
        s->kind = S_GRAPH;
        s->a = coord();
        if (err_)
            return 0;
        if (s->kw == KW_GET) {
            if (!accept(T_MINUS)) {
                error(D_MINUS_MISSING);
                return 0;
            }
            s->b = coord();
            if (err_)
                return 0;
        }
        if (!accept(T_COMMA)) {
            error(D_COMMA_MISSING);
            return 0;
        }
        s->c = lvalue();
        if (err_)
            return 0;
        s->op = 4;                          /* XOR */
        if (s->kw == KW_PUT && accept(T_COMMA)) {
            static const Keyword actions[] = {
                KW_OR, KW_AND, KW_PRESET, KW_PSET, KW_XOR
            };
            int i = 0;
            while (i < 5 && !isKw(actions[i]))
                ++i;
            if (i == 5) {
                error(D_SYNTAX);
                return 0;
            }
            s->op = i;
            advance();
        }
        return s;
    }
    s->a = fileNumber();
    if (!err_ && accept(T_COMMA)) {
        if (!is(T_COMMA))
            s->b = expr();
        if (!err_ && accept(T_COMMA))
            s->c = lvalue();
    }
    return err_ ? 0 : s;
}

/* The (n) of KEY, TIMER, COM, PLAY and STRIG events (STRIG ON alone is
   the old form, which does nothing) */
bool Parser::eventSpec(Stmt *s, bool gosub)
{
    if (s->kw == KW_PEN || s->kw == KW_UEVENT || s->kw == KW_EVENT)
        return true;
    /* TIMER ON, PLAY ON: no number; KEY ON, STRIG ON: other statements */
    if (!gosub && (s->kw == KW_TIMER || s->kw == KW_PLAY))
        return true;
    if (!gosub && (s->kw == KW_STRIG || s->kw == KW_KEY) && !is(T_LPAREN))
        return true;
    if (!accept(T_LPAREN)) {
        error(D_LPAREN_MISSING);
        return false;
    }
    s->a = expr();
    if (err_)
        return false;
    if (!accept(T_RPAREN)) {
        error(D_RPAREN_MISSING);
        return false;
    }
    return true;
}

/* event ON | OFF | STOP; KEY ON | OFF | LIST; EVENT ON | OFF */
Stmt *Parser::eventStmt()
{
    Stmt *s = newStmt(S_EVENT);
    s->kw = tok().keyword;
    advance();
    if (!eventSpec(s, false))
        return 0;
    if (isKw(KW_ON) || isKw(KW_OFF) ||
        (isKw(KW_STOP) && s->kw != KW_EVENT &&
         !(s->kw == KW_KEY && !s->a)) ||
        (isKw(KW_LIST) && s->kw == KW_KEY && !s->a)) {
        s->op = tok().keyword;
        advance();
        return s;
    }
    error(D_SYNTAX);
    return 0;
}

/* [STEP] (x, y) */
Expr *Parser::coord()
{
    Expr *c = newExpr(E_COORD);
    if (acceptKw(KW_STEP))
        c->flags = 1;
    if (!accept(T_LPAREN)) {
        error(D_LPAREN_MISSING);
        return 0;
    }
    c->a = expr();
    if (err_)
        return 0;
    if (!accept(T_COMMA)) {
        error(D_COMMA_MISSING);
        return 0;
    }
    c->b = expr();
    if (err_)
        return 0;
    if (!accept(T_RPAREN)) {
        error(D_RPAREN_MISSING);
        return 0;
    }
    return c;
}

/* {, [expr]}: at most max items, E_NONE for an omitted one (not the last) */
Expr *Parser::optArgs(int max)
{
    Expr *head = 0, *tail = 0;
    int n = 0;
    while (accept(T_COMMA)) {
        if (++n > max) {
            error(D_SYNTAX);
            return 0;
        }
        if (is(T_COMMA)) {
            append(head, tail, newExpr(E_NONE));
            continue;
        }
        if (atEndOfStatement()) {
            error(D_SYNTAX);
            return 0;
        }
        append(head, tail, expr());
        if (err_)
            return 0;
    }
    return head;
}

/* [SCREEN] (x1, y1)-(x2, y2) of VIEW and WINDOW */
bool Parser::twoPoints(Stmt *s)
{
    if (acceptKw(KW_SCREEN))
        s->op = 1;
    s->a = coord();
    if (err_)
        return false;
    if (!accept(T_MINUS)) {
        error(D_MINUS_MISSING);
        return false;
    }
    s->b = coord();
    return !err_;
}

/*
 * PSET|PRESET p [, color]; LINE [p] - p [, [color] [, [B|BF] [, style]]];
 * CIRCLE p, r [, [color] [, [start] [, [end] [, aspect]]]];
 * PAINT p [, [paint] [, [border] [, background]]];
 * VIEW [[SCREEN] p-p [, [color] [, border]]]; VIEW PRINT [a TO b];
 * WINDOW [[SCREEN] p-p]; PALETTE [attribute, color]; PALETTE USING array
 */
Stmt *Parser::graphStmt()
{
    Stmt *s = newStmt(S_GRAPH);
    s->kw = tok().keyword;
    advance();
    switch (s->kw) {
    case KW_PSET:
    case KW_PRESET:
        s->a = coord();
        if (!err_)
            s->list = optArgs(1);
        break;
    case KW_LINE: {
        if (!is(T_MINUS)) {
            s->a = coord();
            if (err_)
                return 0;
        }
        if (!accept(T_MINUS)) {
            error(D_MINUS_MISSING);
            return 0;
        }
        s->b = coord();
        if (err_)
            return 0;
        Expr *head = 0, *tail = 0;
        if (!accept(T_COMMA))
            break;
        append(head, tail, is(T_COMMA) ? newExpr(E_NONE) : expr());
        if (!err_ && accept(T_COMMA)) {
            const Token &t = tok();
            if (t.kind == T_IDENT && !t.suffix && upper(t.text[0]) == 'B' &&
                (t.len == 1 || (t.len == 2 && upper(t.text[1]) == 'F'))) {
                s->op = tok().len == 1 ? 1 : 2;
                advance();
            } else if (!is(T_COMMA)) {
                error(D_SYNTAX);
                return 0;
            }
            if (accept(T_COMMA)) {
                append(head, tail, newExpr(E_NONE));
                append(head, tail, expr());
            }
        }
        s->list = head;
        break;
    }
    case KW_CIRCLE:
        s->a = coord();
        if (err_)
            return 0;
        if (!accept(T_COMMA)) {
            error(D_COMMA_MISSING);
            return 0;
        }
        s->list = expr();
        if (!err_)
            s->list->next = optArgs(4);
        break;
    case KW_PAINT:
        s->a = coord();
        if (!err_)
            s->list = optArgs(3);
        break;
    case KW_VIEW:
        if (acceptKw(KW_PRINT)) {
            s->op = KW_PRINT;
            if (atEndOfStatement())
                break;
            s->list = expr();
            if (err_)
                return 0;
            if (!acceptKw(KW_TO)) {
                error(D_SYNTAX);
                return 0;
            }
            s->list->next = expr();
            break;
        }
        if (atEndOfStatement())
            break;
        if (twoPoints(s))
            s->list = optArgs(2);
        break;
    case KW_WINDOW:
        if (!atEndOfStatement())
            twoPoints(s);
        break;
    case KW_PALETTE:
        if (acceptKw(KW_USING)) {
            s->op = KW_USING;
            s->c = lvalue();
            break;
        }
        if (atEndOfStatement())
            break;
        s->list = expr();
        if (err_)
            return 0;
        if (!accept(T_COMMA)) {
            error(D_COMMA_MISSING);
            return 0;
        }
        s->list->next = expr();
        break;
    default:
        break;
    }
    return err_ ? 0 : s;
}

/* MID$(variable, start [, length]) = expr */
Stmt *Parser::midStmt()
{
    Stmt *s = newStmt(S_MID);
    advance();
    if (!accept(T_LPAREN)) {
        error(D_SYNTAX);
        return 0;
    }
    s->a = lvalue();
    if (err_)
        return 0;
    if (!accept(T_COMMA)) {
        error(D_COMMA_MISSING);
        return 0;
    }
    s->b = expr();
    if (!err_ && accept(T_COMMA))
        s->c = expr();
    if (err_)
        return 0;
    if (!accept(T_RPAREN)) {
        error(D_RPAREN_MISSING);
        return 0;
    }
    if (!accept(T_EQ)) {
        error(D_EQUAL_MISSING);
        return 0;
    }
    s->d = expr();
    return err_ ? 0 : s;
}

/* FIELD [#]n, width AS variable {, width AS variable} */
Stmt *Parser::fieldStmt()
{
    Stmt *s = newStmt(S_FIELD);
    advance();
    s->a = fileNumber();
    if (err_)
        return 0;
    if (!accept(T_COMMA)) {
        error(D_COMMA_MISSING);
        return 0;
    }
    Expr *head = 0, *tail = 0;
    do {
        Expr *item = newExpr(E_RANGE);
        item->a = expr();
        if (err_)
            return 0;
        if (!acceptKw(KW_AS)) {
            error(D_AS_MISSING);
            return 0;
        }
        item->b = lvalue();
        if (err_)
            return 0;
        append(head, tail, item);
    } while (accept(T_COMMA));
    s->list = head;
    return s;
}

/* LOCK|UNLOCK [#]n [, [first] [TO last]] */
Stmt *Parser::lockStmt()
{
    Stmt *s = newStmt(S_LOCK);
    s->kw = tok().keyword;
    advance();
    s->a = fileNumber();
    if (!err_ && accept(T_COMMA)) {
        if (!isKw(KW_TO))
            s->b = expr();
        if (!err_ && acceptKw(KW_TO))
            s->c = expr();
    }
    return err_ ? 0 : s;
}

/* DATA items are raw text: unquoted items are trimmed, quoted ones kept. */
Stmt *Parser::dataStmt()
{
    Stmt *s = newStmt(S_DATA);
    const char *p;
    int len;
    lx_.rawStatement(&p, &len);
    const char *end = p + len;
    s->name = arena_.copy(p, len);          /* the text, for BC_DS */

    Expr *head = 0, *tail = 0;
    for (;;) {
        while (p < end && (*p == ' ' || *p == '\t'))
            ++p;
        Expr *item = newExpr(E_STRING);
        const char *start, *stop;
        if (p < end && *p == '"') {
            start = ++p;
            while (p < end && *p != '"')
                ++p;
            stop = p;
            item->flags = 1;
            while (p < end && *p != ',')
                ++p;
        } else {
            start = p;
            while (p < end && *p != ',')
                ++p;
            stop = p;
            while (stop > start && (stop[-1] == ' ' || stop[-1] == '\t'))
                --stop;
        }
        item->name = arena_.copy(start, (int)(stop - start));
        item->ival = (long)(stop - start);
        append(head, tail, item);
        if (p >= end)
            break;
        ++p;                                /* ',' */
    }
    s->list = head;
    advance();                              /* token after the raw text */
    return s;
}

Stmt *Parser::ifStmt()
{
    Stmt *s = newStmt(S_IF);
    advance();
    s->a = expr();
    if (err_)
        return 0;

    if (isKw(KW_GOTO)) {
        /* IF cond GOTO label [ELSE ...] */
        ++lineIf_;
        s->body = jumpStmt(S_GOTO);
        if (!err_ && acceptKw(KW_ELSE)) {
            s->flags |= SF_ELSE;
            s->elseBody = lineIfBranch();
        }
        --lineIf_;
        return s;
    }
    if (!acceptKw(KW_THEN)) {
        error(D_THEN_MISSING);
        return 0;
    }
    if (is(T_EOL) || is(T_EOF) || is(T_COMMENT)) {
        s->flags |= SF_BLOCK;
        push(B_IF);
        return s;
    }

    ++lineIf_;
    s->body = lineIfBranch();
    if (!err_ && acceptKw(KW_ELSE)) {
        s->flags |= SF_ELSE;
        s->elseBody = lineIfBranch();
    }
    --lineIf_;
    return s;
}

/* THEN or ELSE part of a single-line IF: a line number, or statements. */
Stmt *Parser::lineIfBranch()
{
    if (is(T_NUMBER)) {
        Stmt *g = newStmt(S_GOTO);
        g->name = copyText(tok());
        advance();
        return g;
    }
    return statementList(true);
}

Stmt *Parser::forStmt()
{
    Stmt *s = newStmt(S_FOR);
    advance();
    if (!is(T_IDENT) || lx_.peek().kind == T_LPAREN) {
        error(D_FOR_VAR_ILLEGAL);
        return 0;
    }
    Expr *v = newExpr(E_VAR);
    v->name = copyText(tok());
    v->suffix = tok().suffix;
    advance();
    s->a = v;
    if (!accept(T_EQ)) {
        error(D_EQUAL_MISSING);
        return 0;
    }
    s->b = expr();
    if (err_)
        return 0;
    if (!acceptKw(KW_TO)) {
        error(D_TO_MISSING);
        return 0;
    }
    s->c = expr();
    if (err_)
        return 0;
    if (acceptKw(KW_STEP))
        s->d = expr();
    if (err_)
        return 0;

    push(B_FOR);
    if (!err_) {
        Block &b = blocks_[depth_ - 1];
        strncpy(b.var, v->name, NAME_SIZE - 1);
        b.var[NAME_SIZE - 1] = '\0';
        b.suffix = v->suffix;
    }
    return s;
}

Stmt *Parser::nextStmt()
{
    Stmt *s = newStmt(S_NEXT);
    advance();

    if (atEndOfStatement()) {
        if (!popIf(B_FOR))
            error(D_NEXT_WITHOUT_FOR);
        return err_ ? 0 : s;
    }

    Expr *head = 0, *tail = 0;
    for (;;) {
        if (!is(T_IDENT)) {
            error(D_VAR_REQUIRED);
            return 0;
        }
        /*
         * The name must match the innermost FOR. The suffix is compared only
         * when both are given: whether I and I% are the same variable
         * depends on DEFxxx, which semantic analysis knows.
         */
        Block *b = depth_ > 0 && blocks_[depth_ - 1].kind == B_FOR
                       ? &blocks_[depth_ - 1] : 0;
        if (!b || !sameName(b->var, copyText(tok())) ||
            (b->suffix && tok().suffix && b->suffix != tok().suffix)) {
            error(D_NEXT_WITHOUT_FOR);
            return 0;
        }
        --depth_;
        Expr *v = newExpr(E_VAR);
        v->name = copyText(tok());
        v->suffix = tok().suffix;
        append(head, tail, v);
        advance();
        if (!accept(T_COMMA))
            break;
    }
    s->list = head;
    return s;
}

Stmt *Parser::doLoop(StmtKind kind)
{
    Stmt *s = newStmt(kind);
    if (kind == S_LOOP && !popIf(B_DO)) {
        error(D_LOOP_WITHOUT_DO);
        return 0;
    }
    advance();
    if (isKw(KW_WHILE) || isKw(KW_UNTIL)) {
        s->op = tok().keyword;
        advance();
        s->a = expr();
    }
    if (kind == S_DO && !err_)
        push(B_DO);
    return s;
}

Stmt *Parser::selectStmt()
{
    Stmt *s = newStmt(S_SELECT);
    advance();
    if (!acceptKw(KW_CASE)) {
        error(D_SYNTAX);
        return 0;
    }
    s->a = expr();
    if (err_)
        return 0;
    push(B_SELECT);
    selectPending_ = true;
    return s;
}

/* CASE ELSE | CASE item {, item}; item = expr [TO expr] | [IS] relop expr */
Stmt *Parser::caseStmt()
{
    Stmt *s = newStmt(S_CASE);
    if (depth_ == 0 || blocks_[depth_ - 1].kind != B_SELECT) {
        error(D_CASE_WITHOUT_SELECT);
        return 0;
    }
    selectPending_ = false;
    advance();
    if (acceptKw(KW_ELSE)) {
        s->flags |= SF_ELSE;
        return s;
    }

    Expr *head = 0, *tail = 0;
    for (;;) {
        /* BC requires IS before a relational operator: CASE < 3 fails. */
        if (acceptKw(KW_IS)) {
            TokKind k = tok().kind;
            if (!(k == T_EQ || k == T_NE || k == T_LT || k == T_LE ||
                  k == T_GT || k == T_GE)) {
                error(D_SYNTAX);
                return 0;
            }
            Expr *e = newExpr(E_CASE_IS);
            e->op = k;
            advance();
            e->a = additive();
            append(head, tail, e);
        } else {
            Expr *e = expr();
            if (!err_ && acceptKw(KW_TO)) {
                Expr *r = newExpr(E_RANGE);
                r->a = e;
                r->b = expr();
                e = r;
            }
            append(head, tail, e);
        }
        if (err_ || !accept(T_COMMA))
            break;
    }
    s->list = head;
    return s;
}

const char *Parser::label()
{
    if (is(T_NUMBER) || (is(T_IDENT) && !tok().suffix)) {
        const char *n = copyText(tok());
        advance();
        return n;
    }
    error(D_LABEL_MISSING);
    return 0;
}

Stmt *Parser::jumpStmt(StmtKind kind)
{
    Stmt *s = newStmt(kind);
    advance();
    s->name = label();
    return err_ ? 0 : s;
}

/* ON expr GOTO|GOSUB label {, label} */
Stmt *Parser::onStmt()
{
    Stmt *s = newStmt(S_ON_GOTO);
    advance();
    if (isKw(KW_LOCAL) || isKw(KW_ERROR)) {
        /* ON [LOCAL] ERROR GOTO label | ON [LOCAL] ERROR RESUME NEXT */
        s->kind = S_ON_ERROR;
        if (acceptKw(KW_LOCAL))
            s->flags |= SF_LOCAL;
        if (!acceptKw(KW_ERROR)) {
            error(D_SYNTAX);
            return 0;
        }
        if (acceptKw(KW_GOTO)) {
            s->kw = KW_GOTO;
            s->name = label();
        } else if (isKw(KW_RESUME)) {
            s->kw = KW_RESUME;
            advance();
            if (!acceptKw(KW_NEXT))
                error(D_SYNTAX);
        } else {
            error(D_SYNTAX);
        }
        return err_ ? 0 : s;
    }
    if (is(T_KEYWORD)) {
        Keyword k = tok().keyword;
        if (k == KW_SIGNAL) {
            /* OS/2 only: BC 7.1 for DOS rejects it */
            error(D_FEATURE_UNAVAILABLE);
            return 0;
        }
        if (k == KW_KEY || k == KW_TIMER || k == KW_COM ||
            k == KW_PEN || k == KW_PLAY || k == KW_STRIG || k == KW_UEVENT) {
            /* ON event GOSUB label */
            s->kind = S_EVENT;
            s->kw = k;
            advance();
            if (!eventSpec(s, true))
                return 0;
            if (!acceptKw(KW_GOSUB)) {
                error(D_SYNTAX);
                return 0;
            }
            s->op = KW_GOSUB;
            s->name = label();
            return err_ ? 0 : s;
        }
    }
    s->a = expr();
    if (err_)
        return 0;
    if (!isKw(KW_GOTO) && !isKw(KW_GOSUB)) {
        error(D_SYNTAX);
        return 0;
    }
    s->kw = tok().keyword;
    advance();
    Expr *head = 0, *tail = 0;
    do {
        Expr *l = newExpr(E_LABEL);
        l->name = label();
        if (err_)
            return 0;
        append(head, tail, l);
    } while (accept(T_COMMA));
    s->list = head;
    return s;
}

Stmt *Parser::exitStmt()
{
    Stmt *s = newStmt(S_EXIT);
    advance();
    if (word("PROPERTY") && accessor()) {
        s->kw = accessor() == B_SUB ? KW_SUB : KW_FUNCTION;
        advance();
        return s;
    }
    if (word("TRY")) {
        int i = findBlock(B_TRY, true);
        if (i < 0 || leavesFinally(i)) {
            error(i < 0 ? D_EXIT_TRY_OUTSIDE : D_TRY_ILLEGAL);
            return 0;
        }
        s->op = 1;                          /* kw: KW_NONE */
        advance();
        return s;
    }
    if (!is(T_KEYWORD)) {
        error(D_SYNTAX);
        return 0;
    }
    s->kw = tok().keyword;
    switch (s->kw) {
    case KW_FOR:
        if (findBlock(B_FOR, true) < 0) {
            error(D_EXIT_FOR_OUTSIDE);
            return 0;
        }
        break;
    case KW_DO:
        if (findBlock(B_DO, true) < 0) {
            error(D_EXIT_DO_OUTSIDE);
            return 0;
        }
        break;
    case KW_SUB:
    case KW_FUNCTION:
    case KW_DEF:
        if (!inProc()) {
            error(D_ILLEGAL_OUTSIDE_PROC);
            return 0;
        }
        break;
    default:
        error(D_SYNTAX);
        return 0;
    }
    if (leavesFinally(s->kw == KW_FOR ? findBlock(B_FOR, true) :
                      s->kw == KW_DO ? findBlock(B_DO, true) : 0)) {
        error(D_TRY_ILLEGAL);
        return 0;
    }
    advance();
    return s;
}

/* END, END n, END IF / SELECT / SUB / FUNCTION / DEF / TYPE */
Stmt *Parser::endStmt()
{
    Stmt *s = newStmt(S_END);
    advance();

    int acc = accessor();
    if ((acc == B_FUNCTION && isKw(KW_GET)) || (acc == B_SUB && word("SET"))) {
        /* END GET, END SET */
        s->kind = acc == B_SUB ? S_END_SUB : S_END_FUNCTION;
        closeProc((BlockKind)acc, D_ENDSUB_WITHOUT_SUB);
        advance();
        return s;
    }
    if (word("TRY") && findBlock(B_TRY, true) >= 0) {
        s->kind = S_END_TRY;
        while (blocks_[depth_ - 1].kind != B_TRY)
            reportOpen(blocks_[--depth_]);
        if (blocks_[--depth_].part == 0)
            error(D_TRY_WITHOUT_CATCH);
        advance();
        return err_ ? 0 : s;
    }

    if (is(T_KEYWORD)) {
        switch (tok().keyword) {
        case KW_IF:
            s->kind = S_END_IF;
            if (!popIf(B_IF)) {
                error(D_ENDIF_WITHOUT_IF);
                return 0;
            }
            advance();
            return s;
        case KW_SELECT:
            s->kind = S_END_SELECT;
            if (!popIf(B_SELECT)) {
                error(D_ENDSELECT_WITHOUT_SELECT);
                return 0;
            }
            selectPending_ = false;
            advance();
            return s;
        case KW_SUB:
        case KW_FUNCTION:
            s->kind = tok().keyword == KW_SUB ? S_END_SUB : S_END_FUNCTION;
            closeProc(tok().keyword == KW_SUB ? B_SUB : B_FUNCTION,
                      D_ENDSUB_WITHOUT_SUB);
            if (err_)
                return 0;
            advance();
            return s;
        case KW_DEF:
            s->kind = S_END_DEF;
            closeProc(B_DEF, D_ENDDEF_WITHOUT_DEF);
            if (err_)
                return 0;
            advance();
            return s;
        case KW_TYPE:
            /* END TYPE outside a TYPE block: BC reports a syntax error. */
            error(D_SYNTAX);
            return 0;
        default:
            break;
        }
    }
    if (!atEndOfStatement())
        s->a = expr();
    return s;
}

/* ---------------------------------------------------------------- */
/* Declarations                                                       */
/* ---------------------------------------------------------------- */

/*
 * AS type: INTEGER | LONG | SINGLE | DOUBLE | STRING [* n] | ANY | name.
 * The current token is AS.
 */
bool Parser::typeClause(Expr *d, bool allowAny)
{
    advance();                              /* AS */
    d->flags |= DF_HAS_AS;
    if (is(T_KEYWORD)) {
        Keyword k = tok().keyword;
        if (k == KW_INTEGER || k == KW_LONG || k == KW_SINGLE ||
            k == KW_DOUBLE || k == KW_STRING || (k == KW_ANY && allowAny)) {
            d->typeKw = k;
            advance();
            if (k == KW_STRING && accept(T_STAR))
                d->b = primary();
            return !err_;
        }
        error(D_SYNTAX);
        return false;
    }
    if (is(T_IDENT) && !tok().suffix) {
        if (word("NEW") && lx_.peek().kind == T_IDENT) {
            advance();
            d->flags |= DF_NEW;
            d->a = newObject();
            d->typeName = d->a ? d->a->typeName : 0;
            return !err_;
        }
        d->typeName = copyText(tok());
        advance();
        return !err_;
    }
    error(D_IDENT_EXPECTED);
    return false;
}

/* name[suffix] [(dims)] [AS type]; for parameters: [BYVAL] [SEG] name [()] */
Expr *Parser::declItem(bool param, bool dims)
{
    Expr *d = newExpr(E_DECL);
    if (param) {
        if (acceptKw(KW_BYVAL))
            d->flags |= DF_BYVAL;
        if (acceptKw(KW_SEG))
            d->flags |= DF_SEG;
    }
    if (!is(T_IDENT)) {
        error(param ? D_IDENT_EXPECTED : D_SYNTAX);
        return 0;
    }
    d->name = copyText(tok());
    d->suffix = tok().suffix;
    advance();

    if (accept(T_LPAREN)) {
        if (is(T_RPAREN) || !dims) {
            /*
             * Parameters: A() or, in old declarations, A(1) where the number
             * gives the count of dimensions (QBX.BI uses it).
             */
            d->flags |= DF_ARRAY;
            if (inClass_ && dims)
                d->ival = 1;
            if (!dims && is(T_NUMBER) && tok().ntype == NT_INTEGER) {
                d->ival = tok().ival;
                advance();
            }
        } else if (dims && inClassBody() && is(T_COMMA)) {
            /* a field A(,): a dynamic array of two dimensions */
            d->flags |= DF_ARRAY;
            for (d->ival = 1; accept(T_COMMA);)
                ++d->ival;
        } else {
            Expr *head = 0, *tail = 0;
            for (;;) {
                Expr *e = expr();
                if (err_)
                    return 0;
                if (acceptKw(KW_TO)) {
                    Expr *r = newExpr(E_RANGE);
                    r->a = e;
                    r->b = expr();
                    e = r;
                }
                append(head, tail, e);
                if (err_ || !accept(T_COMMA))
                    break;
            }
            d->args = head;
        }
        if (!err_ && !accept(T_RPAREN))
            error(is(T_EOL) ? D_SYNTAX : D_RPAREN_MISSING);
        finish(d);              /* after the ')': BC's position of errors */
    }
    if (!err_ && isKw(KW_AS))
        typeClause(d, param);
    return err_ ? 0 : d;
}

Stmt *Parser::dimStmt()
{
    Stmt *s = newStmt(S_DIM);
    s->kw = tok().keyword;
    advance();
    if (acceptKw(KW_SHARED))
        s->flags |= SF_SHARED;
    if (s->kw == KW_REDIM && acceptKw(KW_PRESERVE))
        s->flags |= SF_PRESERVE;

    Expr *head = 0, *tail = 0;
    do {
        append(head, tail, declItem(false, true));
    } while (!err_ && accept(T_COMMA));
    s->list = head;
    return err_ ? 0 : s;
}

Stmt *Parser::declListStmt(StmtKind kind)
{
    Stmt *s = newStmt(kind);
    advance();
    Expr *head = 0, *tail = 0;
    do {
        append(head, tail, declItem(false, false));
    } while (!err_ && accept(T_COMMA));
    s->list = head;
    return err_ ? 0 : s;
}

/* COMMON [SHARED] [/block/] declarations */
Stmt *Parser::commonStmt()
{
    Stmt *s = newStmt(S_COMMON);
    advance();
    if (acceptKw(KW_SHARED))
        s->flags |= SF_SHARED;
    if (accept(T_SLASH)) {
        if (!is(T_IDENT)) {
            error(D_IDENT_EXPECTED);
            return 0;
        }
        s->name = copyText(tok());
        advance();
        if (!accept(T_SLASH)) {
            error(D_SYNTAX);
            return 0;
        }
    }
    Expr *head = 0, *tail = 0;
    do {
        append(head, tail, declItem(false, false));
    } while (!err_ && accept(T_COMMA));
    s->list = head;
    return err_ ? 0 : s;
}

Stmt *Parser::constStmt()
{
    Stmt *s = newStmt(S_CONST);
    advance();
    Expr *head = 0, *tail = 0;
    do {
        if (!is(T_IDENT)) {
            error(D_IDENT_EXPECTED);
            return 0;
        }
        Expr *c = newExpr(E_CONST);
        c->name = copyText(tok());
        c->suffix = tok().suffix;
        advance();
        if (!accept(T_EQ)) {
            error(D_EQUAL_MISSING);
            return 0;
        }
        c->a = expr();
        append(head, tail, c);
    } while (!err_ && accept(T_COMMA));
    s->list = head;
    return err_ ? 0 : s;
}

/* DEFINT A-C, X ... */
Stmt *Parser::defTypeStmt()
{
    Stmt *s = newStmt(S_DEFTYPE);
    s->kw = tok().keyword;
    advance();
    Expr *head = 0, *tail = 0;
    do {
        if (!is(T_IDENT) || tok().len != 1 || tok().suffix) {
            error(D_DEFTYPE_ILLEGAL);
            return 0;
        }
        Expr *l = newExpr(E_LETTERS);
        l->ival = upper(tok().text[0]);
        l->op = (int)l->ival;
        advance();
        if (accept(T_MINUS)) {
            if (!is(T_IDENT) || tok().len != 1 || tok().suffix ||
                upper(tok().text[0]) < (char)l->ival) {
                error(D_DEFTYPE_ILLEGAL);
                return 0;
            }
            l->op = upper(tok().text[0]);
            advance();
        }
        append(head, tail, l);
    } while (accept(T_COMMA));
    s->list = head;
    return s;
}

Stmt *Parser::typeStmt()
{
    Stmt *s = newStmt(S_TYPE);
    if (inProc()) {
        error(D_TYPE_NESTED);
        diag_.report(tok().line, tok().col, D_TYPE_SKIPPING);
        inType_ = true;
        typeSkip_ = true;
        return 0;
    }
    advance();
    inType_ = true;
    if (!is(T_IDENT) || tok().suffix) {
        /* BC: TYPE Point (a reserved word) -> Identifier expected, skip */
        error(D_IDENT_EXPECTED);
        diag_.report(tok().line, tok().col, D_TYPE_SKIPPING);
        typeSkip_ = true;
        return 0;
    }
    s->name = copyText(tok());
    advance();
    typeSkip_ = false;
    return s;
}

/* (param {, param}) */
Expr *Parser::paramList()
{
    Expr *head = 0, *tail = 0;
    advance();                              /* ( */
    if (accept(T_RPAREN))
        return 0;
    do {
        append(head, tail, declItem(true, false));
    } while (!err_ && accept(T_COMMA));
    if (!err_ && !accept(T_RPAREN))
        error(D_RPAREN_MISSING);
    return head;
}

/* AS type after FUNCTION name (params), as in VB */
void Parser::resultType(Stmt *s)
{
    if (err_ || !isKw(KW_AS))
        return;
    Expr *d = newExpr(E_DECL);
    d->name = s->name;
    d->suffix = s->suffix;
    if (typeClause(d, false))
        s->b = d;
}

/* SUB name [(params)] [STATIC]
   FUNCTION name[suffix] [(params)] [AS type] [STATIC] */
Stmt *Parser::procStmt(StmtKind kind, unsigned flags)
{
    Stmt *s = newStmt(kind);
    s->flags = flags;
    if (inProc()) {
        error(D_NESTED_FUNCTION);
        return 0;
    }
    advance();
    if (!is(T_IDENT) || (kind == S_SUB && tok().suffix)) {
        error(D_SUB_NAME_ILLEGAL);
        return 0;
    }
    s->name = copyText(tok());
    s->suffix = tok().suffix;
    advance();
    if (is(T_LPAREN))
        s->list = paramList();
    if (!err_ && acceptKw(KW_STATIC))
        s->flags |= SF_STATIC;
    if (kind == S_FUNCTION)
        resultType(s);
    if (!err_ && acceptKw(KW_STATIC))
        s->flags |= SF_STATIC;
    if (err_)
        return 0;
    if (kind == S_SUB)
        addSub(s->name, inClass_ ? N_METHOD : N_SUB,
               (flags & SF_PRIVATE) != 0);
    if (inClass_ && (flags & SF_MUSTOVERRIDE)) {
        s->flags |= SF_SCAN;                /* no body */
        return s;
    }
    if (scan_ != SCAN_NONE) {
        /* only the declaration */
        s->flags |= SF_SCAN;
        scanBody_ = scan_ == SCAN_ON;
        return s;
    }
    push(kind == S_SUB ? B_SUB : B_FUNCTION);
    return s;
}

/* DECLARE SUB|FUNCTION name [CDECL] [ALIAS "name"] [(params)] [AS type] */
Stmt *Parser::declareStmt()
{
    Stmt *s = newStmt(S_DECLARE);
    advance();
    if (classHeading())
        return classStmt(true);
    if (!isKw(KW_SUB) && !isKw(KW_FUNCTION)) {
        error(D_SYNTAX);
        return 0;
    }
    s->kw = tok().keyword;
    advance();
    if (!is(T_IDENT) || (s->kw == KW_SUB && tok().suffix)) {
        error(D_SUB_NAME_ILLEGAL);
        return 0;
    }
    s->name = copyText(tok());
    s->suffix = tok().suffix;
    advance();
    if (acceptKw(KW_CDECL))
        s->flags |= SF_CDECL;
    if (acceptKw(KW_ALIAS)) {
        if (!is(T_STRING)) {
            error(D_SYNTAX);
            return 0;
        }
        s->alias = copyText(tok());
        advance();
    }
    if (is(T_LPAREN)) {
        s->flags |= SF_PARAMS;
        s->list = paramList();
    }
    if (s->kw == KW_FUNCTION)
        resultType(s);
    if (err_)
        return 0;
    if (s->kw == KW_SUB)
        addSub(s->name);
    return s;
}

/* DEF FNname[suffix] [(params)] [= expr] */
Stmt *Parser::defFnStmt()
{
    Stmt *s = newStmt(S_DEF_FN);
    advance();
    if (isKw(KW_SEG)) {
        /* DEF SEG [= address] */
        s->kind = S_GENERIC;
        s->kw = KW_SEG;
        advance();
        if (accept(T_EQ))
            s->list = expr();
        return err_ ? 0 : s;
    }
    if (!is(T_IDENT) || tok().len < 3 || !startsWithFn(tok().text)) {
        error(D_FN_NAME_ILLEGAL);
        return 0;
    }
    if (inProc()) {
        error(D_NESTED_FUNCTION);
        return 0;
    }
    s->name = copyText(tok());
    s->suffix = tok().suffix;
    advance();
    if (is(T_LPAREN))
        s->list = paramList();
    if (err_)
        return 0;
    if (accept(T_EQ))
        s->a = expr();
    else
        push(B_DEF);
    return err_ ? 0 : s;
}

/* OPTION BASE n */
Stmt *Parser::optionStmt()
{
    Stmt *s = newStmt(S_GENERIC);
    s->kw = KW_OPTION;
    advance();
    if (!acceptKw(KW_BASE)) {
        error(D_SYNTAX);
        return 0;
    }
    s->list = primary();
    return err_ ? 0 : s;
}

/*
 * Most arguments a plain statement takes (BC 7.1), -1: no limit here.
 * One more is a Syntax error at the comma before it; for COLOR, LOCATE
 * and SCREEN (a count of optional arguments), at the comma after an
 * empty argument, else at the token after the comma.
 */
static int maxArgs(Keyword kw, bool &counted)
{
    static const struct { Keyword kw; signed char max; } table[] = {
        { KW_BEEP, 0 }, { KW_BLOAD, 2 }, { KW_BSAVE, 3 }, { KW_CHAIN, 1 },
        { KW_CHDIR, 1 }, { KW_CHDRIVE, 1 }, { KW_CLEAR, 3 }, { KW_CLS, 1 },
        { KW_COLOR, -3 }, { KW_DRAW, 1 }, { KW_ENVIRON, 1 }, { KW_ERROR, 1 },
        { KW_FILES, 1 }, { KW_IOCTL, 2 }, { KW_KILL, 1 }, { KW_LOCATE, -5 },
        { KW_MKDIR, 1 }, { KW_OUT, 2 }, { KW_PCOPY, 2 }, { KW_POKE, 2 },
        { KW_RANDOMIZE, 1 }, { KW_RMDIR, 1 }, { KW_SCREEN, -4 },
        { KW_SEEK, 2 }, { KW_SHELL, 1 }, { KW_SLEEP, 1 }, { KW_SOUND, 2 },
        { KW_STACK, 1 }, { KW_STOP, 1 }, { KW_SWAP, 2 }, { KW_SYSTEM, 1 },
        { KW_WAIT, 3 }, { KW_WIDTH, 2 },
        { KW_NONE, 0 }
    };
    for (int i = 0; table[i].kw != KW_NONE; ++i)
        if (table[i].kw == kw) {
            counted = table[i].max < 0;
            return counted ? -table[i].max : table[i].max;
        }
    counted = false;
    return -1;
}

Stmt *Parser::genericStmt()
{
    Stmt *s = newStmt(S_GENERIC);
    s->kw = tok().keyword;
    advance();
    bool counted;
    int max = maxArgs(s->kw, counted);
    if (atEndOfStatement())
        return s;
    if (max == 0) {
        error(D_SYNTAX);
        return 0;
    }
    if (max < 0) {
        s->list = argList(true);
        return err_ ? 0 : s;
    }
    /* argList(true), counting */
    Expr *head = 0, *tail = 0;
    for (int n = 1;; ++n) {
        bool empty = is(T_COMMA) || atEndOfStatement();
        if (counted && (is(T_COMMA) ? n >= max : n > max)) {
            error(D_SYNTAX);
            return 0;
        }
        if (empty) {
            append(head, tail, newExpr(E_NONE));
        } else {
            bool hash = accept(T_HASH);
            Expr *e = expr();
            if (err_)
                return 0;
            if (hash)
                e->hash = 1;
            append(head, tail, e);
        }
        if (!is(T_COMMA))
            break;
        if (!counted && n >= max) {
            error(D_SYNTAX);
            return 0;
        }
        advance();
    }
    s->list = head;
    return s;
}

/* ---------------------------------------------------------------- */
/* Lists                                                              */
/* ---------------------------------------------------------------- */

/*
 * [#]expr {, [#]expr}. With allowHash, an argument may also be omitted
 * (COLOR , 2), giving E_NONE.
 */
Expr *Parser::argList(bool allowHash)
{
    Expr *head = 0, *tail = 0;
    for (;;) {
        if (allowHash && (is(T_COMMA) || atEndOfStatement())) {
            append(head, tail, newExpr(E_NONE));
        } else {
            bool hash = allowHash && accept(T_HASH);
            Expr *e = expr();
            if (err_)
                return 0;
            if (hash)
                e->hash = 1;
            append(head, tail, e);
        }
        if (!accept(T_COMMA))
            break;
    }
    return head;
}

Expr *Parser::lvalue()
{
    if (!is(T_IDENT)) {
        error(D_VAR_REQUIRED);
        return 0;
    }
    return primary();
}

Expr *Parser::lvalueList()
{
    Expr *head = 0, *tail = 0;
    do {
        append(head, tail, lvalue());
    } while (!err_ && accept(T_COMMA));
    return err_ ? 0 : head;
}

/* ---------------------------------------------------------------- */
/* Expressions                                                        */
/* ---------------------------------------------------------------- */
/*
 * Precedence, checked against BC 7.1 (lowest first):
 *   IMP, EQV, XOR, OR, AND, NOT, relational, + -, MOD, \, * /,
 *   negation, ^
 * All binary operators are left-associative (2 ^ 3 ^ 2 = 64). NOT may also
 * start an operand (1 + NOT 0 = 0); its operand extends over relational
 * operators (NOT 1 = 2 is NOT (1 = 2)). A negation may follow any operator
 * (2 * -3, 2 ^ -1).
 */

/* An expression is complete: the current token follows it */
void Parser::finish(Expr *e)
{
    if (e) {
        e->eline = tok().line;
        e->ecol = tok().col;
    }
}

Expr *Parser::binary(int op, Keyword kw, Expr *a, Expr *b)
{
    Expr *e = newExpr(E_BINARY);
    e->op = op;
    e->kw = kw;
    e->a = a;
    e->b = b;
    if (a) {
        e->line = a->line;
        e->col = a->col;
    }
    finish(e);
    return e;
}

Expr *Parser::expr()
{
    return binaryKw(0);
}

Expr *Parser::binaryKw(int level)
{
    static const Keyword ops[] = { KW_IMP, KW_EQV, KW_XOR, KW_OR, KW_AND };
    if (level == 5)
        return notLevel();
    Expr *a = binaryKw(level + 1);
    while (!err_ && isKw(ops[level])) {
        advance();
        Expr *b = binaryKw(level + 1);
        a = binary(0, ops[level], a, b);
    }
    return a;
}

Expr *Parser::notLevel()
{
    if (isKw(KW_NOT) && !pending_) {
        Expr *e = newExpr(E_UNARY);
        e->kw = KW_NOT;
        advance();
        e->a = notLevel();
        finish(e);
        return e;
    }
    return relational();
}

Expr *Parser::relational()
{
    Expr *a = additive();
    for (;;) {
        TokKind k = tok().kind;
        if (!err_ && isKw(KW_IS)) {
            /* a IS b: the same object */
            advance();
            a = binary(0, KW_IS, a, additive());
            continue;
        }
        if (err_ || !(k == T_EQ || k == T_NE || k == T_LT || k == T_LE ||
                      k == T_GT || k == T_GE))
            return a;
        advance();
        a = binary(k, KW_NONE, a, additive());
    }
}

Expr *Parser::additive()
{
    Expr *a = modLevel();
    while (!err_ && (is(T_PLUS) || is(T_MINUS))) {
        TokKind k = tok().kind;
        advance();
        a = binary(k, KW_NONE, a, modLevel());
    }
    return a;
}

Expr *Parser::modLevel()
{
    Expr *a = idivLevel();
    while (!err_ && isKw(KW_MOD)) {
        advance();
        a = binary(0, KW_MOD, a, idivLevel());
    }
    return a;
}

Expr *Parser::idivLevel()
{
    Expr *a = multiplicative();
    while (!err_ && is(T_BACKSLASH)) {
        advance();
        a = binary(T_BACKSLASH, KW_NONE, a, multiplicative());
    }
    return a;
}

Expr *Parser::multiplicative()
{
    Expr *a = negation();
    while (!err_ && (is(T_STAR) || is(T_SLASH))) {
        TokKind k = tok().kind;
        advance();
        a = binary(k, KW_NONE, a, negation());
    }
    return a;
}

Expr *Parser::negation()
{
    if (!pending_ && (is(T_MINUS) || is(T_PLUS))) {
        Expr *e = newExpr(E_UNARY);
        e->op = tok().kind;
        advance();
        e->a = negation();
        finish(e);
        return e;
    }
    return power();
}

Expr *Parser::power()
{
    Expr *a = primary();
    while (!err_ && is(T_CARET)) {
        advance();
        Expr *b;
        if (is(T_MINUS) || is(T_PLUS)) {
            b = newExpr(E_UNARY);
            b->op = tok().kind;
            advance();
            b->a = negation();
            finish(b);
        } else {
            b = primary();
        }
        a = binary(T_CARET, KW_NONE, a, b);
    }
    return a;
}

Expr *Parser::primary()
{
    Expr *e = primaryItem();
    if (!err_)
        finish(e);
    return e;
}

Expr *Parser::primaryItem()
{
    if (err_)
        return 0;
    const Token &t = tok();
    Expr *e;
    if (pending_) {
        e = pending_;
        pending_ = 0;
        return e;
    }

    switch (t.kind) {
    case T_NUMBER:
        if (t.ntype == NT_INTEGER || t.ntype == NT_LONG) {
            e = newExpr(E_INT);
            e->ival = t.ival;
        } else {
            e = newExpr(E_FLOAT);
            e->name = copyText(t);
        }
        e->ntype = t.ntype;
        advance();
        return e;
    case T_STRING:
        e = newExpr(E_STRING);
        e->name = copyText(t);
        e->ival = t.len;
        advance();
        return e;
    case T_LPAREN:
        e = newExpr(E_PAREN);
        advance();
        e->a = expr();
        if (!err_ && !accept(T_RPAREN))
            error(D_RPAREN_MISSING);
        return e;
    case T_IDENT:
        if (word("NEW") && isClass(lx_.peek())) {
            advance();
            return newObject();
        }
        if (nclasses_ && word("TYPEOF") && lx_.peek().kind == T_IDENT)
            return typeOf();
        e = newExpr(E_VAR);
        e->name = copyText(t);
        e->suffix = t.suffix;
        advance();
        if (is(T_LPAREN)) {
            e->kind = E_INDEX;
            advance();
            if (!is(T_RPAREN))
                e->args = argList(false);
            if (!err_ && !accept(T_RPAREN))
                error(D_RPAREN_MISSING);
        }
        return postfix(e);
    case T_KEYWORD:
        if (t.keyword == KW_NOT) {
            e = newExpr(E_UNARY);
            e->kw = KW_NOT;
            advance();
            e->a = notLevel();
            return e;
        }
        if (inList(t.keyword, functionKws)) {
            e = newExpr(E_BUILTIN);
            e->kw = t.keyword;
            advance();
            if (!inList(e->kw, noArgKws) && accept(T_LPAREN)) {
                e->args = argList(true);
                if (!err_ && !accept(T_RPAREN))
                    error(D_RPAREN_MISSING);
                /* '#' only before the file number of INPUT$(n, #f):
                   EOF(#1) is a Syntax error in BC */
                int i = 0;
                for (Expr *a = e->args; a && !err_; a = a->next, ++i)
                    if (a->hash && !(e->kw == KW_INPUT_S && i == 1))
                        errorAt(a->line, a->col - 1, D_SYNTAX);
            }
            return e;
        }
        break;
    default:
        break;
    }
    error(D_SYNTAX);
    return 0;
}

/* a(1).field, a(1).field(2) */
Expr *Parser::postfix(Expr *e)
{
    while (!err_ && is(T_DOT)) {
        advance();
        if (!is(T_IDENT)) {
            error(D_IDENT_EXPECTED);
            return 0;
        }
        Expr *f = newExpr(E_FIELD);
        f->a = e;
        f->name = copyText(tok());
        f->suffix = tok().suffix;
        advance();
        if (accept(T_LPAREN)) {
            f->args = argList(false);
            if (!err_ && !accept(T_RPAREN))
                error(D_RPAREN_MISSING);
        }
        e = f;
    }
    return e;
}

} // namespace b16
