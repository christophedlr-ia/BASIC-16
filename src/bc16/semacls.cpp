/*
 * BASIC-16 - semantic analysis: classes (see sema.h and parsecls.cpp).
 *
 * A class is an SK_CLASS symbol with the list of its fields; its methods
 * are module procedures named CLASS@NAME (properties: CLASS@GET@NAME and
 * CLASS@SET@NAME), a name BASIC code cannot write. References to members
 * are rewritten here: a name with dots whose first part is an object
 * becomes a chain of E_FIELD, then each E_FIELD an E_OBJFLD (a field), an
 * E_INDEX (an element of an array field) or an E_METHOD.
 */
#include "sema.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

static TypeRef noType()
{
    return makeType(TB_NONE);
}

Symbol *Sema::classOf(TypeRef t) const
{
    return t.base == TB_OBJECT && t.arg >= 1 && t.arg <= nclasses_
               ? classes_[t.arg] : 0;
}

Symbol *Sema::method(const Symbol *cls, const char *prefix,
                     const char *name) const
{
    char key[NAME_SIZE];
    if (strlen(cls->name) + strlen(prefix) + strlen(name) + 2 > sizeof key)
        return 0;
    strcpy(key, cls->name);
    strcat(key, "@");
    strcat(key, prefix);
    strcat(key, name);
    return findProc(key);
}

Symbol *Sema::field(const Symbol *cls, const char *name) const
{
    return findElement((Symbol *)cls, name);
}

void Sema::procName(char *out, const char *name) const
{
    /* at most 40 + 1 + 4 + 40 characters */
    strcpy(out, class_->name);
    strcat(out, "@");
    int n = (int)strlen(out);
    upperName(out + n, NAME_SIZE - n, name, (int)strlen(name));
}

/* name is the FUNCTION being analyzed (NAME, CLASS@NAME, CLASS@GET@NAME) */
bool Sema::isResult(const char *name) const
{
    if (!proc_ || proc_->kind != SK_FUNCTION)
        return false;
    const char *own = strrchr(proc_->name, '@');
    return equalNames(own ? own + 1 : proc_->name, name);
}

/* A name the procedure itself declared or used */
bool Sema::isLocal(const char *name) const
{
    return locals_->find(name, SK_VAR) || locals_->find(name, SK_ARRAY) ||
           locals_->find(name, SK_CONST);
}

bool Sema::isMember(const char *name) const
{
    return field(class_, name) || method(class_, "", name) ||
           method(class_, "GET@", name) || method(class_, "SET@", name);
}

/* An expression made by the analysis; it lives as long as the line. */
Expr *Sema::node(ExprKind kind, const Expr *at)
{
    if (!nodes_)
        nodes_ = new Arena(8192);
    Expr *e = nodes_ ? (Expr *)nodes_->alloc(sizeof(Expr)) : 0;
    if (!e) {
        error(at, D_OUT_OF_MEMORY);
        return 0;
    }
    e->kind = kind;
    e->line = at->line;
    e->col = at->col;
    e->eline = at->eline;
    e->ecol = at->ecol;
    return e;
}

/* ---------------------------------------------------------------- */
/* Declarations                                                       */
/* ---------------------------------------------------------------- */

/* CLASS name, DECLARE CLASS name: the first reading starts */
void Sema::classStmt(Stmt *s)
{
    char name[NAME_SIZE];
    upperName(name, sizeof name, s->name, (int)strlen(s->name));
    classScan_ = true;
    Symbol *c = globals_->find(name, SK_CLASS);
    if (globals_->find(name, SK_RECORD) ||
        (c && ((c->flags & SYF_DEFINED) || s->op))) {
        error(s->line, s->col, D_DUP_DEF);
        c = 0;
    } else if (!c) {
        c = nclasses_ < MAX_CLASSES ? globals_->add(name, SK_CLASS) : 0;
        if (c) {
            c->number = (unsigned short)++nclasses_;
            c->type = makeType(TB_OBJECT, c->number);
            c->size = OBJ_HEADER;
            classes_[nclasses_] = c;
        } else {
            error(s->line, s->col, D_OUT_OF_MEMORY);
        }
    }
    if (!c) {
        /* in error: a class that no name reaches */
        c = globals_->add("@", SK_CLASS);
        if (!c)
            return;
        c->size = OBJ_HEADER;
    }
    class_ = c;
    if (!s->op)
        c->flags |= SYF_DEFINED;
}

void Sema::endClass(Stmt *s)
{
    if (!class_)
        return;
    class_->flags |= SYF_PARAMS;            /* its fields are known */
    if ((s->flags & SF_SCAN) && !s->op) {
        classScan_ = false;                 /* now the code */
        return;
    }
    s->name = class_->name;
    class_ = 0;
    classScan_ = false;
}

void Sema::membersStmt(Stmt *s)
{
    if (!class_)
        return;
    for (Expr *d = s->list; d; d = d->next) {
        addField(d, (s->flags & SF_PRIVATE) ? SYF_PRIVATE : 0);
        if (!classScan_ && err_)
            return;
        err_ = false;
    }
}

/*
 * A field: added at the first reading, which reports nothing; at the
 * second one, it is found again by its place in the source, or the error
 * is met again. When the class was DECLAREd, its fields must be the same.
 */
void Sema::addField(Expr *d, unsigned flags)
{
    TypeRef t;
    bool as;
    char name[NAME_SIZE];
    upperName(name, sizeof name, d->name, (int)strlen(d->name));
    Symbol *f = field(class_, name);
    if (f && f->addr == (unsigned)d->line && f->seg == (unsigned short)d->col &&
        !classScan_)
        return;
    if (!declType(d, t, as, false))
        return;
    if (strchr(name, '.')) {
        error(d, D_SYNTAX);
        return;
    }
    int dims = d->args ? 0 : (int)d->ival;
    for (Expr *b = d->args; b; b = b->next)
        ++dims;
    if (dims > MAX_FIELD_DIMS) {
        error(d, D_TOO_MANY_DIMS);
        return;
    }
    if (class_->flags & SYF_PARAMS) {
        if (f && !f->addr && sameType(f->type, t) && f->dims == dims &&
            (f->flags & SYF_PRIVATE) == flags) {
            f->addr = (unsigned)d->line;
            f->seg = (unsigned short)d->col;
            return;
        }
        error(d, D_DUP_DEF);
        return;
    }
    if (f) {
        error(d, D_DUP_DEF);
        return;
    }
    Bounds *bounds = 0;
    if (d->args) {
        /* a new array is made with each object: constant bounds */
        bounds = (Bounds *)malloc(dims * sizeof(Bounds));
        int i = 0;
        for (Expr *b = d->args; b && bounds; b = b->next, ++i) {
            Value lo, hi;
            long long l = 0, h = 0;
            Expr *last = b->kind == E_RANGE ? b->b : b;
            if ((b->kind == E_RANGE &&
                 (!constant(b->a, lo) || !isIntegral(lo.type))) ||
                !constant(last, hi) || !isIntegral(hi.type)) {
                error(last, D_INT_RANGE);
                break;
            }
            if (b->kind == E_RANGE)
                l = lo.i;
            h = hi.i;
            if (l < -32768L || h > 32767L || h < l) {
                error(last, D_INT_RANGE);
                break;
            }
            bounds[i].lo = (int)l;
            bounds[i].hi = (int)h;
        }
    }
    unsigned long size = dims ? 14 + 4UL * dims : typeSize(t);
    size = (size + 1) & ~1UL;
    Symbol *n = 0;
    if (!err_ && class_->size + size > 0x7FF0UL)
        error(d, D_CG_TOO_LARGE);
    if (!err_) {
        n = SymTable::create(name, dims ? SK_ARRAY : SK_ELEMENT);
        if (!n || (d->args && !bounds))
            error(d, D_OUT_OF_MEMORY);
    }
    if (err_) {
        free(bounds);
        if (n)
            SymTable::destroy(n);
        return;
    }
    n->type = t;
    n->dims = (unsigned char)dims;
    n->params = (Param *)bounds;
    n->flags = (unsigned short)(SYF_FIELD | flags | (as ? SYF_AS : 0) |
                                (dims ? SYF_DYNAMIC : 0));
    n->number = (unsigned short)class_->size;
    if (!(class_->flags & SYF_DEFINED)) {
        n->addr = 0;                        /* DECLARE CLASS */
    } else {
        n->addr = (unsigned)d->line;
        n->seg = (unsigned short)d->col;
    }
    class_->size = (unsigned)(class_->size + size);
    Symbol **last = &class_->elems;
    while (*last)
        last = &(*last)->next;
    *last = n;
    ++class_->count;
}

/* The heading of a method, before the code of the class is read */
void Sema::methodDecl(Stmt *s)
{
    char name[NAME_SIZE];
    if (!class_)
        return;
    procName(name, s->name);
    if (findProc(name))
        return;                             /* reported by procStmt() */
    SymKind kind = s->kind == S_SUB ? SK_SUB : SK_FUNCTION;
    TypeRef t = noType();
    if (kind == SK_FUNCTION && !resultType(s, s->name, t))
        return;
    unsigned count;
    bool ok;
    Param *p = params(s->list, count, ok);
    Symbol *m = ok ? globals_->add(name, kind) : 0;
    if (!m) {
        free(p);
        return;
    }
    m->type = t;
    m->params = p;
    m->count = (unsigned short)count;
    m->flags = (unsigned short)(SYF_PARAMS | SYF_METHOD |
                                ((s->flags & SF_PRIVATE) ? SYF_PRIVATE : 0));
}

/* ---------------------------------------------------------------- */
/* References                                                         */
/* ---------------------------------------------------------------- */

/* name, before a dot, is an object or a member of the current class. */
bool Sema::objectRoot(const char *name)
{
    if (proc_ || fn_) {
        Symbol *v = locals_->find(name, SK_VAR);
        if (v && (v->flags & SYF_AS)) {
            if (v->flags & SYF_ALIAS)
                v = v->target;
            return v->type.base == TB_OBJECT;
        }
    }
    if (inMethod()) {
        if (strcmp(name, "ME") == 0)
            return true;
        if (isResult(name))
            return proc_->type.base == TB_OBJECT;
        if (isMember(name))
            return true;
    }
    Symbol *v = lookup(name, SK_VAR, true, 0);
    if (v)
        return v->type.base == TB_OBJECT;
    v = globals_->find(name, SK_FUNCTION);
    return v && v->type.base == TB_OBJECT;
}

/*
 * e (E_VAR or E_INDEX) called name: true if it is ME, NOTHING, a member of
 * the current class or a path from an object, then e is rewritten and t is
 * its type (after an error, TB_NONE).
 */
bool Sema::objectRef(Expr *e, char *name, bool index, TypeRef &t)
{
    int how = how_;
    char *dot = strchr(name, '.');
    if (!dot) {
        if (inMethod() && !isLocal(name)) {
            if (!index && strcmp(name, "ME") == 0) {
                e->kind = E_ME;
                e->type = t = class_->type;
                how_ = REF_VALUE;
                return true;
            }
            if (isMember(name)) {
                how_ = REF_VALUE;
                e->type = t = memberRef(e, 0, class_, name, how);
                return true;
            }
        }
        if (!index && !e->suffix && strcmp(name, "NOTHING") == 0 &&
            !lookup(name, SK_VAR, true, 0) && !findConst(name) &&
            !lookup(name, SK_VAR, false, defType('N'))) {
            e->kind = E_NOTHING;
            e->type = t = makeType(TB_OBJECT);
            how_ = REF_VALUE;
            return true;
        }
        return false;
    }
    *dot = '\0';
    bool object = objectRoot(name);
    bool result = object && isResult(name) && !isLocal(name);
    *dot = '.';
    if (!object)
        return false;
    /* A.B.C(args): ((A).B).C(args) */
    const char *p = e->name;
    Expr *obj = 0;
    for (;;) {
        const char *q = strchr(p, '.');
        if (!q)
            break;
        Expr *n = node(obj ? E_FIELD : E_VAR, e);
        if (!n) {
            t = noType();
            return true;
        }
        if (!obj && result)
            n->flags |= EF_RESULT;
        n->a = obj;
        n->name = nodes_->copy(p, (int)(q - p));
        if (!n->name) {
            error(e, D_OUT_OF_MEMORY);
            t = noType();
            return true;
        }
        obj = n;
        p = q + 1;
    }
    e->kind = E_FIELD;
    e->a = obj;
    e->name = p;
    how_ = how;
    e->type = t = fieldRef(e);
    how_ = REF_VALUE;
    return true;
}

/*
 * e becomes the member name (upper case) of obj (0: ME), an object of class
 * cls. how: REF_SET, the left side of an assignment (a property gives its
 * SET, whose last argument is still missing); REF_CALL, a statement.
 */
TypeRef Sema::memberRef(Expr *e, Expr *obj, Symbol *cls, const char *name,
                        int how)
{
    TypeBase st = suffixType(e->suffix);
    Symbol *m = field(cls, name);
    if (!m)
        m = method(cls, "", name);
    if (!m) {
        Symbol *get = method(cls, "GET@", name);
        Symbol *set = method(cls, "SET@", name);
        m = how == REF_SET ? set : get;
        if (!m && (get || set)) {
            error(e, how == REF_SET ? D_READ_ONLY : D_WRITE_ONLY);
            return noType();
        }
    }
    if (!m) {
        error(e, D_ELEM_NOT_DEF);
        return noType();
    }
    if ((m->flags & SYF_PRIVATE) && cls != class_) {
        error(e, D_PRIVATE);
        return noType();
    }
    if (obj && obj->kind == E_ME)
        obj = 0;
    if (m->flags & SYF_FIELD) {
        if (st != TB_NONE && st != m->type.base &&
            !(st == TB_STRING && m->type.base == TB_FIXSTR)) {
            error(e, D_SYNTAX);
            return noType();
        }
        int n = 0;
        for (Expr *a = e->args; a; a = a->next)
            ++n;
        if (m->kind == SK_ARRAY) {
            if (n != m->dims) {
                error(e, n ? D_WRONG_DIMS : D_SYNTAX);
                return noType();
            }
            subscripts(e->args);
            e->kind = E_INDEX;
        } else {
            if (n || e->kind == E_INDEX) {
                error(e, D_SYNTAX);
                return noType();
            }
            e->kind = E_OBJFLD;
        }
        e->a = obj;
        e->sym = m;
        e->ival = (long)m->number;
        return m->type;
    }
    bool setter = m->kind == SK_SUB && strncmp(m->name + strlen(cls->name),
                                               "@SET@", 5) == 0;
    if (m->kind == SK_SUB && how != REF_CALL && !setter) {
        error(e, D_SYNTAX);
        return noType();
    }
    TypeRef t = setter ? m->params[m->count - 1].type : m->type;
    if (st != TB_NONE && st != t.base) {
        error(e, D_DUP_DEF);
        return noType();
    }
    if (!setter)
        callArgs(m, e->args, e->line, e->col);
    if (err_)
        return noType();
    e->kind = E_METHOD;
    e->a = obj;
    e->sym = m;
    return t;
}

/* NEW class(args) */
TypeRef Sema::newObject(Expr *e)
{
    if (e->type.base == TB_OBJECT)
        return e->type;                     /* done */
    Symbol *c = globals_->find(e->typeName, SK_CLASS);
    if (!c) {
        error(e, D_TYPE_NOT_DEF);
        return noType();
    }
    Symbol *m = method(c, "", "NEW");
    if (m && m->kind == SK_SUB) {
        if ((m->flags & SYF_PRIVATE) && c != class_) {
            error(e, D_PRIVATE);
            return noType();
        }
        callArgs(m, e->args, e->line, e->col);
        e->sym = m;
    } else if (e->args) {
        error(e, D_ARG_COUNT);
    }
    return err_ ? noType() : c->type;
}

/* CALL name(args), name args, or "a.name:", read as a label: true if name
   is a method. */
bool Sema::methodCall(Stmt *s)
{
    char name[NAME_SIZE];
    upperName(name, sizeof name, s->name, (int)strlen(s->name));
    if (strchr(name, '.')) {
        char *dot = strchr(name, '.');
        *dot = '\0';
        bool object = objectRoot(name);
        if (!object)
            return false;
    } else if (!inMethod() || !method(class_, "", name)) {
        return false;
    }
    static Expr at;
    at.line = s->line;
    at.col = s->col;
    Expr *e = node(s->list ? E_INDEX : E_VAR, &at);
    if (!e)
        return true;
    e->name = s->name;
    e->args = s->list;
    s->kind = S_METHOD;
    s->list = 0;
    s->a = e;
    methodStmt(s);
    return true;
}

/*
 * The call of a method as a statement. When it is not an object, the line
 * is an assignment without '=', as BC says.
 */
void Sema::methodStmt(Stmt *s)
{
    if (!nclasses_) {
        error(s->line, s->col, D_EQUAL_MISSING);
        return;
    }
    how_ = REF_CALL;
    operand(s->a);
    how_ = REF_VALUE;
    if (!err_ && s->a->kind != E_METHOD)
        error(s->line, s->col, D_EQUAL_MISSING);
}

} // namespace b16
