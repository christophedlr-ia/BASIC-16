/*
 * BASIC-16 - semantic analysis.
 *
 * Every rule here was checked against the real BC 7.1 (tests/qbx); the
 * unit tests (tests/unit/t_sema.cpp) quote the cases.
 */
#include "sema.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

/* Dimensions of an array, as BC 7.1 */
enum { MAX_DIMS = 60 };

/* ---------------------------------------------------------------- */
/* Builtin functions                                                  */
/* ---------------------------------------------------------------- */

/*
 * result: I L S D C = INTEGER ... CURRENCY, $ = STRING, x = type of the
 * first argument, f = SINGLE or DOUBLE after the first argument (SQR(2&)
 * is DOUBLE).
 * args, one letter per argument: n = numeric, s = string, a = numeric or
 * string, v = any variable or expression (records too), A = array name,
 * ? = INSTR ([n,] s, s).
 */
struct BuiltinInfo {
    Keyword kw;
    char result;
    unsigned char minArgs;
    unsigned char maxArgs;
    const char *args;
};

static const BuiltinInfo builtins[] = {
    { KW_ABS, 'x', 1, 1, "n" },
    { KW_ASC, 'I', 1, 1, "s" },
    { KW_ATN, 'f', 1, 1, "n" },
    { KW_BOF, 'I', 1, 1, "n" },
    { KW_CCUR, 'C', 1, 1, "n" },
    { KW_CDBL, 'D', 1, 1, "n" },
    { KW_CHR_S, '$', 1, 1, "n" },
    { KW_CINT, 'I', 1, 1, "n" },
    { KW_CLNG, 'L', 1, 1, "n" },
    { KW_COMMAND_S, '$', 0, 0, "" },
    { KW_COS, 'f', 1, 1, "n" },
    { KW_CSNG, 'S', 1, 1, "n" },
    { KW_CSRLIN, 'I', 0, 0, "" },
    { KW_CURDIR_S, '$', 0, 1, "s" },
    { KW_CVC, 'C', 1, 1, "s" },
    { KW_CVD, 'D', 1, 1, "s" },
    { KW_CVDMBF, 'D', 1, 1, "s" },
    { KW_CVI, 'I', 1, 1, "s" },
    { KW_CVL, 'L', 1, 1, "s" },
    { KW_CVS, 'S', 1, 1, "s" },
    { KW_CVSMBF, 'S', 1, 1, "s" },
    { KW_DATE_S, '$', 0, 0, "" },
    { KW_DIR_S, '$', 0, 1, "s" },
    { KW_ENVIRON_S, '$', 1, 1, "a" },
    { KW_EOF, 'I', 1, 1, "n" },
    { KW_ERDEV, 'I', 0, 0, "" },
    { KW_ERDEV_S, '$', 0, 0, "" },
    { KW_ERL, 'L', 0, 0, "" },
    { KW_ERR, 'I', 0, 0, "" },
    { KW_EXP, 'f', 1, 1, "n" },
    { KW_FILEATTR, 'L', 2, 2, "nn" },
    { KW_FIX, 'x', 1, 1, "n" },
    { KW_FRE, 'L', 1, 1, "a" },
    { KW_FREEFILE, 'I', 0, 0, "" },
    { KW_GETINDEX_S, '$', 1, 1, "n" },
    { KW_HEX_S, '$', 1, 1, "n" },
    { KW_INKEY_S, '$', 0, 0, "" },
    { KW_INP, 'I', 1, 1, "n" },
    { KW_INPUT_S, '$', 1, 2, "nn" },
    { KW_INSTR, 'I', 2, 3, "?" },
    { KW_INT, 'x', 1, 1, "n" },
    { KW_IOCTL_S, '$', 1, 1, "n" },
    { KW_LBOUND, 'I', 1, 2, "An" },
    { KW_LCASE_S, '$', 1, 1, "s" },
    { KW_LEFT_S, '$', 2, 2, "sn" },
    { KW_LEN, 'I', 1, 1, "v" },
    { KW_LOC, 'L', 1, 1, "n" },
    { KW_LOF, 'L', 1, 1, "n" },
    { KW_LOG, 'f', 1, 1, "n" },
    { KW_LPOS, 'I', 1, 1, "n" },
    { KW_LTRIM_S, '$', 1, 1, "s" },
    { KW_MID_S, '$', 2, 3, "snn" },
    { KW_MKC_S, '$', 1, 1, "n" },
    { KW_MKD_S, '$', 1, 1, "n" },
    { KW_MKDMBF_S, '$', 1, 1, "n" },
    { KW_MKI_S, '$', 1, 1, "n" },
    { KW_MKL_S, '$', 1, 1, "n" },
    { KW_MKS_S, '$', 1, 1, "n" },
    { KW_MKSMBF_S, '$', 1, 1, "n" },
    { KW_OCT_S, '$', 1, 1, "n" },
    { KW_PEEK, 'I', 1, 1, "n" },
    { KW_PEN, 'I', 1, 1, "n" },
    { KW_PLAY, 'I', 1, 1, "n" },
    { KW_PMAP, 'S', 2, 2, "nn" },
    { KW_POINT, 'S', 1, 2, "nn" },
    { KW_POS, 'I', 1, 1, "n" },
    { KW_RIGHT_S, '$', 2, 2, "sn" },
    { KW_RND, 'S', 0, 1, "n" },
    { KW_RTRIM_S, '$', 1, 1, "s" },
    { KW_SADD, 'I', 1, 1, "s" },
    { KW_SAVEPOINT, 'I', 0, 0, "" },
    { KW_SCREEN, 'I', 2, 3, "nnn" },
    { KW_SEEK, 'L', 1, 1, "n" },
    { KW_SETMEM, 'L', 1, 1, "n" },
    { KW_SGN, 'x', 1, 1, "n" },     /* BC: the type of the argument */
    { KW_SIN, 'f', 1, 1, "n" },
    { KW_SPACE_S, '$', 1, 1, "n" },
    { KW_SPC, '$', 1, 1, "n" },
    { KW_SQR, 'f', 1, 1, "n" },
    { KW_SSEG, 'I', 1, 1, "s" },
    { KW_SSEGADD, 'L', 1, 1, "s" },
    { KW_STACK, 'L', 0, 0, "" },
    { KW_STICK, 'I', 1, 1, "n" },
    { KW_STR_S, '$', 1, 1, "n" },
    { KW_STRIG, 'I', 1, 1, "n" },
    { KW_STRING_S, '$', 2, 2, "na" },
    { KW_TAB, '$', 1, 1, "n" },
    { KW_TAN, 'f', 1, 1, "n" },
    { KW_TEXTCOMP, 'I', 2, 2, "ss" },
    { KW_TIME_S, '$', 0, 0, "" },
    { KW_TIMER, 'S', 0, 0, "" },
    { KW_UBOUND, 'I', 1, 2, "An" },
    { KW_UCASE_S, '$', 1, 1, "s" },
    { KW_VAL, 'D', 1, 1, "s" },
    { KW_VARPTR, 'I', 1, 1, "v" },
    { KW_VARPTR_S, '$', 1, 1, "v" },
    { KW_VARSEG, 'I', 1, 1, "v" },
    { KW_NONE, 0, 0, 0, "" }
};

static const BuiltinInfo *findBuiltin(Keyword kw)
{
    for (const BuiltinInfo *b = builtins; b->kw != KW_NONE; ++b)
        if (b->kw == kw)
            return b;
    return 0;
}

/* ---------------------------------------------------------------- */
/* Helpers                                                            */
/* ---------------------------------------------------------------- */

static TypeRef noType()
{
    return makeType(TB_NONE);
}

static bool isFnName(const char *upper)
{
    return upper[0] == 'F' && upper[1] == 'N' && upper[2] != '\0';
}

/* A suffix agrees with a declared type: X$ is X AS STRING * 10. */
static bool suffixMatches(int declared, TypeBase suffix)
{
    if (declared == suffix)
        return true;
    return suffix == TB_STRING && declared == TB_FIXSTR;
}

static int countList(const Expr *e)
{
    int n = 0;
    for (; e; e = e->next)
        ++n;
    return n;
}

/* An assignment or a BYREF argument may convert between these. */
bool Sema::compatible(TypeRef to, TypeRef from)
{
    if (isNumeric(to.base))
        return isNumeric(from.base);
    if (isStringType(to.base))
        return isStringType(from.base);
    if (to.base == TB_RECORD)
        return sameType(to, from);
    if (to.base == TB_OBJECT)
        return sameType(to, from) || (from.base == TB_OBJECT && !from.arg);
    return to.base == TB_ANY;
}

static bool isVariable(const Expr *e)
{
    if (!e || !e->sym)
        return false;
    if (e->flags & EF_RESULT)
        return e->kind == E_VAR;
    if (e->kind != E_VAR && e->kind != E_OBJFLD && e->kind != E_INDEX && e->kind != E_FIELD)
        return false;
    int k = e->sym->kind;
    return k == SK_VAR || k == SK_ARRAY || k == SK_ELEMENT;
}

/* Rounding of CINT/CLNG: to the nearest, halves to even (CINT(2.5) = 2). */
static double roundEven(double d)
{
    double f = floor(d);
    double r = d - f;
    if (r > 0.5 || (r == 0.5 && fmod(f, 2.0) != 0.0))
        f += 1.0;
    return f;
}

static double toDouble(const Value &v)
{
    switch (v.type) {
    case TB_INTEGER:
    case TB_LONG:
        return (double)v.i;
    case TB_CURRENCY:
        return (double)v.i / 10000.0;
    default:
        return v.d;
    }
}

/* Integer value of a number; false if outside the LONG range. */
static bool toLong(const Value &v, long long &out)
{
    if (isIntegral(v.type)) {
        out = v.i;
        return true;
    }
    double d = v.type == TB_CURRENCY ? (double)v.i / 10000.0 : v.d;
    d = roundEven(d);
    if (d < -2147483648.0 || d > 2147483647.0)
        return false;
    out = (long long)d;
    return true;
}

/* Wraps an integer result to its type, as the 16/32-bit arithmetic does. */
static long long wrap(long long i, TypeBase t)
{
    if (t == TB_INTEGER) {
        i &= 0xFFFF;
        return i >= 0x8000 ? i - 0x10000 : i;
    }
    i &= 0xFFFFFFFFLL;
    return i >= 0x80000000LL ? i - 0x100000000LL : i;
}

/* ---------------------------------------------------------------- */

Sema::Sema(Diag &diag)
    : diag_(diag), sink_(0), depth_(0), endPending_(false), globals_(new SymTable), locals_(new SymTable), proc_(0),
      fn_(0), procId_(0), optE_(false), optX_(false), optV_(false), nextProcId_(0), dynamic_(false), err_(false),
      lhsField_(false), allowNew_(false), dummy_(0), record_(0), recordSkip_(false), nrecords_(0),
      class_(0), classScan_(false), nclasses_(0), needBase_(false), inBaseNew_(false), nodes_(0),
      regions_(0), nregions_(0), maxRegions_(0), region_(0), leaves_(0), how_(REF_VALUE),
      nselect_(0)
{
    for (int i = 0; i < 26; ++i)
        defTypes_[i] = TB_SINGLE;
    for (unsigned r = 0; r <= MAX_RECORDS; ++r)
        records_[r] = 0;
    for (unsigned c = 0; c <= MAX_CLASSES; ++c)
        slots_[c] = 0;
    for (int b = 0; b < LABEL_BUCKETS; ++b) {
        labels_[b] = 0;
        refs_[b] = 0;
    }
}

Sema::~Sema()
{
    if (dummy_)
        SymTable::destroy(dummy_);
    delete locals_;
    delete globals_;
    delete nodes_;
    for (unsigned c = 0; c <= MAX_CLASSES; ++c)
        free(slots_[c]);
    free(regions_);
    while (leaves_) {
        Leave *n = leaves_->next;
        free(leaves_);
        leaves_ = n;
    }
    for (int b = 0; b < LABEL_BUCKETS; ++b) {
        while (labels_[b]) {
            Label *n = labels_[b]->next;
            free(labels_[b]);
            labels_[b] = n;
        }
        while (refs_[b]) {
            LabelRef *n = refs_[b]->next;
            free(refs_[b]);
            refs_[b] = n;
        }
    }
}

Symbol *Sema::global(const char *name, SymKind kind) const
{
    return globals_->find(name, kind);
}

TypeBase Sema::defType(char letter) const
{
    if (letter >= 'a' && letter <= 'z')
        letter = (char)(letter - 'a' + 'A');
    if (letter < 'A' || letter > 'Z')
        return TB_SINGLE;
    return (TypeBase)defTypes_[letter - 'A'];
}

Symbol *Sema::record(unsigned number) const
{
    return (number >= 1 && number <= nrecords_) ? records_[number] : 0;
}

void Sema::error(int line, int col, DiagCode code)
{
    if (err_)
        return;
    err_ = true;
    diag_.report(line, col, code);
}

/*
 * An error on expression e. BC 7.1 reports a type error at the token after
 * the expression (X% = "a" + "b" at the end of the line), and a wrong
 * number of subscripts or arguments at the ')' (after the last one); the
 * other errors at the start of the expression.
 */
void Sema::error(const Expr *e, DiagCode code)
{
    if (!e) {
        error(0, 0, code);
        return;
    }
    int line = e->line, col = e->col;
    switch (code) {
    case D_TYPE_MISMATCH:
    case D_STRING_EXPR_REQUIRED:
    case D_TYPED_VAR:
        if (e->ecol) {
            line = e->eline;
            col = e->ecol;
        }
        break;
    case D_WRONG_DIMS:
    case D_ARG_COUNT: {
        if (e->kind == E_DECL && e->ecol) {
            /* DIM / REDIM a(...): after the ')' */
            line = e->eline;
            col = e->ecol;
            break;
        }
        const Expr *last = e->args;
        while (last && last->next)
            last = last->next;
        if (last && last->ecol) {
            line = last->eline;
            col = last->ecol;
        }
        break;
    }
    default:
        break;
    }
    error(line, col, code);
}

void Sema::warning(const Expr *e, DiagCode code)
{
    if (!err_)
        diag_.report(e->line, e->col, code);
}

/* ---------------------------------------------------------------- */
/* Symbols                                                            */
/* ---------------------------------------------------------------- */

Symbol *Sema::findIn(const SymTable &t, const char *name, SymKind kind,
                     bool asOnly, int type, bool sharedOnly) const
{
    for (Symbol *s = t.find(name, kind); s; s = SymTable::findNext(s)) {
        if (sharedOnly && !(s->flags & SYF_SHARED))
            continue;
        if (asOnly ? (s->flags & SYF_AS) != 0 : s->type.base == type)
            return s;
    }
    return 0;
}

/*
 * Visible symbol: locals first (procedure, or DEF FN parameters), then
 * module names; inside a SUB or FUNCTION only the SHARED ones.
 */
Symbol *Sema::lookup(const char *name, SymKind kind, bool asOnly,
                     int type) const
{
    Symbol *s = 0;
    if (proc_ || fn_)
        s = findIn(*locals_, name, kind, asOnly, type, false);
    if (!s)
        s = findIn(*globals_, name, kind, asOnly, type, proc_ != 0);
    if (s && (s->flags & SYF_ALIAS))
        s = s->target;
    return s;
}

/*
 * The variable (or array) that name[suffix] means here. A name declared
 * with AS has a single type: another suffix is a Duplicate definition.
 * Without suffix, the DEFxxx type of the first letter applies.
 */
Symbol *Sema::variable(const char *name, char suffix, SymKind kind,
                       const Expr *at, bool create)
{
    TypeBase st = suffixType(suffix);
    if (kind == SK_ARRAY && inMethod() && !isLocal(name)) {
        /* an array field of the class */
        Symbol *f = ownField(name);
        if (f && f->kind == SK_ARRAY) {
            if (st != TB_NONE && !suffixMatches(f->type.base, st)) {
                error(at, D_DUP_DEF);
                return 0;
            }
            return f;
        }
    }
    Symbol *as = lookup(name, kind, true, 0);
    if (as) {
        if (st != TB_NONE && !suffixMatches(as->type.base, st)) {
            error(at, D_DUP_DEF);
            return 0;
        }
        return as;
    }
    TypeBase t = st != TB_NONE ? st : defType(name[0]);
    Symbol *s = lookup(name, kind, false, t);
    if (s || !create)
        return s;
    s = scope().add(name, kind);
    if (!s) {
        error(at, D_OUT_OF_MEMORY);
        return 0;
    }
    s->type = makeType(t);
    if (proc_)
        s->flags |= SYF_LOCAL;
    return s;
}

Symbol *Sema::findConst(const char *name) const
{
    Symbol *s = 0;
    if (proc_)
        s = locals_->find(name, SK_CONST);
    return s ? s : globals_->find(name, SK_CONST);
}

/* An array of that name, whatever its type */
bool Sema::findAnyArray(SymTable &tab, const char *name) const
{
    for (Symbol *s = tab.find(name, SK_ARRAY); s; s = tab.findNext(s))
        if (!(s->flags & SYF_AS))
            return true;
    return false;
}

Symbol *Sema::findProc(const char *name) const
{
    Symbol *s = globals_->find(name, SK_FUNCTION);
    if (!s)
        s = globals_->find(name, SK_SUB);
    return s;
}

/*
 * Type of a declaration: AS type, else the suffix, else DEFxxx. A name
 * with both a suffix and AS is a Syntax error (DIM A% AS INTEGER).
 */
bool Sema::declType(Expr *d, TypeRef &t, bool &as, bool param)
{
    as = (d->flags & DF_HAS_AS) != 0;
    if (!as) {
        TypeBase st = suffixType(d->suffix);
        t = makeType(st != TB_NONE ? st : defType(d->name[0]));
        return true;
    }
    if (d->suffix) {
        error(d, D_SYNTAX);
        return false;
    }
    if ((d->flags & DF_NEW) && (d->args || !allowNew_)) {
        error(d, D_SYNTAX);         /* AS NEW: only DIM of a variable */
        return false;
    }
    switch (d->typeKw) {
    case KW_INTEGER: t = makeType(TB_INTEGER); return true;
    case KW_LONG:    t = makeType(TB_LONG); return true;
    case KW_SINGLE:  t = makeType(TB_SINGLE); return true;
    case KW_DOUBLE:  t = makeType(TB_DOUBLE); return true;
    case KW_ANY:     t = makeType(TB_ANY); return true;
    case KW_STRING:
        if (!d->b) {
            t = makeType(TB_STRING);
            return true;
        } else if (param && !(d->flags & DF_ARRAY)) {
            /* only arrays: A() AS STRING * n */
            error(d->b, D_FIXED_ILLEGAL);
            return false;
        } else {
            Value v;
            long long n = 0;
            if (!constant(d->b, v) || !isNumeric(v.type) || !toLong(v, n) ||
                n < 1 || n > 32767L) {
                error(d->b, D_INT_RANGE);
                return false;
            }
            t = makeType(TB_FIXSTR, (unsigned)n);
            return true;
        }
    default:
        break;
    }
    if (d->typeName) {
        if (equalNames(d->typeName, "CURRENCY")) {
            t = makeType(TB_CURRENCY);
            return true;
        }
        Symbol *r = globals_->find(d->typeName, SK_RECORD);
        if (r) {
            t = makeType(TB_RECORD, r->number);
            return true;
        }
        r = nclasses_ ? globals_->find(d->typeName, SK_CLASS) : 0;
        if (r) {
            t = makeType(TB_OBJECT, r->number);
            return true;
        }
        /* in DECLARE CLASS: a class that is declared later, since classes
           may refer to each other */
        if (class_ && classScan_ && !(class_->flags & SYF_DEFINED)) {
            char name[NAME_SIZE];
            upperName(name, sizeof name, d->typeName,
                      (int)strlen(d->typeName));
            r = newClass(name);
            if (r) {
                t = r->type;
                return true;
            }
        }
    }
    error(d, D_TYPE_NOT_DEF);
    return false;
}

unsigned Sema::typeSize(TypeRef t) const
{
    switch (t.base) {
    case TB_INTEGER:  return 2;
    case TB_LONG:     return 4;
    case TB_SINGLE:   return 4;
    case TB_DOUBLE:   return 8;
    case TB_CURRENCY: return 8;
    case TB_STRING:   return 4;     /* descriptor */
    case TB_FIXSTR:   return t.arg;
    case TB_OBJECT:   return 2;     /* near address, 0: NOTHING */
    case TB_RECORD:   return record(t.arg) ? record(t.arg)->size : 0;
    default:          return 0;
    }
}

/* Parameter list of a declaration (malloc'd, 0 if empty). */
Param *Sema::params(Expr *list, unsigned &count, bool &ok)
{
    count = (unsigned)countList(list);
    ok = true;
    if (!count)
        return 0;
    Param *p = (Param *)malloc(count * sizeof(Param));
    if (!p) {
        error(list, D_OUT_OF_MEMORY);
        ok = false;
        return 0;
    }
    unsigned i = 0;
    for (Expr *d = list; d; d = d->next, ++i) {
        bool as;
        p[i].flags = d->flags;
        p[i].dims = (unsigned char)d->ival;
        if (!declType(d, p[i].type, as, true))
            ok = false;
    }
    return p;
}

bool Sema::sameParams(Symbol *proc, const Param *p, unsigned count,
                      int line, int col)
{
    if (proc->count != count) {
        error(line, col, D_ARG_COUNT);
        return false;
    }
    for (unsigned i = 0; i < count; ++i) {
        const Param &a = proc->params[i];
        bool any = a.type.base == TB_ANY || p[i].type.base == TB_ANY;
        if ((!any && !sameType(a.type, p[i].type)) ||
            (a.flags & DF_ARRAY) != (p[i].flags & DF_ARRAY)) {
            error(line, col, D_PARAM_TYPE);
            return false;
        }
    }
    return true;
}

/* (types.h) */
double toSingle(double d)
{
    volatile float f = (float)d;
    return (double)f;
}

/* ---------------------------------------------------------------- */
/* Constants                                                          */
/* ---------------------------------------------------------------- */

/* Value of a number literal; reports overflows. */
bool Sema::literal(Expr *e, Value &v)
{
    v.s = 0;
    v.slen = 0;
    v.d = 0;
    v.i = 0;
    if (e->kind == E_INT) {
        v.type = e->ntype == NT_INTEGER ? TB_INTEGER : TB_LONG;
        v.i = e->ival;
        return true;
    }
    char buf[64];
    int n = 0;
    for (const char *p = e->name; *p && n < (int)sizeof buf - 1; ++p)
        buf[n++] = (*p == 'D' || *p == 'd') ? 'E' : *p;
    buf[n] = '\0';

    if (e->ntype == NT_CURRENCY) {
        /* Exact decimal: integer part and 4 decimals, rounded. */
        long long ip = 0;
        int frac = 0, digits = 0;
        bool big = false, roundUp = false;
        const char *p = buf;
        for (; *p >= '0' && *p <= '9'; ++p) {
            ip = ip * 10 + (*p - '0');
            if (ip > 922337203685477LL)
                big = true;
        }
        if (*p == '.') {
            for (++p; *p >= '0' && *p <= '9'; ++p) {
                if (digits < 4) {
                    frac = frac * 10 + (*p - '0');
                    ++digits;
                } else if (digits == 4) {
                    roundUp = *p >= '5';
                    ++digits;
                }
            }
        }
        if (*p == 'E' || *p == 'e') {
            /* Rare: go through a double. */
            double d = strtod(buf, 0);
            if (d > 922337203685477.0) {
                error(e, D_OVERFLOW_NUM);
                return false;
            }
            v.type = TB_CURRENCY;
            v.i = (long long)roundEven(d * 10000.0);
            return true;
        }
        while (digits < 4) {
            frac *= 10;
            ++digits;
        }
        if (big) {
            error(e, D_OVERFLOW_NUM);
            return false;
        }
        v.type = TB_CURRENCY;
        v.i = ip * 10000 + frac + (roundUp ? 1 : 0);
        return true;
    }

    double d = strtod(buf, 0);
    if (e->ntype == NT_SINGLE) {
        if (d > FLT_MAX || d < -FLT_MAX) {
            error(e, D_MATH_OVERFLOW);
            return false;
        }
        v.type = TB_SINGLE;
        v.d = toSingle(d);
        return true;
    }
    if (d > DBL_MAX || d < -DBL_MAX) {
        error(e, D_OVERFLOW_NUM);
        return false;
    }
    v.type = TB_DOUBLE;
    v.d = d;
    return true;
}

/* Converts a number to type t; false on overflow. */
static bool convert(Value &v, TypeBase t)
{
    if (v.type == t)
        return true;
    if (t == TB_INTEGER || t == TB_LONG) {
        long long i;
        if (!toLong(v, i))
            return false;
        if (t == TB_INTEGER && (i < -32768L || i > 32767L))
            return false;
        v.i = i;
    } else if (t == TB_CURRENCY) {
        double d = toDouble(v);
        if (d > 922337203685477.0 || d < -922337203685477.0)
            return false;
        v.i = isIntegral(v.type) ? v.i * 10000
                                 : (long long)roundEven(d * 10000.0);
    } else if (t == TB_SINGLE) {
        double d = toDouble(v);
        if (d > FLT_MAX || d < -FLT_MAX)
            return false;
        v.d = toSingle(d);
    } else {
        v.d = toDouble(v);
    }
    v.type = t;
    return true;
}

bool Sema::constant(Expr *e, Value &v)
{
    return fold(e, v);
}

/*
 * Constant folding with the types and the 16/32-bit wrap-around of BC
 * (PRINT 32767 + 1 prints -32768). Strings: literals only (BC refuses
 * CONST S$ = "a" + "b").
 */
bool Sema::fold(Expr *e, Value &v)
{
    if (!e)
        return false;
    switch (e->kind) {
    case E_INT:
    case E_FLOAT:
        return literal(e, v);
    case E_STRING:
        v.type = TB_STRING;
        v.s = e->name;
        v.slen = (int)e->ival;
        v.i = 0;
        v.d = 0;
        return true;
    case E_PAREN:
        return fold(e->a, v);
    case E_VAR: {
        char name[NAME_SIZE];
        upperName(name, sizeof name, e->name, (int)strlen(e->name));
        Symbol *c = findConst(name);
        if (!c || !c->value)
            return false;
        v = *c->value;
        return true;
    }
    case E_UNARY: {
        if (!fold(e->a, v) || !isNumeric(v.type))
            return false;
        if (e->kw == KW_NOT) {
            long long i;
            if (!toLong(v, i)) {
                error(e, D_MATH_OVERFLOW);
                return false;
            }
            TypeBase t = v.type == TB_INTEGER ? TB_INTEGER : TB_LONG;
            v.type = t;
            v.i = wrap(~i, t);
            return true;
        }
        if (e->op == T_MINUS) {
            if (isIntegral(v.type))
                v.i = wrap(-v.i, v.type);
            else if (v.type == TB_CURRENCY)
                v.i = -v.i;
            else
                v.d = -v.d;
        }
        return true;
    }
    case E_BINARY:
        break;
    default:
        return false;
    }

    Value b;
    if (!fold(e->a, v) || !fold(e->b, b))
        return false;
    bool sa = v.type == TB_STRING, sb = b.type == TB_STRING;
    if (sa || sb) {
        if (sa != sb)
            return false;
        int op = e->op;
        if (op < T_EQ || op > T_GE)
            return false;
        int n = v.slen < b.slen ? v.slen : b.slen;
        int c = memcmp(v.s, b.s, (unsigned)n);
        if (c == 0)
            c = v.slen - b.slen;
        bool r = (op == T_EQ && c == 0) || (op == T_NE && c != 0) ||
                 (op == T_LT && c < 0) || (op == T_LE && c <= 0) ||
                 (op == T_GT && c > 0) || (op == T_GE && c >= 0);
        v.type = TB_INTEGER;
        v.i = r ? -1 : 0;
        v.s = 0;
        v.slen = 0;
        return true;
    }

    if (e->kw != KW_NONE) {
        /* MOD AND OR XOR EQV IMP */
        long long x, y;
        TypeBase t = integralType(v.type, b.type);
        if (!toLong(v, x) || !toLong(b, y)) {
            error(e, D_MATH_OVERFLOW);
            return false;
        }
        long long r;
        switch (e->kw) {
        case KW_MOD:
            if (y == 0) {
                error(e->b, D_DIV_ZERO);
                return false;
            }
            r = x % y;
            break;
        case KW_AND: r = x & y; break;
        case KW_OR:  r = x | y; break;
        case KW_XOR: r = x ^ y; break;
        case KW_EQV: r = ~(x ^ y); break;
        case KW_IMP: r = ~x | y; break;
        default:     return false;
        }
        v.type = t;
        v.i = wrap(r, t);
        return true;
    }

    int op = e->op;
    if (op >= T_EQ && op <= T_GE) {
        if (addType(v.type, b.type) == TB_CURRENCY) {
            /* compared as CURRENCY: 1@ / 3 = 1! / 3 is true */
            convert(v, TB_CURRENCY);
            convert(b, TB_CURRENCY);
            v.d = (double)v.i;
            b.d = (double)b.i;
            v.type = b.type = TB_DOUBLE;
        }
        double x = toDouble(v), y = toDouble(b);
        bool r = (op == T_EQ && x == y) || (op == T_NE && x != y) ||
                 (op == T_LT && x < y) || (op == T_LE && x <= y) ||
                 (op == T_GT && x > y) || (op == T_GE && x >= y);
        v.type = TB_INTEGER;
        v.i = r ? -1 : 0;
        return true;
    }
    if (op == T_BACKSLASH) {
        long long x, y;
        TypeBase t = integralType(v.type, b.type);
        if (!toLong(v, x) || !toLong(b, y)) {
            error(e, D_MATH_OVERFLOW);
            return false;
        }
        if (y == 0) {
            error(e->b, D_DIV_ZERO);
            return false;
        }
        v.type = t;
        v.i = wrap(x / y, t);
        return true;
    }

    TypeBase t;
    if (op == T_SLASH || op == T_CARET)
        t = floatType(v.type, b.type);
    else if (op == T_STAR)
        t = arithType(v.type, b.type);
    else
        t = addType(v.type, b.type);

    if (isIntegral(t)) {
        long long r = op == T_PLUS ? v.i + b.i
                    : op == T_MINUS ? v.i - b.i : v.i * b.i;
        v.type = t;
        v.i = wrap(r, t);
        return true;
    }
    if (t == TB_CURRENCY) {
        Value x = v, y = b;
        convert(x, TB_CURRENCY);
        convert(y, TB_CURRENCY);
        long long r = op == T_PLUS ? x.i + y.i
                    : op == T_MINUS ? x.i - y.i : x.i * y.i / 10000;
        v.type = TB_CURRENCY;
        v.i = r;
        return true;
    }
    double x = toDouble(v), y = toDouble(b), r;
    switch (op) {
    case T_PLUS:  r = x + y; break;
    case T_MINUS: r = x - y; break;
    case T_STAR:  r = x * y; break;
    case T_SLASH:
        if (y == 0) {
            error(e->b, D_DIV_ZERO);
            return false;
        }
        r = x / y;
        break;
    default:
        /* Out of the domain of ^ (a negative number to a non-integral
           power, 0 to a negative one): left to the run time, where BC
           reports "Illegal function call" / "Division by zero". */
        if ((x < 0 && y != floor(y)) || (x == 0 && y < 0))
            return false;
        r = pow(x, y);
        break;
    }
    double lim = t == TB_SINGLE ? FLT_MAX : DBL_MAX;
    if (r > lim || r < -lim) {
        error(e, D_MATH_OVERFLOW);
        return false;
    }
    v.type = t;
    v.d = t == TB_SINGLE ? toSingle(r) : r;
    return true;
}

/* ---------------------------------------------------------------- */
/* Expressions                                                        */
/* ---------------------------------------------------------------- */

/* Any operand, records included (assignments, arguments, LEN). */
TypeRef Sema::operand(Expr *e)
{
    TypeRef t = noType();
    if (!e)
        return t;
    switch (e->kind) {
    case E_NONE:
        break;
    case E_INT:
    case E_FLOAT: {
        Value v;
        if (literal(e, v))
            t = makeType(v.type);
        break;
    }
    case E_STRING:
        t = makeType(TB_STRING);
        break;
    case E_VAR:
        t = variableRef(e, false);
        break;
    case E_INDEX:
        t = variableRef(e, true);
        break;
    case E_FIELD:
        t = fieldRef(e);
        break;
    case E_BUILTIN:
        t = builtin(e);
        break;
    case E_PAREN:
        t = operand(e->a);
        if (t.base != TB_OBJECT)
            t = value(e->a);
        e->sym = 0;
        break;
    case E_UNARY:
        t = unary(e);
        break;
    case E_BINARY:
        t = binaryOp(e);
        break;
    case E_NEW:
        t = newObject(e);
        break;
    case E_TYPEOF: {
        char name[NAME_SIZE];
        upperName(name, sizeof name, e->typeName, (int)strlen(e->typeName));
        t = operand(e->a);
        if (!err_ && t.base != TB_OBJECT)
            error(e->a, D_OBJECT_REQUIRED);
        else if (!knownClass(name))
            error(e, D_TYPE_NOT_DEF);
        t = makeType(err_ ? TB_NONE : TB_INTEGER);
        break;
    }
    case E_ME:
    case E_NOTHING:
    case E_CAST:
    case E_OBJFLD:
    case E_METHOD:
        return e->type;             /* done */
    default:
        break;
    }
    e->type = t;
    return t;
}

/* A number or a string: records are refused. */
TypeRef Sema::value(Expr *e)
{
    TypeRef t = operand(e);
    if (t.base == TB_RECORD || t.base == TB_OBJECT) {
        error(e, D_TYPED_VAR);
        return noType();
    }
    return t;
}

TypeRef Sema::numeric(Expr *e)
{
    TypeRef t = value(e);
    if (!err_ && !isNumeric(t.base)) {
        error(e, D_TYPE_MISMATCH);
        return noType();
    }
    return t;
}

TypeRef Sema::stringValue(Expr *e)
{
    TypeRef t = value(e);
    if (!err_ && !isStringType(t.base)) {
        error(e, D_TYPE_MISMATCH);
        return noType();
    }
    return t;
}

void Sema::condition(Expr *e)
{
    numeric(e);
}

void Sema::subscripts(Expr *args)
{
    for (Expr *a = args; a && !err_; a = a->next)
        numeric(a);
}

/* name or name(args): variable, constant, function or array element. */
TypeRef Sema::variableRef(Expr *e, bool index)
{
    char name[NAME_SIZE];
    upperName(name, sizeof name, e->name, (int)strlen(e->name));

    if (e->flags & EF_RESULT) {
        e->sym = proc_;                     /* F in F.X, see objectRef() */
        return proc_->type;
    }
    if (isFnName(name))
        return fnCall(e, name);
    if (nclasses_) {
        TypeRef t = noType();
        if (objectRef(e, name, index, t))
            return t;
        if (err_)
            return noType();
    }

    /* The lexer keeps dots in names: V.A.X may be a record element. */
    char *dot = strchr(name, '.');
    if (dot) {
        *dot = '\0';
        Symbol *r = variable(name, 0, SK_VAR, e, false);
        if (r && r->type.base == TB_RECORD)
            return elementPath(e, r, dot + 1, index);
        Symbol *f = r ? 0 : isResult(name) ? proc_
                          : globals_->find(name, SK_FUNCTION);
        if (f && f->type.base == TB_RECORD) {
            /* F.X: the result inside F, else a call of F */
            if (f == proc_)
                e->flags |= EF_RESULT;
            else
                callArgs(f, 0, e->line, e->col);
            return err_ ? noType() : elementPath(e, f, dot + 1, index);
        }
        *dot = '.';
    }

    Symbol *c = findConst(name);
    if (c) {
        if (index) {
            error(e, D_SYNTAX);
            return noType();
        }
        e->sym = c;
        return c->type;
    }

    Symbol *p = findProc(name);
    if (p) {
        if (p->kind == SK_SUB) {
            error(e, D_SYNTAX);
            return noType();
        }
        TypeBase st = suffixType(e->suffix);
        if (st != TB_NONE && st != p->type.base) {
            error(e, D_DUP_DEF);
            return noType();
        }
        if (index && !e->args &&
            (p->count || !(p->flags & SYF_PARAMS))) {
            /* F(): a call in VB only (BC: Syntax error), without
               parameters */
            error(e, D_SYNTAX);
            return noType();
        }
        e->sym = p;
        callArgs(p, e->args, e->line, e->col);
        return p->type;
    }

    if (index)
        return arrayElement(e, name);

    Symbol *s = variable(name, e->suffix, SK_VAR, e, true);
    if (!s)
        return noType();
    e->sym = s;
    return s->type;
}

/* A(i, j): an array used without DIM gets the dimensions it is used with
   (bounds 0 TO 10), with the warning "Array not dimensioned". */
TypeRef Sema::arrayElement(Expr *e, const char *name)
{
    if (!e->args) {
        /* A(): a whole array, only as an argument */
        error(e, D_SYNTAX);
        return noType();
    }
    int n = countList(e->args);
    if (n > MAX_DIMS) {
        error(e, D_TOO_MANY_DIMS);
        return noType();
    }
    Symbol *s = variable(name, e->suffix, SK_ARRAY, e, false);
    if (!s) {
        if (err_)
            return noType();
        s = variable(name, e->suffix, SK_ARRAY, e, true);
        if (!s)
            return noType();
        s->dims = (unsigned char)n;
        s->flags |= SYF_IMPLICIT;
        warning(e, D_ARRAY_NOT_DIM);
    } else if (!s->dims) {
        s->dims = (unsigned char)n;      /* COMMON A(), SHARED A() */
    } else if (s->dims != n) {
        error(e, D_WRONG_DIMS);
        return noType();
    }
    e->sym = s;
    subscripts(e->args);
    return s->type;
}

/* Name of a pure chain A.B.C (no subscripts, no suffix but the last). */
static bool dottedName(const Expr *e, char *out, int size)
{
    if (e->kind == E_VAR) {
        if (e->suffix)
            return false;
        upperName(out, size, e->name, (int)strlen(e->name));
        return true;
    }
    if (e->kind != E_FIELD || e->args || e->suffix)
        return false;
    if (!dottedName(e->a, out, size))
        return false;
    int n = (int)strlen(out);
    int m = (int)strlen(e->name);
    if (n + 1 + m >= size)
        return false;
    out[n] = '.';
    upperName(out + n + 1, size - n - 1, e->name, m);
    return true;
}

/* The innermost name of a field chain. */
static const Expr *rootOf(const Expr *e)
{
    while (e->kind == E_FIELD)
        e = e->a;
    return e;
}

/*
 * a.name: an element of a record, or, when a is not a record variable, a
 * plain name with dots (V.X = 5 is valid BASIC).
 */
TypeRef Sema::fieldRef(Expr *e)
{
    int how = how_;
    how_ = REF_VALUE;
    const Expr *root = rootOf(e);
    char name[NAME_SIZE];
    if (root->kind == E_VAR)
        upperName(name, sizeof name, root->name, (int)strlen(root->name));
    if (root->kind == E_VAR && !root->suffix && !(root->flags & EF_RESULT) &&
        !(nclasses_ && objectRoot(name))) {
        Symbol *r = isFnName(name) ? 0
                                   : variable(name, 0, SK_VAR, root, false);
        if (err_)
            return noType();
        if ((!r || r->type.base != TB_RECORD) &&
            dottedName(e->a, name, sizeof name)) {
            int n = (int)strlen(name);
            int m = (int)strlen(e->name);
            if (n + 1 + m >= (int)sizeof name) {
                error(e, D_SYNTAX);
                return noType();
            }
            name[n] = '.';
            upperName(name + n + 1, (int)sizeof name - n - 1, e->name, m);
            return dottedRef(e, name);
        }
    }

    TypeRef base = operand(e->a);
    if (err_)
        return noType();
    if (base.base == TB_OBJECT) {
        const char *dot = strchr(e->name, '.');
        if (dot) {
            /* a(1).b.c: (a(1).b).c */
            Expr *in = node(E_FIELD, e);
            if (!in)
                return noType();
            in->a = e->a;
            in->name = nodes_->copy(e->name, (int)(dot - e->name));
            e->a = in;
            e->name = dot + 1;
            how_ = how;
            return fieldRef(e);
        }
        upperName(name, sizeof name, e->name, (int)strlen(e->name));
        Symbol *cls = classOf(base);
        if (!cls) {
            error(e, D_OBJECT_REQUIRED);
            return noType();
        }
        return memberRef(e, e->a, cls, name, how);
    }
    if (base.base != TB_RECORD) {
        error(e, lhsField_ ? D_EQUAL_MISSING : D_SYNTAX);
        return noType();
    }
    char path[NAME_SIZE];
    upperName(path, sizeof path, e->name, (int)strlen(e->name));
    unsigned offset = 0;
    TypeRef t = walkPath(e, base, path, offset);
    if (err_)
        return noType();
    if (e->args) {
        error(e, D_SYNTAX);
        return noType();
    }
    e->ival = (long)offset;
    e->flags |= EF_ELEMENT;
    e->sym = e->a->sym;
    return t;
}

/* V.A.X where V is a record variable: path = "A.X". */
TypeRef Sema::elementPath(Expr *e, Symbol *var, char *path, bool index)
{
    unsigned offset = 0;
    TypeRef t = walkPath(e, var->type, path, offset);
    if (err_)
        return noType();
    if (index) {
        error(e, D_SYNTAX);
        return noType();
    }
    e->sym = var;
    e->ival = (long)offset;
    e->flags |= EF_ELEMENT;
    return t;
}

/* Follows A.X (path) from a record type; checks the suffix of e. */
TypeRef Sema::walkPath(Expr *e, TypeRef t, char *path, unsigned &offset)
{
    char *seg = path;
    while (seg) {
        char *next = strchr(seg, '.');
        if (next)
            *next++ = '\0';
        Symbol *el = t.base == TB_RECORD ? findElement(record(t.arg), seg) : 0;
        if (!el) {
            error(e, D_ELEM_NOT_DEF);
            return noType();
        }
        offset += el->number;
        t = el->type;
        seg = next;
    }
    TypeBase st = suffixType(e->suffix);
    if (st != TB_NONE && !suffixMatches(t.base, st)) {
        error(e, D_SYNTAX);
        return noType();
    }
    return t;
}

Symbol *Sema::findElement(Symbol *rec, const char *name) const
{
    for (Symbol *el = rec ? rec->elems : 0; el; el = el->next)
        if (equalNames(el->name, name))
            return el;
    return 0;
}

/* A.B as one variable name (a scalar, or an array with subscripts). */
TypeRef Sema::dottedRef(Expr *e, const char *name)
{
    if (e->args)
        return arrayElement(e, name);
    Symbol *s = variable(name, e->suffix, SK_VAR, e, true);
    if (!s)
        return noType();
    e->sym = s;
    return s->type;
}

/* FNname[(args)]: must be defined before (DEF FN), unlike FUNCTION. */
TypeRef Sema::fnCall(Expr *e, const char *name)
{
    Symbol *f = globals_->find(name, SK_DEFFN);
    if (!f) {
        error(e, D_FN_NOT_DEF);
        return noType();
    }
    e->sym = f;
    callArgs(f, e->args, e->line, e->col);
    return f->type;
}

TypeRef Sema::unary(Expr *e)
{
    TypeRef t = value(e->a);
    if (err_)
        return noType();
    if (!isNumeric(t.base)) {
        error(e, D_TYPE_MISMATCH);
        return noType();
    }
    if (e->kw == KW_NOT)
        return makeType(t.base == TB_INTEGER ? TB_INTEGER : TB_LONG);
    return t;
}

TypeRef Sema::binaryOp(Expr *e)
{
    if (e->kw == KW_IS) {
        TypeRef x = operand(e->a);
        TypeRef y = err_ ? noType() : operand(e->b);
        if (!err_ && (x.base != TB_OBJECT || y.base != TB_OBJECT ||
                      (x.arg && y.arg && !derives(classOf(x), classOf(y)) &&
                       !derives(classOf(y), classOf(x)))))
            error(e, D_OBJECT_REQUIRED);
        return makeType(err_ ? TB_NONE : TB_INTEGER);
    }
    TypeRef a = value(e->a);
    TypeRef b = value(e->b);
    if (err_)
        return noType();
    bool sa = isStringType(a.base), sb = isStringType(b.base);
    int op = e->op;
    bool rel = e->kw == KW_NONE && op >= T_EQ && op <= T_GE;

    if (sa || sb) {
        if (sa && sb && (rel || (e->kw == KW_NONE && op == T_PLUS)))
            return makeType(rel ? TB_INTEGER : TB_STRING);
        error(e, D_TYPE_MISMATCH);
        return noType();
    }
    if (!isNumeric(a.base) || !isNumeric(b.base)) {
        error(e, D_TYPE_MISMATCH);
        return noType();
    }
    if (rel)
        return makeType(TB_INTEGER);
    if (e->kw != KW_NONE || op == T_BACKSLASH)
        return makeType(integralType(a.base, b.base));
    if (op == T_SLASH || op == T_CARET)
        return makeType(floatType(a.base, b.base));
    if (op == T_STAR)
        return makeType(arithType(a.base, b.base));
    return makeType(addType(a.base, b.base));
}

TypeRef Sema::builtin(Expr *e)
{
    const BuiltinInfo *b = findBuiltin(e->kw);
    if (!b) {
        /* Not a function (should not happen): analyze the arguments. */
        for (Expr *a = e->args; a && !err_; a = a->next)
            operand(a);
        return noType();
    }
    int n = countList(e->args);
    if (n < b->minArgs || n > b->maxArgs) {
        error(e, D_ARG_COUNT);
        return noType();
    }
    const char *spec = b->args;
    if (spec[0] == '?')
        spec = n == 3 ? "nss" : "ss";

    TypeRef first = noType();
    int i = 0;
    for (Expr *a = e->args; a && !err_; a = a->next, ++i) {
        TypeRef t = noType();
        switch (spec[i]) {
        case 'n':
            t = numeric(a);
            break;
        case 's':
            t = stringValue(a);
            break;
        case 'a':
            t = value(a);
            break;
        case 'A': {
            Symbol *s = 0;
            if (a->kind == E_VAR) {
                char name[NAME_SIZE];
                upperName(name, sizeof name, a->name, (int)strlen(a->name));
                s = variable(name, a->suffix, SK_ARRAY, a, false);
            }
            if (!s) {
                error(a, D_ARRAY_NOT_DEF);
                return noType();
            }
            a->sym = s;
            a->type = s->type;
            t = s->type;
            break;
        }
        default:
            t = operand(a);
            if (!err_ && t.base == TB_OBJECT)
                error(a, D_TYPED_VAR);
            break;
        }
        if (i == 0)
            first = t;
    }
    if (err_)
        return noType();
    if (e->kw == KW_POINT && n == 2)
        return makeType(TB_INTEGER);        /* the color; POINT(n) is SINGLE */
    switch (b->result) {
    case 'I': return makeType(TB_INTEGER);
    case 'L': return makeType(TB_LONG);
    case 'S': return makeType(TB_SINGLE);
    case 'D': return makeType(TB_DOUBLE);
    case 'C': return makeType(TB_CURRENCY);
    case '$': return makeType(TB_STRING);
    case 'x': return first;
    case 'f':
        return makeType(floatType(first.base, TB_INTEGER));
    default:  return noType();
    }
}

/*
 * Arguments of a SUB, FUNCTION or DEF FN call. A variable passed by
 * reference must have the type of the parameter ("Parameter type
 * mismatch"); an expression is converted (CALL S(X! + 1) to an INTEGER
 * parameter is fine). A() passes a whole array.
 */
/* calls: CALLS, whose arguments must be SEG parameters (BC 7.1:
   Parameter type mismatch) */
void Sema::callArgs(Symbol *proc, Expr *args, int line, int col, bool calls)
{
    bool known = (proc->flags & SYF_PARAMS) != 0;
    int n = countList(args);
    if (known && n != (int)proc->count) {
        error(line, col, D_ARG_COUNT);
        return;
    }
    int i = 0;
    for (Expr *a = args; a && !err_; a = a->next, ++i) {
        const Param *p = known ? &proc->params[i] : 0;
        if (a->kind == E_INDEX && !a->args && !isFunction(a)) {
            /* A(): the whole array */
            char name[NAME_SIZE];
            upperName(name, sizeof name, a->name, (int)strlen(a->name));
            Symbol *s = variable(name, a->suffix, SK_ARRAY, a, false);
            if (err_)
                return;
            if (!s) {
                error(a, D_ARRAY_NOT_DEF);
                return;
            }
            a->sym = s;
            a->type = s->type;
            if (p && (!(p->flags & DF_ARRAY) ||
                      (p->type.base != TB_ANY && !sameType(p->type, s->type)))) {
                error(a, D_PARAM_TYPE);
                return;
            }
            continue;
        }
        TypeRef t = operand(a);
        if (err_ || !p)
            continue;
        if ((p->flags & DF_ARRAY) || (calls && !(p->flags & DF_SEG))) {
            error(a, D_PARAM_TYPE);
            return;
        }
        if (p->type.base == TB_ANY)
            continue;
        if (!(p->flags & DF_BYVAL) && isVariable(a) &&
            proc->kind != SK_DEFFN) {
            /* a variable of another class is passed by value */
            bool same = sameType(p->type, t) ||
                        (p->type.base == TB_OBJECT && fits(p->type, a, t)) ||
                        (p->type.base == TB_STRING && t.base == TB_FIXSTR);
            if (!same) {
                error(a, D_PARAM_TYPE);
                return;
            }
            continue;
        }
        if (!fits(p->type, a, t)) {
            error(a, D_TYPE_MISMATCH);
            return;
        }
    }
}

/* The name of a FUNCTION */
bool Sema::isFunction(const Expr *e) const
{
    char name[NAME_SIZE];
    upperName(name, sizeof name, e->name, (int)strlen(e->name));
    return globals_->find(name, SK_FUNCTION) != 0;
}

/*
 * A variable that receives a value (left of =, INPUT, READ, FOR, SWAP).
 * simpleOnly: no records (INPUT V gives "Only simple variables allowed").
 */
TypeRef Sema::lvalue(Expr *e, bool simpleOnly)
{
    if (!e)
        return noType();
    TypeRef t = noType();
    if (e->kind == E_VAR) {
        char name[NAME_SIZE];
        upperName(name, sizeof name, e->name, (int)strlen(e->name));
        if (nclasses_ && !isResult(name)) {
            int how = how_;
            if (objectRef(e, name, false, t))
                return err_ ? noType() : lvalueDone(e, t, simpleOnly, how);
            if (err_)
                return noType();
        }
        how_ = REF_VALUE;
        if (findConst(name)) {
            error(e, D_STMT_UNRECOGNIZABLE);
            return noType();
        }
        Symbol *p = isResult(name) ? proc_
                    : isFnName(name) ? globals_->find(name, SK_DEFFN)
                                     : findProc(name);
        if (p) {
            /* FUNCTION F: F = value inside F sets the result */
            if (p != proc_ && p != fn_) {
                error(e, D_VAR_REQUIRED);
                return noType();
            }
            TypeBase st = suffixType(e->suffix);
            if (st != TB_NONE && st != p->type.base) {
                error(e, D_DUP_DEF);
                return noType();
            }
            e->sym = p;
            t = p->type;
            if (t.base == TB_RECORD || t.base == TB_OBJECT)
                e->flags |= EF_RESULT;
        } else if (isFnName(name)) {
            error(e, D_VAR_REQUIRED);
            return noType();
        } else {
            t = operand(e);
        }
    } else if (e->kind == E_INDEX) {
        char name[NAME_SIZE];
        upperName(name, sizeof name, e->name, (int)strlen(e->name));
        if (nclasses_) {
            int how = how_;
            if (objectRef(e, name, true, t))
                return err_ ? noType() : lvalueDone(e, t, simpleOnly, how);
            if (err_)
                return noType();
        }
        how_ = REF_VALUE;
        if (findProc(name) || isFnName(name) || findConst(name)) {
            error(e, D_VAR_REQUIRED);
            return noType();
        }
        t = operand(e);
    } else if (e->kind == E_FIELD) {
        int how = how_;
        lhsField_ = true;
        t = operand(e);
        lhsField_ = false;
        how_ = how;
    } else {
        how_ = REF_VALUE;
        error(e, D_VAR_REQUIRED);
        return noType();
    }
    int how = how_;
    how_ = REF_VALUE;
    return err_ ? noType() : lvalueDone(e, t, simpleOnly, how);
}

/* The last checks of lvalue(): e, of type t, can receive a value */
TypeRef Sema::lvalueDone(Expr *e, TypeRef t, bool simpleOnly, int how)
{
    const Expr *root = e;
    while (root->kind == E_FIELD && (root->flags & EF_ELEMENT))
        root = root->a;
    if ((root->kind == E_METHOD && (how != REF_SET || root != e)) ||
        root->kind == E_ME || root->kind == E_NOTHING) {
        error(e, D_VAR_REQUIRED);
        return noType();
    }
    if (!err_ && t.base != TB_NONE && e->sym &&
        e->sym->kind == SK_FUNCTION && e->sym != proc_ &&
        !(e->flags & EF_RESULT)) {
        error(e, D_VAR_REQUIRED);           /* F(1).X = 2 */
        return noType();
    }
    if (!err_ && e->kind == E_FIELD && e->sym &&
        e->sym->kind == SK_FUNCTION) {
        error(e, D_VAR_REQUIRED);           /* the same, inside F */
        return noType();
    }
    if (!err_ && simpleOnly && (t.base == TB_RECORD ||
                                t.base == TB_OBJECT)) {
        error(e, D_ONLY_SIMPLE);
        return noType();
    }
    e->type = t;
    return t;
}

/* to = from: same kind of value; constant integers must fit an INTEGER. */
void Sema::checkAssign(TypeRef to, Expr *from, TypeRef ft)
{
    if (err_ || to.base == TB_NONE)
        return;
    if (!fits(to, from, ft)) {
        error(from, D_TYPE_MISMATCH);
        return;
    }
    if (to.base == TB_INTEGER) {
        Value v;
        if (fold(from, v) && isIntegral(v.type) &&
            (v.i < -32768L || v.i > 32767L))
            error(from, D_MATH_OVERFLOW);
    }
}

/* ---------------------------------------------------------------- */
/* Statements                                                         */
/* ---------------------------------------------------------------- */

void Sema::analyze(Stmt *line)
{
    statements(line);
}

void Sema::statements(Stmt *s)
{
    if (depth_ == 0 && nodes_)
        nodes_->reset();
    ++depth_;
    for (; s; s = s->next) {
        err_ = false;
        how_ = REF_VALUE;
        if (needBase_ && depth_ == 1)
            baseNew(s);
        statement(s);
        inBaseNew_ = false;
        if (depth_ == 1) {
            if (sink_)
                sink_->statement(s);
            if (endPending_) {
                endPending_ = false;
                endProc();
            }
        }
    }
    --depth_;
    err_ = false;
}

void Sema::statement(Stmt *s)
{
    if (record_ && s->kind != S_TYPE_ELEM && s->kind != S_END_TYPE)
        return;
    switch (s->kind) {
    case S_LABEL:
        if (nclasses_ && strchr(s->name, '.') && methodCall(s))
            break;                          /* obj.method: statement */
        defineLabel(s->name, s->line, s->col);
        break;
    case S_LET:
        assignment(s);
        break;
    case S_CALL:
        if (!nclasses_ || !methodCall(s))
            callStmt(s);
        break;
    case S_METHOD:
        methodStmt(s);
        break;
    case S_CLASS:
        classStmt(s);
        break;
    case S_INHERITS:
        inheritsStmt(s);
        break;
    case S_MEMBERS:
        membersStmt(s);
        break;
    case S_END_CLASS:
        endClass(s);
        break;
    case S_TRY:
    case S_CATCH:
    case S_FINALLY:
    case S_END_TRY:
        tryStmt(s);
        break;
    case S_THROW:
        if (s->a && operand(s->a).base != TB_OBJECT && !err_)
            numeric(s->a);
        break;
    case S_PRINT:
        printStmt(s);
        break;
    case S_INPUT:
        inputStmt(s);
        break;
    case S_OPEN:
        if (s->kw == KW_ISAM) {
            openIsam(s);
            break;
        }
        strExpr(s->a);
        if (s->d)
            strExpr(s->d);
        numeric(s->b);
        if (s->c)
            numeric(s->c);
        break;
    case S_GRAPH:
        graphStmt(s);
        break;
    case S_EVENT:
        /* BC 7.1: ON event GOSUB and KEY(n) / COM(n) / STRIG(n) ON...
           need /V or /W; EVENT ON too */
        if (s->kw == KW_EVENT) {
            if (s->op == KW_ON && !optV_)
                error(s->line, s->col, D_EVENT_NEED_V);
            break;
        }
        if (s->a)
            numeric(s->a);
        if (err_)
            break;
        if (s->op == KW_GOSUB) {
            if (!s->a && s->kw != KW_PEN && s->kw != KW_UEVENT)
                error(s->line, s->col, D_LPAREN_MISSING);
            else if (!optV_)
                error(s->line, s->col, D_NEED_V);
            else if (strcmp(s->name, "0") != 0)
                referLabel(s->name, s->line, s->col, 0, J_ENTER);
        } else if (s->a && !optV_ && (s->kw == KW_KEY || s->kw == KW_COM ||
                                      s->kw == KW_STRIG)) {
            error(s->line, s->col, D_NEED_V);
        }
        break;
    case S_ISAM:
        isamStmt(s);
        break;
    case S_GET_PUT:
        numeric(s->a);
        if (s->b)
            numeric(s->b);
        if (s->c && lvalue(s->c, false).base == TB_OBJECT)
            error(s->c, D_TYPED_VAR);
        break;
    case S_LOCK:
        numeric(s->a);
        if (s->b)
            numeric(s->b);
        if (s->c)
            numeric(s->c);
        break;
    case S_NAME:
        strExpr(s->a);
        strExpr(s->b);
        break;
    case S_MID: {
        TypeRef t = lvalue(s->a, false);
        if (!err_ && !isStringType(t.base)) {
            error(s->a, D_STRING_VAR_REQUIRED);
            break;
        }
        numeric(s->b);
        if (s->c)
            numeric(s->c);
        stringValue(s->d);
        break;
    }
    case S_LSET: {
        /* a string from a string, a record from any record */
        TypeRef t = lvalue(s->a, false);
        if (err_)
            break;
        if (t.base == TB_RECORD) {
            TypeRef f = operand(s->b);
            if (!err_ && f.base != TB_RECORD)
                error(s->b, D_TYPE_MISMATCH);
        } else if (isStringType(t.base)) {
            strExpr(s->b);
        } else {
            error(s->a, D_RECORD_STRING_REQUIRED);
        }
        break;
    }
    case S_FIELD:
        numeric(s->a);
        for (Expr *e = s->list; e && !err_; e = e->next) {
            numeric(e->a);
            TypeRef t = lvalue(e->b, false);
            if (!err_ && t.base != TB_STRING)
                error(e->b, D_VARLEN_STRING_REQUIRED);
        }
        break;
    case S_READ:
        for (Expr *e = s->list; e && !err_; e = e->next)
            lvalue(e, true);
        break;
    case S_RESTORE:
        /* DATA is module-level: RESTORE works from a procedure too. */
        if (s->name)
            referLabel(s->name, s->line, s->col, ANY_PROC, J_DATA);
        break;
    case S_RETURN:
        if (region_) {
            error(s->line, s->col, D_TRY_ILLEGAL);
            break;
        }
    case S_GOTO:
    case S_GOSUB:
        if (s->kind == S_GOSUB && region_ && !optE_)
            error(s->line, s->col, D_TRY_GOSUB);
        else if (s->name)
            referLabel(s->name, s->line, s->col, procId_,
                       s->kind == S_GOSUB ? J_ENTER : J_GOTO);
        break;
    case S_ON_ERROR:
        /* ON ERROR GOTO goes to a label of the module level, ON LOCAL
           ERROR GOTO to one of the procedure (else "Subprogram error"). */
        if ((s->flags & SF_LOCAL) && procId_ == 0)
            error(s->line, s->col, D_ILLEGAL_OUTSIDE_SUB);
        else if (s->kw == KW_RESUME && !optX_)
            error(s->line, s->col, D_NEED_X);
        else if (s->kw == KW_GOTO && !optE_)
            error(s->line, s->col, D_NEED_E);
        else if (s->kw == KW_GOTO && strcmp(s->name, "0") != 0)
            referLabel(s->name, s->line, s->col,
                       (s->flags & SF_LOCAL) ? procId_ : 0, J_ENTER);
        break;
    case S_RESUME:
        /* RESUME label needs no switch (BC 7.1) */
        if (region_)
            error(s->line, s->col, D_TRY_ILLEGAL);
        else if (s->name)
            referLabel(s->name, s->line, s->col, procId_);
        else if (!optX_)
            error(s->line, s->col, D_NEED_X);
        break;
    case S_IF:
        condition(s->a);
        if (!(s->flags & SF_BLOCK)) {
            statements(s->body);
            statements(s->elseBody);
        }
        break;
    case S_ELSEIF:
    case S_DO:
    case S_LOOP:
    case S_WHILE:
        if (s->a)
            condition(s->a);
        break;
    case S_FOR:
        forStmt(s);
        break;
    case S_NEXT:
        for (Expr *e = s->list; e && !err_; e = e->next)
            lvalue(e, true);
        break;
    case S_SELECT:
        selectStmt(s);
        break;
    case S_CASE:
        caseStmt(s);
        break;
    case S_END_SELECT:
        if (nselect_ > 0)
            --nselect_;
        break;
    case S_ON_GOTO:
        numeric(s->a);
        for (Expr *l = s->list; l; l = l->next)
            referLabel(l->name, l->line, l->col, procId_,
                       s->kw == KW_GOSUB ? J_ENTER : J_GOTO);
        if (s->kw == KW_GOSUB && region_ && !optE_)
            error(s->line, s->col, D_TRY_GOSUB);
        break;
    case S_END:
        if (s->a)
            numeric(s->a);
        break;
    case S_DIM:
        dimStmt(s);
        break;
    case S_CONST:
        constStmt(s);
        break;
    case S_DEFTYPE:
        defTypeStmt(s);
        break;
    case S_SHARED:
        sharedStmt(s);
        break;
    case S_STATIC:
        staticStmt(s);
        break;
    case S_COMMON:
        commonStmt(s);
        break;
    case S_TYPE:
        typeStmt(s);
        break;
    case S_TYPE_ELEM:
        typeElement(s);
        break;
    case S_END_TYPE:
        endType();
        break;
    case S_DECLARE:
        declareStmt(s);
        break;
    case S_SUB:
    case S_FUNCTION:
        if (s->flags & SF_SCAN) {
            methodDecl(s);
            break;
        }
        region_ = 0;
        procStmt(s);
        break;
    case S_END_SUB:
    case S_END_FUNCTION:
    case S_END_DEF:
        if (depth_ == 1)
            endPending_ = true;
        else
            endProc();
        break;
    case S_DEF_FN:
        if (region_)
            error(s->line, s->col, D_TRY_ILLEGAL);
        else
            defFnStmt(s);
        break;
    case S_META:
        if (s->name && equalNames(s->name, "$DYNAMIC"))
            dynamic_ = true;
        else if (s->name && equalNames(s->name, "$STATIC"))
            dynamic_ = false;
        break;
    case S_GENERIC:
        genericStmt(s);
        break;
    default:
        break;
    }
}

void Sema::assignment(Stmt *s)
{
    if (s->a->kind == E_BUILTIN) {
        /* ERR = n, DATE$ = d$, TIME$ = t$ */
        if (s->a->kw == KW_ERR) {
            s->a->type = makeType(TB_INTEGER);
            numeric(s->b);
        } else {
            s->a->type = makeType(TB_STRING);
            stringValue(s->b);
        }
        return;
    }
    how_ = REF_SET;
    TypeRef to = lvalue(s->a, false);
    if (err_)
        return;
    if ((s->flags & SF_SET) && to.base != TB_OBJECT) {
        error(s->a, D_OBJECT_REQUIRED);
        return;
    }
    if (s->a->kind == E_METHOD) {
        /* a property: a call of its SET with one more argument */
        Expr **last = &s->a->args;
        while (*last)
            last = &(*last)->next;
        *last = s->b;
        if (to.base != TB_RECORD && to.base != TB_OBJECT) {
            /* converted as in an assignment, never by reference */
            *last = node(E_PAREN, s->b);
            if (!*last)
                return;
            (*last)->a = s->b;
        }
        callArgs(s->a->sym, s->a->args, s->a->line, s->a->col);
        return;
    }
    TypeRef from = to.base == TB_RECORD || to.base == TB_OBJECT
                       ? operand(s->b) : value(s->b);
    checkAssign(to, s->b, from);
}

void Sema::printStmt(Stmt *s)
{
    if (s->a)
        numeric(s->a);
    if (s->b) {
        TypeRef t = value(s->b);
        if (!err_ && !isStringType(t.base))
            error(s->b, D_STRING_EXPR_REQUIRED);
    }
    for (Expr *e = s->list; e && !err_; e = e->next)
        if (e->kind != E_SEP)
            value(e);
}

/*
 * OPEN db$ FOR ISAM type table$ AS n. BC 7.1 rejects a TYPE with a SINGLE
 * element or an element name longer than 30 characters ("Type not valid
 * for ISAM open", at the end of the statement); nested TYPEs are not
 * checked. d->sym = the TYPE, for code generation.
 */
void Sema::openIsam(Stmt *s)
{
    strExpr(s->a);
    if (err_)
        return;
    Expr *t = s->d;
    Symbol *r = 0;
    if (!t->suffix) {
        char name[NAME_SIZE];
        upperName(name, sizeof name, t->name, (int)strlen(t->name));
        r = globals_->find(name, SK_RECORD);
    }
    if (!r) {
        error(t, D_TYPE_NOT_DEF);
        return;
    }
    t->sym = r;
    strExpr(s->c);
    if (!err_)
        numeric(s->b);
    if (err_)
        return;
    for (const Symbol *e = r->elems; e; e = e->next)
        if (e->type.base == TB_SINGLE || strlen(e->name) > 30) {
            error((int)t->ival, s->op, D_ISAM_TYPE);
            return;
        }
}

/*
 * The other ISAM statements (see Parser::isamStmt). INSERT "a", x reports
 * both errors, as BC: Type mismatch, then Record variable required.
 */
void Sema::isamStmt(Stmt *s)
{
    switch (s->kw) {
    case KW_BEGINTRANS:
    case KW_COMMITTRANS:
    case KW_CHECKPOINT:
        return;
    case KW_ROLLBACK:
        if (s->a)
            numeric(s->a);
        return;
    case KW_DELETETABLE:
        strExpr(s->a);
        if (!err_)
            strExpr(s->b);
        return;
    default:
        break;
    }
    numeric(s->a);
    switch (s->kw) {
    case KW_INSERT:
    case KW_UPDATE:
    case KW_RETRIEVE: {
        err_ = false;
        TypeRef t = operand(s->b);
        if (!err_ && t.base != TB_RECORD)
            error(s->b, D_RECORD_VAR_REQUIRED);
        break;
    }
    case KW_SEEKEQ:
    case KW_SEEKGE:
    case KW_SEEKGT:
        for (Expr *e = s->list; e && !err_; e = e->next)
            value(e);
        break;
    case KW_CREATEINDEX:
        if (!err_)
            strExpr(s->b);
        if (!err_)
            numeric(s->c);
        for (Expr *e = s->list; e && !err_; e = e->next)
            strExpr(e);
        break;
    case KW_DELETEINDEX:
    case KW_SETINDEX:
        if (!err_ && s->b)
            strExpr(s->b);
        break;
    default:
        break;
    }
}

/* A string argument of a statement: "String expression required" */
void Sema::strExpr(Expr *e)
{
    TypeRef t = value(e);
    if (!err_ && !isStringType(t.base))
        error(e, D_STRING_EXPR_REQUIRED);
}

/*
 * Arguments of the file statements: 's' a string, 'n' a number, in
 * order; the optional ones are after '['. Too few arguments: "Comma
 * missing" when a comma could follow, as BC says for SEEK #1.
 */
void Sema::fileArgs(Stmt *s, const char *spec)
{
    Expr *a = s->list, *prev = 0;
    bool optional = false;
    for (const char *p = spec; *p && !err_; ++p) {
        if (*p == '[') {
            optional = true;
            continue;
        }
        if (!a) {
            if (!optional) {
                /* Comma missing after the last argument (BC) */
                const Expr *last = s->list;
                while (last && last->next)
                    last = last->next;
                if (p != spec && last && last->ecol)
                    error(last->eline, last->ecol, D_COMMA_MISSING);
                else
                    error(s->line, s->col,
                          p == spec ? D_SYNTAX : D_COMMA_MISSING);
            }
            return;
        }
        if (a->kind == E_NONE) {
            error(a, D_SYNTAX);
            return;
        }
        if (*p == 's')
            strExpr(a);
        else
            numeric(a);
        prev = a;
        a = a->next;
    }
    /* one too many: BC says Syntax error at the comma before it */
    if (a && !err_) {
        if (prev && prev->ecol)
            error(prev->eline, prev->ecol, D_SYNTAX);
        else
            error(a, D_SYNTAX);
    }
}

void Sema::inputStmt(Stmt *s)
{
    if (s->a)
        numeric(s->a);
    if (s->b)
        stringValue(s->b);
    for (Expr *e = s->list; e && !err_; e = e->next) {
        TypeRef t = lvalue(e, true);
        if (!err_ && s->kw == KW_LINE && !isStringType(t.base))
            error(e, D_STRING_VAR_REQUIRED);
    }
}

/* FOR v = a TO b [STEP c]: v is a simple numeric variable. */
void Sema::forStmt(Stmt *s)
{
    char name[NAME_SIZE];
    upperName(name, sizeof name, s->a->name, (int)strlen(s->a->name));
    if (findConst(name) || findProc(name) || isFnName(name)) {
        error(s->a, D_FOR_VAR_ILLEGAL);
        return;
    }
    TypeRef t = operand(s->a);
    if (err_)
        return;
    if (!isNumeric(t.base) ||
        (s->a->kind != E_VAR && (s->a->kind != E_OBJFLD || s->a->a))) {
        /* (a field of ME is a variable too) */
        error(s->a, D_FOR_VAR_ILLEGAL);
        return;
    }
    numeric(s->b);
    numeric(s->c);
    if (s->d)
        numeric(s->d);
}

void Sema::selectStmt(Stmt *s)
{
    TypeRef t = value(s->a);
    if (nselect_ < MAX_SELECT)
        selects_[nselect_] = t;
    ++nselect_;
}

/* CASE items must be strings or numbers like the SELECT expression. */
void Sema::caseStmt(Stmt *s)
{
    TypeRef st = (nselect_ > 0 && nselect_ <= MAX_SELECT)
                     ? selects_[nselect_ - 1] : noType();
    for (Expr *e = s->list; e && !err_; e = e->next) {
        Expr *items[2];
        int n = 0;
        if (e->kind == E_RANGE) {
            items[n++] = e->a;
            items[n++] = e->b;
        } else if (e->kind == E_CASE_IS) {
            items[n++] = e->a;
        } else {
            items[n++] = e;
        }
        for (int i = 0; i < n && !err_; ++i) {
            TypeRef t = value(items[i]);
            if (err_ || st.base == TB_NONE)
                continue;
            if (isStringType(st.base) != isStringType(t.base))
                error(items[i], D_TYPE_MISMATCH);
        }
    }
}

/*
 * DIM [SHARED] / REDIM [SHARED] [PRESERVE]. An array may be dimensioned
 * once ("Array already dimensioned"), also when it was used before
 * without DIM; REDIM only works on dynamic arrays ($DYNAMIC, variable
 * bounds, or created by REDIM). A scalar may be declared once.
 */
void Sema::dimStmt(Stmt *s)
{
    bool redim = s->kw == KW_REDIM;
    if (proc_ && (s->flags & SF_SHARED)) {
        error(s->line, s->col, D_SIMPLE_OR_ARRAY);
        return;
    }
    for (Expr *d = s->list; d && !err_; d = d->next) {
        TypeRef t;
        bool as;
        allowNew_ = !redim;
        bool typed = declType(d, t, as, false);
        allowNew_ = false;
        if (!typed)
            return;
        char name[NAME_SIZE];
        upperName(name, sizeof name, d->name, (int)strlen(d->name));
        if (findConst(name) || isFnName(name)) {
            error(d, D_DUP_DEF);
            return;
        }
        SymTable &tab = scope();
        if (d->args) {
            int n = countList(d->args);
            bool constBounds = true;
            for (Expr *b = d->args; b && !err_; b = b->next) {
                Expr *parts[2] = { b->kind == E_RANGE ? b->a : b,
                                   b->kind == E_RANGE ? b->b : 0 };
                for (int i = 0; i < 2 && !err_; ++i) {
                    if (!parts[i])
                        continue;
                    numeric(parts[i]);
                    Value v;
                    if (!err_ && !fold(parts[i], v))
                        constBounds = false;
                }
            }
            if (n > MAX_DIMS)
                error(d, D_TOO_MANY_DIMS);
            if (err_)
                return;
            Symbol *old = as ? findIn(tab, name, SK_ARRAY, true, 0, false)
                             : findIn(tab, name, SK_ARRAY, false, t.base, false);
            if (!old && !as) {
                old = findIn(tab, name, SK_ARRAY, true, 0, false);
                /* declared with AS: DIM / REDIM again needs it too */
                if (old) {
                    error(d, D_AS_REQUIRED);
                    return;
                }
            }
            if (!old && as && findAnyArray(tab, name)) {
                /* A&(5) then REDIM A(7) AS LONG */
                error(d, D_AS_FIRST);
                return;
            }
            if (!old && redim && inMethod() && !isLocal(name)) {
                old = ownField(name);
                if (old && old->kind != SK_ARRAY)
                    old = 0;
                if (old && (as || d->suffix) && !sameType(old->type, t)) {
                    error(d, D_DUP_DEF);
                    return;
                }
            }
            if (old && (old->flags & SYF_ALIAS))
                old = old->target;
            if (old) {
                bool open = old->dims == 0 && !(old->flags & SYF_IMPLICIT);
                /* A dynamic array may be dimensioned again (after ERASE:
                   checked at run time), by DIM as by REDIM. */
                if ((redim || (old->flags & SYF_DYNAMIC)) &&
                    ((old->flags & SYF_DYNAMIC) || open)) {
                    if (old->dims && old->dims != n) {
                        error(d, D_WRONG_DIMS);
                        return;
                    }
                } else if (open && !redim) {
                    /* COMMON A() or STATIC A(), then DIM A(10) */
                } else {
                    error(d, D_ARRAY_ALREADY_DIM);
                    return;
                }
                old->dims = (unsigned char)n;
                /* STATIC A(), then DIM A(10): dynamic too (a second call
                   gives "Duplicate definition"), as BC */
                if (redim || !constBounds || (open && (old->flags & SYF_STATIC)))
                    old->flags |= SYF_DYNAMIC;
                d->sym = old;
                continue;
            }
            Symbol *a = tab.add(name, SK_ARRAY);
            if (!a) {
                error(d, D_OUT_OF_MEMORY);
                return;
            }
            a->type = t;
            a->dims = (unsigned char)n;
            if (as)
                a->flags |= SYF_AS;
            if (s->flags & SF_SHARED)
                a->flags |= SYF_SHARED;
            if (proc_)
                a->flags |= SYF_LOCAL;
            /* Arrays of a non-STATIC procedure are allocated at each call. */
            if (redim || dynamic_ || !constBounds ||
                (proc_ && !(proc_->flags & SYF_STATIC)))
                a->flags |= SYF_DYNAMIC;
            d->sym = a;
        } else {
            if (redim) {
                error(d, D_SYNTAX);
                return;
            }
            Symbol *old = findIn(tab, name, SK_VAR, true, 0, false);
            if (!old && !as)
                old = findIn(tab, name, SK_VAR, false, t.base, false);
            if (old) {
                error(d, D_DUP_DEF);
                return;
            }
            Symbol *v = tab.add(name, SK_VAR);
            if (!v) {
                error(d, D_OUT_OF_MEMORY);
                return;
            }
            v->type = t;
            if (as)
                v->flags |= SYF_AS;
            if (s->flags & SF_SHARED)
                v->flags |= SYF_SHARED;
            if (proc_)
                v->flags |= SYF_LOCAL;
            d->sym = v;
        }
        if (d->flags & DF_NEW)
            operand(d->a);
    }
}

/*
 * CONST name = constant expression. The type is the suffix (the value is
 * converted: CONST K% = 5.6 is 6) or the type of the value (CONST K = 40000
 * is a LONG). Anything but literals, constants and operators is a Syntax
 * error, as in BC.
 */
/* A relational operator anywhere in e (refused by BC in a CONST, even
   in parentheses: CONST V = (1 = 1) is a "Syntax error") */
static bool hasRelational(const Expr *e)
{
    if (!e)
        return false;
    if (e->kind == E_BINARY && e->kw == KW_NONE && e->op >= T_EQ &&
        e->op <= T_GE)
        return true;
    if (e->kind == E_BINARY)
        return hasRelational(e->a) || hasRelational(e->b);
    if (e->kind == E_UNARY || e->kind == E_PAREN)
        return hasRelational(e->a);
    return false;
}

void Sema::constStmt(Stmt *s)
{
    for (Expr *c = s->list; c && !err_; c = c->next) {
        char name[NAME_SIZE];
        upperName(name, sizeof name, c->name, (int)strlen(c->name));
        if (findConst(name)) {
            error(c, D_SYNTAX);
            return;
        }
        Value v;
        if (hasRelational(c->a) || !fold(c->a, v)) {
            error(c->a, D_SYNTAX);
            return;
        }
        TypeBase st = suffixType(c->suffix);
        if (st != TB_NONE) {
            if ((st == TB_STRING) != (v.type == TB_STRING)) {
                error(c->a, D_TYPE_MISMATCH);
                return;
            }
            if (st != TB_STRING && !convert(v, st)) {
                error(c->a, D_OVERFLOW_NUM);
                return;
            }
        }
        if (findIn(scope(), name, SK_VAR, true, 0, false) ||
            findIn(scope(), name, SK_VAR, false, v.type, false)) {
            error(c, D_DUP_DEF);
            return;
        }
        Symbol *k = scope().add(name, SK_CONST);
        Value *val = (Value *)malloc(sizeof(Value));
        if (!k || !val) {
            free(val);
            error(c, D_OUT_OF_MEMORY);
            return;
        }
        *val = v;
        if (v.type == TB_STRING) {
            char *copy = (char *)malloc((unsigned)v.slen + 1);
            if (copy) {
                memcpy(copy, v.s, (unsigned)v.slen);
                copy[v.slen] = '\0';
            }
            val->s = copy;
        } else {
            val->s = 0;
        }
        k->value = val;
        k->type = makeType(v.type);
        c->sym = k;
    }
}

void Sema::defTypeStmt(Stmt *s)
{
    TypeBase t;
    switch (s->kw) {
    case KW_DEFINT: t = TB_INTEGER; break;
    case KW_DEFLNG: t = TB_LONG; break;
    case KW_DEFDBL: t = TB_DOUBLE; break;
    case KW_DEFSTR: t = TB_STRING; break;
    case KW_DEFCUR: t = TB_CURRENCY; break;
    default:        t = TB_SINGLE; break;
    }
    for (Expr *l = s->list; l; l = l->next) {
        int first = (int)l->ival, last = l->op;
        for (int c = first; c <= last; ++c)
            if (c >= 'A' && c <= 'Z')
                defTypes_[c - 'A'] = (unsigned char)t;
    }
}

/* SHARED in a procedure: the module variable, created if needed. */
void Sema::sharedStmt(Stmt *s)
{
    if (!proc_)
        return;
    for (Expr *d = s->list; d && !err_; d = d->next) {
        TypeRef t;
        bool as;
        if (!declType(d, t, as, false))
            return;
        char name[NAME_SIZE];
        upperName(name, sizeof name, d->name, (int)strlen(d->name));
        SymKind kind = (d->flags & DF_ARRAY) ? SK_ARRAY : SK_VAR;
        Symbol *g = findIn(*globals_, name, kind, true, 0, false);
        if (!g)
            g = findIn(*globals_, name, kind, false, t.base, false);
        if (g && as && !sameType(g->type, t)) {
            error(d, D_DUP_DEF);
            return;
        }
        if (!g) {
            g = globals_->add(name, kind);
            if (!g) {
                error(d, D_OUT_OF_MEMORY);
                return;
            }
            g->type = t;
            if (as)
                g->flags |= SYF_AS;
        }
        if (findIn(*locals_, name, kind, true, 0, false) ||
            findIn(*locals_, name, kind, false, g->type.base, false)) {
            error(d, D_DUP_DEF);
            return;
        }
        Symbol *l = locals_->add(name, kind);
        if (!l) {
            error(d, D_OUT_OF_MEMORY);
            return;
        }
        l->type = g->type;
        l->flags = (unsigned short)(SYF_ALIAS | (g->flags & SYF_AS));
        l->target = g;
        d->sym = g;
    }
}

void Sema::staticStmt(Stmt *s)
{
    /* SUB, FUNCTION or DEF FN: the names are local, kept in BC_DATA */
    if (!proc_ && !fn_)
        return;
    for (Expr *d = s->list; d && !err_; d = d->next) {
        TypeRef t;
        bool as;
        if (!declType(d, t, as, false))
            return;
        char name[NAME_SIZE];
        upperName(name, sizeof name, d->name, (int)strlen(d->name));
        SymKind kind = (d->flags & DF_ARRAY) ? SK_ARRAY : SK_VAR;
        if (findIn(*locals_, name, kind, true, 0, false) ||
            findIn(*locals_, name, kind, false, t.base, false)) {
            error(d, D_DUP_DEF);
            return;
        }
        Symbol *l = locals_->add(name, kind);
        if (!l) {
            error(d, D_OUT_OF_MEMORY);
            return;
        }
        l->type = t;
        l->flags = (unsigned short)(SYF_STATIC | (as ? SYF_AS : 0));
        d->sym = l;
    }
}

void Sema::commonStmt(Stmt *s)
{
    for (Expr *d = s->list; d && !err_; d = d->next) {
        TypeRef t;
        bool as;
        if (!declType(d, t, as, false))
            return;
        char name[NAME_SIZE];
        upperName(name, sizeof name, d->name, (int)strlen(d->name));
        SymKind kind = (d->flags & DF_ARRAY) ? SK_ARRAY : SK_VAR;
        Symbol *g = findIn(*globals_, name, kind, true, 0, false);
        if (!g)
            g = findIn(*globals_, name, kind, false, t.base, false);
        if (!g) {
            g = globals_->add(name, kind);
            if (!g) {
                error(d, D_OUT_OF_MEMORY);
                return;
            }
            g->type = t;
            if (as)
                g->flags |= SYF_AS;
        }
        g->flags |= SYF_COMMON;
        if (s->flags & SF_SHARED)
            g->flags |= SYF_SHARED;
        d->sym = g;
    }
}

/* ---------------------------------------------------------------- */
/* TYPE ... END TYPE                                                  */
/* ---------------------------------------------------------------- */

void Sema::typeStmt(Stmt *s)
{
    char name[NAME_SIZE];
    upperName(name, sizeof name, s->name, (int)strlen(s->name));
    recordSkip_ = false;
    if (globals_->find(name, SK_RECORD)) {
        error(s->line, s->col, D_DUP_DEF);
        record_ = SymTable::create(name, SK_RECORD);   /* thrown away */
        recordSkip_ = true;
        return;
    }
    if (nrecords_ >= MAX_RECORDS) {
        error(s->line, s->col, D_OUT_OF_MEMORY);
        record_ = SymTable::create(name, SK_RECORD);
        recordSkip_ = true;
        return;
    }
    record_ = globals_->add(name, SK_RECORD);
    if (!record_)
        return;
    record_->number = (unsigned short)++nrecords_;
    record_->type = makeType(TB_RECORD, record_->number);
    records_[nrecords_] = record_;
}

/* name AS type: STRING needs a length; a record type must exist. */
void Sema::typeElement(Stmt *s)
{
    if (!record_ || recordSkip_)
        return;
    Expr *d = s->list;
    if (!d)
        return;
    if (d->typeKw == KW_STRING && !d->b) {
        error(d, D_ASTERISK_MISSING);
        diag_.report(d->line, d->col, D_TYPE_SKIPPING);
        recordSkip_ = true;
        return;
    }
    TypeRef t;
    bool as;
    if (!declType(d, t, as, false)) {
        if (d->typeName && !d->typeKw)
            diag_.report(d->line, d->col, D_TYPE_SKIPPING);
        recordSkip_ = true;
        return;
    }
    if (t.base == TB_ANY || t.base == TB_OBJECT ||
        (t.base == TB_RECORD && t.arg == record_->number)) {
        error(d, D_TYPE_NOT_DEF);
        recordSkip_ = true;
        return;
    }
    char name[NAME_SIZE];
    upperName(name, sizeof name, d->name, (int)strlen(d->name));
    Symbol *last = 0;
    for (Symbol *e = record_->elems; e; e = e->next) {
        if (equalNames(e->name, name)) {
            error(d, D_DUP_DEF);
            return;
        }
        last = e;
    }
    Symbol *el = SymTable::create(name, SK_ELEMENT);
    if (!el) {
        error(d, D_OUT_OF_MEMORY);
        return;
    }
    el->type = t;
    el->number = (unsigned short)record_->size;
    record_->size += typeSize(t);
    ++record_->count;
    if (last)
        last->next = el;
    else
        record_->elems = el;
}

void Sema::endType()
{
    if (record_ && !record_->number)
        SymTable::destroy(record_);         /* duplicate TYPE */
    record_ = 0;
    recordSkip_ = false;
}

/* ---------------------------------------------------------------- */
/* Procedures                                                         */
/* ---------------------------------------------------------------- */

/* Type of a FUNCTION: AS type (VB), else its suffix or DEFxxx. */
bool Sema::resultType(Stmt *s, const char *name, TypeRef &t)
{
    TypeBase st = suffixType(s->suffix);
    t = makeType(st != TB_NONE ? st : defType(name[0]));
    if (!s->b)
        return true;
    TypeRef as;
    bool flag;
    if (!declType(s->b, as, flag, true))
        return false;
    t = as;
    return true;
}

void Sema::declareStmt(Stmt *s)
{
    char name[NAME_SIZE];
    upperName(name, sizeof name, s->name, (int)strlen(s->name));
    SymKind kind = s->kw == KW_SUB ? SK_SUB : SK_FUNCTION;
    TypeRef t = noType();
    if (kind == SK_FUNCTION && !resultType(s, name, t))
        return;
    if (s->b)
        s->flags |= SF_PARAMS;      /* AS type without a list: none, as VB */
    unsigned count;
    bool ok;
    Param *p = params(s->list, count, ok);
    if (!ok) {
        free(p);
        return;
    }
    Symbol *old = findProc(name);
    if (old) {
        if (old->kind != kind || !sameType(old->type, t)) {
            free(p);
            error(s->line, s->col, D_DUP_DEF);
            return;
        }
        if ((s->flags & SF_PARAMS) && (old->flags & SYF_PARAMS))
            sameParams(old, p, count, s->line, s->col);
        if ((s->flags & SF_PARAMS) && !(old->flags & SYF_PARAMS)) {
            old->params = p;
            old->count = (unsigned short)count;
            old->flags |= SYF_PARAMS;
        } else {
            free(p);
        }
        return;
    }
    Symbol *sym = globals_->add(name, kind);
    if (!sym) {
        free(p);
        error(s->line, s->col, D_OUT_OF_MEMORY);
        return;
    }
    sym->type = t;
    sym->params = p;
    sym->count = (unsigned short)count;
    if (s->flags & SF_PARAMS)
        sym->flags |= SYF_PARAMS;
    if (s->flags & SF_CDECL)
        sym->flags |= SYF_CDECL;
}

/*
 * SUB / FUNCTION: the name must not be an array or variable already, nor
 * a procedure already defined ("Function already defined", also for
 * SUBs); a DECLARE must agree with it.
 */
void Sema::procStmt(Stmt *s)
{
    char name[NAME_SIZE];
    upperName(name, sizeof name, s->name, (int)strlen(s->name));
    SymKind kind = s->kind == S_SUB ? SK_SUB : SK_FUNCTION;
    TypeRef t = noType();
    if (kind == SK_FUNCTION)
        resultType(s, name, t);
    if (class_)
        procName(name, s->name);

    /*
     * Enter the procedure whatever happens (the parser opened the block):
     * after an error, a throw-away symbol keeps the local names local.
     */
    locals_->clear();
    procId_ = ++nextProcId_;

    unsigned count;
    bool ok;
    Param *p = params(s->list, count, ok);
    Symbol *sym = findProc(name);
    if (globals_->find(name, SK_ARRAY) || globals_->find(name, SK_VAR)) {
        error(s->line, s->col, D_SUB_NAME_ILLEGAL);
        sym = 0;
    } else if (sym) {
        if (sym->flags & SYF_DEFINED)
            error(s->line, s->col, D_FN_ALREADY_DEF);
        else if (sym->kind != kind || !sameType(sym->type, t))
            error(s->line, s->col, D_DUP_DEF);
        else if (ok && (sym->flags & SYF_PARAMS))
            sameParams(sym, p, count, s->line, s->col);
        else if (class_ && ((s->flags & SF_VIRTUAL) != 0) !=
                               (sym->number != 0))
            error(s->line, s->col, D_DUP_DEF);  /* not as DECLAREd */
        if (err_)
            sym = 0;
    } else {
        if (class_) {
            /* the first reading did not take it: why? */
            Symbol *base;
            checkOverride(s, strchr(name, '@') + 1, kind, t, p, count, base);
            if (s->flags & SF_VIRTUAL)
                error(s->line, s->col, D_DUP_DEF);
        }
        sym = err_ ? 0 : globals_->add(name, kind);
        if (sym)
            sym->type = t;
    }
    if (!sym) {
        sym = SymTable::create(name, kind);
        if (!sym) {
            free(p);
            error(s->line, s->col, D_OUT_OF_MEMORY);
            return;
        }
        sym->type = t;
        dummy_ = sym;
    }
    free(sym->params);
    sym->params = p;
    sym->count = (unsigned short)count;
    sym->flags |= SYF_DEFINED | SYF_PARAMS;
    if (s->flags & SF_STATIC)
        sym->flags |= SYF_STATIC;
    if (s->b)
        sym->flags |= SYF_AS;
    proc_ = sym;
    if (class_) {
        sym->flags |= SYF_METHOD;
        s->name = sym->name;                /* for the code generator */
        needBase_ = class_->target && kind == SK_SUB &&
                    strcmp(strchr(name, '@'), "@NEW") == 0;
    }
    addParamLocals(s->list, p);
}

/* Parameters become local variables (arrays for A()). */
void Sema::addParamLocals(Expr *list, const Param *p)
{
    unsigned i = 0;
    for (Expr *d = list; d; d = d->next, ++i) {
        char name[NAME_SIZE];
        upperName(name, sizeof name, d->name, (int)strlen(d->name));
        Symbol *l = locals_->add(name, (d->flags & DF_ARRAY) ? SK_ARRAY
                                                             : SK_VAR);
        if (!l) {
            error(d, D_OUT_OF_MEMORY);
            return;
        }
        /* An array parameter can be dimensioned again (DIM or REDIM:
           BC 7.1 accepts both; the caller's array must be dynamic). */
        l->flags = (unsigned short)(SYF_PARAM |
                                    ((d->flags & DF_HAS_AS) ? SYF_AS : 0) |
                                    ((d->flags & DF_ARRAY) ? SYF_DYNAMIC : 0));
        l->dims = (unsigned char)d->ival;
        l->number = (unsigned short)i;
        l->type = p ? p[i].type : makeType(TB_SINGLE);
    }
}

/* DEF FNname: defined once, before its first use. */
void Sema::defFnStmt(Stmt *s)
{
    char name[NAME_SIZE];
    upperName(name, sizeof name, s->name, (int)strlen(s->name));
    /* The default type comes from the letter after FN (DEFINT A: FNA%). */
    TypeBase st = suffixType(s->suffix);
    TypeRef t = makeType(st != TB_NONE ? st : defType(name[2]));

    locals_->clear();
    bool block = s->a == 0;
    if (block)
        procId_ = ++nextProcId_;

    if (globals_->find(name, SK_DEFFN)) {
        error(s->line, s->col, D_FN_ALREADY_DEF);
        return;
    }
    unsigned count;
    bool ok;
    Param *p = params(s->list, count, ok);
    for (unsigned i = 0; ok && i < count; ++i)
        if (p[i].type.base == TB_OBJECT) {
            error(s->list, D_TYPE_MISMATCH);
            ok = false;
        }
    if (!ok) {
        free(p);
        return;
    }
    Symbol *f = globals_->add(name, SK_DEFFN);
    if (!f) {
        free(p);
        error(s->line, s->col, D_OUT_OF_MEMORY);
        return;
    }
    f->type = t;
    f->params = p;
    f->count = (unsigned short)count;
    f->flags |= SYF_DEFINED | SYF_PARAMS;
    fn_ = f;
    addParamLocals(s->list, p);
    if (!block) {
        TypeRef vt = value(s->a);
        if (!err_ && !compatible(t, vt))
            error(s->a, D_TYPE_MISMATCH);
        /* The parameters stay alive until the sink got the statement. */
        if (depth_ == 1) {
            endPending_ = true;
        } else {
            fn_ = 0;
            locals_->clear();
        }
    }
}

void Sema::endProc()
{
    if (dummy_) {
        SymTable::destroy(dummy_);
        dummy_ = 0;
    }
    locals_->clear();
    proc_ = 0;
    fn_ = 0;
    procId_ = 0;
}

/* CALL name [(args)] or name args: an undeclared SUB is external. */
void Sema::callStmt(Stmt *s)
{
    char name[NAME_SIZE];
    upperName(name, sizeof name, s->name, (int)strlen(s->name));
    Symbol *p = globals_->find(name, SK_SUB);
    if (!p) {
        if (globals_->find(name, SK_FUNCTION)) {
            error(s->line, s->col, D_SYNTAX);
            return;
        }
        p = globals_->add(name, SK_SUB);
        if (!p) {
            error(s->line, s->col, D_OUT_OF_MEMORY);
            return;
        }
    }
    callArgs(p, s->list, s->line, s->col, (s->flags & SF_CALLS) != 0);
}

void Sema::genericStmt(Stmt *s)
{
    if (s->kw == KW_OPTION)
        return;
    if (s->kw == KW_ERASE) {
        for (Expr *a = s->list; a && !err_; a = a->next) {
            Symbol *arr = 0;
            if (a->kind == E_VAR) {
                char name[NAME_SIZE];
                upperName(name, sizeof name, a->name, (int)strlen(a->name));
                arr = variable(name, a->suffix, SK_ARRAY, a, false);
            }
            if (!err_ && !arr)
                error(a, D_ARRAY_NOT_DEF);
            a->sym = arr;
        }
        return;
    }
    if (s->kw == KW_ERROR) {
        /* ERROR n: one number */
        if (!s->list || s->list->next || s->list->kind == E_NONE)
            error(s->line, s->col, D_SYNTAX);
        else
            numeric(s->list);
        return;
    }
    switch (s->kw) {
    case KW_CLOSE:
        /* CLOSE [[#]n {, [#]n}] */
        for (Expr *a = s->list; a && !err_; a = a->next) {
            if (a->kind == E_NONE)
                error(a, D_SYNTAX);
            else
                numeric(a);
        }
        return;
    case KW_KILL:
    case KW_MKDIR:
    case KW_RMDIR:
    case KW_CHDIR:
    case KW_CHDRIVE:
        fileArgs(s, "s");
        return;
    case KW_FILES:
        fileArgs(s, "[s");
        return;
    case KW_RESET:
        fileArgs(s, "");
        return;
    case KW_CHAIN:
    case KW_ENVIRON:
        fileArgs(s, "s");
        return;
    case KW_SHELL:
        fileArgs(s, "[s");
        return;
    case KW_SLEEP:
        fileArgs(s, "[n");
        return;
    case KW_STACK:
        fileArgs(s, "n");
        return;
    case KW_OUT:
    case KW_POKE:
        fileArgs(s, "nn");
        return;
    case KW_WAIT:
        fileArgs(s, "nn[n");
        return;
    case KW_CLEAR:
    case KW_CLS:
    case KW_COLOR:
    case KW_LOCATE:
    case KW_RANDOMIZE:
        /* numbers (BC 7.1: Type mismatch) */
        for (Expr *a = s->list; a && !err_; a = a->next)
            if (a->kind != E_NONE)
                numeric(a);
        return;
    case KW_TRON:
    case KW_TROFF:
        /* BC 7.1: a warning, no code */
        diag_.report(s->line, s->col, D_STMT_IGNORED);
        return;
    case KW_RUN:
        if (s->name) {
            referLabel(s->name, s->line, s->col, ANY_PROC);
            return;
        }
        fileArgs(s, "[s");
        return;
    case KW_SEEK:
        fileArgs(s, "nn");
        return;
    case KW_DRAW:
    case KW_PLAY:
        fileArgs(s, "s");
        return;
    case KW_KEY:
        fileArgs(s, "ns");
        return;
    case KW_SOUND:
    case KW_PCOPY:
        fileArgs(s, "nn");
        return;
    case KW_SCREEN: {
        int n = 0;
        for (Expr *a = s->list; a && !err_; a = a->next) {
            if (++n > 5) {
                error(a, D_SYNTAX);
                return;
            }
            if (a->kind != E_NONE)
                numeric(a);
        }
        return;
    }
    case KW_IOCTL:
        fileArgs(s, "ns");
        return;
    case KW_BLOAD:
        fileArgs(s, "s[n");
        return;
    case KW_BSAVE:
        fileArgs(s, "snn");
        return;
    case KW_WIDTH: {
        /* WIDTH [#]n, w / WIDTH device$, w / WIDTH [cols] [, rows] /
           WIDTH LPRINT w */
        Expr *a = s->list;
        if (s->op == KW_LPRINT) {
            numeric(a);
            return;
        }
        if (a && a->kind != E_NONE && !a->hash) {
            TypeRef t = value(a);
            if (err_)
                return;
            if (isStringType(t.base)) {
                if (!a->next)
                    error(a->eline, a->ecol, D_COMMA_MISSING);
                else if (a->next->next)
                    error(a->next->next, D_SYNTAX);
                else
                    numeric(a->next);
                return;
            }
            if (!isNumeric(t.base)) {
                error(a, D_TYPE_MISMATCH);
                return;
            }
            a = a->next;
        }
        for (; a && !err_; a = a->next)
            if (a->kind != E_NONE)
                numeric(a);
        return;
    }
    default:
        break;
    }
    if (s->kw == KW_SWAP) {
        Expr *a = s->list;
        Expr *b = a ? a->next : 0;
        TypeRef ta = lvalue(a, false);
        TypeRef tb = lvalue(b, false);
        /* any two strings: fixed-length (of any lengths) or not (BC) */
        if (!err_ && !sameType(ta, tb) &&
            !(isStringType(ta.base) && isStringType(tb.base)))
            error(b, D_TYPE_MISMATCH);
        return;
    }
    for (Expr *a = s->list; a && !err_; a = a->next)
        if (a->kind != E_NONE)
            value(a);
}

/* The array of GET, PUT, PALETTE USING: a whole array or an element */
void Sema::graphArray(Expr *e)
{
    if (e->kind == E_VAR) {
        char name[NAME_SIZE];
        upperName(name, sizeof name, e->name, (int)strlen(e->name));
        Symbol *arr = variable(name, e->suffix, SK_ARRAY, e, false);
        if (!err_ && !arr)
            error(e, D_ARRAY_NOT_DEF);
        e->sym = arr;
        if (arr)
            e->type = arr->type;
        return;
    }
    if (e->kind != E_INDEX) {
        error(e, D_ARRAY_NOT_DEF);
        return;
    }
    TypeRef t = lvalue(e, false);
    if (!err_ && (!e->sym || e->sym->kind != SK_ARRAY))
        error(e, D_ARRAY_NOT_DEF);
    else if (!err_ && !isNumeric(t.base))
        error(e, D_TYPE_MISMATCH);
}

void Sema::graphStmt(Stmt *s)
{
    for (Expr *p = s->a; p && !err_; p = p == s->a ? s->b : 0) {
        numeric(p->a);
        numeric(p->b);
    }
    if (!s->a && s->b) {
        numeric(s->b->a);
        numeric(s->b->b);
    }
    if (err_)
        return;
    if (s->c) {
        graphArray(s->c);
        return;
    }
    Expr *a = s->list;
    if (s->kw == KW_PAINT && a) {
        /* PAINT p, [paint], [border], [background]: a string paint is a
           tile, which alone allows a background */
        bool tile = false;
        if (a->kind != E_NONE) {
            TypeRef t = value(a);
            if (err_)
                return;
            tile = isStringType(t.base);
            if (!tile && !isNumeric(t.base)) {
                error(a, D_TYPE_MISMATCH);
                return;
            }
        }
        a = a->next;
        if (a && a->kind != E_NONE)
            numeric(a);
        if (!err_ && a && a->next) {
            if (!tile)
                error(a->next, D_SYNTAX);
            else if (a->next->kind == E_NONE)
                error(a->next, D_SYNTAX);
            else
                strExpr(a->next);
        }
        return;
    }
    for (; a && !err_; a = a->next)
        if (a->kind != E_NONE)
            numeric(a);
}

/* ---------------------------------------------------------------- */
/* Labels                                                             */
/* ---------------------------------------------------------------- */

/*
 * One namespace for the whole module (line 10 in a SUB and in the module
 * is a Duplicate label), but a jump must stay in its procedure
 * ("Subprogram error"). Line numbers compare by value (GOTO 010 goes to
 * 10).
 */
static void labelKey(const char *name, char *out, int size)
{
    bool digits = *name != '\0';
    for (const char *p = name; *p; ++p)
        if (*p < '0' || *p > '9')
            digits = false;
    if (digits) {
        while (name[0] == '0' && name[1] != '\0')
            ++name;
    }
    upperName(out, size, name, (int)strlen(name));
}

void Sema::defineLabel(const char *label, int line, int col)
{
    char key[NAME_SIZE];
    labelKey(label, key, sizeof key);
    unsigned h = hashName(key) % LABEL_BUCKETS;
    for (Label *l = labels_[h]; l; l = l->next) {
        if (equalNames(l->name, key)) {
            error(line, col, D_DUP_LABEL);
            return;
        }
    }
    unsigned len = (unsigned)strlen(key);
    Label *l = (Label *)malloc(sizeof(Label) + len);
    if (!l) {
        error(line, col, D_OUT_OF_MEMORY);
        return;
    }
    memcpy(l->name, key, len + 1);
    l->proc = procId_;
    l->region = (unsigned short)region_;
    l->next = labels_[h];
    labels_[h] = l;

    /* Resolve the pending references to it. */
    bool wrong = false;
    LabelRef **pp = &refs_[h];
    while (*pp) {
        LabelRef *r = *pp;
        if (equalNames(r->name, key)) {
            if (r->proc == procId_ || r->proc == ANY_PROC) {
                *pp = r->next;
                checkJump(r->region, region_, (JumpKind)r->jump, r->line,
                          r->col);
                free(r);
                continue;
            }
            wrong = true;
        }
        pp = &r->next;
    }
    if (wrong)
        error(line, col, D_SUBPROGRAM_ERROR);
}

void Sema::referLabel(const char *label, int line, int col, unsigned proc,
                      JumpKind jump)
{
    char key[NAME_SIZE];
    labelKey(label, key, sizeof key);
    unsigned h = hashName(key) % LABEL_BUCKETS;
    for (Label *l = labels_[h]; l; l = l->next) {
        if (equalNames(l->name, key)) {
            if (l->proc != proc && proc != ANY_PROC)
                error(line, col, D_SUBPROGRAM_ERROR);
            else
                checkJump(region_, l->region, jump, line, col);
            return;
        }
    }
    unsigned len = (unsigned)strlen(key);
    LabelRef *r = (LabelRef *)malloc(sizeof(LabelRef) + len);
    if (!r) {
        error(line, col, D_OUT_OF_MEMORY);
        return;
    }
    memcpy(r->name, key, len + 1);
    r->proc = (unsigned short)proc;
    r->region = (unsigned short)region_;
    r->jump = (unsigned char)jump;
    r->line = line;
    r->col = col;
    r->next = refs_[h];
    refs_[h] = r;
}

/*
 * A jump cannot enter a part of a TRY, and GOTO cannot leave a TRY that has
 * a FINALLY (EXIT can); this is only known at its end.
 */
void Sema::checkJump(unsigned from, unsigned to, JumpKind jump, int line,
                     int col)
{
    if (from == to || jump == J_DATA)
        return;
    unsigned r = from;
    while (r && r != to)
        r = regions_[r].parent;
    if (r != to) {
        diag_.report(line, col, D_TRY_JUMP);
        return;
    }
    if (jump != J_GOTO)
        return;
    Leave *l = (Leave *)malloc(sizeof(Leave));
    if (!l) {
        error(line, col, D_OUT_OF_MEMORY);
        return;
    }
    l->from = (unsigned short)from;
    l->to = (unsigned short)to;
    l->line = line;
    l->col = col;
    l->next = leaves_;
    leaves_ = l;
}

unsigned Sema::newRegion(unsigned parent, unsigned group)
{
    if (nregions_ + 1 >= maxRegions_) {
        unsigned n = maxRegions_ ? maxRegions_ * 2 : 32;
        Region *p = n > 8192 ? 0 :
            (Region *)realloc(regions_, n * sizeof(Region));
        if (!p) {
            error(0, 0, D_OUT_OF_MEMORY);
            return parent;
        }
        regions_ = p;
        maxRegions_ = n;
    }
    unsigned r = ++nregions_;
    regions_[r].parent = (unsigned short)parent;
    regions_[r].group = (unsigned short)(group ? group : r);
    regions_[r].finally = false;
    return r;
}

/* TRY, CATCH, FINALLY, END TRY */
void Sema::tryStmt(Stmt *s)
{
    if (s->kind == S_TRY) {
        region_ = newRegion(region_, 0);
        return;
    }
    if (!region_)
        return;                             /* after an error */
    unsigned parent = regions_[region_].parent;
    unsigned group = regions_[region_].group;
    if (s->kind == S_END_TRY) {
        region_ = parent;
        return;
    }
    if (s->kind == S_FINALLY)
        regions_[group].finally = true;
    region_ = newRegion(parent, group);
    if (s->kind == S_CATCH)
        catchStmt(s);
}

/* CATCH v AS class: v is declared if it is not yet such a variable. */
void Sema::catchStmt(Stmt *s)
{
    if (s->list) {
        Expr *d = s->list;
        TypeRef t;
        bool as;
        if (!declType(d, t, as, false))
            return;
        if (t.base != TB_OBJECT) {
            error(d, D_OBJECT_REQUIRED);
            return;
        }
        char name[NAME_SIZE];
        upperName(name, sizeof name, d->name, (int)strlen(d->name));
        Symbol *v = scope().find(name, SK_VAR);
        if (!v || !(v->flags & SYF_AS) || !sameType(v->type, t)) {
            Stmt dim;
            memset(&dim, 0, sizeof dim);
            dim.kind = S_DIM;
            dim.kw = KW_DIM;
            dim.line = s->line;
            dim.col = s->col;
            dim.list = d;
            dimStmt(&dim);
            if (err_)
                return;
        }
        s->a = node(E_VAR, d);
        if (!s->a)
            return;
        s->a->name = d->name;
        s->a->type = operand(s->a);
    }
    if (!err_ && s->b)
        condition(s->b);
}

/* Labels never defined, in source order. */
void Sema::finish()
{
    for (Leave *l = leaves_; l; l = l->next)
        for (unsigned r = l->from; r != l->to; r = regions_[r].parent)
            if (regions_[regions_[r].group].finally) {
                diag_.report(l->line, l->col, D_TRY_JUMP);
                break;
            }
    for (;;) {
        LabelRef **best = 0;
        for (int b = 0; b < LABEL_BUCKETS; ++b) {
            for (LabelRef **pp = &refs_[b]; *pp; pp = &(*pp)->next) {
                LabelRef *r = *pp;
                if (!best || r->line < (*best)->line ||
                    (r->line == (*best)->line && r->col < (*best)->col))
                    best = pp;
            }
        }
        if (!best)
            break;
        LabelRef *r = *best;
        *best = r->next;
        diag_.report(r->line, r->col, D_LABEL_NOT_DEF, r->name);
        free(r);
    }
}

} // namespace b16
