/*
 * BASIC-16 - parser: classes and TRY (see parser.h).
 *
 *   [MUSTINHERIT] CLASS name
 *     [INHERITS class]
 *     [PUBLIC | PRIVATE | DIM] field [(bounds)] AS type {, field...}
 *     [PUBLIC | PRIVATE] SUB | FUNCTION ... END SUB | END FUNCTION
 *     (also PROTECTED; OVERRIDABLE, OVERRIDES, MUSTOVERRIDE before SUB,
 *     FUNCTION and PROPERTY)
 *     [PUBLIC | PRIVATE] [READONLY | WRITEONLY] PROPERTY name [(params)] AS type
 *       GET ... END GET
 *       SET [(value AS type)] ... END SET
 *     END PROPERTY
 *   END CLASS
 *
 * None of these words is reserved: they are only recognized where BC gives
 * an error. The members of a class may be used before their definition, so
 * its lines are read twice: first for the declarations only (statements with
 * SF_SCAN, diagnostics off, the bodies skipped), then for the code.
 * DECLARE CLASS (a class of another module) has only declarations.
 */
#include "parser.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

bool Parser::isWord(const Token &t, const char *w)
{
    if (t.kind != T_IDENT || t.suffix || t.len != (int)strlen(w))
        return false;
    for (int i = 0; i < t.len; ++i) {
        char c = t.text[i];
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
        if (c != w[i])
            return false;
    }
    return true;
}

bool Parser::word(const char *w) const
{
    return isWord(tok(), w);
}

bool Parser::isClass(const Token &t) const
{
    return t.kind == T_IDENT && !t.suffix &&
           isName(t.text, t.len, 1 << N_CLASS);
}

/* The next line is one of a class, not of a method */
bool Parser::inClassBody() const
{
    return depth_ > 0 && (blocks_[depth_ - 1].kind == B_CLASS ||
                          blocks_[depth_ - 1].kind == B_PROP);
}

/* In GET ... END GET: B_FUNCTION, in SET ... END SET: B_SUB, else 0 */
int Parser::accessor() const
{
    for (int i = depth_ - 1; i >= 0; --i) {
        int k = blocks_[i].kind;
        if (k == B_SUB || k == B_FUNCTION || k == B_DEF)
            return k != B_DEF && blocks_[i].sawElse ? k : 0;
    }
    return 0;
}

/* [MUSTINHERIT] CLASS name */
bool Parser::classHeading()
{
    TokKind next = lx_.peek().kind;
    return (word("CLASS") && (next == T_IDENT || next == T_KEYWORD)) ||
           (word("MUSTINHERIT") && isWord(lx_.peek(), "CLASS"));
}

Stmt *Parser::classStmt(bool declare)
{
    Stmt *s = newStmt(S_CLASS);
    if (word("MUSTINHERIT")) {
        s->flags = SF_MUSTOVERRIDE;
        advance();
    }
    if (depth_ > 0) {
        error(D_CLASS_NESTED);
        return 0;
    }
    advance();
    if (!is(T_IDENT) || tok().suffix || (int)tok().len >= NAME_SIZE ||
        memchr(tok().text, '.', (size_t)tok().len)) {
        error(D_IDENT_EXPECTED);
        return 0;
    }
    s->name = copyText(tok());
    s->op = declare;
    s->flags |= SF_SCAN;
    advance();
    bool inherits = is(T_COLON) && isWord(lx_.peek(), "INHERITS");
    if (!atEndOfStatement() || (is(T_COLON) && !inherits)) {
        error(D_SYNTAX);
        return 0;
    }
    addSub(s->name, N_CLASS);
    const SubName *n = findName(s->name, (int)strlen(s->name), 1 << N_CLASS);
    if (!n)
        return 0;
    class_ = n->cls;
    push(B_CLASS);
    inClass_ = true;
    scan_ = declare ? SCAN_DECLARE : SCAN_START;
    scanBody_ = false;
    if (inherits) {
        /* CLASS name: INHERITS class; only read once */
        advance();
        if (lx_.peek().kind != T_IDENT) {
            error(D_IDENT_EXPECTED);
            return s;
        }
        s->next = inheritsStmt();
        s->next->op = 1;
        if (!atEndOfStatement() || is(T_COLON))
            error(D_SYNTAX);
    }
    return s;
}

Parser::SubName *Parser::classNumber(int number) const
{
    SubName *n = subs_;
    while (n && (n->kind != N_CLASS || n->cls != number))
        n = n->next;
    return n;
}

/* The methods of a class are only SUBs for its own code and for that of the
   classes that inherit it. */
bool Parser::knowsMethod(const SubName *m) const
{
    if (!inClass_)
        return false;
    if (m->cls == class_)
        return true;
    if (m->hidden)
        return false;
    int c = class_;
    while (c && c != m->cls) {
        const SubName *n = classNumber(c);
        c = n ? n->base : 0;
    }
    return c != 0;
}

/* INHERITS class */
Stmt *Parser::inheritsStmt()
{
    Stmt *s = newStmt(S_INHERITS);
    advance();
    s->name = copyText(tok());
    if (scan_ != SCAN_NONE)
        s->flags = SF_SCAN;
    const SubName *b = findName(tok().text, tok().len, 1 << N_CLASS);
    SubName *n = classNumber(class_);
    if (b && n && b->cls < class_)          /* no circle */
        n->base = b->cls;
    advance();
    return s;
}

/* TYPEOF object IS class */
Expr *Parser::typeOf()
{
    Expr *e = newExpr(E_TYPEOF);
    advance();
    e->a = primary();
    if (err_)
        return 0;
    if (!acceptKw(KW_IS) || !is(T_IDENT) || tok().suffix) {
        error(D_SYNTAX);
        return 0;
    }
    e->typeName = copyText(tok());
    advance();
    return e;
}

/* First reading: skips the line, in the body of a method, up to its END */
void Parser::skipBody()
{
    while (!is(T_EOL) && !is(T_EOF)) {
        bool end = isKw(KW_END);
        advance();
        if (end && (isKw(KW_SUB) || isKw(KW_FUNCTION) || isKw(KW_GET) ||
                    word("SET"))) {
            scanBody_ = false;
            advance();
            return;
        }
    }
}

/* A line of a class, outside its methods */
void Parser::classLine(Stmt *&head, Stmt *&tail)
{
    while (!err_ && !is(T_EOL) && !is(T_EOF)) {
        if (scanBody_) {
            skipBody();
            continue;
        }
        if (accept(T_COLON))
            continue;
        Stmt *s = 0;
        if (is(T_COMMENT)) {
            comment(head, tail);
            continue;
        }
        if (!inClassBody())
            s = statementList(false);       /* SUB s: statements */
        else
            s = member();
        if (err_)
            break;
        if (s) {
            if (tail)
                tail->next = s;
            else
                head = s;
            while (s->next)
                s = s->next;
            tail = s;
        }
        if (!scanBody_ && !atEndOfStatement())
            error(D_SYNTAX);
        if (!inClass_)
            break;
    }
    while (!is(T_EOL) && !is(T_EOF))
        advance();
}

Stmt *Parser::member()
{
    unsigned flags = 0;
    bool access = false;
    if (isKw(KW_END))
        return endMember();
    if (blocks_[depth_ - 1].kind == B_PROP) {
        if (isKw(KW_GET))
            return accessorStmt(false);
        if (word("SET"))
            return accessorStmt(true);
        error(D_STMT_UNRECOGNIZABLE);
        return 0;
    }
    if (word("INHERITS") && lx_.peek().kind == T_IDENT)
        return inheritsStmt();
    static const struct {
        const char *word;
        unsigned flag;
    } modifiers[] = {
        { "PUBLIC", 0 }, { "PRIVATE", SF_PRIVATE },
        { "PROTECTED", SF_PROTECTED }, { "OVERRIDABLE", SF_OVERRIDABLE },
        { "OVERRIDES", SF_OVERRIDES }, { "MUSTOVERRIDE", SF_MUSTOVERRIDE }
    };
    for (int i = 0; i < 6; ++i) {
        const Token &next = lx_.peek();
        if (!word(modifiers[i].word) || (next.kind != T_IDENT &&
            (next.kind != T_KEYWORD || next.keyword == KW_AS)))
            continue;                       /* else a field may have it */
        if (i < 3 && access)
            break;
        access = access || i < 3;
        flags |= modifiers[i].flag;
        advance();
        i = -1;
    }
    if ((flags & SF_VIRTUAL) && (flags & SF_PRIVATE)) {
        error(D_SYNTAX);
        return 0;
    }
    if (isKw(KW_SUB))
        return procStmt(S_SUB, flags);
    if (isKw(KW_FUNCTION))
        return procStmt(S_FUNCTION, flags);
    if ((word("PROPERTY") || word("READONLY") || word("WRITEONLY")) &&
        (lx_.peek().kind == T_IDENT || lx_.peek().kind == T_KEYWORD))
        return propertyStmt(flags);
    if (flags & SF_VIRTUAL) {
        error(D_SYNTAX);
        return 0;
    }
    if (isKw(KW_CONST) && !access)
        return scan_ == SCAN_ON ? (skipBody(), (Stmt *)0) : constStmt();
    if (acceptKw(KW_DIM))
        return memberList(access ? flags : SF_PRIVATE);
    if (access)
        return memberList(flags);
    error(D_STMT_UNRECOGNIZABLE);
    return 0;
}

/* The fields after PUBLIC, PRIVATE or DIM */
Stmt *Parser::memberList(unsigned flags)
{
    Stmt *s = newStmt(S_MEMBERS);
    Expr *head = 0, *tail = 0;
    s->flags = flags | (scan_ != SCAN_NONE ? SF_SCAN : 0);
    do {
        append(head, tail, declItem(false, true));
    } while (!err_ && accept(T_COMMA));
    s->list = head;
    return err_ ? 0 : s;
}

/* END CLASS, END PROPERTY */
Stmt *Parser::endMember()
{
    Stmt *s = newStmt(S_END_CLASS);
    advance();
    bool prop = blocks_[depth_ - 1].kind == B_PROP;
    if (prop && word("PROPERTY")) {
        --depth_;
        advance();
        return 0;
    }
    if (!word("CLASS")) {
        error(D_SYNTAX);
        return 0;
    }
    if (prop) {
        reportOpen(blocks_[depth_ - 1]);
        --depth_;
    }
    advance();
    if (scan_ == SCAN_ON) {
        s->flags = SF_SCAN;
        scan_ = SCAN_BACK;
        return s;
    }
    if (scan_ == SCAN_DECLARE) {
        s->flags = SF_SCAN;
        s->op = 1;
    }
    scan_ = SCAN_NONE;
    inClass_ = false;
    --depth_;
    return s;
}

/* Copies of declarations (parameters), which outlive their line in to */
Expr *Parser::cloneDecls(Arena &to, const Expr *list)
{
    Expr *head = 0, *tail = 0;
    for (; list; list = list->next) {
        Expr *e = (Expr *)to.alloc(sizeof(Expr));
        if (!e) {
            error(D_OUT_OF_MEMORY);
            return head;
        }
        *e = *list;
        e->next = 0;
        e->name = to.copy(list->name, (int)strlen(list->name));
        if (list->typeName)
            e->typeName = to.copy(list->typeName,
                                  (int)strlen(list->typeName));
        if (list->b)
            e->b = cloneDecls(to, list->b);
        append(head, tail, e);
        if (to.failed()) {
            error(D_OUT_OF_MEMORY);
            return head;
        }
    }
    return head;
}

/* [READONLY | WRITEONLY] PROPERTY name [(params)] AS type */
Stmt *Parser::propertyStmt(unsigned flags)
{
    bool get = true, set = true;
    while (word("READONLY") || word("WRITEONLY")) {
        if (word("READONLY"))       /* GET and SET tell it as well */
            set = false;
        else
            get = false;
        advance();
    }
    if (!word("PROPERTY")) {
        error(D_SYNTAX);
        return 0;
    }
    advance();
    if (!is(T_IDENT)) {
        error(D_IDENT_EXPECTED);
        return 0;
    }
    Stmt *s = newStmt(S_FUNCTION);          /* only to hold the pieces */
    s->name = copyText(tok());
    s->suffix = tok().suffix;
    advance();
    if (is(T_LPAREN))
        s->list = paramList();
    if (!err_ && !isKw(KW_AS) && !s->suffix)
        error(D_AS_MISSING);
    resultType(s);
    if (err_)
        return 0;
    if (!s->b) {
        s->b = newExpr(E_DECL);
        s->b->name = s->name;
        s->b->suffix = s->suffix;
    }
    if (!propArena_)
        propArena_ = new Arena(4096);
    propArena_->reset();
    propFlags_ = flags;
    propList_ = cloneDecls(*propArena_, s->list);
    propType_ = cloneDecls(*propArena_, s->b);
    if (err_)
        return 0;
    propName_ = propType_->name;
    if (flags & SF_MUSTOVERRIDE) {
        /* no GET ... END GET: only their declarations */
        Stmt *g = get ? accessorDecl(false) : 0;
        Stmt *t = set && !err_ ? accessorDecl(true) : 0;
        if (g)
            g->next = t;
        return err_ ? 0 : g ? g : t;
    }
    push(B_PROP);
    return 0;
}

/*
 * GET of a property P is the FUNCTION "GET@P", SET the SUB "SET@P" with the
 * value as last parameter, BYVAL (VALUE when it is not written).
 */
Stmt *Parser::accessorStmt(bool set)
{
    int line = tok().line, col = tok().col;
    advance();
    Stmt *s = accessorDecl(set);
    if (!s)
        return 0;
    s->line = line;
    s->col = col;
    if (scan_ != SCAN_NONE) {
        s->flags |= SF_SCAN;
        scanBody_ = scan_ == SCAN_ON;
        return s;
    }
    push(set ? B_SUB : B_FUNCTION);
    blocks_[depth_ - 1].sawElse = true;
    return s;
}

Stmt *Parser::accessorDecl(bool set)
{
    Stmt *s = newStmt(set ? S_SUB : S_FUNCTION);
    char name[NAME_SIZE + 4];
    strcpy(name, set ? "SET@" : "GET@");
    strcat(name, propName_);
    s->name = arena_.copy(name, (int)strlen(name));
    s->flags = propFlags_;
    s->list = cloneDecls(arena_, propList_);
    Expr *type = cloneDecls(arena_, propType_);
    if (err_ || !s->name)
        return 0;
    if (!set) {
        if (type->flags & DF_HAS_AS)
            s->b = type;
        else
            s->suffix = type->suffix;
    } else {
        Expr *v = 0;
        if (is(T_LPAREN)) {
            v = paramList();
            if (err_)
                return 0;
            if (!v || v->next) {
                error(D_ARG_COUNT);
                return 0;
            }
        } else {
            v = type;
            v->name = "VALUE";
        }
        v->flags |= DF_BYVAL;               /* written or not */
        if (s->list) {
            Expr *last = s->list;
            while (last->next)
                last = last->next;
            last->next = v;
        } else {
            s->list = v;
        }
    }
    if (propFlags_ & SF_MUSTOVERRIDE)
        s->flags |= SF_SCAN;
    return s;
}

/* class [(args)], after NEW */
Expr *Parser::newObject()
{
    Expr *e = newExpr(E_NEW);
    e->typeName = copyText(tok());
    advance();
    if (accept(T_LPAREN)) {
        if (!is(T_RPAREN))
            e->args = argList(false);
        if (!err_ && !accept(T_RPAREN))
            error(D_RPAREN_MISSING);
    }
    return err_ ? 0 : e;
}

/*
 * obj.method args: what looked like the left side of an assignment has no
 * '='. "obj.m(x)" is a call with the argument x, as in VB; in
 * "obj.m (x) * 2, y", (x) was taken for the arguments: it is the start of
 * the first one.
 */
Stmt *Parser::methodCall(Stmt *s)
{
    Expr *c = s->a;
    s->kind = S_METHOD;
    s->line = tok().line;
    s->col = tok().col;
    if (c->args && !c->args->next && !atEndOfStatement()) {
        Expr *p = newExpr(E_PAREN);
        p->line = c->args->line;
        p->col = c->args->col;
        p->a = c->args;
        finish(p);
        pending_ = p;
        c->args = argList(false);
        pending_ = 0;
    } else if (!atEndOfStatement()) {
        if (c->args) {
            error(D_EQUAL_MISSING);
            return 0;
        }
        c->args = argList(false);
        if (c->kind == E_VAR)
            c->kind = E_INDEX;
    }
    return err_ ? 0 : s;
}

/* ---------------------------------------------------------------- */
/* TRY                                                                */
/* ---------------------------------------------------------------- */

/*
 *   TRY
 *   CATCH [variable AS class] [WHEN condition]     (any number)
 *   FINALLY
 *   END TRY
 *   THROW [error number | object]
 *
 * These words are not reserved either. True if the statement is one of
 * them; *out = the statement, or 0 after an error.
 */
bool Parser::tryStmt(Stmt **out)
{
    TokKind next = lx_.peek().kind;
    bool alone = next == T_EOL || next == T_EOF || next == T_COLON ||
                 next == T_COMMENT;
    int block = findBlock(B_TRY, true);
    *out = 0;
    if (word("TRY") && alone && lineIf_ == 0) {
        *out = newStmt(S_TRY);
        advance();
        push(B_TRY);
        return true;
    }
    if (block >= 0 && lineIf_ == 0 &&
        ((word("CATCH") && next != T_EQ && next != T_LPAREN) ||
         (word("FINALLY") && alone))) {
        while (depth_ - 1 > block)
            reportOpen(blocks_[--depth_]);
    } else {
        block = -1;
    }
    if (block >= 0 && word("CATCH")) {
        *out = catchStmt();
        return true;
    }
    if (block >= 0) {
        if (blocks_[depth_ - 1].part == 2)
            error(D_CATCH_AFTER_FINALLY);
        blocks_[depth_ - 1].part = 2;
        *out = err_ ? 0 : newStmt(S_FINALLY);
        advance();
        return true;
    }
    if (word("THROW") && next != T_EQ && next != T_LPAREN) {
        *out = throwStmt();
        return true;
    }
    return false;
}

Stmt *Parser::catchStmt()
{
    Block &b = blocks_[depth_ - 1];
    Stmt *s = newStmt(S_CATCH);
    if (b.part == 2) {
        error(D_CATCH_AFTER_FINALLY);
        return 0;
    }
    b.part = 1;
    advance();
    if (is(T_IDENT) && !(word("WHEN") && !(lx_.peek().kind == T_KEYWORD &&
                                           lx_.peek().keyword == KW_AS))) {
        s->list = declItem(false, false);
        if (!err_ && (!s->list->typeName || s->list->flags & DF_NEW))
            error(D_OBJECT_REQUIRED);
    }
    if (!err_ && word("WHEN")) {
        advance();
        s->b = expr();
    }
    if (!err_ && !atEndOfStatement())
        error(D_SYNTAX);
    return err_ ? 0 : s;
}

/* THROW alone, in a CATCH, throws its error again. */
Stmt *Parser::throwStmt()
{
    Stmt *s = newStmt(S_THROW);
    advance();
    if (!atEndOfStatement()) {
        s->a = expr();
        return err_ ? 0 : s;
    }
    for (int i = depth_ - 1; i >= 0; --i) {
        if (blocks_[i].kind == B_TRY && blocks_[i].part == 1)
            return s;
        if (blocks_[i].kind == B_SUB || blocks_[i].kind == B_FUNCTION ||
            blocks_[i].kind == B_DEF)
            break;
    }
    error(D_THROW_OUTSIDE);
    return 0;
}

/* An EXIT that leaves the block would leave a FINALLY of this procedure. */
bool Parser::leavesFinally(int block) const
{
    for (int i = depth_ - 1; i >= block && i >= 0; --i) {
        if (blocks_[i].kind == B_SUB || blocks_[i].kind == B_FUNCTION ||
            blocks_[i].kind == B_DEF)
            return false;
        if (blocks_[i].kind == B_TRY && blocks_[i].part == 2)
            return true;
    }
    return false;
}

} // namespace b16
