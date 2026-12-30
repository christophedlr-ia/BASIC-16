/*
 * BASIC-16 - code generation (see codegen.h): arrays.
 */
#include "codegen.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

/* ---------------------------------------------------------------- */
/* Arrays                                                             */
/* ---------------------------------------------------------------- */

CodeGen::ArrInfo *CodeGen::newArr(Symbol *s, int dims)
{
    unsigned elem = sema_.typeSize(s->type);
    if (!elem) {
        unsupported(0, 0, typeName(s->type.base));
        return 0;
    }
    /* the bounds follow the structure */
    unsigned head = (sizeof(ArrInfo) + sizeof(long) - 1) & ~(sizeof(long) - 1);
    unsigned size = head + dims * (sizeof(long) + sizeof(unsigned));
    ArrInfo *a = (ArrInfo *)malloc(size);
    if (!a) {
        diag_.report(0, 0, D_OUT_OF_MEMORY);
        ok_ = false;
        return 0;
    }
    memset(a, 0, size);
    a->lb = (long *)((char *)a + head);
    a->cnt = (unsigned *)(a->lb + dims);
    a->sym = s;
    a->dims = (unsigned char)dims;
    a->elem = elem;
    a->isString = s->type.base == TB_STRING;
    a->seg = SEG_DATA;
    a->cnDesc = -1;
    a->local = (proc_ || fn_) &&
               (s->flags & (SYF_LOCAL | SYF_PARAM | SYF_STATIC)) != 0;
    a->next = arrays_;
    arrays_ = a;
    return a;
}

/* Forgets the arrays of the procedure that ends (their symbols go). */
void CodeGen::endArrays()
{
    ArrInfo **pp = &arrays_;
    while (*pp) {
        ArrInfo *a = *pp;
        if (a->local) {
            *pp = a->next;
            free(a);
        } else {
            pp = &a->next;
        }
    }
}

/*
 * The array of symbol s: as DIM made it, or an array parameter, or an
 * array used without DIM (static, bounds OPTION BASE TO 10).
 */
CodeGen::ArrInfo *CodeGen::arrInfo(Symbol *s, const Expr *at)
{
    bool isField = (s->flags & SYF_FIELD) != 0;
    for (ArrInfo *a = arrays_; a; a = a->next)
        if (a->sym == s && (!isField || a->at == at))
            return a;
    if (isField) {
        /* the descriptor is in the object; forgotten after the statement */
        Mem m;
        if (!objBase(at->kind == E_INDEX ? at->a : 0, m))
            return 0;
        ArrInfo *a = newArr(s, s->dims);
        if (!a)
            return 0;
        a->at = at;
        a->desc = memPlus(m, (int)s->number);
        return a;
    }
    if (s->flags & SYF_PARAM) {
        if (!proc_ || s->number >= proc_->count) {
            internal(at->line, at->col);
            return 0;
        }
        ArrInfo *a = newArr(s, s->dims);
        if (!a)
            return 0;
        a->desc.base = Mem::PARAM;
        a->desc.seg = 0;
        a->desc.disp = (int)paramOffset(proc_, s->number);
        a->desc.off = 0;
        return a;
    }
    if (s->flags & SYF_IMPLICIT) {
        ArrInfo *a = newArr(s, s->dims);
        if (!a)
            return 0;
        a->isStatic = true;
        for (int i = 0; i < a->dims; ++i) {
            a->lb[i] = optionBase_;
            a->cnt[i] = (unsigned)(11 - optionBase_);
        }
        return a;
    }
    unsupported(at, "arrays used before their DIM");
    return 0;
}

/* Allocates the data of a static array at size (in segment seg). */
bool CodeGen::placeStatic(ArrInfo *a, unsigned seg, unsigned &size)
{
    if (a->placed)
        return true;
    unsigned long total = a->elem;
    for (int i = 0; i < a->dims; ++i)
        total *= a->cnt[i];
    size = (size + 1) & ~1u;
    if (total > 0xFFF0UL || (unsigned long)size + total > 0xFFF0UL) {
        diag_.report(0, 0, D_CG_TOO_LARGE);
        ok_ = false;
        return false;
    }
    a->seg = seg;
    a->data = size;
    a->placed = true;
    size = (unsigned)(size + total);
    return true;
}

/* Element (0, 0, ...) of a static array, as an offset (16 bits) */
static unsigned adjusted(unsigned data, const long *lb, const unsigned *cnt,
                         int dims, unsigned elem)
{
    long idx = 0, stride = 1;
    for (int i = 0; i < dims; ++i) {
        idx += lb[i] * stride;
        stride *= (long)cnt[i];
    }
    return (unsigned)(((long)data - idx * (long)elem) & 0xFFFFL);
}

static void putWord(unsigned char *p, long v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
}

/* The descriptor of a static array, in BC_CN (written once) */
long CodeGen::staticDesc(ArrInfo *a)
{
    if (a->cnDesc >= 0)
        return a->cnDesc;
    if (!placeStatic(a, SEG_DATA, dataSize_))
        return -1;
    static unsigned char d[14 + 4 * MAX_DIMS];
    unsigned size = 14 + 4 * a->dims;
    memset(d, 0, sizeof d);
    d[8] = a->dims;
    d[9] = (unsigned char)(0x40 | (a->isString ? 0x80 : 0));
    putWord(d + 0x0C, (long)a->elem);
    for (int i = 0; i < a->dims; ++i) {
        int j = a->dims - 1 - i;            /* from the last dimension */
        putWord(d + 0x0E + 4 * i, (long)a->cnt[j]);
        putWord(d + 0x10 + 4 * i, a->lb[j]);
    }
    unsigned off = cnSize_;
    OmfFixup f;
    f.selfRelative = false;
    f.frameMethod = OMF_M_GROUP;
    f.frameIndex = GRP_DGROUP;
    f.targetMethod = OMF_M_SEGMENT;
    f.targetIndex = a->seg;
    f.displacement = (long)a->data;
    if (opt_.farStrings && a->isString) {
        /* the pointer is to a word before the descriptor, which holds the
           offset of the data */
        f.loc = OMF_LOC_OFFSET;
        w_->data(SEG_CN, off, d, 2, &f);
        f.targetIndex = SEG_CN;
        f.displacement = (long)off;
        off += 2;
    }
    f.loc = OMF_LOC_POINTER;
    w_->data(SEG_CN, off, d, 4, &f);
    f.targetIndex = a->seg;
    w_->data(SEG_CN, off + 4, d + 4, 6);
    f.loc = OMF_LOC_OFFSET;
    f.displacement = (long)adjusted(a->data, a->lb, a->cnt, a->dims, a->elem);
    w_->data(SEG_CN, off + 0x0A, d + 0x0A, 2, &f);
    w_->data(SEG_CN, off + 0x0C, d + 0x0C, size - 0x0C);
    if ((unsigned long)off + size > 0xFFF0UL) {
        diag_.report(0, 0, D_CG_TOO_LARGE);
        ok_ = false;
    }
    cnSize_ = off + size;
    a->cnDesc = (long)off;
    return a->cnDesc;
}

/* reg = near address of the descriptor (BX is used for a static one) */
void CodeGen::descAddr(ArrInfo *a, int reg)
{
    if (!a->isStatic) {
        code_->loadAddr(reg, a->desc);
        return;
    }
    long d = staticDesc(a);
    if (d < 0)
        return;
    /* As BC: the segment of the far pointer is set at run time too. */
    code_->movRegOffset(R_BX, SEG_CN, (unsigned)d);
    Mem m;
    m.base = Mem::BX;
    m.seg = 0;
    m.disp = 2;
    m.off = 0;
    code_->movMemSeg(m, S_DS);
    if (reg != R_BX)
        code_->movRegReg(reg, R_BX);
}

/* BX = AX * size */
void CodeGen::scale(unsigned size)
{
    int k = 0;
    while (k < 15 && (1u << k) < size)
        ++k;
    if ((1u << k) == size) {
        code_->movRegReg(R_BX, R_AX);
        code_->shlReg(R_BX, k);
        return;
    }
    code_->movRegImm(R_CX, size);
    code_->group3Reg(G3_IMUL, R_CX);
    code_->movRegReg(R_BX, R_AX);
}

/* The number of subscripts of e, an element of a; 0: error */
int CodeGen::subscripts(const Expr *e, ArrInfo *a)
{
    int n = 0;
    for (const Expr *x = e->args; x; x = x->next)
        ++n;
    if (!a->dims && !a->isStatic) {
        a->dims = (unsigned char)n;         /* array parameter, COMMON */
        if (n > BIG_DIMS && a->sym && !(a->sym->flags & SYF_PARAM)) {
            unsupported(e, "COMMON arrays of more than 8 dimensions");
            return 0;
        }
    }
    if (n != a->dims || n == 0) {
        internal(e->line, e->col);
        return 0;
    }
    return n;
}

/* Subscript (or bounds) i of a list of n, in the order of storage: the
   first one varies fastest, or the last one with /R */
Expr *CodeGen::subscript(Expr *list, int n, int i) const
{
    if (opt_.rowMajor)
        i = n - 1 - i;
    while (i-- > 0)
        list = list->next;
    return list;
}

/* The elements of a are found by the runtime (B$HARY), which checks the
   subscripts: /D, and dynamic arrays with /Ah */
bool CodeGen::byRuntime(const ArrInfo *a) const
{
    return opt_.debug || (opt_.hugeArr && !a->isStatic);
}

/* The n subscripts are pushed: B$HARY(subscripts, n), BX = descriptor;
   the element is at ES:BX (BX for a static array, or strings) */
Mem CodeGen::hary(ArrInfo *a, int n, int off)
{
    code_->movRegImm(R_AX, (unsigned)n);
    code_->push(R_AX);
    if (a->isStatic) {
        long d = staticDesc(a);
        if (d >= 0)
            code_->movRegOffset(R_BX, SEG_CN, (unsigned)d);
    } else {
        code_->loadAddr(R_BX, a->desc);
    }
    callRt("B$HARY");
    Mem m;
    m.base = a->isString || a->isStatic ? Mem::BX : Mem::ESBX;
    m.seg = 0;
    m.disp = off;
    m.off = 0;
    return m;
}

/* m = the element off bytes into e (E_INDEX) */
bool CodeGen::element(Expr *e, ArrInfo *a, int off, Mem &m)
{
    if (byRuntime(a)) {
        int n = subscripts(e, a);
        if (!n)
            return false;
        for (int i = 0; i < n; ++i)
            pushInt(subscript(e->args, n, i));
        m = hary(a, n, off);
        return active();
    }
    bool dyn;
    if (!elemRel(e, a, m, dyn))
        return false;
    m = dyn ? elemFinish(a, off) : memPlus(m, off);
    return true;
}

/* The element c.elem of a dynamic array, whose place is kept in c.rel
   (its offset, or its subscripts) for elemAgain() */
bool CodeGen::elemSave(CopyBack &c, Mem &m)
{
    if (byRuntime(c.arr)) {
        int n = subscripts(c.elem, c.arr);
        if (!n)
            return false;
        c.rel = tempMem(2 * (unsigned)n, false);
        for (int i = 0; i < n; ++i) {
            value(subscript(c.elem->args, n, i), K_INT);
            code_->movMemReg(memPlus(c.rel, 2 * i), R_AX);
        }
        m = elemAgain(c);
        return active();
    }
    bool dyn;
    if (!elemRel(c.elem, c.arr, m, dyn))
        return false;
    c.rel = tempMem(2, false);
    code_->movMemReg(c.rel, R_BX);
    m = elemFinish(c.arr, c.off);
    return true;
}

Mem CodeGen::elemAgain(const CopyBack &c)
{
    if (byRuntime(c.arr)) {
        int n = c.arr->dims;
        for (int i = 0; i < n; ++i)
            code_->pushMem(memPlus(c.rel, 2 * i));
        return hary(c.arr, n, c.off);
    }
    code_->movRegMem(R_BX, c.rel);
    return elemFinish(c.arr, c.off);
}

/*
 * The element e (E_INDEX) of array a. Static array: m is the element
 * (no code when the subscripts are constants, else [bx + fixup]).
 * Dynamic array: BX = offset of the element from element (0, 0, ...),
 * dyn = true; elemFinish() adds the address of the data. Column-major
 * order, as BC: the first subscript varies fastest. No bounds check (BC
 * without /D).
 */
bool CodeGen::elemRel(Expr *e, ArrInfo *a, Mem &m, bool &dyn)
{
    int n = subscripts(e, a);
    if (!n)
        return false;
    dyn = !a->isStatic;
    if (a->isStatic) {
        if (!placeStatic(a, SEG_DATA, dataSize_))
            return false;
        long idx = 0, stride = 1;
        bool constant = true;
        for (int i = 0; i < n && constant; ++i) {
            long c;
            if (!intConst(subscript(e->args, n, i), c))
                constant = false;
            else
                idx += (c - a->lb[i]) * stride;
            stride *= (long)a->cnt[i];
        }
        if (constant) {
            m.base = Mem::DATA;
            m.seg = a->seg;
            m.disp = (int)(unsigned)(((long)a->data + idx * (long)a->elem)
                                     & 0xFFFFL);
            m.off = 0;
            return true;
        }
    } else if (n == 1) {
        long c;
        if (intConst(e->args, c)) {
            code_->movRegImm(R_BX, lo16(c * (long)a->elem));
            return true;
        }
    }
    /* AX = s1 + c1 * (s2 + c2 * (s3 ...)) */
    for (int i = 0; i < n - 1; ++i) {
        value(subscript(e->args, n, i), K_INT);
        code_->push(R_AX);
    }
    value(subscript(e->args, n, n - 1), K_INT);
    if (dyn && n > 1)
        code_->loadAddr(R_SI, a->desc);
    for (int i = n - 2; i >= 0; --i) {
        if (dyn) {
            Mem c;
            c.base = Mem::SI;
            c.seg = 0;
            c.disp = 0x0E + 4 * (n - 1 - i);
            c.off = 0;
            code_->group3Mem(G3_IMUL, c);
        } else {
            code_->movRegImm(R_CX, a->cnt[i]);
            code_->group3Reg(G3_IMUL, R_CX);
        }
        code_->pop(R_CX);
        code_->aluRegReg(A_ADD, R_AX, R_CX);
    }
    scale(a->elem);
    if (a->isStatic) {
        m.base = Mem::BX;
        m.seg = a->seg;
        m.disp = (int)adjusted(a->data, a->lb, a->cnt, a->dims, a->elem);
        m.off = 0;
    }
    return true;
}

/* BX += offset of element (0, 0, ...); far arrays: ES = their segment */
Mem CodeGen::elemFinish(ArrInfo *a, int off)
{
    code_->loadAddr(R_SI, a->desc);
    Mem d;
    d.base = Mem::SI;
    d.seg = 0;
    d.disp = 0x0A;
    d.off = 0;
    code_->aluRegMem(A_ADD, R_BX, d);
    Mem m;
    m.base = a->isString ? Mem::BX : Mem::ESBX;
    m.seg = 0;
    m.disp = off;
    m.off = 0;
    if (!a->isString) {
        d.disp = 2;
        code_->movSegMem(S_ES, d);
    }
    return m;
}

/* e is an element of an array (or a record element of one): the array,
   the E_INDEX and the record element offset. */
CodeGen::ArrInfo *CodeGen::elemArray(Expr *e, Expr **index, int *off)
{
    int o = 0;
    while (e->kind == E_FIELD && (e->flags & EF_ELEMENT)) {
        o += (int)e->ival;
        e = e->a;
    }
    if (e->kind != E_INDEX || !e->args || !e->sym ||
        e->sym->kind != SK_ARRAY)
        return 0;
    ArrInfo *a = arrInfo(e->sym, e);
    if (!a)
        return 0;
    *index = e;
    *off = o;
    return a;
}

/* A string operand that is only an address: a constant, a variable, a
   constant element of a static array (no temporary, no call) */
bool CodeGen::simpleStr(Expr *e)
{
    Value v;
    while (e->kind == E_PAREN)
        e = e->a;
    if (sema_.constant(e, v))
        return v.type == TB_STRING;
    if (e->type.base != TB_STRING || e->hoist || !e->sym ||
        (e->kind != E_VAR && e->kind != E_INDEX))
        return false;
    if (e->sym->kind != SK_VAR && e->sym->kind != SK_ARRAY)
        return false;
    return stable(e);
}

/* No code is needed to address e (a variable, a constant element). */
bool CodeGen::stable(const Expr *e)
{
    while (e->kind == E_FIELD && (e->flags & EF_ELEMENT))
        e = e->a;
    if (e->kind == E_OBJFLD)
        return isMe(e->a);
    if (e->kind != E_INDEX)
        return true;
    if (!e->args || !e->sym || e->sym->kind != SK_ARRAY)
        return true;                        /* reported by lval() */
    if (opt_.debug)
        return false;
    ArrInfo *a = 0;
    for (ArrInfo *x = arrays_; x; x = x->next)
        if (x->sym == e->sym)
            a = x;
    if (!a || !a->isStatic)
        return false;
    for (Expr *s = e->args; s; s = s->next) {
        long c;
        if (!intConst(s, c))
            return false;
    }
    return true;
}

/*
 * The name of a FUNCTION that returns a record, when e is a call of it, an
 * element of a call (F(1).X) or the result of the current function
 * (EF_RESULT); else 0.
 */
const Expr *CodeGen::recordFn(const Expr *e)
{
    while (e->kind == E_FIELD && (e->flags & EF_ELEMENT))
        e = e->a;
    return (e->kind == E_VAR || e->kind == E_INDEX ||
            e->kind == E_METHOD) && e->sym &&
           e->sym->kind == SK_FUNCTION && e->sym->type.base == TB_RECORD
               ? e : 0;
}

bool CodeGen::lval(Expr *e, Mem &m)
{
    Expr *index;
    int off;
    if (fieldRoot(e)) {
        off = 0;
        for (; e->kind == E_FIELD; e = e->a)
            off += (int)e->ival;
        if (!objBase(e->a, m))
            return false;
        m = memPlus(m, off + (int)e->ival);
        return true;
    }
    if ((e->flags & EF_RESULT) && e->type.base == TB_OBJECT) {
        m = result_;
        return true;
    }
    if (recordFn(e)) {
        off = 0;
        for (; e->kind == E_FIELD; e = e->a)
            off += (int)e->ival;
        if (e->flags & EF_ELEMENT)
            off += (int)e->ival;
        if (e->flags & EF_RESULT) {
            m = result_;
        } else if (e->hoist) {
            m = hoist_[e->hoist - 1];
        } else {
            callFn(e);
            m = callResult_;
        }
        m = memPlus(m, off);
        return active();
    }
    if (e->kind == E_FIELD && (e->flags & EF_ELEMENT)) {
        ArrInfo *a = elemArray(e, &index, &off);
        if (a)
            return element(index, a, off, m);
        if (!active())
            return false;
        /* a record element of a scalar record variable */
        Expr *b = e;
        off = 0;
        while (b->kind == E_FIELD && (b->flags & EF_ELEMENT)) {
            off += (int)b->ival;
            b = b->a;
        }
        if (!varMem(b, m))
            return false;
        m = memPlus(m, off);
        return true;
    }
    if (e->kind == E_INDEX && e->args && e->sym && e->sym->kind == SK_ARRAY) {
        ArrInfo *a = arrInfo(e->sym, e);
        if (!a)
            return false;
        return element(e, a, 0, m);
    }
    return varMem(e, m);
}

/* target = v, target being an element that needs code to address */
void CodeGen::storeVolatile(Expr *target, int k, Expr *v)
{
    Mem m;
    long n;
    Value c;
    if (onFpu(k) && numConst(v, c)) {
        unsigned short w[4];
        constWords(c, k, w);
        if (!lval(target, m))
            return;
        for (unsigned i = 0; i < kindSize(k) / 2; ++i)
            code_->movMemImm(memPlus(m, 2 * (int)i), w[i]);
        return;
    }
    int kv = kindOf(v->type);
    if (onFpu(k) || ((k == K_INT || k == K_LONG) && isFloat(kv) &&
                     !intConst(v, n))) {
        /* the value first (ST0 or the CPU stack), then the element */
        value(v, onFpu(k) ? k : kv);
        if (!lval(target, m))
            return;
        fpStore(m, k);
        return;
    }
    if (k != K_STR && intConst(v, n)) {
        if (!lval(target, m))
            return;
        n = fistp16(n, k);
        code_->movMemImm(m, lo16(n));
        if (k == K_LONG)
            code_->movMemImm(memPlus(m, 2), hi16(n));
        return;
    }
    value(v, k);
    if (k == K_STR) {
        /* B$SASS(source, element) */
        code_->push(R_AX);
        if (!lval(target, m))
            return;
        code_->loadAddr(R_AX, m);
        code_->push(R_AX);
        callRt("B$SASS");
        return;
    }
    if (k == K_LONG)
        code_->push(R_DX);
    code_->push(R_AX);
    if (!lval(target, m))
        return;
    code_->pop(R_AX);
    code_->movMemReg(m, R_AX);
    if (k == K_LONG) {
        code_->pop(R_DX);
        code_->movMemReg(memPlus(m, 2), R_DX);
    }
}

/*
 * DIM / REDIM. A static array only records its bounds (its data is
 * allocated when first used, or by COMMON). A dynamic one is allocated
 * now: B$DDIM (B$RDIM for REDIM, B$RDMP for REDIM PRESERVE) with, for
 * each dimension, its lower and upper bounds, then the element size, the
 * number of dimensions + flags << 8 (01h far, 02h huge, 80h string) and
 * the address of the descriptor.
 */
void CodeGen::dimStmt(Stmt *s)
{
    bool redim = s->kw == KW_REDIM;
    for (Expr *d = s->list; d && active(); d = d->next) {
        Symbol *sym = d->sym;
        if (!sym) {
            internal(d->line, d->col);
            return;
        }
        if (d->flags & DF_NEW) {
            Expr v;
            memset(&v, 0, sizeof v);
            v.kind = E_VAR;
            v.line = d->line;
            v.col = d->col;
            v.sym = sym;
            v.type = sym->type;
            objLet(&v, d->a);
            continue;
        }
        if (!d->args)
            continue;                       /* allocated when first used */
        int n = 0;
        for (Expr *b = d->args; b; b = b->next)
            ++n;
        ArrInfo *a = 0;
        for (ArrInfo *x = arrays_; x; x = x->next)
            if (x->sym == sym && !x->at)
                a = x;
        if (!a && (sym->flags & (SYF_PARAM | SYF_FIELD))) {
            a = arrInfo(sym, d);            /* the caller's descriptor */
            if (!a)
                return;
        }
        if (!a) {
            a = newArr(sym, n);
            if (!a)
                return;
            a->isStatic = !redim && !(sym->flags & SYF_DYNAMIC);
            if (a->isStatic) {
                unsigned long total = a->elem;
                for (int i = 0; i < n; ++i) {
                    Expr *b = subscript(d->args, n, i);
                    Expr *lo = b->kind == E_RANGE ? b->a : 0;
                    Expr *hi = b->kind == E_RANGE ? b->b : b;
                    long l = optionBase_, h;
                    if ((lo && !intConst(lo, l)) || !intConst(hi, h)) {
                        internal(d->line, d->col);
                        return;
                    }
                    if (h < l) {
                        internal(d->line, d->col);
                        return;
                    }
                    a->lb[i] = l;
                    a->cnt[i] = (unsigned)(h - l + 1);
                    if (h - l + 1 > 0xFFF0L / (long)total) {
                        diag_.report(d->line, d->col, D_ARRAY_TOO_BIG);
                        ok_ = false;
                        return;
                    }
                    total *= a->cnt[i];
                }
                continue;
            }
            unsigned size = 14 + 4 * (unsigned)n;
            if (proc_ && !procStatic_ && (sym->flags & SYF_LOCAL)) {
                if (nerase_ >= MAX_FREE) {
                    unsupported(d, "this many local arrays");
                    return;
                }
                a->desc = frameMem(size, false);
                eraseObj_[nerase_] = sym->type.base == TB_OBJECT;
                erase_[nerase_++] = a->desc.disp;
            } else {
                a->desc = dataMem(temp(size));
            }
        } else if (a->isStatic) {
            internal(d->line, d->col);
            return;
        } else if (!a->dims) {
            if (n > BIG_DIMS && !(sym->flags & SYF_PARAM)) {
                unsupported(d, "COMMON arrays of more than 8 dimensions");
                return;
            }
            a->dims = (unsigned char)n;     /* COMMON A() */
        }
        if (redim && sym->type.base == TB_OBJECT &&
            !(s->flags & SF_PRESERVE)) {
            code_->loadAddr(R_AX, a->desc);
            code_->push(R_AX);
            callRt("B$OBJE");
        }
        for (int i = 0; i < n && active(); ++i) {
            Expr *b = subscript(d->args, n, i);
            Expr *lo = b->kind == E_RANGE ? b->a : 0;
            Expr *hi = b->kind == E_RANGE ? b->b : b;
            if (lo)
                value(lo, K_INT);
            else
                loadImm(optionBase_, K_INT);
            code_->push(R_AX);
            value(hi, K_INT);
            code_->push(R_AX);
        }
        code_->movRegImm(R_AX, a->elem);
        code_->push(R_AX);
        code_->movRegImm(R_AX, (a->isString ? 0x8000u :
                                opt_.hugeArr ? 0x0200u : 0x0100u) |
                                   (unsigned)n);
        code_->push(R_AX);
        code_->loadAddr(R_AX, a->desc);
        code_->push(R_AX);
        callRt(!redim ? "B$DDIM" : (s->flags & SF_PRESERVE) ? "B$RDMP"
                                                            : "B$RDIM");
    }
}

/* ERASE: B$ERAS(descriptor) clears a static array, frees a dynamic one */
void CodeGen::eraseStmt(Stmt *s)
{
    for (Expr *e = s->list; e && active(); e = e->next) {
        if (!e->sym || e->sym->kind != SK_ARRAY) {
            internal(e->line, e->col);
            return;
        }
        ArrInfo *a = arrInfo(e->sym, e);
        if (!a)
            return;
        descAddr(a, R_BX);
        code_->push(R_BX);
        if (e->sym->type.base == TB_OBJECT) {
            callRt("B$OBJE");
            descAddr(a, R_BX);
            code_->push(R_BX);
        }
        /* an array field with bounds keeps them, as a static array */
        bool fixed = (e->sym->flags & SYF_FIELD) && e->sym->params;
        callRt(fixed ? "B$OBJC" : "B$ERAS");
    }
}

/* A(): the address of the descriptor */
void CodeGen::wholeArray(Expr *e)
{
    ArrInfo *a = arrInfo(e->sym, e);
    if (!a)
        return;
    descAddr(a, R_BX);
    code_->push(R_BX);
}

/* LBOUND / UBOUND(A [, dimension]): constant for a static array, else
   B$LBND / B$UBND(descriptor, dimension). */
void CodeGen::boundFn(Expr *e, bool upper)
{
    Expr *arr = e->args;
    Expr *dim = arr ? arr->next : 0;
    if (!arr || !arr->sym || arr->sym->kind != SK_ARRAY) {
        internal(e->line, e->col);
        return;
    }
    ArrInfo *a = arrInfo(arr->sym, arr);
    if (!a)
        return;
    long d = 1;
    if (a->isStatic && (!dim || intConst(dim, d)) && d >= 1 && d <= a->dims) {
        long lb = a->lb[d - 1];
        code_->movRegImm(R_AX, lo16(upper ? lb + (long)a->cnt[d - 1] - 1
                                          : lb));
        return;
    }
    descAddr(a, R_BX);
    code_->push(R_BX);
    if (dim)
        value(dim, K_INT);
    else
        code_->movRegImm(R_AX, 1);
    code_->push(R_AX);
    callRt(upper ? "B$UBND" : "B$LBND");
}

} // namespace b16
