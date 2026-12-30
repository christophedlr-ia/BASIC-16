#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ast.h"

namespace b16 {

Arena::Arena(unsigned size)
    : bytes_((char *)malloc(size)), size_(size), used_(0), failed_(false)
{
}

Arena::~Arena()
{
    free(bytes_);
}

void *Arena::alloc(unsigned size)
{
    size = (size + 3u) & ~3u;
    if (bytes_ == 0 || size > size_ - used_) {
        failed_ = true;
        return 0;
    }
    void *p = bytes_ + used_;
    used_ += size;
    memset(p, 0, size);
    return p;
}

char *Arena::copy(const char *text, int len)
{
    char *p = (char *)alloc((unsigned)len + 1);
    if (p) {
        memcpy(p, text, len);
        p[len] = '\0';
    }
    return p;
}

/* ---------------------------------------------------------------- */
/* Dump                                                              */
/* ---------------------------------------------------------------- */

namespace {

class Out {
public:
    Out(char *buf, int size) : buf_(buf), size_(size), n_(0), ok_(true)
    {
        if (size > 0)
            buf[0] = '\0';
    }

    void put(const char *s)
    {
        while (*s) {
            if (n_ + 1 >= size_) {
                ok_ = false;
                return;
            }
            buf_[n_++] = *s++;
        }
        buf_[n_] = '\0';
    }

    void putc(char c)
    {
        if (n_ + 1 >= size_) {
            ok_ = false;
            return;
        }
        buf_[n_++] = c;
        buf_[n_] = '\0';
    }

    void space()
    {
        if (n_ > 0 && buf_[n_ - 1] != '(')
            put(" ");
    }

    bool ok() const { return ok_; }

private:
    char *buf_;
    int size_;
    int n_;
    bool ok_;
};

const char *opText(int op, Keyword kw)
{
    if (kw != KW_NONE)
        return keywordText(kw);
    return Lexer::kindName((TokKind)op);
}

void expr(Out &o, const Expr *e);

void list(Out &o, const Expr *e)
{
    for (; e; e = e->next) {
        o.space();
        expr(o, e);
    }
}

void name(Out &o, const char *n, char suffix)
{
    o.put(n ? n : "?");
    if (suffix)
        o.putc(suffix);
}

void typeOf(Out &o, const Expr *e)
{
    if (!(e->flags & DF_HAS_AS))
        return;
    o.put(" as ");
    if (e->typeKw != KW_NONE)
        o.put(keywordText(e->typeKw));
    else
        o.put(e->typeName ? e->typeName : "?");
    if (e->b) {
        o.put(" * ");
        expr(o, e->b);
    }
}

void expr(Out &o, const Expr *e)
{
    char tmp[16];
    static const char ntypeSuffix[] = { 0, '&', '!', '#', '@' };

    if (!e) {
        o.put("?");
        return;
    }
    if (e->hash)
        o.putc('#');

    switch (e->kind) {
    case E_NONE:
        o.put("_");
        break;
    case E_INT:
        sprintf(tmp, "%ld", e->ival);
        o.put(tmp);
        if (e->ntype == NT_LONG)
            o.putc('&');
        break;
    case E_FLOAT:
        o.put(e->name);
        o.putc(ntypeSuffix[e->ntype]);
        break;
    case E_STRING:
        o.putc('"');
        o.put(e->name);
        o.putc('"');
        break;
    case E_VAR:
    case E_LABEL:
        name(o, e->name, e->suffix);
        break;
    case E_INDEX:
        o.put("(idx ");
        name(o, e->name, e->suffix);
        list(o, e->args);
        o.putc(')');
        break;
    case E_FIELD:
        o.put("(. ");
        expr(o, e->a);
        o.space();
        name(o, e->name, e->suffix);
        list(o, e->args);
        o.putc(')');
        break;
    case E_BUILTIN:
        o.putc('(');
        o.put(keywordText(e->kw));
        list(o, e->args);
        o.putc(')');
        break;
    case E_PAREN:
        o.put("(paren ");
        expr(o, e->a);
        o.putc(')');
        break;
    case E_UNARY:
        o.putc('(');
        o.put(e->kw == KW_NOT ? "NOT" : e->op == T_MINUS ? "neg" : "pos");
        o.space();
        expr(o, e->a);
        o.putc(')');
        break;
    case E_BINARY:
        o.putc('(');
        o.put(opText(e->op, e->kw));
        o.space();
        expr(o, e->a);
        o.space();
        expr(o, e->b);
        o.putc(')');
        break;
    case E_SEP:
        o.put(e->op == T_COMMA ? "," : ";");
        break;
    case E_COORD:
        o.put(e->flags & 1 ? "(step " : "(pt ");
        expr(o, e->a);
        o.space();
        expr(o, e->b);
        o.putc(')');
        break;
    case E_RANGE:
        o.put("(to ");
        expr(o, e->a);
        o.space();
        expr(o, e->b);
        o.putc(')');
        break;
    case E_CASE_IS:
        o.put("(is ");
        o.put(opText(e->op, KW_NONE));
        o.space();
        expr(o, e->a);
        o.putc(')');
        break;
    case E_DECL:
        o.put("(decl ");
        if (e->flags & DF_BYVAL)
            o.put("byval ");
        if (e->flags & DF_SEG)
            o.put("seg ");
        name(o, e->name, e->suffix);
        if (e->flags & DF_ARRAY) {
            if (e->ival) {
                sprintf(tmp, "(%ld)", e->ival);
                o.put(tmp);
            } else {
                o.put("()");
            }
        }
        if (e->args) {
            o.put(" (dims");
            list(o, e->args);
            o.putc(')');
        }
        typeOf(o, e);
        o.putc(')');
        break;
    case E_TYPEOF:
        o.put("(typeof ");
        expr(o, e->a);
        o.space();
        o.put(e->typeName);
        o.putc(')');
        break;
    case E_NEW:
        o.put("(new ");
        o.put(e->typeName);
        list(o, e->args);
        o.putc(')');
        break;
    case E_CONST:
        o.put("(= ");
        name(o, e->name, e->suffix);
        o.space();
        expr(o, e->a);
        o.putc(')');
        break;
    case E_LETTERS:
        o.putc((char)e->ival);
        if (e->op != e->ival) {
            o.putc('-');
            o.putc((char)e->op);
        }
        break;
    }
}

void stmts(Out &o, const Stmt *s);

void open(Out &o, const char *word)
{
    o.putc('(');
    o.put(word);
}

void stmt(Out &o, const Stmt *s)
{
    switch (s->kind) {
    case S_LABEL:
        o.put("label:");
        o.put(s->name);
        return;
    case S_LET:
        open(o, "let");
        o.space();
        expr(o, s->a);
        o.space();
        expr(o, s->b);
        break;
    case S_CALL:
        open(o, (s->flags & SF_CALLS) ? "calls " : "call ");
        o.put(s->name);
        list(o, s->list);
        break;
    case S_PRINT:
        open(o, s->kw == KW_LPRINT ? "lprint" :
                s->kw == KW_WRITE ? "write" : "print");
        if (s->a) {
            o.space();
            expr(o, s->a);
        }
        if (s->b) {
            o.put(" (using ");
            expr(o, s->b);
            o.putc(')');
        }
        list(o, s->list);
        break;
    case S_INPUT:
        open(o, s->kw == KW_LINE ? "line-input" : "input");
        if (s->flags & SF_SEMI)
            o.put(" ;");
        if (s->a) {
            o.space();
            expr(o, s->a);
        }
        if (s->b) {
            o.put(" (prompt ");
            expr(o, s->b);
            o.put(s->op == T_COMMA ? " ,)" : " ;)");
        }
        list(o, s->list);
        break;
    case S_DATA:
        open(o, "data");
        list(o, s->list);
        break;
    case S_READ:
        open(o, "read");
        list(o, s->list);
        break;
    case S_RESTORE:
        open(o, "restore");
        if (s->name) {
            o.space();
            o.put(s->name);
        }
        break;
    case S_IF:
        if (s->flags & SF_BLOCK) {
            open(o, "if-block");
            o.space();
            expr(o, s->a);
            break;
        }
        open(o, "if");
        o.space();
        expr(o, s->a);
        o.put(" (then");
        if (s->body) {
            o.space();
            stmts(o, s->body);
        }
        o.putc(')');
        if (s->flags & SF_ELSE) {
            o.put(" (else");
            if (s->elseBody) {
                o.space();
                stmts(o, s->elseBody);
            }
            o.putc(')');
        }
        break;
    case S_ELSEIF:
        open(o, "elseif");
        o.space();
        expr(o, s->a);
        break;
    case S_ELSE:
        open(o, "else");
        break;
    case S_END_IF:
        open(o, "end-if");
        break;
    case S_FOR:
        open(o, "for");
        o.space();
        expr(o, s->a);
        o.space();
        expr(o, s->b);
        o.space();
        expr(o, s->c);
        if (s->d) {
            o.put(" (step ");
            expr(o, s->d);
            o.putc(')');
        }
        break;
    case S_NEXT:
        open(o, "next");
        list(o, s->list);
        break;
    case S_DO:
    case S_LOOP:
        open(o, s->kind == S_DO ? "do" : "loop");
        if (s->op) {
            o.put(s->op == KW_WHILE ? " (while " : " (until ");
            expr(o, s->a);
            o.putc(')');
        }
        break;
    case S_WHILE:
        open(o, "while");
        o.space();
        expr(o, s->a);
        break;
    case S_WEND:
        open(o, "wend");
        break;
    case S_SELECT:
        open(o, "select");
        o.space();
        expr(o, s->a);
        break;
    case S_CASE:
        open(o, (s->flags & SF_ELSE) ? "case-else" : "case");
        list(o, s->list);
        break;
    case S_END_SELECT:
        open(o, "end-select");
        break;
    case S_GOTO:
    case S_GOSUB:
        open(o, s->kind == S_GOTO ? "goto " : "gosub ");
        o.put(s->name);
        break;
    case S_RETURN:
        open(o, "return");
        if (s->name) {
            o.space();
            o.put(s->name);
        }
        break;
    case S_ON_GOTO:
        open(o, "on");
        o.space();
        expr(o, s->a);
        o.put(s->kw == KW_GOSUB ? " gosub" : " goto");
        list(o, s->list);
        break;
    case S_ON_ERROR:
        open(o, (s->flags & SF_LOCAL) ? "on-local-error " : "on-error ");
        if (s->kw == KW_RESUME)
            o.put("resume-next");
        else
            o.put(s->name);
        break;
    case S_RESUME:
        open(o, "resume");
        if (s->kw == KW_NEXT) {
            o.put(" next");
        } else if (s->name) {
            o.space();
            o.put(s->name);
        }
        break;
    case S_EXIT:
        open(o, "exit ");
        o.put(keywordText(s->kw));
        break;
    case S_END:
        open(o, "end");
        if (s->a) {
            o.space();
            expr(o, s->a);
        }
        break;
    case S_DIM:
        open(o, s->kw == KW_REDIM ? "redim" : "dim");
        if (s->flags & SF_SHARED)
            o.put(" shared");
        if (s->flags & SF_PRESERVE)
            o.put(" preserve");
        list(o, s->list);
        break;
    case S_CONST:
        open(o, "const");
        list(o, s->list);
        break;
    case S_DEFTYPE:
        open(o, keywordText(s->kw));
        list(o, s->list);
        break;
    case S_SHARED:
        open(o, "shared");
        list(o, s->list);
        break;
    case S_STATIC:
        open(o, "static");
        list(o, s->list);
        break;
    case S_COMMON:
        open(o, "common");
        if (s->flags & SF_SHARED)
            o.put(" shared");
        if (s->name) {
            o.put(" /");
            o.put(s->name);
            o.putc('/');
        }
        list(o, s->list);
        break;
    case S_TYPE:
        open(o, "type ");
        o.put(s->name);
        break;
    case S_TYPE_ELEM:
        open(o, "elem");
        list(o, s->list);
        break;
    case S_END_TYPE:
        open(o, "end-type");
        break;
    case S_SUB:
    case S_FUNCTION:
        open(o, s->kind == S_SUB ? "sub " : "function ");
        name(o, s->name, s->suffix);
        list(o, s->list);
        if (s->b)
            typeOf(o, s->b);
        if (s->flags & SF_STATIC)
            o.put(" static");
        break;
    case S_END_SUB:
        open(o, "end-sub");
        break;
    case S_END_FUNCTION:
        open(o, "end-function");
        break;
    case S_DECLARE:
        open(o, s->kw == KW_SUB ? "declare sub " : "declare function ");
        name(o, s->name, s->suffix);
        if (s->flags & SF_CDECL)
            o.put(" cdecl");
        if (s->alias) {
            o.put(" (alias \"");
            o.put(s->alias);
            o.put("\")");
        }
        if (s->flags & SF_PARAMS) {
            o.put(" (params");
            list(o, s->list);
            o.putc(')');
        }
        if (s->b)
            typeOf(o, s->b);
        break;
    case S_DEF_FN:
        open(o, "def ");
        name(o, s->name, s->suffix);
        list(o, s->list);
        if (s->a) {
            o.put(" = ");
            expr(o, s->a);
        }
        break;
    case S_END_DEF:
        open(o, "end-def");
        break;
    case S_METHOD:
        open(o, "method ");
        expr(o, s->a);
        break;
    case S_CLASS:
        open(o, s->op ? "declare class " : "class ");
        o.put(s->name);
        if (s->flags & SF_MUSTOVERRIDE)
            o.put(" mustinherit");
        break;
    case S_INHERITS:
        open(o, "inherits ");
        o.put(s->name);
        break;
    case S_MEMBERS:
        open(o, s->flags & SF_PRIVATE ? "private" :
                s->flags & SF_PROTECTED ? "protected" : "public");
        list(o, s->list);
        break;
    case S_END_CLASS:
        open(o, "end-class");
        break;
    case S_TRY:
        open(o, "try");
        break;
    case S_CATCH:
        open(o, "catch");
        list(o, s->list);
        if (s->b) {
            o.put(" when ");
            expr(o, s->b);
        }
        break;
    case S_FINALLY:
        open(o, "finally");
        break;
    case S_END_TRY:
        open(o, "end-try");
        break;
    case S_THROW:
        open(o, "throw");
        if (s->a) {
            o.space();
            expr(o, s->a);
        }
        break;
    case S_OPEN:
        open(o, "open");
        o.space();
        expr(o, s->a);
        if (s->kw == KW_ISAM) {
            o.put(" (for isam ");
            o.put(s->d->name);
            o.space();
            expr(o, s->c);
            o.putc(')');
        } else if (s->d) {
            o.put(" (mode ");
            expr(o, s->d);
            o.putc(')');
        } else {
            static const char *const modes[] = {
                "input", "output", "random", "append", "4", "binary"
            };
            int m = s->op & 0xFF, i = 0;
            while (i < 5 && (1 << i) != m)
                ++i;
            o.put(" (for ");
            o.put(modes[i]);
            o.putc(')');
            if (s->op & 0x0F00) {
                static const char *const acc[] = { "read", "write", "read-write" };
                o.put(" (access ");
                o.put(acc[((s->op >> 8) & 3) - 1]);
                o.putc(')');
            }
            if (s->op & 0xF000) {
                static const char *const lck[] = {
                    "lock-read-write", "lock-write", "lock-read", "shared"
                };
                o.space();
                o.put(lck[((s->op >> 12) & 7) - 1]);
            }
        }
        o.put(" (as ");
        expr(o, s->b);
        o.putc(')');
        if (s->c && s->kw != KW_ISAM) {
            o.put(" (len ");
            expr(o, s->c);
            o.putc(')');
        }
        break;
    case S_GET_PUT:
    case S_LOCK:
        open(o, s->kw == KW_GET ? "get" : s->kw == KW_PUT ? "put" :
                s->kw == KW_LOCK ? "lock" : "unlock");
        o.space();
        expr(o, s->a);
        if (s->b || s->c) {
            o.space();
            if (s->b)
                expr(o, s->b);
            else
                o.putc('_');
        }
        if (s->c) {
            o.put(s->kind == S_LOCK ? " to " : " ");
            expr(o, s->c);
        }
        break;
    case S_MID:
        open(o, "mid$");
        o.space();
        expr(o, s->a);
        o.space();
        expr(o, s->b);
        if (s->c) {
            o.space();
            expr(o, s->c);
        }
        o.put(" = ");
        expr(o, s->d);
        break;
    case S_LSET:
        open(o, s->kw == KW_LSET ? "lset " : "rset ");
        expr(o, s->a);
        o.put(" = ");
        expr(o, s->b);
        break;
    case S_FIELD:
        open(o, "field ");
        expr(o, s->a);
        for (const Expr *e = s->list; e; e = e->next) {
            o.put(" (");
            expr(o, e->a);
            o.put(" as ");
            expr(o, e->b);
            o.putc(')');
        }
        break;
    case S_EVENT:
        if (s->op == KW_GOSUB)
            o.put("(on ");
        else
            o.putc('(');
        o.put(keywordText(s->kw));
        if (s->a) {
            o.space();
            expr(o, s->a);
        }
        o.space();
        o.put(s->op == KW_GOSUB ? "gosub " : keywordText((Keyword)s->op));
        if (s->op == KW_GOSUB)
            o.put(s->name);
        break;
    case S_GRAPH:
        open(o, keywordText(s->kw));
        if (s->op == KW_PRINT)
            o.put(" print");
        else if (s->op == KW_USING)
            o.put(" using");
        else if (s->op) {
            char tmp[8];
            sprintf(tmp, " op%d", s->op);
            o.put(tmp);
        }
        if (s->a) {
            o.space();
            expr(o, s->a);
        }
        if (s->b) {
            o.put(" -");
            expr(o, s->b);
        }
        if (s->c) {
            o.space();
            expr(o, s->c);
        }
        for (const Expr *e = s->list; e; e = e->next) {
            o.space();
            expr(o, e);
        }
        break;
    case S_ISAM:
        open(o, keywordText(s->kw));
        if (s->op)
            o.put(" all");
        if (s->a) {
            o.space();
            expr(o, s->a);
        }
        if (s->b) {
            o.space();
            expr(o, s->b);
        }
        if (s->c) {
            o.space();
            expr(o, s->c);
        }
        for (const Expr *e = s->list; e; e = e->next) {
            o.space();
            expr(o, e);
        }
        break;
    case S_NAME:
        open(o, "name");
        o.space();
        expr(o, s->a);
        o.put(" as ");
        expr(o, s->b);
        break;
    case S_META:
        open(o, "meta ");
        o.put(s->name);
        if (s->alias) {
            o.put(" \"");
            o.put(s->alias);
            o.putc('"');
        }
        break;
    case S_GENERIC:
        open(o, s->kw == KW_SEG ? "DEF-SEG" :
                s->op == KW_LPRINT ? "WIDTH-LPRINT" : keywordText(s->kw));
        list(o, s->list);
        break;
    }
    o.putc(')');
}

void stmts(Out &o, const Stmt *s)
{
    for (; s; s = s->next) {
        stmt(o, s);
        if (s->next)
            o.put(" ");
    }
}

} // namespace

bool dumpStmts(const Stmt *s, char *out, int size)
{
    Out o(out, size);
    stmts(o, s);
    return o.ok();
}

} // namespace b16
