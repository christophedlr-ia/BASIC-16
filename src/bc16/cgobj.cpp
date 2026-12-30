/*
 * BASIC-16 - code generation (see codegen.h): classes.
 *
 * A variable of a class holds the near address of the object, 0 for
 * NOTHING; the runtime (src/rt/obj.c) counts the references. The value of
 * an expression is either borrowed (a variable, a field: the reference
 * belongs to it) or owned (NEW, a function: the code that uses it must
 * store it or drop it). Owned values that are only used in passing go to a
 * hidden variable (objSlot), released at the end of the statement.
 *
 * A method is a procedure whose last argument, after the address of the
 * result, is the address of its object (ME, at [bp+6]).
 */
#include "codegen.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

/* The E_OBJFLD of a field of an object or of an element of a record field,
   else 0 */
const Expr *CodeGen::fieldRoot(const Expr *e)
{
    while (e->kind == E_FIELD && (e->flags & EF_ELEMENT))
        e = e->a;
    return e->kind == E_OBJFLD ? e : 0;
}

/* A call of a FUNCTION, a DEF FN or a method */
bool CodeGen::isCall(const Expr *e)
{
    if (e->kind == E_METHOD)
        return true;
    return (e->kind == E_VAR || e->kind == E_INDEX) && e->sym &&
           (e->sym->kind == SK_FUNCTION || e->sym->kind == SK_DEFFN) &&
           !(e->flags & EF_RESULT);
}

void CodeGen::callFn(Expr *e)
{
    if (e->kind == E_METHOD)
        methodCall(e);
    else
        call(e->sym, e->args, e->line, e->col);
}

/* The parameter ME of the current method */
Mem CodeGen::meMem() const
{
    Mem m;
    m.base = Mem::BP;
    m.seg = 0;
    m.disp = 6;
    m.off = 0;
    return m;
}

/* A new variable for a reference, released at the end of the procedure */
Mem CodeGen::objVar()
{
    Mem m = tempMem(2, false);
    if (m.base == Mem::BP) {
        if (nobj_ >= MAX_FREE)
            unsupported(0, 0, "this many local objects");
        else
            obj_[nobj_++] = m.disp;
    }
    return m;
}

/* A hidden variable for a reference, released at the end of the statement.
   After a jump out of the statement, it still has one: it is released when
   the variable is used again, or by the end of the procedure. */
Mem CodeGen::objSlot()
{
    int i = procSlot_;
    while (i < nslots_ && slots_[i].busy)
        ++i;
    if (i == nslots_) {
        if (i == MAX_SLOTS) {
            unsupported(0, 0, "this many objects in a statement");
            return slots_[0].m;
        }
        slots_[i].m = objVar();
        ++nslots_;
    }
    slots_[i].busy = slots_[i].held = true;
    return slots_[i].m;
}

/* The slot m is empty again. */
void CodeGen::slotDone(const Mem &m)
{
    for (int i = procSlot_; i < nslots_; ++i)
        if (slots_[i].m.disp == m.disp)
            slots_[i].held = false;
}

/* The end of a statement */
void CodeGen::dropSlots()
{
    for (int i = procSlot_; i < nslots_; ++i) {
        if (slots_[i].held && active()) {
            code_->loadAddr(R_AX, slots_[i].m);
            code_->push(R_AX);
            callRt("B$OBJD");
        }
        slots_[i].busy = slots_[i].held = false;
    }
}

/* The value of e needs hidden references */
bool CodeGen::makesObject(const Expr *e)
{
    for (; e; e = e->next) {
        if (e->kind == E_NEW || (e->type.base == TB_OBJECT && isCall(e)))
            return true;
        if (makesObject(e->a) || makesObject(e->b) || makesObject(e->args))
            return true;
    }
    return false;
}

/* What the address in pointer (BP or DATA) points to */
Mem CodeGen::through(const Mem &pointer)
{
    Mem m = pointer;
    m.base = pointer.base == Mem::BP ? Mem::PARAM : Mem::IND;
    m.off = 0;
    return m;
}

/* m = AX, an object */
void CodeGen::objSet(const Mem &m, bool owned)
{
    code_->push(R_AX);
    pushFarMem(m);
    callRt(owned ? "B$OBJM" : "B$OBJS");
}

/* AX = the object e; owned: its reference must be stored or dropped */
void CodeGen::objValue(Expr *e, bool &owned)
{
    owned = false;
    while (e->kind == E_PAREN)
        e = e->a;
    if (!active())
        return;
    Mem m;
    if (e->hoist) {
        code_->movRegMem(R_AX, hoist_[e->hoist - 1]);
        return;
    }
    switch (e->kind) {
    case E_NOTHING:
        code_->aluRegReg(A_XOR, R_AX, R_AX);
        owned = true;
        return;
    case E_ME:
        code_->movRegMem(R_AX, meMem());
        return;
    case E_NEW:
        objNew(e);
        owned = true;
        return;
    case E_CAST:
        /* AX again, or "Type mismatch" (which drops an owned one) */
        objValue(e->a, owned);
        code_->push(R_AX);
        pushClass(sema_.classType(e->type));
        code_->movRegImm(R_AX, owned);
        code_->push(R_AX);
        callRt("B$OBJK");
        return;
    default:
        break;
    }
    if (isCall(e)) {
        callFn(e);
        owned = true;
        return;
    }
    if (lval(e, m))
        code_->movRegMem(R_AX, m);
}

/* m = e, m being a variable whose address needs no code */
void CodeGen::objStore(const Mem &m, Expr *e)
{
    bool owned;
    objValue(e, owned);
    objSet(m, owned);
}

/* target = v */
void CodeGen::objLet(Expr *target, Expr *v)
{
    bool owned;
    Mem m;
    objValue(v, owned);
    code_->push(R_AX);
    if (!lval(target, m))
        return;
    pushFarMem(m);
    callRt(owned ? "B$OBJM" : "B$OBJS");
}

/* "Object variable not set" if pointer is NOTHING */
void CodeGen::objCheck(const Mem &pointer)
{
    code_->ensure(24, 8);
    code_->aluMemImm(A_CMP, pointer, 0);
    unsigned ok = code_->jccShort(CC_NE);
    callRt("B$OBJ0");
    code_->land(ok);
}

/* m = the memory of the object obj (0: ME) */
bool CodeGen::objBase(Expr *obj, Mem &m)
{
    if (isMe(obj)) {
        m = through(meMem());
        return active();
    }
    while (obj->kind == E_PAREN)
        obj = obj->a;
    Mem p;
    if (obj->hoist) {
        p = hoist_[obj->hoist - 1];
    } else if (!keepBase_ && obj->kind == E_VAR && obj->sym &&
               obj->sym->kind == SK_VAR && varMem(obj, p) &&
               (p.base == Mem::BP || p.base == Mem::DATA)) {
        /* the variable itself */
    } else {
        bool owned;
        objValue(obj, owned);
        if (owned || keepBase_) {
            p = objSlot();
            objSet(p, owned);
        } else {
            p = tempMem(2, false);
            code_->movMemReg(p, R_AX);
        }
    }
    if (!active())
        return false;
    objCheck(p);
    m = through(p);
    return active();
}

/* Flags of a IS b (jump if equal) */
void CodeGen::objCompare(Expr *e)
{
    Mem kept[2];
    for (int i = 0; i < 2 && active(); ++i) {
        bool owned;
        Expr *x = i == 0 ? e->a : e->b;
        objValue(x, owned);
        while (x->kind == E_PAREN)
            x = x->a;
        if (owned && x->kind != E_NOTHING) {
            kept[i] = objSlot();
            objSet(kept[i], true);
            code_->movRegMem(R_AX, kept[i]);
        }
        if (i == 0)
            code_->push(R_AX);
    }
    code_->pop(R_CX);
    code_->aluRegReg(A_CMP, R_AX, R_CX);
}

/* Pushes the address of a class (CLASS@). */
void CodeGen::pushClass(const Symbol *c)
{
    char name[96];
    if (!c) {
        internal(0, 0);
        return;
    }
    strcpy(name, c->name);
    strcat(name, "@");
    code_->ensure(8);
    code_->byte(0xB8);                      /* mov ax, offset CLASS@ */
    code_->extOffset(ext(name));
    code_->push(R_AX);
}

/* AX = TYPEOF a IS class */
void CodeGen::objTypeOf(Expr *e)
{
    char name[96];
    bool owned;
    upperName(name, sizeof name, e->typeName, (int)strlen(e->typeName));
    objValue(e->a, owned);
    if (owned) {
        Mem m = objSlot();
        objSet(m, true);
        code_->movRegMem(R_AX, m);
    }
    code_->push(R_AX);
    pushClass(sema_.global(name, SK_CLASS));
    callRt("B$OBJI");
}

/* AX = NEW class(args), owned */
void CodeGen::objNew(Expr *e)
{
    char name[96];
    Symbol *c = 0;
    upperName(name, sizeof name - 1, e->typeName, (int)strlen(e->typeName));
    c = sema_.global(name, SK_CLASS);
    if (!c) {
        internal(e->line, e->col);
        return;
    }
    pushClass(c);
    callRt("B$OBJN");
    if (!e->sym)
        return;
    Mem slot = objSlot();
    objSet(slot, true);
    call(e->sym, e->args, e->line, e->col, false, &slot);
    code_->movRegMem(R_AX, slot);
    code_->movMemImm(slot, 0);
    slotDone(slot);
}

/*
 * Calls method e; the result is left as call() does. The object is kept
 * alive during the call, whatever the method does with the variable.
 */
void CodeGen::methodCall(Expr *e)
{
    bool over = e->sym->number && !(e->flags & EF_BASE);
    if (isMe(e->a)) {
        Mem me = meMem();
        call(e->sym, e->args, e->line, e->col, false, &me, over);
        return;
    }
    Mem slot;
    bool drop = !e->a->hoist;
    if (drop) {
        bool owned;
        objValue(e->a, owned);
        slot = objSlot();
        objSet(slot, owned);
    } else {
        slot = hoist_[e->a->hoist - 1];
    }
    if (!active())
        return;
    objCheck(slot);
    call(e->sym, e->args, e->line, e->col, false, &slot, over);
    if (!drop)
        return;
    int k = e->sym->kind == SK_FUNCTION ? kindOf(e->sym->type) : K_BAD;
    bool inAx = k == K_INT || k == K_LONG || k == K_STR || k == K_OBJ;
    if (inAx)
        code_->push(R_AX);
    if (k == K_LONG)
        code_->push(R_DX);
    code_->loadAddr(R_AX, slot);
    code_->push(R_AX);
    callRt("B$OBJD");
    slotDone(slot);
    if (k == K_LONG)
        code_->pop(R_DX);
    if (inAx)
        code_->pop(R_AX);
}

/* obj.method args: the result of a FUNCTION is not used */
void CodeGen::methodStmt(Stmt *s)
{
    Expr *e = s->a;
    methodCall(e);
    if (e->sym->kind != SK_FUNCTION)
        return;
    int k = kindOf(e->sym->type);
    if (k == K_STR || k == K_OBJ) {
        code_->push(R_AX);
        callRt(k == K_STR ? "B$STDL" : "B$OBJR");
    }
}

/* Array fields: their descriptor is found again in each statement. */
void CodeGen::freeFieldArrays()
{
    ArrInfo **pp = &arrays_;
    while (*pp) {
        ArrInfo *a = *pp;
        if (a->at) {
            *pp = a->next;
            free(a);
        } else {
            pp = &a->next;
        }
    }
}

/*
 * END CLASS: the description of the class, CLASS@ in BC_CN, for the
 * runtime (words):
 *   size of an object, address of the base class or 0,
 *   far address of its own SUB FINALIZE or 0,
 *   for each field of its own that needs care: its kind, its offset, and for an array
 *   (kind 3) what its elements are (0 numbers, 1 strings, 2 objects), its
 *   flags << 8 | dimensions as given to B$DDIM (0: made by REDIM), the
 *   element size, then for each dimension the upper and lower bounds;
 *   0.
 * Before CLASS@, the far addresses of the virtual methods (OVERRIDABLE), the
 * first one last: number n is at CLASS@ - 4 * n in all derived classes too.
 */
void CodeGen::classEnd(Stmt *s)
{
    Symbol *c = sema_.global(s->name, SK_CLASS);
    if (!c) {
        internal(s->line, s->col);
        return;
    }
    if (opt_.farStrings) {
        unsupported(s->line, s->col, "classes with /FS");
        return;
    }
    char name[96];
    strcpy(name, c->name);
    strcat(name, "@FINALIZE");
    Symbol *fin = sema_.global(name, SK_SUB);
    if (fin && fin->count) {
        diag_.report(s->line, s->col, D_ARG_COUNT);
        return;
    }
    unsigned finExt = fin ? ext(name) : 0;
    cnSize_ = (cnSize_ + 1) & ~1u;
    unsigned at = cnSize_;
    unsigned char b[2 * (5 + 2 * 8)];
    memset(b, 0, sizeof b);
    OmfFixup f;
    f.loc = OMF_LOC_POINTER;
    f.selfRelative = false;
    f.frameMethod = OMF_M_TARGET;
    f.frameIndex = 0;
    f.targetMethod = OMF_M_EXTERNAL;
    f.displacement = 0;
    for (unsigned i = c->seg; i-- > 0; at += 4) {
        const Symbol *m = sema_.slots(c)[i];
        if (m->dims) {
            w_->data(SEG_CN, at, b, 4);     /* MUSTOVERRIDE */
            continue;
        }
        f.targetIndex = ext(m->name);
        w_->data(SEG_CN, at, b, 4, &f);
    }
    unsigned baseExt = 0;
    if (c->target) {
        strcpy(name, c->target->name);
        strcat(name, "@");
        baseExt = ext(name);
    }
    strcpy(name, c->name);
    strcat(name, "@");
    w_->publicSym(name, GRP_DGROUP, SEG_CN, at);
    dbgClassAt(c, at);
    b[0] = (unsigned char)(c->size & 0xFF);
    b[1] = (unsigned char)(c->size >> 8);
    w_->data(SEG_CN, at, b, 2);
    b[0] = b[1] = 0;
    if (c->target) {
        OmfFixup o = f;
        o.loc = OMF_LOC_OFFSET;
        o.frameMethod = OMF_M_GROUP;
        o.frameIndex = GRP_DGROUP;
        o.targetIndex = baseExt;
        w_->data(SEG_CN, at + 2, b, 2, &o);
    } else {
        w_->data(SEG_CN, at + 2, b, 2);
    }
    at += 4;
    if (fin) {
        f.targetIndex = finExt;
        w_->data(SEG_CN, at, b, 4, &f);
    } else {
        w_->data(SEG_CN, at, b, 4);
    }
    at += 4;
    for (Symbol *e = c->elems; e; e = e->next) {
        unsigned w[5 + 2 * 8];
        int n = 0;
        int t = e->type.base;
        if (e->kind == SK_ARRAY) {
            const Bounds *d = (const Bounds *)e->params;
            w[n++] = 3;
            w[n++] = e->number;
            w[n++] = t == TB_STRING ? 1 : t == TB_OBJECT ? 2 : 0;
            w[n++] = !d ? 0 : (t == TB_STRING ? 0x8000u :
                               opt_.hugeArr ? 0x0200u : 0x0100u) | e->dims;
            w[n++] = sema_.typeSize(e->type);
            for (int i = e->dims - 1; d && i >= 0; --i) {
                /* the order of the descriptor: the last one first */
                int j = opt_.rowMajor ? e->dims - 1 - i : i;
                w[n++] = (unsigned)d[j].hi & 0xFFFFu;
                w[n++] = (unsigned)d[j].lo & 0xFFFFu;
            }
        } else if (t == TB_STRING || t == TB_OBJECT) {
            w[n++] = t == TB_STRING ? 1 : 2;
            w[n++] = e->number;
        } else {
            continue;
        }
        for (int i = 0; i < n; ++i) {
            b[2 * i] = (unsigned char)(w[i] & 0xFF);
            b[2 * i + 1] = (unsigned char)(w[i] >> 8);
        }
        w_->data(SEG_CN, at, b, 2 * n);
        at += 2 * n;
    }
    b[0] = b[1] = 0;
    w_->data(SEG_CN, at, b, 2);
    cnSize_ = at + 2;
}

} // namespace b16
