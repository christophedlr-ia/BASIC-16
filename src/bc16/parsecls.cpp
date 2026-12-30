/*
 * BASIC-16 - parser: classes (see parser.h).
 *
 *   CLASS name
 *     [PUBLIC | PRIVATE | DIM] field [(bounds)] AS type {, field...}
 *     [PUBLIC | PRIVATE] SUB | FUNCTION ... END SUB | END FUNCTION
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

Stmt *Parser::classStmt(bool declare)
{
    Stmt *s = newStmt(S_CLASS);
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
    s->flags = SF_SCAN;
    advance();
    if (!atEndOfStatement() || is(T_COLON)) {
        error(D_SYNTAX);
        return 0;
    }
    addSub(s->name, N_CLASS);
    push(B_CLASS);
    inClass_ = true;
    scan_ = declare ? SCAN_DECLARE : SCAN_START;
    scanBody_ = false;
    return s;
}

/* The methods of a class are only SUBs for its own code. */
void Parser::forgetMethods()
{
    SubName **pp = &subs_;
    while (*pp) {
        SubName *n = *pp;
        if (n->kind == N_METHOD) {
            *pp = n->next;
            free(n);
        } else {
            pp = &n->next;
        }
    }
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
    if (word("PUBLIC") || word("PRIVATE")) {
        access = true;
        if (word("PRIVATE"))
            flags = SF_PRIVATE;
        advance();
    }
    if (isKw(KW_SUB))
        return procStmt(S_SUB, flags);
    if (isKw(KW_FUNCTION))
        return procStmt(S_FUNCTION, flags);
    if ((word("PROPERTY") || word("READONLY") || word("WRITEONLY")) &&
        (lx_.peek().kind == T_IDENT || lx_.peek().kind == T_KEYWORD))
        return propertyStmt(flags);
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
    forgetMethods();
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
    while (word("READONLY") || word("WRITEONLY"))
        advance();                  /* GET and SET tell it as well */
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
    push(B_PROP);
    return 0;
}

/*
 * GET of a property P is the FUNCTION "GET@P", SET the SUB "SET@P" with the
 * value as last parameter (VALUE, BYVAL, when it is not written).
 */
Stmt *Parser::accessorStmt(bool set)
{
    Stmt *s = newStmt(set ? S_SUB : S_FUNCTION);
    advance();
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
            v->flags |= DF_BYVAL;
        }
        if (s->list) {
            Expr *last = s->list;
            while (last->next)
                last = last->next;
            last->next = v;
        } else {
            s->list = v;
        }
    }
    if (scan_ != SCAN_NONE) {
        s->flags |= SF_SCAN;
        scanBody_ = scan_ == SCAN_ON;
        return s;
    }
    push(set ? B_SUB : B_FUNCTION);
    blocks_[depth_ - 1].sawElse = true;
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

} // namespace b16
