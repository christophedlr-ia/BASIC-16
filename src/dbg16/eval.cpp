/*
 * DBG16 - expressions (see eval.h).
 */
#include "eval.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
#include <string.h>

#include "../common/platform.h"

namespace b16 {

const char NO_PAREN[] = "Not understood: ) is missing";
static const char JUNK[] = "Not understood after the value";
static const char MISMATCH[] = "Type mismatch";
static const char OVERFLOW[] = "Overflow";
static const char ZERO[] = "Division by zero";
static const char ILLEGAL[] = "Illegal function call";
static const char TOO_LONG[] = "This string is too long for an expression";
/* what the stack must still hold to evaluate one more level: the calls of
   the program and the reading of its .EXE need some 300 bytes */
static const unsigned STACK_LEFT = 1500;
static const char COMPLEX[] = "The expression is too complex";

enum Op {
    OP_NONE, OP_IMP, OP_EQV, OP_XOR, OP_OR, OP_AND, OP_IS, OP_EQ, OP_NE,
    OP_LT, OP_LE, OP_GT, OP_GE, OP_ADD, OP_SUB, OP_MOD, OP_IDIV, OP_MUL,
    OP_DIV, OP_POW
};
/* the parser's levels (bc16/parser.cpp) */
enum { L_ALL = 1, L_NOT = 6, L_REL = 7, L_ADD = 8, L_NEG = 12, L_POW = 13 };

enum Func {
    F_NONE, F_ABS, F_ASC, F_ATN, F_CCUR, F_CDBL, F_CHR, F_CINT, F_CLNG, F_COS,
    F_CSNG, F_ERL, F_ERR, F_EXP, F_FIX, F_HEX, F_INSTR, F_INT, F_LBOUND,
    F_LCASE, F_LEFT, F_LEN, F_LOG, F_LTRIM, F_MID, F_OCT, F_RIGHT, F_RTRIM,
    F_SGN, F_SIN, F_SPACE, F_SQR, F_STR, F_STRING, F_TAN, F_UBOUND, F_UCASE,
    F_VAL, F_VARPTR, F_VARSEG, F_NOTHING, F_TYPEOF, F_NOT
};

static const struct {
    const char *name;                   /* its $ apart */
    U8 text, id, min, max;              /* arguments */
} funcs[] = {
    { "ABS", 0, F_ABS, 1, 1 }, { "ASC", 0, F_ASC, 1, 1 },
    { "ATN", 0, F_ATN, 1, 1 }, { "CCUR", 0, F_CCUR, 1, 1 },
    { "CDBL", 0, F_CDBL, 1, 1 }, { "CHR", 1, F_CHR, 1, 1 },
    { "CINT", 0, F_CINT, 1, 1 }, { "CLNG", 0, F_CLNG, 1, 1 },
    { "COS", 0, F_COS, 1, 1 }, { "CSNG", 0, F_CSNG, 1, 1 },
    { "ERL", 0, F_ERL, 0, 0 }, { "ERR", 0, F_ERR, 0, 0 },
    { "EXP", 0, F_EXP, 1, 1 }, { "FIX", 0, F_FIX, 1, 1 },
    { "HEX", 1, F_HEX, 1, 1 }, { "INSTR", 0, F_INSTR, 2, 3 },
    { "INT", 0, F_INT, 1, 1 }, { "LBOUND", 0, F_LBOUND, 0, 0 },
    { "LCASE", 1, F_LCASE, 1, 1 }, { "LEFT", 1, F_LEFT, 2, 2 },
    { "LEN", 0, F_LEN, 1, 1 }, { "LOG", 0, F_LOG, 1, 1 },
    { "LTRIM", 1, F_LTRIM, 1, 1 }, { "MID", 1, F_MID, 2, 3 },
    { "NOT", 0, F_NOT, 0, 0 }, { "NOTHING", 0, F_NOTHING, 0, 0 },
    { "OCT", 1, F_OCT, 1, 1 }, { "RIGHT", 1, F_RIGHT, 2, 2 },
    { "RTRIM", 1, F_RTRIM, 1, 1 }, { "SGN", 0, F_SGN, 1, 1 },
    { "SIN", 0, F_SIN, 1, 1 }, { "SPACE", 1, F_SPACE, 1, 1 },
    { "SQR", 0, F_SQR, 1, 1 }, { "STR", 1, F_STR, 1, 1 },
    { "STRING", 1, F_STRING, 2, 2 }, { "TAN", 0, F_TAN, 1, 1 },
    { "TYPEOF", 0, F_TYPEOF, 0, 0 }, { "UBOUND", 0, F_UBOUND, 0, 0 },
    { "UCASE", 1, F_UCASE, 1, 1 }, { "VAL", 0, F_VAL, 1, 1 },
    { "VARPTR", 0, F_VARPTR, 1, 1 }, { "VARSEG", 0, F_VARSEG, 1, 1 }
};

Eval::Eval(Engine &e, Vars &v)
    : pure(false), e_(e), vars_(v), f_(0), top_(0), depth_(0), used_(0),
      nobjects_(0), start_(0), lone_(0), isLone_(false)
{
    /* (now: the program may take the rest of the memory) */
    vals_ = (Val *)malloc(VALUES * sizeof(Val));
    pool_ = (char *)malloc(POOL);
    record_ = (U8 *)malloc(RECORD);
    vars_.setEval(this);
}

Eval::~Eval()
{
    free(vals_);
    free(pool_);
    free(record_);
}

void blanks(const char *&p)
{
    while (*p == ' ' || *p == '\t')
        ++p;
}

void Eval::begin(const Frame &f)
{
    f_ = &f;
    top_ = depth_ = 0;
    used_ = 0;
    start_ = 0;
    lone_ = 0;
    isLone_ = false;
}

Val *Eval::push()
{
    if (top_ == VALUES)
        return 0;
    Val *v = &vals_[top_++];
    memset(v, 0, sizeof *v);
    return v;
}

/* n characters in the pool, or 0 */
char *Eval::room(unsigned n)
{
    if (n > POOL - used_)
        return 0;
    used_ += n;
    return pool_ + used_ - n;
}

/* The text of v goes to the pool: the program may move it, or a Var may be
   used again */
const char *Eval::own(Val &v)
{
    if ((const char *)v.s >= pool_ && (const char *)v.s < pool_ + POOL &&
        (unsigned long)v.s >> 16 == (unsigned long)pool_ >> 16)
        return 0;
    char *t = room(v.len);
    if (!t)
        return TOO_LONG;
    memcpy(t, v.s, v.len);
    v.s = (const U8 *)t;
    return 0;
}

/* After an operation: false precision and overflows of the type */
const char *Eval::round(Val &v)
{
    U8 b[8];
    if (v.base == TB_DOUBLE)
        return 0;
    int base = v.base == TB_CURRENCY ? TB_NONE : v.base;
    if (!fromNumber(v.n, base, b))
        return OVERFLOW;
    toNumber(base, b, v.n);
    return 0;
}

static void setLong(Val &v, int base, long k)
{
    v.base = (U8)base;
    v.place = v.array = false;
    setNumber(v.n, k);
}

static const char *getLong(const Val &v, long &k)
{
    U8 b[8];
    if (v.array)
        return MISMATCH;
    const char *err = toBytes(v, TB_LONG, b);
    if (!err)
        memcpy(&k, b, 4);
    return err;
}

static void setText(Val &v, const char *s, unsigned n)
{
    v.base = TB_STRING;
    v.place = v.array = false;
    v.s = (const U8 *)s;
    v.len = (U16)n;
}

/* ------------------------------------------------------------------ */
/* Operators */

/* The operator at p, which goes after it, and its level */
static int getOp(const char *&p, int &level)
{
    static const struct {
        const char *name;
        U8 op, level;
    } words[] = {
        { "IMP", OP_IMP, 1 }, { "EQV", OP_EQV, 2 }, { "XOR", OP_XOR, 3 },
        { "OR", OP_OR, 4 }, { "AND", OP_AND, 5 }, { "IS", OP_IS, L_REL },
        { "MOD", OP_MOD, 9 }
    };
    blanks(p);
    char c = *p;
    if (isalpha((unsigned char)c)) {
        const char *q = p;
        char name[42], suffix;
        if (!getName(q, name, suffix, false) || suffix)
            return OP_NONE;
        for (int i = 0; i < sizeof words / sizeof words[0]; ++i)
            if (strcmp(name, words[i].name) == 0) {
                p = q;
                level = words[i].level;
                return words[i].op;
            }
        return OP_NONE;
    }
    if (c)
        ++p;
    switch (c) {
    case '+': level = L_ADD; return OP_ADD;
    case '-': level = L_ADD; return OP_SUB;
    case '\\': level = 10; return OP_IDIV;
    case '*': level = 11; return OP_MUL;
    case '/': level = 11; return OP_DIV;
    case '^': level = L_POW; return OP_POW;
    }
    level = L_REL;
    const char *q = p;
    blanks(q);
    switch (c) {
    case '=':
        if (*q == '<' || *q == '>') {
            p = q + 1;
            return *q == '<' ? OP_LE : OP_GE;
        }
        return OP_EQ;
    case '<':
        if (*q == '=' || *q == '>') {
            p = q + 1;
            return *q == '=' ? OP_LE : OP_NE;
        }
        return OP_LT;
    case '>':
        if (*q == '=' || *q == '<') {
            p = q + 1;
            return *q == '=' ? OP_GE : OP_NE;
        }
        return OP_GT;
    }
    return OP_NONE;
}

static bool relation(int op, int c)
{
    return op == OP_EQ ? c == 0 : op == OP_NE ? c != 0
         : op == OP_LT ? c < 0 : op == OP_LE ? c <= 0
         : op == OP_GT ? c > 0 : c >= 0;
}

const char *Eval::texts(int op, Val &a, Val &b)
{
    if (op == OP_ADD) {
        unsigned n = a.len + b.len;
        char *t = n < a.len ? 0 : room(n);
        if (!t)
            return TOO_LONG;
        memcpy(t, a.s, a.len);
        memcpy(t + a.len, b.s, b.len);
        setText(a, t, n);
        return 0;
    }
    if (op < OP_EQ || op > OP_GE)
        return MISMATCH;
    U16 n = a.len < b.len ? a.len : b.len;
    int c = n ? memcmp(a.s, b.s, n) : 0;
    if (!c)
        c = a.len < b.len ? -1 : a.len > b.len;
    setLong(a, TB_INTEGER, relation(op, c) ? -1 : 0);
    return 0;
}

/* a = a op b. The compiler computes with constants itself, and rounds each
   result; the program does not (as the coprocessor). */
const char *Eval::operate(int op, Val &a, Val &b)
{
    U8 bytes[8];
    bool constant = a.constant && b.constant;
    const char *err = compute(op, a, b);
    a.constant = constant;
    if (!err && constant && (a.base == TB_SINGLE || a.base == TB_DOUBLE)) {
        err = toBytes(a, a.base, bytes);
        if (!err)
            toNumber(a.base, bytes, a.n);
    }
    return err;
}

const char *Eval::compute(int op, Val &a, Val &b)
{
    const char *err;
    int t;
    if (a.array || b.array)
        return MISMATCH;
    a.place = false;
    if (op == OP_IS) {
        if (a.base != TB_OBJECT || b.base != TB_OBJECT)
            return MISMATCH;
        setLong(a, TB_INTEGER, a.object == b.object ? -1 : 0);
        return 0;
    }
    if (isStringType(a.base) && isStringType(b.base))
        return texts(op, a, b);
    if (!isNumeric(a.base) || !isNumeric(b.base))
        return MISMATCH;
    if (a.n.special || b.n.special)
        return OVERFLOW;
    switch (op) {
    case OP_POW:
        return power(a, b);
    case OP_DIV:
        t = floatType(a.base, b.base);
        if ((err = convert(a, t)) != 0 || (err = convert(b, t)) != 0)
            return err;
        if (!b.n.m)
            return ZERO;
        divNumbers(a.n, b.n, a.n);
        return 0;
    case OP_MUL:
        t = arithType(a.base, b.base);
        if ((err = convert(a, t)) != 0 || (err = convert(b, t)) != 0)
            return err;
        mulNumbers(a.n, b.n, a.n);
        if (t == TB_CURRENCY) {
            setNumber(b.n, 10000);
            divNumbers(a.n, b.n, a.n);
        }
        return t == TB_SINGLE ? 0 : round(a);
    case OP_ADD: case OP_SUB:
    case OP_EQ: case OP_NE: case OP_LT: case OP_LE: case OP_GT: case OP_GE:
        t = addType(a.base, b.base);
        if ((err = convert(a, t)) != 0 || (err = convert(b, t)) != 0)
            return err;
        if (op != OP_ADD && op != OP_SUB) {
            setLong(a, TB_INTEGER,
                    relation(op, compareNumbers(a.n, b.n)) ? -1 : 0);
            return 0;
        }
        if (op == OP_SUB)
            b.n.neg = !b.n.neg;
        addNumbers(a.n, b.n, a.n);
        return t == TB_SINGLE ? 0 : round(a);
    }
    /* whole numbers */
    long x, y, r;
    t = integralType(a.base, b.base);
    if ((err = getLong(a, x)) != 0 || (err = getLong(b, y)) != 0)
        return err;
    switch (op) {
    case OP_MOD: case OP_IDIV:
        if (!y)
            return ZERO;
        if (y == -1) {                  /* (the processor would fail) */
            if (op == OP_IDIV && x == (long)0x80000000UL)
                return OVERFLOW;
            r = op == OP_MOD ? 0 : -x;
        } else {
            r = op == OP_MOD ? x % y : x / y;
        }
        break;
    case OP_AND: r = x & y; break;
    case OP_OR:  r = x | y; break;
    case OP_XOR: r = x ^ y; break;
    case OP_EQV: r = ~(x ^ y); break;
    default:     r = ~x | y; break;
    }
    setLong(a, t, r);
    return round(a);
}

/* Whole powers here; the others by the program's own routine */
const char *Eval::power(Val &a, Val &b)
{
    int t = floatType(a.base, b.base);
    Number whole;
    long k = 0;
    convert(a, TB_DOUBLE);
    convert(b, TB_DOUBLE);
    whole = b.n;
    wholeNumber(whole, false);
    if (!a.n.m && b.n.neg)
        return ZERO;
    if (compareNumbers(whole, b.n) != 0 || getLong(b, k) != 0 || k > 1000 ||
        k < -1000) {
        a.base = b.base = (U8)t;
        return math("B$POW", a, &b);
    }
    Number r, x = a.n;
    bool neg = k < 0;
    setNumber(r, 1);
    if (neg)
        k = -k;
    while (k) {
        if (k & 1)
            mulNumbers(r, x, r);
        k >>= 1;
        if (k)
            mulNumbers(x, x, x);
        /* (the exponents must not leave an int) */
        if (r.m && (r.e > 8000 || r.e < -8000))
            return OVERFLOW;
        if (x.m && (x.e > 8000 || x.e < -8000))
            return OVERFLOW;
    }
    if (neg) {
        setNumber(x, 1);
        divNumbers(x, r, r);
    }
    a.n = r;
    a.base = (U8)t;
    return round(a);
}

/* entry + "4" or "8": a routine of the runtime for ST0 = a, and y */
const char *Eval::math(const char *entry, Val &a, const Val *y)
{
    static Fpu fpu;
    char name[12];
    if (a.array || !isNumeric(a.base))
        return MISMATCH;
    int t = floatType(a.base, a.base);
    convert(a, TB_DOUBLE);
    if (!e_.canCall())
        return "Only with the BASIC-16 runtime";
    fpu.in = 0;
    fpu.out = true;
    if (y)
        toExtended(y->n, fpu.x[fpu.in++]);
    toExtended(a.n, fpu.x[fpu.in++]);
    strcpy(name, entry);
    strcat(name, t == TB_SINGLE ? "4" : "8");
    const char *err = e_.call(name, 0, 0, 0, &fpu);
    if (err)
        return err;
    fromExtended(fpu.x[0], a.n);
    a.base = (U8)t;
    a.place = false;
    return a.n.special ? OVERFLOW : 0;
}

/* ------------------------------------------------------------------ */
/* The text */

/* v is one of vals_: a call of the program saves their strings */
const char *Eval::expr(const char *&p, int level, Val &v)
{
    if (depth_ == DEPTH || stackavail() < STACK_LEFT)
        return COMPLEX;
    ++depth_;
    const char *err = primary(p, v);
    while (!err && !isLone_) {
        const char *q = p;
        int l = 0, op = getOp(q, l);
        if (!op || l < level)
            break;
        p = q;
        Val *b = push();
        if (!b) {
            err = COMPLEX;
            break;
        }
        err = expr(p, l + 1, *b);
        if (!err)
            err = operate(op, v, *b);
        --top_;
    }
    --depth_;
    return err;
}

/* As the compiler's lexer types them */
const char *Eval::number(const char *&p, Val &v)
{
    U8 b[8];
    const char *q = p, *err;
    int base = TB_INTEGER;
    if (*p == '&') {
        if ((err = readNumber(p, &p, TB_LONG, b)) != 0)
            return err;
        long k;
        memcpy(&k, b, 4);
        setLong(v, k >= -32768L && k <= 32767 && p[-1] != '&' ? TB_INTEGER
                                                              : TB_LONG, k);
        v.constant = true;
        return 0;
    }
    int digits = 0;
    unsigned long whole = 0;
    bool big = false, real = false, twice = false;
    for (; isdigit((unsigned char)*q) || (*q == '.' && !real); ++q) {
        if (*q == '.') {
            real = true;
            continue;
        }
        if (digits || *q != '0')
            ++digits;
        if (whole > (0x7FFFFFFFUL - (*q - '0')) / 10)
            big = true;
        else
            whole = whole * 10 + (*q - '0');
    }
    if (*q == 'E' || *q == 'e' || *q == 'D' || *q == 'd') {
        const char *x = q + 1;
        if (*x == '+' || *x == '-')
            ++x;
        if (isdigit((unsigned char)*x)) {
            real = true;
            twice = *q == 'D' || *q == 'd';
            while (isdigit((unsigned char)*x))
                ++x;
            q = x;
        }
    }
    base = *q ? suffixType(*q) : TB_NONE;
    if (base == TB_STRING)
        base = TB_NONE;
    if (base == TB_NONE)
        base = !real && !big ? (whole <= 32767 ? TB_INTEGER : TB_LONG)
             : twice || digits > 7 ? TB_DOUBLE : TB_SINGLE;
    if ((err = readNumber(p, &p, base, b)) != 0)
        return err;
    v.base = (U8)base;
    v.constant = true;
    toNumber(base == TB_CURRENCY ? TB_NONE : base, b, v.n);
    return 0;
}

const char *Eval::primary(const char *&p, Val &v)
{
    const char *err;
    blanks(p);
    switch (*p) {
    case '\0':
        return "A value is missing";
    case '(':
        ++p;
        if ((err = expr(p, L_ALL, v)) != 0)
            return err;
        blanks(p);
        if (*p != ')')
            return NO_PAREN;
        ++p;
        v.place = false;
        return v.array ? MISMATCH : 0;
    case '"': {
        const char *q = ++p;
        while (*p && *p != '"')
            ++p;
        setText(v, q, (unsigned)(p - q));
        if (*p)
            ++p;
        return 0;
    }
    case '-': case '+': {
        bool minus = *p++ == '-';
        if ((err = expr(p, L_POW, v)) != 0)
            return err;
        if (v.array || !isNumeric(v.base))
            return MISMATCH;
        v.place = false;
        if (minus && v.n.m)
            v.n.neg = !v.n.neg;
        return v.n.special ? OVERFLOW : v.base == TB_SINGLE ? 0 : round(v);
    }
    }
    if (isdigit((unsigned char)*p) || *p == '.' || *p == '&')
        return number(p, v);
    return name(p, v);
}

const char *Eval::name(const char *&p, Val &v)
{
    const char *q = p, *err;
    char word[42], suffix;
    if (*p != ':') {
        if (!getName(q, word, suffix, false))
            return "Not understood: a value was expected";
        for (int i = 0; i < sizeof funcs / sizeof funcs[0]; ++i) {
            if (strcmp(funcs[i].name, word) != 0 ||
                (funcs[i].text ? suffix != '$' : suffix != '\0'))
                continue;
            p = q;
            if (funcs[i].id == F_NOT) {
                long k;
                if ((err = expr(p, L_REL, v)) != 0)
                    return err;
                if ((err = getLong(v, k)) != 0)
                    return err;
                setLong(v, v.base == TB_INTEGER ? TB_INTEGER : TB_LONG, ~k);
                return 0;
            }
            return builtin(p, i, v);
        }
    }
    Var *w = vars_.slot();
    if (!w)
        return COMPLEX;
    err = variable(p, *w, v);
    vars_.release();
    return err;
}

static void putWord(U8 *at, U16 w)
{
    at[0] = (U8)w;
    at[1] = (U8)(w >> 8);
}

/* The descriptor of a static array, to pass it to a procedure: the same as
   the compiler's (cgarr.cpp) */
const char *Eval::describe(Var &w, Val &v)
{
    const char *err = vars_.bounds(w);
    if (err)
        return err;
    unsigned size = 14 + 4 * w.dims, first = 0;
    U8 *d = (U8 *)room(size);
    if (!d)
        return COMPLEX;
    memset(d, 0, size);
    putWord(d, w.off);
    putWord(d + 2, w.seg);
    d[8] = w.dims;
    d[9] = (U8)(w.type.base == TB_STRING ? 0xC0 : 0x40);
    putWord(d + 12, w.esize);
    for (int i = 0; i < w.dims; ++i) {
        int k = w.dims - 1 - i;
        first = first * w.count[k] + w.lower[k];
        putWord(d + 14 + 4 * i, w.count[k]);
        putWord(d + 16 + 4 * i, w.lower[k]);
    }
    putWord(d + 10, (U16)(w.off - first * w.esize));
    v.s = d;
    v.len = (U16)size;
    return 0;
}

/* A variable, or what a procedure of the program returns, and the fields
   that follow */
const char *Eval::variable(const char *&p, Var &w, Val &v)
{
    bool called = false, first;
    bool alone = lone_ != 0 && p == start_;
    const char *err = vars_.find(p, *f_, w);
    for (;;) {
        if (!err) {
            const char *q = p;
            blanks(q);
            if (alone && !called && !*q) {
                *lone_ = w;
                isLone_ = true;
                return 0;
            }
            err = vars_.load(w, v);
            if (!err && w.kind == V_CONST && isStringType(v.base))
                err = own(v);
            v.constant = w.kind == V_CONST;
            if (!err && v.array && !w.descriptor)
                err = describe(w, v);
            return err;
        }
        if (!Vars::missing(err, first))
            return err;
        int base = top_;
        const Proc *q = 0;
        Val *me = 0;
        const char *e = methodOf(p, w, first, q, me, false);
        if (e)
            return e;
        if (!q)
            return err;
        if (q->kind == DPK_SUB)
            return "A SUB has no value";
        int args = top_;
        const char *r = p;
        blanks(r);
        err = 0;
        if (*r == '(') {
            p = r + 1;
            err = arguments(p, ')');
        }
        if (!err)
            err = invoke(q, me, args, v);
        top_ = base;
        if (err)
            return err;
        called = true;
        if (*p != '.' || (v.base != TB_OBJECT && v.base != TB_RECORD))
            return 0;
        /* a part of the result */
        w.kind = V_PLACE;
        w.flags = 0;
        w.fixed = w.array = w.descriptor = false;
        w.module = v.module;
        w.type.base = v.base;
        w.type.arg = v.arg;
        w.seg = v.seg;
        w.off = v.off;
        if (v.base == TB_OBJECT) {
            const U8 *at = (const U8 *)&v.object;
            w.seg = (U16)((unsigned long)at >> 16);
            w.off = (U16)(unsigned long)at;
        }
        err = vars_.follow(p, *f_, w);
    }
}

/* TYPEOF x IS class */
const char *Eval::typeOf(const char *&p, Val &v)
{
    char word[42], suffix;
    const char *err;
    blanks(p);
    if ((err = name(p, v)) != 0)
        return err;
    if (v.array || v.base != TB_OBJECT)
        return MISMATCH;
    blanks(p);
    if (!getName(p, word, suffix, false) || strcmp(word, "IS") != 0)
        return "TYPEOF OBJECT IS CLASS";
    blanks(p);
    if (!getName(p, word, suffix, false) || !f_->module)
        return "TYPEOF OBJECT IS CLASS";
    U16 at = vars_.findClassAt(word), o = v.object, dg = e_.dgroup();
    if (!at)
        return "No such class";
    U16 c = o ? vars_.word(dg, o) : 0;
    while (c && c != at)
        c = vars_.word(dg, (U16)(c + 2));       /* its base class */
    setLong(v, TB_INTEGER, c ? -1 : 0);
    return 0;
}

/* LBOUND, UBOUND: p is after "(" */
const char *Eval::limits(const char *&p, bool upper, Val &v)
{
    long k = 1;
    Var *w = vars_.slot();
    if (!w)
        return COMPLEX;
    const char *err = vars_.find(p, *f_, *w);
    if (!err && !w->array)
        err = "Not an array";
    if (!err)
        err = vars_.bounds(*w);
    blanks(p);
    if (!err && *p == ',') {
        ++p;
        /* (w may be needed no more: only its limits are read below) */
        err = whole(p, *f_, k);
        blanks(p);
    }
    if (!err && *p++ != ')')
        err = NO_PAREN;
    if (!err && (k < 1 || k > w->dims))
        err = "Subscript out of range";
    if (!err) {
        int i = (int)(w->rowMajor ? w->dims - k : k - 1);
        k = (short)w->lower[i];
        if (upper)
            k += (long)w->count[i] - 1;
        setLong(v, TB_INTEGER, k);
    }
    vars_.release();
    return err;
}

/* Values between commas, each one pushed, up to close */
const char *Eval::arguments(const char *&p, char close)
{
    const char *err;
    int n = 0;
    blanks(p);
    if (*p == close) {
        if (close)
            ++p;
        return 0;
    }
    for (;;) {
        Val *v = push();
        if (!v || ++n > MAX_ARGS)
            return COMPLEX;
        if ((err = expr(p, L_ALL, *v)) != 0)
            return err;
        blanks(p);
        if (*p == ',') {
            ++p;
            continue;
        }
        if (*p != close)
            return close ? NO_PAREN : JUNK;
        if (close)
            ++p;
        return 0;
    }
}

/* funcs[i]; p: after its name */
const char *Eval::builtin(const char *&p, int i, Val &v)
{
    static const char *const entries[] = { "B$ATN", "B$COS", "B$EXP", "B$LOG",
                                           "B$SIN", "B$TAN" };
    const char *err = 0;
    int id = funcs[i].id, base = top_, n;
    long k = 0, m = 0;
    char *t;
    switch (id) {
    case F_NOTHING:
        v.base = TB_OBJECT;
        return 0;
    case F_TYPEOF:
        return typeOf(p, v);
    case F_ERR: case F_ERL: {
        if ((err = e_.call(id == F_ERR ? "B$FERR" : "B$FERL", 0, 0)) != 0)
            return err;
        const TRegs &r = e_.after();
        setLong(v, id == F_ERR ? TB_INTEGER : TB_LONG, id == F_ERR
                ? (long)r.ax : (long)((unsigned long)r.dx << 16 | r.ax));
        return 0;
    }
    }
    blanks(p);
    if (*p != '(')
        return "Not understood: ( is missing";
    ++p;
    if (id == F_LBOUND || id == F_UBOUND)
        return limits(p, id == F_UBOUND, v);
    if ((err = arguments(p, ')')) != 0)
        return err;
    n = top_ - base;
    if (n < funcs[i].min || n > funcs[i].max)
        return "Argument-count mismatch";
    Val *a = &vals_[base];
    Val &x = a[0];
    if (id == F_LEN) {
        TypeRef type;
        type.base = x.base;
        type.arg = x.arg;
        if (x.array || (!x.place && !isStringType(x.base)))
            err = "A variable is needed";
        else
            setLong(v, TB_INTEGER, isStringType(x.base)
                    ? (long)x.len : (long)vars_.sizeOf(x.module, type));
        top_ = base;
        return err;
    }
    if (id == F_VARPTR || id == F_VARSEG) {
        if (x.array || !x.place)
            err = "A variable is needed";
        else
            setLong(v, TB_INTEGER, (short)(id == F_VARPTR ? x.off : x.seg));
        top_ = base;
        return err;
    }
    /* which arguments are strings: a bit for each */
    unsigned want = id == F_ASC || id == F_LCASE || id == F_LEFT ||
                    id == F_LTRIM || id == F_MID || id == F_RIGHT ||
                    id == F_RTRIM || id == F_UCASE || id == F_VAL ? 1
                  : id == F_INSTR ? (n == 3 ? 6 : 3) : 0;
    if (id == F_STRING && isStringType(a[1].base))
        want = 2;
    for (int j = 0; j < n; ++j)
        if (a[j].array ||
            (want >> j & 1 ? !isStringType(a[j].base)
                           : !isNumeric(a[j].base) || a[j].n.special))
            err = MISMATCH;
    if (!err && id != F_INSTR && n > 1 && !(want & 2))
        err = getLong(a[1], k);
    if (!err && n > 2 && id == F_MID)
        err = getLong(a[2], m);
    if (err) {
        top_ = base;
        return err;
    }
    v.base = x.base;
    v.n = x.n;
    switch (id) {
    case F_ABS:
        v.n.neg = false;
        err = v.base == TB_SINGLE ? 0 : round(v);
        break;
    case F_SGN:
        setNumber(v.n, !x.n.m ? 0 : x.n.neg ? -1 : 1);
        if (v.base == TB_CURRENCY) {
            v.base = TB_LONG;
            convert(v, TB_CURRENCY);
        }
        break;
    case F_INT: case F_FIX:
        if (v.base == TB_CURRENCY) {
            Number c;
            setNumber(c, 10000);
            divNumbers(v.n, c, v.n);
            wholeNumber(v.n, id == F_INT);
            mulNumbers(v.n, c, v.n);
            err = round(v);
        } else {
            wholeNumber(v.n, id == F_INT);
        }
        break;
    case F_CINT:
        err = convert(v, TB_INTEGER);
        break;
    case F_CLNG:
        err = convert(v, TB_LONG);
        break;
    case F_CCUR:
        err = convert(v, TB_CURRENCY);
        break;
    case F_CSNG:
        convert(v, TB_SINGLE);
        err = round(v);
        break;
    case F_CDBL:
        convert(v, TB_DOUBLE);
        break;
    case F_SQR:
        convert(v, floatType(v.base, v.base));
        if (v.n.neg && v.n.m)
            err = ILLEGAL;
        else
            sqrtNumber(v.n, v.n);
        break;
    case F_ATN: err = math(entries[0], v, 0); break;
    case F_COS: err = math(entries[1], v, 0); break;
    case F_EXP: err = math(entries[2], v, 0); break;
    case F_LOG: err = math(entries[3], v, 0); break;
    case F_SIN: err = math(entries[4], v, 0); break;
    case F_TAN: err = math(entries[5], v, 0); break;
    case F_ASC:
        if (!x.len)
            err = ILLEGAL;
        else
            setLong(v, TB_INTEGER, x.s[0]);
        break;
    case F_VAL: {
        char buf[64];
        U8 b[8];
        int c = 0;
        for (unsigned j = 0; j < x.len && c < 63; ++j)
            if (x.s[j] != ' ' && x.s[j] != '\t')
                buf[c++] = (char)x.s[j];
        buf[c] = '\0';
        const char *end;
        v.base = TB_DOUBLE;
        setNumber(v.n, 0);
        if (readNumber(buf, &end, TB_DOUBLE, b) == 0)
            toNumber(TB_DOUBLE, b, v.n);
        break;
    }
    case F_CHR:
        if ((err = getLong(x, k)) != 0)
            break;
        t = room(1);
        if (k < 0 || k > 255 || !t) {
            err = t ? ILLEGAL : TOO_LONG;
            break;
        }
        *t = (char)k;
        setText(v, t, 1);
        break;
    case F_SPACE: case F_STRING: {
        int c = ' ';
        err = getLong(x, k);
        if (!err && id == F_STRING) {
            if (want) {
                if (!a[1].len)
                    err = ILLEGAL;
                else
                    c = a[1].s[0];
            } else if ((err = getLong(a[1], m)) == 0) {
                c = (int)m;
                if (m < 0 || m > 255)
                    err = ILLEGAL;
            }
        }
        if (!err && k < 0)
            err = ILLEGAL;
        if (err)
            break;
        t = k > POOL ? 0 : room((unsigned)k);
        if (!t) {
            err = TOO_LONG;
            break;
        }
        memset(t, c, (unsigned)k);
        setText(v, t, (unsigned)k);
        break;
    }
    case F_HEX: case F_OCT: {
        if ((err = getLong(x, k)) != 0)
            break;
        if ((t = room(12)) == 0) {
            err = TOO_LONG;
            break;
        }
        /* an INTEGER that is negative has 16 bits */
        unsigned long u = (unsigned long)k;
        if (k < 0 && k >= -32768L)
            u &= 0xFFFF;
        setText(v, t, sprintf(t, id == F_HEX ? "%lX" : "%lo", u));
        break;
    }
    case F_STR: {
        U8 b[8];
        if ((t = room(NUMBER_TEXT)) == 0) {
            err = TOO_LONG;
            break;
        }
        if ((err = toBytes(x, x.base, b)) != 0)
            break;
        t[0] = ' ';
        numberText(x.base, b, t + 1);
        if (t[1] == '-')
            ++t;
        setText(v, t, strlen(t));
        break;
    }
    case F_LCASE: case F_UCASE:
        if ((t = room(x.len)) == 0) {
            err = TOO_LONG;
            break;
        }
        for (k = 0; k < (long)x.len; ++k)
            t[k] = (char)(x.s[k] >= 128 ? x.s[k]
                          : id == F_LCASE ? tolower(x.s[k])
                                          : toupper(x.s[k]));
        setText(v, t, x.len);
        break;
    case F_LTRIM:
        while (x.len && *x.s == ' ') {
            ++x.s;
            --x.len;
        }
        setText(v, (const char *)x.s, x.len);
        break;
    case F_RTRIM:
        while (x.len && x.s[x.len - 1] == ' ')
            --x.len;
        setText(v, (const char *)x.s, x.len);
        break;
    case F_LEFT: case F_RIGHT:
        if (k < 0)
            err = ILLEGAL;
        else if (k > (long)x.len)
            k = x.len;
        setText(v, (const char *)x.s + (id == F_LEFT ? 0
                                        : x.len - (unsigned)k), (unsigned)k);
        break;
    case F_MID: {
        if (k < 1 || (n == 3 && m < 0)) {
            err = ILLEGAL;
            break;
        }
        long left = (long)x.len - (k - 1);
        if (left < 0)
            left = 0;
        if (n == 3 && m < left)
            left = m;
        setText(v, (const char *)x.s + (left ? (unsigned)k - 1 : 0),
                (unsigned)left);
        break;
    }
    case F_INSTR: {
        const Val &s = a[n - 2], &f = a[n - 1];
        k = 1;
        if (n == 3 && (err = getLong(x, k)) != 0)
            break;
        if (k < 1) {
            err = ILLEGAL;
            break;
        }
        for (; k + f.len <= (long)s.len + 1; ++k)
            if (!f.len || memcmp(s.s + (unsigned)k - 1, f.s, f.len) == 0)
                break;
        setLong(v, TB_INTEGER, k <= (long)s.len &&
                k + f.len <= (long)s.len + 1 ? k : 0);
        break;
    }
    }
    top_ = base;
    return err;
}

/* ------------------------------------------------------------------ */
/* The procedures of the program */

const Proc *Eval::procedure(const char *name, const Val *me, const char *kind)
{
    char full[90];
    const Proc *q;
    if (!me) {
        for (q = e_.map().procs(); q; q = q->next)
            if (stricmp_a(q->name, name) == 0)
                return q;
        return 0;
    }
    U16 module, number;
    if (!vars_.classOf(me->object, module, number))
        return 0;
    /* its class first: an overridden method is then the right one */
    while (number && vars_.type(module, DBG_CLASS, number)) {
        number = vars_.base_;
        strcpy(full, vars_.typeName_);
        strcat(full, ".");
        strcat(full, kind);
        strcat(full, name);
        for (q = e_.map().procs(); q; q = q->next)
            if (stricmp_a(q->name, full) == 0)
                return q;
    }
    return 0;
}

/* p is at a name that is not a variable: a procedure (first), or a method
   or property of the object w. q: 0 if there is none; me: pushed. */
const char *Eval::methodOf(const char *&p, Var &w, bool first, const Proc *&q,
                           Val *&me, bool set)
{
    char name[42], suffix;
    const char *r = p, *err;
    if (first) {
        /* in a method: those of ME */
        if (getName(r, name, suffix, false) && vars_.me(*f_, w)) {
            if (w.kind != V_PLACE)
                return 0;
        } else {
            w.kind = V_NEVER;
        }
        r = p;
    }
    if (!first || w.kind == V_PLACE) {
        if (!getName(r, name, suffix, false))
            return 0;
        if ((me = push()) == 0)
            return COMPLEX;
        if ((err = vars_.load(w, *me)) != 0)
            return err;
        q = set ? 0 : procedure(name, me, "");
        if (!q)
            q = procedure(name, me, set ? "SET." : "GET.");
        if (q) {
            p = r;
            return 0;
        }
        --top_;
        me = 0;
        if (!first)
            return 0;
        r = p;
    }
    if (set || !getName(r, name, suffix, true))
        return 0;
    for (;;) {
        q = procedure(name, 0, "");
        char *dot = strrchr(name, '.');
        if (q || !dot)
            break;
        *dot = '\0';
        r = p + strlen(name);
    }
    if (q)
        p = r;
    return 0;
}

static void pokeBytes(U16 seg, U16 off, const U8 *from, unsigned n)
{
    while (n--)
        Target::poke(seg, off++, *from++);
}

static void pokeWord(U16 seg, U16 off, U16 w)
{
    U8 b[2];
    putWord(b, w);
    pokeBytes(seg, off, b, 2);
}

/* Runs q in the program with the arguments from vals_[first] on */
const char *Eval::invoke(const Proc *q, const Val *me, int first, Val &v)
{
    static Param list[MAX_ARGS];
    static U8 image[8 * MAX_ARGS + 4];  /* what is above the return address */
    static U16 args[sizeof image / 2];
    static U16 temps[MAX_ARGS];         /* copies, 0: none */
    static Fpu fpu;
    const char *err = 0;
    TypeRef result;
    int n = top_ - first, i;
    unsigned k;
    U16 dg = e_.dgroup();
    bool fn = q->kind == DPK_DEFFN;
    if (pure)
        return "A watched expression cannot call a procedure";
    if (!e_.atStmt())
        return "The program is not stopped at a statement";
    if (!e_.canCall())
        return "Only with the BASIC-16 runtime";
    int count = vars_.params(q, list, MAX_ARGS, result);
    if (count < 0 || (q->kind != DPK_SUB && result.base == TB_NONE))
        return "This procedure cannot be called from here";
    if (count != n)
        return "Argument-count mismatch";
    if (fn) {
        /* its parameters are not in a frame */
        Frame f;
        e_.frame(f);
        do
            if (f.proc == q)
                return "This DEF FN is running";
        while (e_.caller(f));
    }
    U16 module = (U16)e_.map().number(e_.map().moduleAt(q->seg, q->off));

    /* the program may move its strings */
    for (i = 0; i < top_; ++i)
        if (isStringType(vals_[i].base) && !vals_[i].array &&
            (err = own(vals_[i])) != 0)
            return err;

    /* types, and the room for copies */
    unsigned room = 0, size = 0;
    unsigned rsize = result.base == TB_RECORD ? vars_.sizeOf(module, result)
                                              : 8;
    bool hidden = q->kind == DPK_FUNCTION &&
                  (result.base == TB_SINGLE || result.base == TB_DOUBLE ||
                   result.base == TB_CURRENCY || result.base == TB_RECORD);
    if (hidden) {
        if (rsize > RECORD)
            return "The record is too long";
        room = (rsize + 1) & ~1u;
        size += 2;
    }
    if (me)
        size += 2;
    for (i = 0; i < n; ++i) {
        const Param &t = list[i];
        const Val &a = vals_[first + i];
        bool same = a.base == t.type.base;
        temps[i] = 0;
        if (t.array != a.array)
            return MISMATCH;
        if (t.array) {
            if (!same)
                return MISMATCH;
            size += 2;
            temps[i] = a.len;           /* 0: the program's descriptor */
            room += a.len;
            if (!a.len && a.seg != dg)
                return "This array cannot be passed from here";
            continue;
        }
        if (isNumeric(t.type.base)) {
            if (!isNumeric(a.base))
                return MISMATCH;
            U8 b[8];
            if ((err = toBytes(a, t.type.base, b)) != 0)
                return err;
        } else if (isStringType(t.type.base)) {
            if (!isStringType(a.base))
                return MISMATCH;
        } else if (t.type.base == TB_RECORD) {
            if (!same || a.module != module || a.arg != t.type.arg)
                return MISMATCH;
        } else if (t.type.base == TB_OBJECT) {
            if (!same)
                return MISMATCH;
            if (a.object) {
                U16 want = vars_.classAt(module, t.type.arg);
                U16 c = vars_.word(dg, a.object);
                while (c && c != want)
                    c = vars_.word(dg, (U16)(c + 2));
                if (!c)
                    return MISMATCH;
            }
        } else {
            return "This procedure cannot be called from here";
        }
        if (t.storage == DST_FRAME) {
            size += t.type.base == TB_OBJECT ? 2
                  : vars_.sizeOf(module, t.type);
            continue;
        }
        if (fn)
            continue;
        size += 2;
        if (same && a.place && a.seg == dg && !(t.flags & DVF_BYVAL) &&
            (a.base != TB_OBJECT || (a.module == module &&
                                     a.arg == t.type.arg)))
            continue;
        k = isStringType(t.type.base) ? 4 + ((a.len + 1) & ~1u)
          : (vars_.sizeOf(module, t.type) + 1) & ~1u;
        room += k;
        temps[i] = (U16)k;
        if (room > 0x7000)
            return TOO_LONG;
    }
    if (size > sizeof image)
        return COMPLEX;
    U16 below = e_.scratch(room);
    if (!below)
        return "Not enough stack for this call";

    /* the arguments */
    U16 at = below;
    U8 b[8];
    memset(image, 0, sizeof image);
    k = 0;
    if (me) {
        putWord(image, me->object);
        k = 2;
    }
    if (hidden) {
        putWord(image + k, below);
        for (i = 0; i < (int)rsize; ++i)
            Target::poke(dg, at++, 0);
        at = (U16)((at + 1) & ~1u);
    }
    for (i = 0; i < n; ++i) {
        const Param &t = list[i];
        const Val &a = vals_[first + i];
        unsigned bytes = isNumeric(t.type.base) || t.type.base == TB_RECORD
                       ? vars_.sizeOf(module, t.type) : 2;
        U8 *to = fn ? 0 : image + (t.off - 6);
        if (fn) {
            if (isNumeric(t.type.base)) {
                toBytes(a, t.type.base, b);
                pokeBytes(t.seg, t.off, b, bytes);
                continue;
            }
            Var *w = vars_.slot();
            if (!w)
                return COMPLEX;
            w->kind = V_PLACE;
            w->fixed = w->array = false;
            w->module = module;
            w->type = t.type;
            w->seg = t.seg;
            w->off = t.off;
            err = vars_.assign(*w, a);
            vars_.release();
            if (err)
                return err;
            continue;
        }
        if (t.storage == DST_FRAME) {
            if (t.type.base == TB_OBJECT) {
                /* the procedure releases this reference */
                putWord(to, a.object);
                if (a.object)
                    pokeWord(dg, (U16)(a.object + 2),
                             (U16)(Target::wordAt(dg, (U16)(a.object + 2))
                                   + 1));
            } else {
                toBytes(a, t.type.base, to);
            }
            continue;
        }
        if (!temps[i]) {
            putWord(to, a.off);
            continue;
        }
        U16 next = (U16)(at + temps[i]);
        putWord(to, at);
        temps[i] = at;
        if (t.array) {
            pokeBytes(dg, at, a.s, a.len);
        } else if (isNumeric(t.type.base)) {
            toBytes(a, t.type.base, b);
            pokeBytes(dg, at, b, bytes);
        } else if (isStringType(t.type.base)) {
            pokeWord(dg, at, a.len);
            pokeWord(dg, (U16)(at + 2), (U16)(at + 4));
            pokeBytes(dg, (U16)(at + 4), a.s, a.len);
        } else if (t.type.base == TB_RECORD) {
            for (k = 0; k < bytes; ++k)
                Target::poke(dg, (U16)(at + k),
                             Target::byteAt(a.seg, (U16)(a.off + k)));
        } else {
            pokeWord(dg, at, a.object);
            if (a.object)
                pokeWord(dg, (U16)(a.object + 2),
                         (U16)(Target::wordAt(dg, (U16)(a.object + 2)) + 1));
        }
        at = next;
    }
    size /= 2;
    for (k = 0; k < size; ++k)
        args[k] = *(const U16 *)(image + 2 * (size - 1 - k));
    fpu.in = 0;
    fpu.out = fn && (result.base == TB_SINGLE || result.base == TB_DOUBLE);
    err = e_.callProc(q, args, (int)size, below, &fpu);
    if (!e_.loaded())
        return err;
    TRegs r = e_.after();

    /* the result, before anything else is called */
    v.place = v.array = false;
    v.base = q->kind == DPK_SUB ? (U8)TB_NONE : result.base;
    v.module = module;
    v.arg = result.arg;
    if (!err && hidden) {
        if (result.base == TB_RECORD) {
            for (k = 0; k < rsize; ++k)
                record_[k] = Target::byteAt(dg, (U16)(below + k));
            v.place = true;
            v.seg = (U16)((unsigned long)record_ >> 16);
            v.off = (U16)(unsigned long)record_;
        } else {
            for (k = 0; k < 8; ++k)
                b[k] = Target::byteAt(dg, (U16)(below + k));
            toNumber(result.base == TB_CURRENCY ? TB_NONE : result.base, b,
                     v.n);
        }
    } else if (!err) {
        switch (v.base) {
        case TB_INTEGER:
            setNumber(v.n, (short)r.ax);
            break;
        case TB_LONG:
            setNumber(v.n, (long)((unsigned long)r.dx << 16 | r.ax));
            break;
        case TB_SINGLE: case TB_DOUBLE:
            fromExtended(fpu.x[0], v.n);
            break;
        case TB_STRING: {
            v.len = Target::wordAt(dg, r.ax);
            v.s = (const U8 *)((unsigned long)dg << 16 |
                               Target::wordAt(dg, (U16)(r.ax + 2)));
            err = own(v);
            U16 a = r.ax;
            const char *e = e_.call("B$STDL", &a, 1, below);
            if (!err)
                err = e;
            break;
        }
        case TB_OBJECT:
            v.object = r.ax;
            if (!v.object)
                break;
            if (nobjects_ == OBJECTS) {
                U16 a = v.object;
                e_.call("B$OBJR", &a, 1, below);
                err = COMPLEX;
            } else {
                objects_[nobjects_++] = v.object;
            }
            break;
        case TB_CURRENCY: {
            Frame f;
            Var *w = vars_.slot();
            f.proc = q;
            f.module = e_.map().moduleAt(q->seg, q->off);
            f.bp = 0;
            err = !w ? COMPLEX : vars_.result(f, *w) ? vars_.load(*w, v)
                : "The result of this DEF FN is not known";
            if (w)
                vars_.release();
            v.place = false;
            break;
        }
        default:
            break;
        }
    }

    /* the copies: what the procedure put there goes to the variables that
       could not be passed themselves, or is released */
    for (i = 0; i < n && e_.loaded() && !fn; ++i) {
        const Param &t = list[i];
        const Val &a = vals_[first + i];
        U16 c = temps[i];
        if (!c || t.array)
            continue;
        if (t.type.base == TB_OBJECT) {
            e_.call("B$OBJD", &c, 1, below);
        } else if (isStringType(t.type.base)) {
            if (!err && Target::wordAt(dg, c) &&
                Target::wordAt(dg, (U16)(c + 2)) != (U16)(c + 4))
                e_.call("B$STDL", &c, 1, below);
        } else if (!err && a.place && a.base == t.type.base &&
                   !(t.flags & DVF_BYVAL) &&
                   a.seg != (U16)((unsigned long)record_ >> 16)) {
            unsigned bytes = vars_.sizeOf(module, t.type);
            for (k = 0; k < bytes; ++k)
                Target::poke(a.seg, (U16)(a.off + k),
                             Target::byteAt(dg, (U16)(c + k)));
        }
    }
    return err;
}

void Eval::release()
{
    while (nobjects_) {
        U16 o = objects_[--nobjects_];
        if (e_.loaded())
            e_.call("B$OBJR", &o, 1);
    }
}

/* ------------------------------------------------------------------ */

const char *Eval::run(const char *text, const Frame &f, Val &v, Var *lone,
                      bool *isLone)
{
    if (!vals_ || !pool_ || !record_ || !vars_.ready())
        return "Out of memory";
    begin(f);
    const char *p = text;
    blanks(p);
    start_ = p;
    lone_ = lone;
    Val *r = push();
    const char *err = expr(p, L_ALL, *r);
    blanks(p);
    if (!err && *p)
        err = JUNK;
    if (isLone)
        *isLone = isLone_;
    v = *r;
    return err;
}

const char *Eval::whole(const char *&p, const Frame &f, long &k)
{
    Var *lone = lone_;
    const Frame *was = f_;
    Val *v = push();
    if (!v)
        return COMPLEX;
    lone_ = 0;
    f_ = &f;
    const char *err = expr(p, L_ALL, *v);
    if (!err)
        err = getLong(*v, k);
    --top_;
    lone_ = lone;
    f_ = was;
    return err;
}

const char *Eval::assignment(const char *text, const Frame &f, Var &x, Val &v,
                             bool &done, const char *&end)
{
    static const char USE[] = "set VARIABLE = EXPRESSION";
    bool first;
    const char *p = text, *err;
    done = false;
    end = text;
    if (!vals_ || !pool_ || !record_ || !vars_.ready())
        return "Out of memory";
    begin(f);
    blanks(p);
    err = vars_.find(p, f, x);
    if (err && !Vars::missing(err, first))
        return err;
    if (!err) {
        end = p;
        blanks(p);
        if (*p != '=')
            return USE;
        return run(p + 1, f, v);
    }
    const Proc *q = 0;
    Val *me = 0;
    const char *e = methodOf(p, x, first, q, me, true);
    if (e || !q)
        return e ? e : err;
    int args = top_;
    blanks(p);
    if (*p == '(') {
        ++p;
        if ((err = arguments(p, ')')) != 0)
            return err;
        blanks(p);
    }
    end = p;
    if (*p != '=')
        return USE;
    ++p;
    Val *r = push();
    if (!r)
        return COMPLEX;
    if ((err = expr(p, L_ALL, *r)) != 0)
        return err;
    blanks(p);
    if (*p)
        return JUNK;
    done = true;
    return invoke(q, me, args, v);
}

const char *Eval::call(const char *text, const Frame &f, Val &v)
{
    const char *p = text, *err;
    char name[42], suffix;
    bool first = true;
    if (!vals_ || !pool_ || !record_ || !vars_.ready())
        return "Out of memory";
    begin(f);
    blanks(p);
    const char *r = p;
    const Proc *q = getName(r, name, suffix, true) ? procedure(name, 0, "")
                                                   : 0;
    Val *me = 0, *result = push();
    if (q) {
        p = r;
    } else {
        Var *w = vars_.slot();
        if (!w)
            return COMPLEX;
        err = vars_.find(p, f, *w);
        if (err && Vars::missing(err, first)) {
            const char *e = methodOf(p, *w, first, q, me, false);
            if (e)
                err = e;
        }
        vars_.release();
        if (!q)
            return err && !first ? err : "No such procedure";
    }
    int args = top_;
    blanks(p);
    char close = '\0';
    if (*p == '(') {
        close = ')';
        ++p;
    }
    if ((err = arguments(p, close)) != 0)
        return err;
    blanks(p);
    if (*p)
        return JUNK;
    err = invoke(q, me, args, *result);
    v = *result;
    return err;
}

} // namespace b16
