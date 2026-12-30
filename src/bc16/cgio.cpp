/*
 * BASIC-16 - code generation (see codegen.h): DATA, INPUT, files, system
 * statements, graphics, ISAM, COMMON.
 */
#include "codegen.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

/* ---------------------------------------------------------------- */
/* DATA, READ, RESTORE, INPUT                                         */
/* ---------------------------------------------------------------- */

/*
 * DATA: a NOP marks its place in the code; BC_DS gets the offset of that
 * NOP, the text of the statement and a 0. RESTORE label finds the first
 * DATA at or after the label's offset.
 */
void CodeGen::dataStmt(Stmt *s)
{
    unsigned at = code_->pc();
    code_->nop();
    const char *text = s->name ? s->name : "";
    unsigned len = (unsigned)strlen(text);
    unsigned char w[2];
    w[0] = (unsigned char)(at & 0xFF);
    w[1] = (unsigned char)(at >> 8);
    w_->data(SEG_DS, dsSize_, w, 2);
    if (len)
        w_->data(SEG_DS, dsSize_ + 2, text, len);
    w[0] = 0;
    w_->data(SEG_DS, dsSize_ + 2 + len, w, 1);
    if ((unsigned long)dsSize_ + len + 6 > 0xFFF0UL) {
        diag_.report(0, 0, D_CG_TOO_LARGE);
        ok_ = false;
    }
    dsSize_ += len + 3;
}

/* Pushes the far address of variable e (for B$RDxx, B$LNIN) */
bool CodeGen::pushFar(Expr *e)
{
    Mem m;
    if (!lval(e, m))
        return false;
    pushFarMem(m);
    return true;
}

/* A fixed-length string variable or element (not an expression) */
bool CodeGen::fixVar(const Expr *e) const
{
    return e && e->type.base == TB_FIXSTR && !e->hoist &&
           (e->kind == E_VAR || e->kind == E_INDEX || e->kind == E_FIELD);
}

/* The source of B$ASSN: far address and length of a fixed-length string,
   or DS, the descriptor of the string value and 0 */
void CodeGen::pushStrRef(Expr *e)
{
    if (fixVar(e)) {
        if (!pushFar(e))
            return;
        code_->movRegImm(R_AX, e->type.arg);
    } else {
        value(e, K_STR);
        code_->pushDS();
        code_->push(R_AX);
        code_->aluRegReg(A_XOR, R_AX, R_AX);
    }
    code_->push(R_AX);
}

void CodeGen::pushFarMem(Mem m)
{
    if (m.base == Mem::ESBX) {
        if (m.disp) {
            Mem b = m;
            b.base = Mem::BX;
            code_->leaRegMem(R_BX, b);
        }
        code_->pushES();
    } else {
        code_->loadAddr(R_BX, m);
        code_->pushDS();
    }
    code_->push(R_BX);
}

/* Reads one item (READ, or after B$INPP) into variable e */
bool CodeGen::readItem(Expr *e)
{
    const char *rt;
    switch (e->type.base) {
    case TB_INTEGER:  rt = "B$RDI2"; break;
    case TB_LONG:     rt = "B$RDI4"; break;
    case TB_SINGLE:   rt = "B$RDR4"; break;
    case TB_DOUBLE:   rt = "B$RDR8"; break;
    case TB_CURRENCY: rt = "B$RDCY"; break;
    case TB_STRING:
    case TB_FIXSTR:   rt = "B$RDSD"; break;
    default:
        unsupported(e, typeName(e->type.base));
        return false;
    }
    if (!pushFar(e))
        return false;
    if (e->type.base == TB_STRING || e->type.base == TB_FIXSTR) {
        /* the length: 0 for a variable-length string */
        code_->movRegImm(R_AX, e->type.base == TB_FIXSTR ? e->type.arg : 0);
        code_->push(R_AX);
    }
    callRt(rt);
    return true;
}

void CodeGen::readStmt(Stmt *s)
{
    for (Expr *e = s->list; e && active(); e = e->next)
        if (!readItem(e))
            return;
}

void CodeGen::restoreStmt(Stmt *s)
{
    if (!s->name) {
        callRt("B$RSTA");
        return;
    }
    code_->ensure(3);
    code_->byte(0xB8);                      /* mov ax, offset label */
    code_->address(basicLabel(s->name));
    code_->push(R_AX);
    callRt("B$RSTB");
}

/* Type code of an INPUT variable in the B$INPP table */
bool CodeGen::inputType(TypeRef t, unsigned char &code)
{
    switch (t.base) {
    case TB_INTEGER:  code = 0x02; return true;
    case TB_LONG:     code = 0x14; return true;
    case TB_STRING:
    case TB_FIXSTR:   code = 0x03; return true;
    case TB_SINGLE:   code = 0x04; return true;
    case TB_DOUBLE:   code = 0x08; return true;
    case TB_CURRENCY: code = 0x18; return true;
    default:          return false;
    }
}

/*
 * INPUT [;] ["prompt" {; | ,}] vars: B$INPP(prompt, far table) reads and
 * checks the whole line, then each variable is assigned with B$RDxx, and
 * B$PEOS ends it. The table is in the code, after a jump: count + 1, 0,
 * flags (1: no "? " after the prompt, 2: no new line), one type code per
 * variable. Its address is taken as BC does: call $+3 / pop ax.
 */
void CodeGen::inputStmt(Stmt *s)
{
    if (s->a) {
        /* INPUT #n: B$DSKI(n), each variable read with B$RDxx, B$PEOS */
        value(s->a, K_INT);
        code_->push(R_AX);
        callRt("B$DSKI");
        for (Expr *e = s->list; e && active(); e = e->next)
            if (!readItem(e))
                return;
        callRt("B$PEOS");
        return;
    }
    unsigned char table[128];
    int n = 0;
    for (Expr *e = s->list; e; e = e->next) {
        if (n + 3 >= (int)sizeof table) {
            unsupported(e, "this many INPUT variables");
            return;
        }
        if (!inputType(e->type, table[3 + n])) {
            unsupported(e, typeName(e->type.base));
            return;
        }
        ++n;
    }
    table[0] = (unsigned char)(n + 1);
    table[1] = 0;
    table[2] = (unsigned char)((s->b && s->op == T_COMMA ? 1 : 0) |
                               ((s->flags & SF_SEMI) ? 2 : 0));
    if (s->b)
        value(s->b, K_STR);
    else
        code_->movRegOffset(R_AX, SEG_CN, emptyStr());
    code_->push(R_AX);
    code_->ensure(16 + (unsigned)n);
    code_->byte(0xE8);                      /* call $+3 */
    code_->word(0);
    code_->pop(R_AX);
    code_->aluRegImm(A_ADD, R_AX, 13);      /* to the table */
    code_->pushCS();
    code_->push(R_AX);
    callRt("B$INPP");
    unsigned over = code_->jmpShort();
    for (int i = 0; i < n + 3; ++i)
        code_->byte(table[i]);
    code_->land(over);
    for (Expr *e = s->list; e && active(); e = e->next)
        if (!readItem(e))
            return;
    callRt("B$PEOS");
}

/* LINE INPUT [;] ["prompt" {; | ,}] var$: B$LNIN(prompt, far var, 0,
   flags: 1, + 2 for no new line); LINE INPUT #n: B$DSKI(n) first */
void CodeGen::lineInput(Stmt *s)
{
    Expr *v = s->list;
    if (!v || (v->type.base != TB_STRING && v->type.base != TB_FIXSTR)) {
        internal(s->line, s->col);
        return;
    }
    if (s->a) {
        value(s->a, K_INT);
        code_->push(R_AX);
        callRt("B$DSKI");
    }
    if (s->b)
        value(s->b, K_STR);
    else
        code_->movRegOffset(R_AX, SEG_CN, emptyStr());
    code_->push(R_AX);
    if (!pushFar(v))
        return;
    code_->movRegImm(R_AX, v->type.base == TB_FIXSTR ? v->type.arg : 0);
    code_->push(R_AX);
    code_->movRegImm(R_AX, (s->flags & SF_SEMI) ? 3 : 1);
    code_->push(R_AX);
    callRt("B$LNIN");
}

/* ---------------------------------------------------------------- */
/* Files                                                              */
/* ---------------------------------------------------------------- */

/* Pushes an integer argument (AX) */
void CodeGen::pushInt(Expr *e)
{
    value(e, K_INT);
    code_->push(R_AX);
}

/* Pushes a LONG argument (DX:AX, high word first) */
void CodeGen::pushLong(Expr *e)
{
    value(e, K_LONG);
    code_->push(R_DX);
    code_->push(R_AX);
}

/* Pushes a string argument (the descriptor's offset), "" if e is 0 */
void CodeGen::pushStr(Expr *e)
{
    if (e && e->kind != E_NONE)
        value(e, K_STR);
    else
        code_->movRegOffset(R_AX, SEG_CN, emptyStr());
    code_->push(R_AX);
}

/*
 * As BC: a name that may be a device (a literal that starts with one, or
 * any expression) declares an external that makes LINK take the device
 * drivers of the QBX runtime.
 */
void CodeGen::deviceName(Expr *e)
{
    static const char devs[] = "SCRN:CONS:KYBD:PIPE:LPT?:COM?:";
    const char *d;
    int i;
    while (e->kind == E_PAREN)
        e = e->a;
    if (e->kind == E_STRING) {
        if (e->ival < 5)
            return;
        for (d = devs; *d; d += 5) {
            for (i = 0; i < 5; ++i) {
                char c = e->name[i];
                if (c >= 'a' && c <= 'z')
                    c = (char)(c - 32);
                if (c != d[i] && !(d[i] == '?' && c >= '1' && c <= '9'))
                    break;
            }
            if (i == 5)
                break;
        }
        if (!*d)
            return;
    }
    ext("B$DEVUSED");
}

/*
 * OPEN f$ FOR ... AS n: B$OPEN(f$, n, LEN or FFFFh, mode word);
 * OPEN m$, n, f$[, len]: B$OOPN(m$, n, f$, len or FFFFh).
 */
void CodeGen::openStmt(Stmt *s)
{
    if (s->kw == KW_ISAM) {
        openIsam(s);
        return;
    }
    deviceName(s->a);
    pushStr(s->d ? s->d : s->a);
    pushInt(s->b);
    if (s->d)
        pushStr(s->a);
    if (s->c)
        value(s->c, K_INT);
    else
        code_->movRegImm(R_AX, 0xFFFF);
    code_->push(R_AX);
    if (s->d) {
        callRt("B$OOPN");
        return;
    }
    code_->movRegImm(R_AX, (unsigned)s->op);
    code_->push(R_AX);
    callRt("B$OPEN");
}

/*
 * The description of a TYPE that B$IOPN takes (BC 7.1 writes one in BC_CN
 * for each OPEN FOR ISAM): the number of elements (a word), then for each
 * one its code, a word for STRING * n (n) and a nested TYPE (its size),
 * and its name in upper case with a NUL; padded to an even size. Codes:
 * INTEGER 3, LONG 4, DOUBLE 5, CURRENCY 7, STRING * n 0Ch, TYPE 0Dh, and
 * 8 and 9 for the last two when they are longer than 255
 * (Sema rejects SINGLE, as BC).
 */
unsigned CodeGen::isamDesc(const Symbol *r)
{
    unsigned off = cnSize_, at = off;
    unsigned char b[48];
    b[0] = (unsigned char)(r->count & 0xFF);
    b[1] = (unsigned char)(r->count >> 8);
    w_->data(SEG_CN, at, b, 2);
    at += 2;
    for (const Symbol *e = r->elems; e; e = e->next) {
        unsigned n = 0, extra = 0;
        switch (e->type.base) {
        case TB_INTEGER:  b[0] = 3; break;
        case TB_LONG:     b[0] = 4; break;
        case TB_DOUBLE:   b[0] = 5; break;
        case TB_CURRENCY: b[0] = 7; break;
        case TB_FIXSTR:
            extra = e->type.arg;
            b[0] = extra > 255 ? 8 : 0x0C;
            n = 2;
            break;
        case TB_RECORD:
            extra = sema_.typeSize(e->type);
            b[0] = extra > 255 ? 9 : 0x0D;
            n = 2;
            break;
        default:
            internal(0, 0);
            return 0;
        }
        b[1] = (unsigned char)(extra & 0xFF);
        b[2] = (unsigned char)(extra >> 8);
        ++n;
        unsigned len = (unsigned)strlen(e->name);
        if (len > 40)
            len = 40;
        memcpy(b + n, e->name, len);
        n += len;
        b[n++] = 0;
        w_->data(SEG_CN, at, b, n);
        at += n;
    }
    if ((at - off) & 1) {
        b[0] = 0;
        w_->data(SEG_CN, at++, b, 1);
    }
    if ((unsigned long)at > 0xFFF0UL) {
        diag_.report(0, 0, D_CG_TOO_LARGE);
        ok_ = false;
    }
    cnSize_ = at;
    return off;
}

/*
 * OPEN db$ FOR ISAM type table$ AS n: B$IOPN(db$, table$, n, 0, far
 * address of the TYPE description); the runtime does not read the 0.
 */
void CodeGen::openIsam(Stmt *s)
{
    const Symbol *r = s->d->sym;
    if (!r) {
        internal(s->line, s->col);
        return;
    }
    unsigned desc = isamDesc(r);
    pushStr(s->a);
    pushStr(s->c);
    pushInt(s->b);
    code_->aluRegReg(A_XOR, R_AX, R_AX);
    code_->push(R_AX);
    code_->movRegOffset(R_BX, SEG_CN, desc);
    code_->pushDS();
    code_->push(R_BX);
    callRt("B$IOPN");
}

/*
 * The ISAM statements, as BC 7.1 compiles them:
 *   INSERT|UPDATE|RETRIEVE n, r: B$SINS|B$SUPD|B$SRET(n, far r, size)
 *   DELETE n: B$SDEL(n); MOVEFIRST|LAST|NEXT|PREVIOUS n: B$SMOV(n, 0|4|8|0Ch)
 *   SEEKEQ|GE|GT n, keys: B$ISEK(n, keys, bytes of the keys, 0|4|8), a key
 *     being its code and its value: FFFFh and a string descriptor (a
 *     STRING * n through B$LDFS), 3 INTEGER, 4 LONG, 5 DOUBLE (a SINGLE
 *     too), 7 CURRENCY
 *   CREATEINDEX n, i$, u, columns: B$SIND(n, i$, u, columns, count)
 *   DELETEINDEX n, i$: B$SDIN; SETINDEX n [, i$]: B$SSIN(n, i$ or 0)
 *   DELETETABLE db$, t$: B$SDTB; BEGINTRANS B$SBTR, COMMITTRANS B$SCTR,
 *   CHECKPOINT B$SCHK, ROLLBACK [n] B$SROL(n or 0), ROLLBACK ALL B$SRLA
 */
void CodeGen::isamStmt(Stmt *s)
{
    switch (s->kw) {
    case KW_BEGINTRANS:
        callRt("B$SBTR");
        return;
    case KW_COMMITTRANS:
        callRt("B$SCTR");
        return;
    case KW_CHECKPOINT:
        callRt("B$SCHK");
        return;
    case KW_ROLLBACK:
        if (s->op) {
            callRt("B$SRLA");
            return;
        }
        if (s->a) {
            pushInt(s->a);
        } else {
            code_->aluRegReg(A_XOR, R_AX, R_AX);
            code_->push(R_AX);
        }
        callRt("B$SROL");
        return;
    case KW_DELETETABLE:
        pushStr(s->a);
        pushStr(s->b);
        callRt("B$SDTB");
        return;
    default:
        break;
    }
    pushInt(s->a);
    switch (s->kw) {
    case KW_INSERT:
    case KW_UPDATE:
    case KW_RETRIEVE: {
        unsigned size = sema_.typeSize(s->b->type);
        if (!pushFar(s->b))
            return;
        code_->movRegImm(R_AX, size);
        code_->push(R_AX);
        callRt(s->kw == KW_INSERT ? "B$SINS" :
               s->kw == KW_UPDATE ? "B$SUPD" : "B$SRET");
        return;
    }
    case KW_DELETE:
        callRt("B$SDEL");
        return;
    case KW_MOVEFIRST:
    case KW_MOVELAST:
    case KW_MOVENEXT:
    case KW_MOVEPREVIOUS:
        code_->movRegImm(R_AX, s->kw == KW_MOVEFIRST ? 0 :
                               s->kw == KW_MOVELAST ? 4 :
                               s->kw == KW_MOVENEXT ? 8 : 12);
        code_->push(R_AX);
        callRt("B$SMOV");
        return;
    case KW_SEEKEQ:
    case KW_SEEKGE:
    case KW_SEEKGT: {
        unsigned bytes = 0;
        for (Expr *e = s->list; e; e = e->next) {
            int k = kindOf(e->type);
            unsigned code;
            switch (k) {
            case K_STR:  code = 0xFFFF; break;
            case K_INT:  code = 3; break;
            case K_LONG: code = 4; break;
            case K_CY:   code = 7; break;
            default:     code = 5; k = K_DBL; break;
            }
            code_->movRegImm(R_AX, code);
            code_->push(R_AX);
            switch (k) {
            case K_STR:  pushStr(e); bytes += 4; break;
            case K_INT:  pushInt(e); bytes += 4; break;
            case K_LONG: pushLong(e); bytes += 6; break;
            default:     pushValue(e, k); bytes += 10; break;
            }
        }
        code_->movRegImm(R_AX, bytes);
        code_->push(R_AX);
        code_->movRegImm(R_AX, s->kw == KW_SEEKEQ ? 0 :
                               s->kw == KW_SEEKGE ? 4 : 8);
        code_->push(R_AX);
        callRt("B$ISEK");
        return;
    }
    case KW_CREATEINDEX: {
        pushStr(s->b);
        pushInt(s->c);
        unsigned n = 0;
        for (Expr *e = s->list; e; e = e->next, ++n)
            pushStr(e);
        code_->movRegImm(R_AX, n);
        code_->push(R_AX);
        callRt("B$SIND");
        return;
    }
    case KW_DELETEINDEX:
        pushStr(s->b);
        callRt("B$SDIN");
        return;
    case KW_SETINDEX:
        if (s->b) {
            pushStr(s->b);
        } else {
            code_->aluRegReg(A_XOR, R_AX, R_AX);
            code_->push(R_AX);
        }
        callRt("B$SSIN");
        return;
    default:
        unsupported(s->line, s->col, keywordText(s->kw));
        return;
    }
}

/*
 * GET|PUT [#]n [, [record] [, variable]]: B$GETx / B$PUTx with x =
 * 1 (n), 2 (n, record), 3 (n, far variable, length), 4 (n, record, far
 * variable, length); the record number is a LONG, the length is the
 * variable's size, 0 for a variable-length string (BC 7.1).
 */
void CodeGen::getPut(Stmt *s)
{
    Expr *v = s->c;
    unsigned len = 0;
    if (v) {
        if (v->type.base != TB_STRING) {
            len = sema_.typeSize(v->type);
            if (!len) {
                unsupported(v, typeName(v->type.base));
                return;
            }
        }
    }
    pushInt(s->a);
    if (s->b)
        pushLong(s->b);
    if (v) {
        if (!pushFar(v))
            return;
        code_->movRegImm(R_AX, len);
        code_->push(R_AX);
    }
    char name[8] = "B$GET1";
    if (s->kw == KW_PUT)
        memcpy(name, "B$PUT", 5);
    name[5] = (char)('1' + (s->b ? 1 : 0) + (v ? 2 : 0));
    callRt(name);
}

/*
 * LOCK|UNLOCK n [, [a] [TO b]]: B$LOCK(n, first, last, flags), first and
 * last LONGs; flags: 1 = UNLOCK, 2 = records given (LOCK n, r locks r..r,
 * LOCK n, TO b locks 1..b); LOCK n alone locks the whole file (0, 0).
 */
void CodeGen::lockStmt(Stmt *s)
{
    pushInt(s->a);
    if (s->b)
        pushLong(s->b);
    else
        pushLongConst(s->c ? 1 : 0);
    if (s->c || s->b)
        pushLong(s->c ? s->c : s->b);
    else
        pushLongConst(0);
    code_->movRegImm(R_AX, (unsigned)((s->kw == KW_UNLOCK ? 1 : 0) |
                                      (s->b || s->c ? 2 : 0)));
    code_->push(R_AX);
    callRt("B$LOCK");
}

void CodeGen::pushLongConst(long v)
{
    code_->movRegImm(R_AX, (unsigned)(v & 0xFFFF));
    code_->movRegImm(R_DX, (unsigned)((v >> 16) & 0xFFFF));
    code_->push(R_DX);
    code_->push(R_AX);
}

/*
 * A graphics point: B$N1I2 / B$S1I2 (first point, absolute or STEP),
 * B$N2I2 / B$S2I2 (second point) with two INTEGERs, or ...R4 with two
 * SINGLEs when either coordinate is not an INTEGER. routine: a name with
 * "xx" to replace by I2 / R4 (POINT(x, y): B$PNxx).
 */
void CodeGen::point(Expr *p, int which, const char *routine)
{
    bool ints = kindOf(p->a->type) == K_INT && kindOf(p->b->type) == K_INT;
    if (ints) {
        pushInt(p->a);
        pushInt(p->b);
    } else {
        pushValue(p->a, K_SNG);
        pushValue(p->b, K_SNG);
    }
    char name[8];
    if (routine) {
        strcpy(name, routine);
    } else {
        strcpy(name, "B$xxxx");
        name[2] = (p->flags & 1) ? 'S' : 'N';
        name[3] = (char)('0' + which);
    }
    name[4] = ints ? 'I' : 'R';
    name[5] = ints ? '2' : '4';
    callRt(name);
}

/* A color, style or border: FFFFh when omitted; the low word of a LONG
   (as BC) */
void CodeGen::pushAttr(Expr *e)
{
    if (!e || e->kind == E_NONE) {
        code_->movRegImm(R_AX, 0xFFFF);
    } else if (kindOf(e->type) == K_LONG) {
        value(e, K_LONG);
    } else {
        value(e, K_INT);
    }
    code_->push(R_AX);
}

/* The array of GET, PUT, PALETTE USING: far address of the data (whole
   array) or of the element, then the near address of the descriptor */
void CodeGen::graphArray(Expr *e)
{
    ArrInfo *a = arrInfo(e->sym, e);
    if (!a)
        return;
    if (e->kind == E_VAR) {
        descAddr(a, R_BX);
        Mem m;
        m.base = Mem::BX;
        m.seg = 0;
        m.disp = 2;
        m.off = 0;
        code_->pushMem(m);
        m.disp = 0;
        code_->pushMem(m);
    } else {
        if (!pushFar(e))
            return;
        descAddr(a, R_BX);
    }
    code_->push(R_BX);
}

void CodeGen::graph(Stmt *s)
{
    Expr *a1 = s->list;
    Expr *a2 = a1 ? a1->next : 0;
    Expr *a3 = a2 ? a2->next : 0;
    switch (s->kw) {
    case KW_PSET:
    case KW_PRESET:
        point(s->a, 1);
        if (a1) {
            pushAttr(a1);
            callRt("B$PSTC");
        } else {
            callRt(s->kw == KW_PSET ? "B$PSET" : "B$PRST");
        }
        return;
    case KW_LINE:
        /* B$LINE(color, style, 0 / 1 = B / 2 = BF) */
        if (s->a)
            point(s->a, 1);
        point(s->b, 2);
        pushAttr(a1);
        pushAttr(a3);
        code_->movRegImm(R_AX, (unsigned)s->op);
        code_->push(R_AX);
        callRt("B$LINE");
        return;
    case KW_CIRCLE: {
        /* start, end and aspect are set first; B$CIRC(radius, color) */
        Expr *start = a2 ? a2->next : 0;
        Expr *end = start ? start->next : 0;
        Expr *aspect = end ? end->next : 0;
        point(s->a, 1);
        if (start && start->kind != E_NONE) {
            pushValue(start, K_SNG);
            callRt("B$CSTT");
        }
        if (end && end->kind != E_NONE) {
            pushValue(end, K_SNG);
            callRt("B$CSTO");
        }
        if (aspect) {
            pushValue(aspect, K_SNG);
            callRt("B$CASP");
        }
        pushValue(a1, K_SNG);
        pushAttr(a2);
        callRt("B$CIRC");
        return;
    }
    case KW_PAINT:
        point(s->a, 1);
        if (a1 && a1->kind != E_NONE && kindOf(a1->type) == K_STR) {
            /* a tile: B$PNTC(tile$, border, background$ or FFFFh) */
            pushStr(a1);
            pushAttr(a2);
            if (a3)
                pushStr(a3);
            else
                pushAttr(0);
            callRt("B$PNTC");
        } else {
            pushAttr(a1);
            pushAttr(a2);
            callRt("B$PAIN");
        }
        return;
    case KW_VIEW:
        if (s->op == KW_PRINT) {
            pushAttr(a1);
            pushAttr(a2);
            callRt("B$VWPT");
        } else if (!s->a) {
            callRt("B$VEW0");
        } else {
            pushInt(s->a->a);
            pushInt(s->a->b);
            pushInt(s->b->a);
            pushInt(s->b->b);
            pushAttr(a1);
            pushAttr(a2);
            code_->movRegImm(R_AX, s->op ? 0xFFFF : 0);
            code_->push(R_AX);
            callRt("B$VIEW");
        }
        return;
    case KW_WINDOW:
        if (!s->a) {
            callRt("B$WIN0");
            return;
        }
        pushValue(s->a->a, K_SNG);
        pushValue(s->a->b, K_SNG);
        pushValue(s->b->a, K_SNG);
        pushValue(s->b->b, K_SNG);
        code_->movRegImm(R_AX, s->op ? 0xFFFF : 0);
        code_->push(R_AX);
        callRt("B$WIND");
        return;
    case KW_PALETTE:
        if (s->op == KW_USING) {
            graphArray(s->c);
            callRt("B$PALU");
        } else if (!a1) {
            callRt("B$PAL0");
        } else {
            pushInt(a1);
            pushLong(a2);
            callRt("B$PAL2");
        }
        return;
    case KW_GET:
        point(s->a, 1);
        point(s->b, 2);
        graphArray(s->c);
        callRt("B$GGET");
        return;
    case KW_PUT:
        point(s->a, 1);
        graphArray(s->c);
        code_->movRegImm(R_AX, (unsigned)s->op);
        code_->push(R_AX);
        callRt("B$GPUT");
        return;
    default:
        unsupported(s->line, s->col, keywordText(s->kw));
        return;
    }
}

/*
 * Event trapping. ON event GOSUB label: B$ONxA([n,] far label, FFFFh for
 * GOSUB 0), n a LONG for TIMER; event ON / OFF / STOP: B$xxx0 / 1 / 2
 * ([n]); KEY ON / OFF / LIST: B$KFUN(1 / 0 / 2). EVENT ON / OFF only
 * switch the checks on and off (at compile time).
 */
void CodeGen::eventStmt(Stmt *s)
{
    if (s->kw == KW_EVENT) {
        evOff_ = s->op == KW_OFF;
        return;
    }
    if (s->kw == KW_KEY && !s->a) {
        code_->movRegImm(R_AX, s->op == KW_ON ? 1 : s->op == KW_OFF ? 0 : 2);
        code_->push(R_AX);
        callRt("B$KFUN");
        evMark();
        return;
    }
    if (s->kw == KW_STRIG && !s->a) {
        /* STRIG ON / OFF: the old form, nothing to do */
        evMark();
        return;
    }
    if (s->a) {
        if (s->kw == KW_TIMER && s->op == KW_GOSUB)
            pushLong(s->a);
        else
            pushInt(s->a);
    }
    if (s->op == KW_GOSUB) {
        if (strcmp(s->name, "0") == 0)
            code_->movRegImm(R_AX, 0xFFFF);
        else
            movAxLabel(basicLabel(s->name));
        code_->pushCS();
        code_->push(R_AX);
        callRt(s->kw == KW_KEY ? "B$ONKA" : s->kw == KW_TIMER ? "B$ONTA"
             : s->kw == KW_COM ? "B$ONCA" : s->kw == KW_PEN ? "B$ONPA"
             : s->kw == KW_PLAY ? "B$ONLA" : s->kw == KW_STRIG ? "B$ONSA"
             : "B$ONUE");
    } else {
        char name[8];
        strcpy(name, s->kw == KW_KEY ? "B$ETK" : s->kw == KW_TIMER ? "B$ETT"
                   : s->kw == KW_COM ? "B$ETC" : s->kw == KW_PEN ? "B$EPE"
                   : s->kw == KW_PLAY ? "B$ETL" : s->kw == KW_STRIG ? "B$ETS"
                   : "B$EUE");
        name[5] = s->op == KW_ON ? '0' : s->op == KW_OFF ? '1' : '2';
        name[6] = '\0';
        callRt(name);
    }
    evMark();
}

/* mov es, b$seg (DEF SEG's segment, for PEEK and POKE) */
void CodeGen::loadBSeg()
{
    code_->ensure(4);
    code_->byte(0x8E);
    code_->byte(0x06);
    code_->extOffset(ext("b$seg"));
}

/* MID$(v, start [, n]) = s$: B$SMID(far v, length or 0, s$, n or 7FFFh,
   start) */
void CodeGen::midStmt(Stmt *s)
{
    if (!pushFar(s->a))
        return;
    code_->movRegImm(R_AX, s->a->type.base == TB_FIXSTR ? s->a->type.arg : 0);
    code_->push(R_AX);
    pushStr(s->d);
    if (s->c)
        value(s->c, K_INT);
    else
        code_->movRegImm(R_AX, 0x7FFF);
    code_->push(R_AX);
    pushInt(s->b);
    callRt("B$SMID");
}

/* LSET|RSET v = s$: B$LSET|B$RSET(s$, far v, length or 0); a record:
   B$ASSN(far source, size, far target, size) */
void CodeGen::lsetStmt(Stmt *s)
{
    Expr *v = s->a;
    if (v->type.base == TB_RECORD) {
        for (int i = 0; i < 2 && active(); ++i) {
            Expr *x = i == 0 ? s->b : v;
            unsigned size = sema_.typeSize(x->type);
            if (!size || !pushFar(x))
                return;
            code_->movRegImm(R_AX, size);
            code_->push(R_AX);
        }
        callRt("B$ASSN");
        return;
    }
    pushStr(s->b);
    if (!pushFar(v))
        return;
    code_->movRegImm(R_AX, v->type.base == TB_FIXSTR ? v->type.arg : 0);
    code_->push(R_AX);
    callRt(s->kw == KW_LSET ? "B$LSET" : "B$RSET");
}

/* The file statements of the generic form (CLOSE, KILL, SEEK...) */
bool CodeGen::fileStmt(Stmt *s)
{
    Expr *a1 = s->list;
    Expr *a2 = a1 ? a1->next : 0;
    switch (s->kw) {
    case KW_CLOSE: {
        /* B$CLOS(n1, ..., count); CLOSE alone: B$CLOS(0) */
        unsigned n = 0;
        for (Expr *a = a1; a && active(); a = a->next, ++n)
            pushInt(a);
        code_->movRegImm(R_AX, n);
        code_->push(R_AX);
        callRt("B$CLOS");
        return true;
    }
    case KW_KILL:
        pushStr(a1);
        callRt("B$KILL");
        return true;
    case KW_MKDIR:
        pushStr(a1);
        callRt("B$MDIR");
        return true;
    case KW_RMDIR:
        pushStr(a1);
        callRt("B$RDIR");
        return true;
    case KW_CHDIR:
        pushStr(a1);
        callRt("B$CDIR");
        return true;
    case KW_CHDRIVE:
        pushStr(a1);
        callRt("B$CHDR");
        return true;
    case KW_FILES:
        pushStr(a1);
        callRt("B$FILS");
        return true;
    case KW_RESET:
        callRt("B$REST");
        return true;
    case KW_CHAIN:
        pushStr(a1);
        callRt("B$SCHN");
        return true;
    case KW_SCREEN:
        /* As BC: an external that makes LINK take the screen drivers the
           mode needs (a literal mode), or all of them */
        if (a1 && a1->kind != E_NONE) {
            const char *used = "B$GRPUSED";
            if (a1->kind == E_INT && a1->ntype == NT_INTEGER) {
                long m = a1->ival;
                used = m == 0 ? 0 : (m == 1 || m == 2) ? "B$CGAUSED"
                     : m == 3 ? "B$HRCUSED" : (m >= 7 && m <= 10) ? "B$EGAUSED"
                     : (m == 11 || m == 12) ? "B$VGAUSED" : "B$GRPUSED";
            }
            if (used)
                ext(used);
        }
        argsCall(s, "B$CSCN");
        return true;
    case KW_DRAW:
        pushStr(a1);
        callRt("B$DRAW");
        return true;
    case KW_KEY:
        pushInt(a1);
        pushStr(a2);
        callRt("B$KMAP");
        return true;
    case KW_PLAY:
        pushStr(a1);
        callRt("B$SPLY");
        return true;
    case KW_SOUND:
        pushInt(a1);
        pushValue(a2, K_SNG);
        callRt("B$SOND");
        return true;
    case KW_PCOPY:
        pushInt(a1);
        pushInt(a2);
        callRt("B$PCPY");
        return true;
    case KW_ENVIRON:
        pushStr(a1);
        callRt("B$SENV");
        return true;
    case KW_SHELL:
        pushStr(a1);
        callRt("B$SSHL");
        return true;
    case KW_SLEEP:
        if (a1)
            pushLong(a1);
        else
            pushLongConst(0);
        callRt("B$SLEP");
        return true;
    case KW_STACK:
        pushLong(a1);
        code_->movRegImm(R_AX, 1);
        code_->push(R_AX);
        callRt("B$SSTK");
        return true;
    case KW_CLEAR: {
        /* B$SCLR(stack size, 1 if given): the first two arguments are
           only checked */
        Expr *st = a2 ? a2->next : 0;
        bool given = st && st->kind != E_NONE;
        if (given)
            value(st, K_INT);
        else
            code_->aluRegReg(A_XOR, R_AX, R_AX);
        code_->push(R_AX);
        code_->movRegImm(R_AX, given ? 1 : 0);
        code_->push(R_AX);
        callRt("B$SCLR");
        return true;
    }
    case KW_RUN:
        if (s->name) {
            /* RUN line: B$RUNL resets the program, then a jump */
            callRt("B$RUNL");
            code_->jmp(basicLabel(s->name));
        } else if (a1) {
            pushStr(a1);
            callRt("B$SRUN");
        } else {
            callRt("B$RUN1");
        }
        return true;
    case KW_TRON:
    case KW_TROFF:
        return true;                        /* ignored, as BC */
    case KW_SEG:
        /* DEF SEG [= n] */
        if (a1) {
            address(a1);
            code_->push(R_AX);
            callRt("B$DSEG");
        } else {
            callRt("B$DSG0");
        }
        return true;
    case KW_OUT:
        /* inline: mov dx, port / mov ax, value / out dx, al */
        pushInt(a1);
        value(a2, K_INT);
        code_->pop(R_DX);
        code_->byte(0xEE);
        return true;
    case KW_POKE:
        /* mov bx, address / mov es, b$seg / mov es:[bx], al */
        address(a1);
        code_->push(R_AX);
        value(a2, K_INT);
        code_->pop(R_BX);
        code_->ensure(8);
        loadBSeg();
        code_->byte(0x26);
        code_->byte(0x88);
        code_->byte(0x07);
        return true;
    case KW_WAIT: {
        /* dx = port, cx = AND mask, bx = XOR mask (third argument):
           loop: in al, dx / [xor al, bl] / and al, cl / jz loop */
        Expr *a3 = a2->next;
        address(a1);
        code_->push(R_AX);
        pushInt(a2);
        if (a3) {
            value(a3, K_INT);
            code_->movRegReg(R_BX, R_AX);
        }
        code_->pop(R_CX);
        code_->pop(R_DX);
        code_->ensure(8);
        unsigned top = code_->pc();
        code_->byte(0xEC);
        if (a3) {
            code_->byte(0x32);
            code_->byte(0xC3);
        }
        code_->byte(0x22);
        code_->byte(0xC1);
        code_->byte(0x74);
        code_->byte((top - (code_->pc() + 1)) & 0xFF);
        return true;
    }
    case KW_SEEK:
        pushInt(a1);
        pushLong(a2);
        callRt("B$SSEK");
        return true;
    case KW_IOCTL:
        pushInt(a1);
        pushStr(a2);
        callRt("B$SICT");
        return true;
    case KW_BSAVE:
        pushStr(a1);
        pushInt(a2);
        pushInt(a2->next);
        callRt("B$BSAV");
        return true;
    case KW_BLOAD:
        /* B$BLOD(f$, offset, 1 if the offset is given) */
        pushStr(a1);
        if (a2)
            address(a2);
        else
            code_->aluRegReg(A_XOR, R_AX, R_AX);
        code_->push(R_AX);
        code_->movRegImm(R_AX, a2 ? 1 : 0);
        code_->push(R_AX);
        callRt("B$BLOD");
        return true;
    case KW_WIDTH:
        if (s->op == KW_LPRINT) {
            pushInt(a1);
            callRt("B$LWID");
            return true;
        }
        if (a1 && a1->hash) {
            pushInt(a1);
            pushInt(a2);
            callRt("B$FWID");
            return true;
        }
        if (a1 && a1->kind != E_NONE && kindOf(a1->type) == K_STR) {
            deviceName(a1);
            pushStr(a1);
            pushInt(a2);
            callRt("B$DWID");
            return true;
        }
        /* WIDTH [cols] [, rows]: B$WIDT(cols, rows), FFFFh if omitted */
        for (int i = 0; i < 2; ++i) {
            Expr *a = i == 0 ? a1 : a2;
            if (a && a->kind != E_NONE)
                value(a, K_INT);
            else
                code_->movRegImm(R_AX, 0xFFFF);
            code_->push(R_AX);
        }
        callRt("B$WIDT");
        return true;
    default:
        return false;
    }
}

/* ---------------------------------------------------------------- */
/* COMMON                                                             */
/* ---------------------------------------------------------------- */

/*
 * COMMON [SHARED] [/name/] vars: blank COMMON is the COMMON segment (its
 * size goes to the module header), a named block is a segment of that
 * name (class BC_VARS, combine COMMON) added to DGROUP. Variables follow
 * each other, word-aligned. An array is placed there if DIM made it
 * static already; else it is dynamic and its descriptor is there (46
 * bytes when its dimensions are not known, as BC).
 */
void CodeGen::commonStmt(Stmt *s)
{
    unsigned seg = SEG_COMMON;
    unsigned *size = &commonSize_;
    if (s->name && s->name[0]) {
        char up[48];
        upperName(up, sizeof up, s->name, (int)strlen(s->name));
        CommonBlock *b = blocks2_;
        while (b && strcmp(b->name, up) != 0)
            b = b->next;
        if (!b) {
            b = (CommonBlock *)malloc(sizeof(CommonBlock) + strlen(up));
            if (!b) {
                diag_.report(0, 0, D_OUT_OF_MEMORY);
                ok_ = false;
                return;
            }
            strcpy(b->name, up);
            b->size = 0;
            code_->flush();
            unsigned nm = w_->name(up);
            b->seg = w_->segment(nm, lnVars_, OMF_ALIGN_WORD, OMF_COMB_COMMON);
            w_->group(lnDgroup_, &b->seg, 1);
            b->next = blocks2_;
            blocks2_ = b;
        }
        seg = b->seg;
        size = &b->size;
    }
    for (Expr *d = s->list; d && active(); d = d->next) {
        Symbol *sym = d->sym;
        if (!sym) {
            internal(d->line, d->col);
            return;
        }
        *size = (*size + 1) & ~1u;
        if (sym->kind == SK_ARRAY) {
            ArrInfo *a = 0;
            for (ArrInfo *x = arrays_; x; x = x->next)
                if (x->sym == sym)
                    a = x;
            if (a && (!a->isStatic || a->placed)) {
                unsupported(d, "COMMON after the array is used");
                return;
            }
            if (a) {
                if (!placeStatic(a, seg, *size))
                    return;
                continue;
            }
            a = newArr(sym, sym->dims);
            if (!a)
                return;
            unsigned dsize = 14 + 4 * (sym->dims ? sym->dims : BIG_DIMS);
            a->desc = dataMem(*size);
            a->desc.seg = seg;
            *size += dsize;
            continue;
        }
        if (sym->flags & SYF_ALLOC) {
            unsupported(d, "COMMON after the variable is used");
            return;
        }
        unsigned n = sema_.typeSize(sym->type);
        if (!n) {
            unsupported(d, typeName(sym->type.base));
            return;
        }
        sym->addr = *size;
        sym->seg = (unsigned short)seg;
        sym->flags |= SYF_ALLOC;
        *size += n;
    }
    if (*size > 0xFFF0u) {
        diag_.report(0, 0, D_CG_TOO_LARGE);
        ok_ = false;
    }
}

} // namespace b16
