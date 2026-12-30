/*
 * DBG16 - variables (see vars.h).
 */
#include "vars.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "eval.h"
#include "../common/platform.h"

namespace b16 {

static const char NOT_FOUND[] = "No such variable here";
static const char NO_ELEMENT[] = "No such element";
static const char MISMATCH[] = "Type mismatch";
static const char OVERFLOW[] = "Overflow";

enum { MAX_ITEMS = 200, MAX_TEXT = 200 };

/* Array descriptor (see the wiki page "Code Generation") */
enum { AD_SEG = 2, AD_DIMS = 8, AD_FLAGS = 9, AD_ESIZE = 12, AD_BOUNDS = 14 };
enum { AF_STATIC = 0x40, AF_STRING = 0x80 };

Vars::Vars(Engine &e)
    : e_(e), d_(e.info()), nextKnown_(0), flagsOf_(0xFFFF), flags_(0),
      class_(0), left_(0), maxText_(MAX_TEXT)
{
    memset(known_, 0, sizeof known_);
    work_ = (Var *)malloc(sizeof(Var));
    source_ = (Var *)malloc(sizeof(Var));
    field_ = (Var *)malloc(sizeof(Var));
    slots_ = (Var *)malloc(SLOTS * sizeof(Var));
    used_ = 0;
    eval_ = 0;
    tracker = 0;
    framed = false;
    memset(found_, 0, sizeof found_);
    memset(elements_, 0, sizeof elements_);
    nextFound_ = nextElement_ = 0;
    meProc_ = 0;
}

Vars::~Vars()
{
    free(work_);
    free(source_);
    free(field_);
    free(slots_);
}

static void copyName(char *to, const char *from)
{
    strncpy(to, from, 41);
    to[41] = '\0';
}

U16 Vars::word(U16 seg, U16 off)
{
    note(seg, off, 2);
    return Target::wordAt(seg, off);
}

void Vars::read(U16 seg, U16 off, U8 *to, unsigned n)
{
    note(seg, off, (U16)n);
    while (n--)
        *to++ = Target::byteAt(seg, off++);
}

static void write(U16 seg, U16 off, const U8 *from, unsigned n)
{
    while (n--)
        Target::poke(seg, off++, *from++);
}

/* ------------------------------------------------------------------ */
/* Types */

unsigned Vars::moduleFlags(U16 module)
{
    if (flagsOf_ != module) {
        flags_ = 0;
        flagsOf_ = module;
        if (d_.module(module) && d_.next(r_) && r_.tag == DBG_MODULE) {
            r_.word();
            r_.word();
            r_.byte();
            flags_ = (U16)r_.word();
        }
    }
    return flags_;
}

/* Finds a TYPE or a CLASS: next() then gives its elements */
bool Vars::type(U16 module, int tag, U16 number)
{
    int i;
    if (!d_.module(module))
        return false;
    for (i = 0; i < KNOWN; ++i)
        if (known_[i].tag == tag && known_[i].module == module &&
            known_[i].number == number) {
            d_.back(known_[i].at);
            break;
        }
    for (;;) {
        unsigned long at = d_.mark();
        if (!d_.next(r_))
            return false;
        if (r_.tag != tag || r_.word() != number)
            continue;
        if (i == KNOWN) {
            Known &k = known_[nextKnown_];
            nextKnown_ = (nextKnown_ + 1) % KNOWN;
            k.at = at;
            k.tag = (U8)tag;
            k.module = module;
            k.number = number;
            k.size = 0;
        }
        base_ = tag == DBG_CLASS ? (U16)r_.word() : 0;
        size_ = (U16)r_.word();
        copyName(typeName_, r_.rest());
        for (i = 0; i < KNOWN; ++i)
            if (known_[i].at == at)
                known_[i].size = size_;
        return true;
    }
}

/* The class of an object, whatever the type of the variable */
bool Vars::classOf(U16 object, U16 &module, U16 &number)
{
    U16 c = word(e_.dgroup(), object);
    if (!c)
        return false;
    if (c != class_) {
        bool found = false;
        for (U16 m = 0; m < d_.modules() && !found; ++m) {
            if (!d_.module(m))
                return false;
            while (!found && d_.next(r_)) {
                if (r_.tag != DBG_CLASSAT)
                    continue;
                U16 seg = (U16)r_.word(), off = (U16)r_.word();
                if (e_.abs(seg) != e_.dgroup() || off != c)
                    continue;
                class_ = c;
                classModule_ = m;
                classNumber_ = (U16)r_.word();
                found = true;
            }
        }
        if (!found)
            return false;
    }
    module = classModule_;
    number = classNumber_;
    return true;
}

/* Where the objects of a class point to; 0: not in the program. The class
   may be defined in another module (DECLARE CLASS) */
U16 Vars::classAt(U16 module, U16 number)
{
    char name[42];
    if (!type(module, DBG_CLASS, number))
        return 0;
    strcpy(name, typeName_);
    return findClassAt(name);
}

U16 Vars::findClassAt(const char *name)
{
    for (U16 m = 0; m < d_.modules(); ++m) {
        if (!d_.module(m))
            break;
        while (d_.next(r_)) {
            if (r_.tag != DBG_CLASSAT)
                continue;
            unsigned long at = d_.mark();
            r_.word();
            U16 off = (U16)r_.word();
            if (type(m, DBG_CLASS, (U16)r_.word()) &&
                strcmp(typeName_, name) == 0)
                return off;
            d_.module(m);
            d_.back(at);
        }
    }
    return 0;
}

/* The same for a name that the module knows (also of an interface that is
   only declared there); 0: none */
U16 Vars::classNamed(U16 module, const char *name)
{
    if (!d_.module(module))
        return 0;
    while (d_.next(r_))
        if (r_.tag == DBG_CLASS) {
            r_.pos = 6;
            if (strcmp(r_.rest(), name) == 0)
                return findClassAt(name);
        }
    return 0;
}

unsigned Vars::sizeOf(U16 module, TypeRef t)
{
    int i;
    switch (t.base) {
    case TB_INTEGER: case TB_OBJECT:
        return 2;
    case TB_LONG: case TB_SINGLE: case TB_STRING:
        return 4;
    case TB_FIXSTR:
        return t.arg;
    case TB_RECORD:
        for (i = 0; i < KNOWN; ++i)
            if (known_[i].tag == DBG_TYPE && known_[i].size &&
                known_[i].module == module && known_[i].number == t.arg)
                return known_[i].size;
        return type(module, DBG_TYPE, t.arg) ? size_ : 0;
    default:
        return 8;
    }
}

/* ------------------------------------------------------------------ */
/* Finding */

/* next() then gives the variables of the procedure of f, up to
   DBG_ENDPROC */
bool Vars::enterProc(const Frame &f)
{
    if (!f.proc || !f.module || !d_.module(e_.map().number(f.module)))
        return false;
    while (d_.next(r_))
        if (r_.tag == DBG_PROC) {
            U16 seg = (U16)r_.word();
            if (seg == f.proc->seg && r_.word() == f.proc->off)
                return true;
        }
    return false;
}

/* The variable of the record r_. False: it is not one */
bool Vars::fromRecord(const Frame &f, Var &v)
{
    int tag = r_.tag, i;
    unsigned char n[8];
    r_.pos = 0;
    v.kind = V_PLACE;
    v.flags = 0;
    v.fixed = v.array = v.descriptor = false;
    v.module = (U16)e_.map().number(f.module);
    v.seg = v.off = 0;
    if (tag == DBG_VARAT || tag == DBG_ARRAYAT || tag == DBG_STATICARRAY) {
        v.seg = e_.abs((U16)r_.word());
        v.off = (U16)r_.word();
        tag &= ~DBG_ADDR;
    }
    if (tag != DBG_CONST && tag != DBG_VAR && tag != DBG_ARRAY &&
        tag != (DBG_STATICARRAY & ~DBG_ADDR) && tag != DBG_SHARED)
        return false;
    v.type.base = (unsigned char)r_.byte();
    v.type.arg = (unsigned short)r_.word();
    if (tag == DBG_CONST) {
        v.kind = V_CONST;
        copyName(v.name, r_.rest());
        r_.pos += strlen(r_.rest()) + 1;
        v.len = 0;
        while (r_.pos < r_.len)
            v.data[v.len++] = (U8)r_.byte();
        if (v.type.base == TB_SINGLE || v.type.base == TB_INTEGER ||
            v.type.base == TB_LONG) {
            /* kept as 8 bytes: whole numbers only lose the high ones */
            if (v.type.base == TB_SINGLE) {
                Number x;
                toNumber(TB_DOUBLE, v.data, x);
                fromNumber(x, TB_SINGLE, n);
                memcpy(v.data, n, 4);
            }
        }
        return true;
    }
    if (tag == DBG_SHARED) {
        v.kind = V_SHARED;
        v.array = r_.byte() != 0;
        copyName(v.name, r_.rest());
        return true;
    }
    v.flags = (U8)r_.byte();
    if (tag == (DBG_STATICARRAY & ~DBG_ADDR)) {
        v.array = true;
        v.dims = (U8)r_.byte();
        for (i = 0; i < v.dims && i < Var::DIMS; ++i) {
            v.lower[i] = (U16)r_.word();
            v.count[i] = (U16)r_.word();
        }
        copyName(v.name, r_.rest());
        return true;
    }
    int storage = r_.byte();
    U16 disp = (U16)r_.word();
    if (tag == DBG_ARRAY) {
        v.array = v.descriptor = true;
        v.dims = (U8)r_.byte();
    }
    copyName(v.name, r_.rest());
    if (storage == DST_NONE) {
        v.kind = V_NEVER;
    } else if (storage != DST_STATIC) {
        framed = true;
        if (!f.bp) {
            v.kind = V_LOST;
            return true;
        }
        v.seg = e_.dgroup();
        v.off = (U16)(f.bp + disp);
        if (storage == DST_POINTER)
            v.off = word(v.seg, v.off);
    }
    return true;
}

static char suffixOf(int base)
{
    static const char s[] = "%&!#@$";
    return base >= TB_INTEGER && base <= TB_STRING ? s[base - TB_INTEGER]
                                                   : '\0';
}

static bool suits(int base, char suffix)
{
    return !suffix || suffixOf(base) == suffix ||
           (suffix == '$' && base == TB_FIXSTR);
}

/* ME: the last argument of a method */
bool Vars::me(const Frame &f, Var &v)
{
    char name[42];
    if (!f.proc || !(f.proc->flags & DPF_METHOD) || !f.module)
        return false;
    if (f.proc != meProc_) {
        copyName(name, f.proc->name);
        char *dot = strchr(name, '.');
        if (!dot)
            return false;
        *dot = '\0';
        meModule_ = (U16)e_.map().number(f.module);
        if (!d_.module(meModule_))
            return false;
        for (;;) {
            if (!d_.next(r_))
                return false;
            if (r_.tag != DBG_CLASS)
                continue;
            meType_ = makeType(TB_OBJECT, r_.word());
            r_.word();
            r_.word();
            if (strcmp(r_.rest(), name) == 0)
                break;
        }
        meProc_ = f.proc;
    }
    framed = true;
    strcpy(v.name, "ME");
    v.type = meType_;
    v.kind = f.bp ? V_PLACE : V_LOST;
    v.flags = DVF_AS;
    v.fixed = true;
    v.array = v.descriptor = false;
    v.module = meModule_;
    v.seg = e_.dgroup();
    v.off = (U16)(f.bp + 6);
    return true;
}

/* While names are searched, nothing is noted */
struct Quiet {
    Tracker *&at;
    Tracker *was;
    Quiet(Tracker *&t) : at(t), was(t) { t = 0; }
    ~Quiet() { at = was; }
};

/* The variable called name in f. The order is BASIC's: the procedure's own,
   the fields of ME, the shared ones of the module level */
const char *Vars::lookup(const char *name, char suffix, bool array,
                         bool global, const Frame &f, Var &v)
{
    static char msg[90];
    if (!f.module)
        return "No debugging information here";
    unsigned long at, found = 0;
    int count = 0;
    TypeRef shared = makeType(TB_NONE);
    bool all = global || !f.proc || f.proc->kind == DPK_DEFFN;
    bool small = strlen(name) < SHORT;
    int i;
    for (i = 0; small && i < CACHE; ++i) {
        const Found &c = found_[i];
        if (c.module != f.module || c.proc != f.proc || c.array != array ||
            c.global != global || c.suffix != suffix ||
            strcmp(c.name, name) != 0)
            continue;
        if (c.field)
            return me(f, v) ? member(v, name, suffix) : NOT_FOUND;
        r_.tag = c.tag;
        r_.len = c.len;
        memcpy(r_.data, c.data, c.len + 1);
        fromRecord(f, v);
        return 0;
    }
    Found &keep = found_[nextFound_];
    Quiet quiet(tracker);
    bool wasFramed = framed;            /* (most of what is read below is
                                           not the one) */
    if (!global && enterProc(f)) {
        for (;;) {
            at = d_.mark();
            if (!d_.next(r_) || r_.tag == DBG_ENDPROC)
                break;
            if (!fromRecord(f, v) || v.array != array ||
                strcmp(v.name, name) != 0 || !suits(v.type.base, suffix))
                continue;
            if (v.kind == V_SHARED)
                shared = v.type;
            else
                found = at;
            ++count;
        }
        framed = wasFramed;
        if (!count && me(f, v)) {
            if (!array && !suffix && strcmp(name, "ME") == 0)
                return 0;
            if (v.kind == V_PLACE) {
                const char *err = member(v, name, suffix);
                if (!err && v.array == array) {
                    if (small) {
                        strcpy(keep.name, name);
                        keep.suffix = suffix;
                        keep.array = array;
                        keep.global = global;
                        keep.field = true;
                        keep.proc = f.proc;
                        keep.module = f.module;
                        nextFound_ = (nextFound_ + 1) % CACHE;
                    }
                    return 0;
                }
            }
            framed = wasFramed;
        }
    }
    if (!found) {
        count = 0;
        if (!d_.module(e_.map().number(f.module)))
            return NOT_FOUND;
        bool inside = false;
        for (;;) {
            at = d_.mark();
            if (!d_.next(r_))
                break;
            if (r_.tag == DBG_PROC)
                inside = true;
            else if (r_.tag == DBG_ENDPROC)
                inside = false;
            if (inside || !fromRecord(f, v) || v.array != array ||
                strcmp(v.name, name) != 0 || !suits(v.type.base, suffix))
                continue;
            if (shared.base != TB_NONE
                    ? !sameType(shared, v.type)
                    : !all && v.kind != V_CONST && !(v.flags & DVF_SHARED))
                continue;
            found = at;
            ++count;
        }
    }
    if (!count)
        return NOT_FOUND;
    if (count > 1) {
        sprintf(msg, "Several variables %s: add %% & ! # @ or $", name);
        return msg;
    }
    d_.module(e_.map().number(f.module));
    d_.back(found);
    d_.next(r_);
    if (small && r_.len < sizeof keep.data) {
        strcpy(keep.name, name);
        keep.suffix = suffix;
        keep.array = array;
        keep.global = global;
        keep.field = false;
        keep.proc = f.proc;
        keep.module = f.module;
        keep.tag = r_.tag;
        keep.len = r_.len;
        memcpy(keep.data, r_.data, r_.len + 1);
        nextFound_ = (nextFound_ + 1) % CACHE;
    }
    framed = wasFramed;
    fromRecord(f, v);
    return 0;
}

/* v (a record or an object) becomes its element */
const char *Vars::member(Var &v, const char *name, char suffix)
{
    U16 module = v.module, number = v.type.arg, off = v.off, seg = v.seg;
    int tag = DBG_TYPE, elem = DBG_ELEM;
    if (v.kind != V_PLACE)
        return v.kind == V_NEVER ? "This variable is never used"
                                 : "Not available here";
    if (v.type.base == TB_OBJECT) {
        off = word(seg, off);
        if (!off)
            return "The object is NOTHING";
        seg = e_.dgroup();
        tag = DBG_CLASS;
        elem = DBG_FIELD;
        if (!classOf(off, module, number))
            return "Not an object";
    } else if (v.type.base != TB_RECORD) {
        return "Not a record or an object";
    }
    Element &c = elements_[nextElement_];
    const Element *e = 0;
    bool small = strlen(name) < SHORT;
    for (int i = 0; small && i < CACHE && !e; ++i) {
        const Element &k = elements_[i];
        if (k.tag == tag && k.module == module && k.number == number &&
            k.suffix == suffix && strcmp(k.name, name) == 0)
            e = &k;
    }
    static Element big;                 /* a long name */
    U16 first = number;
    while (!e && type(module, tag, number)) {
        U16 base = base_;
        while (d_.next(r_) && r_.tag == elem) {
            TypeRef t;
            t.base = (unsigned char)r_.byte();
            t.arg = (unsigned short)r_.word();
            U16 disp = (U16)r_.word();
            U8 dims = elem == DBG_FIELD ? (U8)r_.byte() : 0;
            if (strcmp(r_.rest(), name) != 0 || !suits(t.base, suffix))
                continue;
            Element &to = small ? c : big;
            if (small) {
                strcpy(to.name, name);
                nextElement_ = (nextElement_ + 1) % CACHE;
            }
            to.suffix = suffix;
            to.tag = (U8)tag;
            to.module = module;
            to.number = first;
            to.type = t;
            to.disp = disp;
            to.dims = dims;
            e = &to;
            break;
        }
        if (!base)
            break;
        number = base;
    }
    if (!e)
        return NO_ELEMENT;
    copyName(v.name, name);
    v.kind = V_PLACE;
    v.flags = DVF_AS;
    v.fixed = false;
    v.module = module;
    v.type = e->type;
    v.seg = seg;
    v.off = (U16)(off + e->disp);
    v.array = v.descriptor = e->dims != 0;
    v.dims = e->dims;
    return 0;
}

/* The dimensions of an array, from its descriptor if it has one: then
   seg:off is its first element */
const char *Vars::bounds(Var &v)
{
    int i;
    if (v.kind != V_PLACE)
        return v.kind == V_NEVER ? "This array is never used"
                                 : "Not available here";
    v.rowMajor = (moduleFlags(v.module) & DMF_ROWMAJOR) != 0;
    if (!v.descriptor) {
        v.esize = (U16)sizeOf(v.module, v.type);
        return 0;
    }
    U16 s = v.seg, d = v.off;
    U8 flags = Target::byteAt(s, (U16)(d + AD_FLAGS));
    v.dims = Target::byteAt(s, (U16)(d + AD_DIMS));
    v.seg = word(s, (U16)(d + AD_SEG));
    v.off = word(s, d);
    v.esize = word(s, (U16)(d + AD_ESIZE));
    if ((!v.seg && !(flags & AF_STATIC)) || !v.dims || v.dims > Var::DIMS)
        return "The array is not dimensioned";
    if (flags & (AF_STATIC | AF_STRING))
        v.seg = e_.dgroup();
    v.descriptor = false;
    for (i = 0; i < v.dims; ++i) {
        U16 at = (U16)(d + AD_BOUNDS + 4 * (v.dims - 1 - i));
        v.count[i] = word(s, at);
        v.lower[i] = word(s, (U16)(at + 2));
    }
    return 0;
}

/* seg:off + n, wherever it is (arrays over 64 KB) */
static void advance(U16 &seg, U16 &off, unsigned long n)
{
    n += off;
    if (n > 0xFFFFUL) {
        seg = (U16)(seg + (n >> 4));
        n &= 15;
    }
    off = (U16)n;
}

const char *Vars::element(Var &v, const long *subs, int n)
{
    unsigned long at = 0;
    if (n != v.dims)
        return "Wrong number of dimensions";
    for (int i = n - 1; i >= 0; --i) {
        long k = subs[v.rowMajor ? n - 1 - i : i] - (short)v.lower[i];
        if (k < 0 || k >= (long)v.count[i])
            return "Subscript out of range";
        at = at * v.count[i] + k;
    }
    advance(v.seg, v.off, at * v.esize);
    v.array = false;
    return 0;
}

/* p: after "(". v is an array: its element, or all of it for "()" */
const char *Vars::subscripts(const char *&p, const Frame &f, Var &v)
{
    enum { MAX = 8 };
    long subs[MAX];
    int n = 0;
    blanks(p);
    if (*p == ')') {
        ++p;
        return 0;
    }
    for (;;) {
        const char *err = eval_->whole(p, f, subs[n]);
        if (err)
            return err;
        ++n;
        blanks(p);
        if (*p == ',' && n < MAX) {
            ++p;
            continue;
        }
        if (*p != ')')
            return *p == ',' ? "Too many subscripts" : NO_PAREN;
        ++p;
        break;
    }
    const char *err = bounds(v);
    return err ? err : element(v, subs, n);
}

/* A name (letters, digits; and periods, if dots) and its type suffix */
bool getName(const char *&p, char *name, char &suffix, bool dots)
{
    int n = 0;
    if (!isalpha((unsigned char)*p))
        return false;
    while (isalnum((unsigned char)*p) || *p == '_' || (dots && *p == '.')) {
        if (n == 41)
            return false;
        name[n++] = (char)toupper((unsigned char)*p++);
    }
    name[n] = '\0';
    suffix = '\0';
    if (*p && strchr("%&!#@$", *p))
        suffix = *p++;
    return true;
}

const char *Vars::find(const char *&p, const Frame &f, Var &v)
{
    char name[42], suffix;
    const char *err, *start;
    if (!ready())
        return "Out of memory";
    blanks(p);
    bool global = p[0] == ':' && p[1] == ':';
    if (global)
        p += 2;
    start = p;
    if (!getName(p, name, suffix, true))
        return "Not a variable";
    /* a name may have periods: the longest one that exists */
    for (;;) {
        const char *q = p;
        blanks(q);
        err = lookup(name, suffix, *q == '(', global, f, v);
        if (err == NOT_FOUND && *q != '(')
            err = lookup(name, suffix, true, global, f, v);
        char *dot = strrchr(name, '.');
        if (err != NOT_FOUND || !dot)
            break;
        *dot = '\0';
        suffix = '\0';
        p = start + strlen(name);
    }
    if (err) {
        if (err == NOT_FOUND)
            p = start;
        return err;
    }
    return follow(p, f, v);
}

bool Vars::missing(const char *err, bool &first)
{
    first = err == NOT_FOUND;
    return first || err == NO_ELEMENT;
}

const char *Vars::follow(const char *&p, const Frame &f, Var &v)
{
    char name[42], suffix;
    const char *err;
    for (;;) {
        const char *q = p;
        blanks(q);
        if (v.array) {
            p = q;
            if (*p != '(')
                return 0;
            ++p;
            if ((err = subscripts(p, f, v)) != 0)
                return err;
            if (v.array)
                return 0;
        } else if (*p == '.') {
            const char *at = ++p;
            if (!getName(p, name, suffix, false))
                return "Not understood: a name is missing after .";
            if ((err = member(v, name, suffix)) != 0) {
                if (err == NO_ELEMENT && v.type.base == TB_OBJECT)
                    p = at;
                return err;
            }
        } else {
            return 0;
        }
    }
}

bool Vars::result(const Frame &f, Var &v)
{
    if (!enterProc(f))
        return false;
    while (d_.next(r_) && r_.tag != DBG_ENDPROC)
        if (fromRecord(f, v) && (v.flags & DVF_RESULT) && v.kind == V_PLACE)
            return true;
    return false;
}

/* ------------------------------------------------------------------ */
/* Text */

/* False: enough has been written ("..." is there) */
bool Vars::spend(Sink &out)
{
    if (left_ < 0)
        return false;
    if (left_-- == 0) {
        out.put("...");
        return false;
    }
    return true;
}

/* As BASIC would write it: "a" + CHR$(9) + "b" */
void Vars::text(U16 seg, U16 off, const U8 *data, U16 len, Sink &out)
{
    char buf[50];
    int n = 0;
    bool open = false;
    U16 i;
    if (!len)
        out.put("\"\"");
    for (i = 0; i < len && i < (U16)maxText_; ++i) {
        U8 c = data ? data[i] : Target::byteAt(seg, (U16)(off + i));
        bool plain = c >= ' ' && c != '"' && c != 127;
        if (n > 20) {
            buf[n] = '\0';
            out.put(buf);
            n = 0;
        }
        if (plain != open) {
            if (open)
                buf[n++] = '"';
            if (i)
                n += sprintf(buf + n, " + ");
            if (plain)
                buf[n++] = '"';
            open = plain;
        } else if (!plain && i) {
            n += sprintf(buf + n, " + ");
        }
        if (plain) {
            buf[n++] = (char)c;
            continue;
        }
        U16 k = 1;
        while (i + k < len && c == (data ? data[i + k]
                               : Target::byteAt(seg, (U16)(off + i + k))))
            ++k;
        if (k > 2) {
            n += sprintf(buf + n, "STRING$(%u, %u)", k, c);
            i += k - 1;
        } else {
            n += sprintf(buf + n, "CHR$(%u)", c);
        }
    }
    if (open)
        buf[n++] = '"';
    buf[n] = '\0';
    out.put(buf);
    if (i < len)
        out.put("...");
}

/* The elements of the record or object at seg:off (type() was called): its
   own; those of the base class are written before */
void Vars::body(U16 module, U16 seg, U16 off, int depth, bool &first,
                Sink &out)
{
    U16 base = base_;
    int tag = r_.tag, elem = tag == DBG_CLASS ? DBG_FIELD : DBG_ELEM;
    if (base) {
        unsigned long at = d_.mark();
        if (type(module, tag, base))
            body(module, seg, off, depth, first, out);
        d_.module(module);
        d_.back(at);
    }
    while (d_.next(r_) && r_.tag == elem) {
        unsigned long at = d_.mark();
        char name[42];
        TypeRef t;
        t.base = (unsigned char)r_.byte();
        t.arg = (unsigned short)r_.word();
        U16 disp = (U16)(off + r_.word());
        U8 dims = elem == DBG_FIELD ? (U8)r_.byte() : 0;
        copyName(name, r_.rest());
        if (!first)
            out.put(", ");
        first = false;
        if (dims) {
            Var &v = *field_;         /* (never two at a time) */
            v.kind = V_PLACE;
            v.module = module;
            v.type = t;
            v.seg = seg;
            v.off = disp;
            v.array = v.descriptor = true;
            showLine(v, name, depth + 1, out);
        } else {
            out.put(name);
            out.put(" = ");
            item(module, t, seg, disp, depth + 1, out);
        }
        if (left_ < 0)
            return;
        d_.module(module);
        d_.back(at);
    }
}

void Vars::item(U16 module, TypeRef t, U16 seg, U16 off, int depth,
                Sink &out)
{
    U8 b[8];
    char buf[NUMBER_TEXT];
    bool first = true;
    if (!spend(out))
        return;
    switch (t.base) {
    case TB_STRING:
        if (moduleFlags(module) & DMF_FARSTR)
            out.put("(far string)");
        else
            text(e_.dgroup(), word(seg, (U16)(off + 2)), 0, word(seg, off),
                 out);
        break;
    case TB_FIXSTR:
        text(seg, off, 0, t.arg, out);
        break;
    case TB_RECORD:
        out.put("{");
        if (type(module, DBG_TYPE, t.arg))
            body(module, seg, off, depth, first, out);
        out.put("}");
        break;
    case TB_OBJECT: {
        U16 o = word(seg, off), number;
        if (!o) {
            out.put("NOTHING");
        } else if (!classOf(o, module, number) ||
                   !type(module, DBG_CLASS, number)) {
            out.put("(not an object)");
        } else {
            out.put(typeName_);
            out.put(depth ? " {...}" : " {");
            if (!depth) {
                body(module, e_.dgroup(), o, depth, first, out);
                out.put("}");
            }
        }
        break;
    }
    default:
        read(seg, off, b, sizeof b);
        numberText(t.base, b, buf);
        out.put(buf);
        break;
    }
}

/* {...} for the subscript dim, in the order of the source */
void Vars::elements(const Var &v, int dim, int depth, Sink &out)
{
    int i, k = v.rowMajor ? v.dims - 1 - dim : dim;
    out.put("{");
    for (index_[k] = 0; index_[k] < v.count[k]; ++index_[k]) {
        if (index_[k])
            out.put(", ");
        if (dim + 1 < v.dims) {
            elements(v, dim + 1, depth, out);
        } else {
            unsigned long at = 0;
            U16 seg = v.seg, off = v.off;
            for (i = v.dims - 1; i >= 0; --i)
                at = at * v.count[i] + index_[i];
            advance(seg, off, at * v.esize);
            item(v.module, v.type, seg, off, depth + 1, out);
        }
        if (left_ < 0)
            break;
    }
    out.put("}");
}

/* "(1 TO 3, 0 TO 2) = " */
void Vars::showLimits(Var &v, Sink &out)
{
    char buf[24];
    for (int i = 0; i < v.dims; ++i) {
        int k = v.rowMajor ? v.dims - 1 - i : i;
        short low = (short)v.lower[k];
        sprintf(buf, "%s%d TO %ld", i ? ", " : "(", low,
                low + (long)v.count[k] - 1);
        out.put(buf);
    }
    out.put(") = ");
}

/* (changes v) */
void Vars::showLine(Var &v, const char *name, int depth, Sink &out)
{
    out.put(name);
    if (v.array) {
        const char *err = bounds(v);
        if (err) {
            out.put(v.kind == V_NEVER ? "() = (never used)"
                  : v.kind == V_LOST ? "() = (not available)"
                                     : "() = (not dimensioned)");
            return;
        }
        showLimits(v, out);
        elements(v, 0, depth, out);
        return;
    }
    out.put(" = ");
    if (v.kind == V_NEVER) {
        out.put("(never used)");
    } else if (v.kind == V_LOST) {
        out.put("(not available)");
    } else if (v.kind == V_CONST) {
        char buf[NUMBER_TEXT];
        if (isStringType(v.type.base)) {
            text(0, 0, v.data, v.len, out);
        } else {
            numberText(v.type.base, v.data, buf);
            out.put(buf);
        }
    } else {
        item(v.module, v.type, v.seg, v.off, depth, out);
    }
}

void Vars::line(const Var &v, const char *name, Sink &out)
{
    left_ = MAX_ITEMS;
    maxText_ = MAX_TEXT;
    *work_ = v;
    showLine(*work_, name, 0, out);
}

void Vars::show(const Val &x, Sink &out)
{
    U8 b[8];
    char buf[NUMBER_TEXT];
    TypeRef t;
    left_ = MAX_ITEMS;
    maxText_ = MAX_TEXT;
    t.base = x.base;
    t.arg = x.arg;
    if (isStringType(x.base)) {
        text(0, 0, x.s, x.len, out);
    } else if (isNumeric(x.base)) {
        const char *err = toBytes(x, x.base, b);
        if (!err)
            numberText(x.base, b, buf);
        out.put(err ? err : buf);
    } else if (x.base == TB_OBJECT) {
        /* (item() reads its address wherever it is) */
        const U8 *at = (const U8 *)&x.object;
        item(x.module, t, (U16)((unsigned long)at >> 16),
             (U16)(unsigned long)at, 0, out);
    } else if (x.base == TB_RECORD && !x.array) {
        item(x.module, t, x.seg, x.off, 0, out);
    } else {
        out.put("(nothing)");
    }
}

/* The parameters of a procedure in the order of its arguments: their
   number, -1 if it is not known */
int Vars::params(const Proc *q, Param *list, int max, TypeRef &result)
{
    Frame f;
    int n = 0, i;
    f.proc = q;
    f.module = e_.map().moduleAt(q->seg, q->off);
    if (!enterProc(f))
        return -1;
    r_.pos = 8;
    result.base = (unsigned char)r_.byte();
    result.arg = (unsigned short)r_.word();
    while (d_.next(r_) && r_.tag != DBG_ENDPROC) {
        int tag = r_.tag & ~DBG_ADDR;
        if (tag != DBG_VAR && tag != DBG_ARRAY)
            continue;
        Param p;
        p.seg = p.off = 0;
        if (r_.tag & DBG_ADDR) {
            p.seg = e_.abs((U16)r_.word());
            p.off = (U16)r_.word();
        }
        p.array = tag == DBG_ARRAY;
        p.type.base = (unsigned char)r_.byte();
        p.type.arg = (unsigned short)r_.word();
        p.flags = (U8)r_.byte();
        p.storage = (U8)r_.byte();
        if (!(p.flags & DVF_PARAM))
            continue;
        if (n == max || p.storage == DST_NONE)
            return -1;
        if (p.storage != DST_STATIC)
            p.off = (U16)r_.word();
        /* the first one is the highest in a frame; the lowest of a DEF FN */
        for (i = n++; i > 0 && (p.storage == DST_STATIC
                                ? list[i - 1].off > p.off
                                : list[i - 1].off < p.off); --i)
            list[i] = list[i - 1];
        list[i] = p;
    }
    return n;
}

static void fullName(const Var &v, char *buf)
{
    strcpy(buf, v.name);
    char s = v.flags & DVF_AS ? '\0' : suffixOf(v.type.base);
    size_t n = strlen(buf);
    buf[n] = s;
    buf[n + 1] = '\0';
}

/* The variables in the order of their names. There is no memory to keep all
   names, since the program may have taken it: a few of them at a time. */
struct Entry {
    unsigned long at;
    char name[42];
};

static int order(const Entry &a, const Entry &b)
{
    int c = strcmp(a.name, b.name);
    return c ? c : a.at < b.at ? -1 : a.at > b.at;
}

void Vars::list(const Frame &f, bool module, Sink &out)
{
    enum { MAX = 16 };
    static Entry list[MAX], last;
    char name[44];
    int n, i;
    bool any = false;
    if (!ready() || !f.module) {
        out.put("No debugging information here\n");
        return;
    }
    module = module || !f.proc;
    U16 number = (U16)e_.map().number(f.module);
    if (!module && me(f, *source_)) {
        line(*source_, "ME", out);
        out.put("\n");
        any = true;
    }
    last.name[0] = '\0';
    last.at = 0;
    do {
        bool inside = false;
        n = 0;
        if (module ? d_.module(number) : enterProc(f))
            for (;;) {
                Entry x;
                x.at = d_.mark();
                if (!d_.next(r_) || (!module && r_.tag == DBG_ENDPROC))
                    break;
                if (r_.tag == DBG_PROC)
                    inside = true;
                else if (r_.tag == DBG_ENDPROC)
                    inside = false;
                if (inside || !fromRecord(f, *source_) ||
                    source_->kind == V_NEVER || source_->kind == V_SHARED ||
                    source_->kind == V_CONST)
                    continue;
                strcpy(x.name, source_->name);
                if (order(x, last) <= 0 ||
                    (n == MAX && order(x, list[MAX - 1]) >= 0))
                    continue;
                if (n < MAX)
                    ++n;
                for (i = n - 1; i > 0 && order(x, list[i - 1]) < 0; --i)
                    list[i] = list[i - 1];
                list[i] = x;
            }
        for (i = 0; i < n; ++i) {
            d_.module(number);
            d_.back(list[i].at);
            d_.next(r_);
            fromRecord(f, *source_);
            fullName(*source_, name);
            line(*source_, name, out);
            out.put("\n");
            last = list[i];
            any = true;
        }
    } while (n == MAX);
    if (!any)
        out.put("No variables\n");
}

void Vars::params(const Frame &f, Sink &out)
{
    enum { MAX = 20 };
    unsigned long at[MAX];
    U16 where[MAX];
    char name[44];
    int n = 0, i, k;
    if (!ready() || !enterProc(f))
        return;
    U16 number = (U16)e_.map().number(f.module);
    for (;;) {
        unsigned long m = d_.mark();
        if (!d_.next(r_) || r_.tag == DBG_ENDPROC)
            break;
        if ((r_.tag != DBG_VAR && r_.tag != DBG_ARRAY) || n == MAX)
            continue;
        r_.pos = 3;
        if (!(r_.byte() & DVF_PARAM))
            continue;
        if (r_.byte() == DST_NONE)
            continue;
        /* the first one is the highest in the frame */
        U16 disp = (U16)r_.word();
        for (i = n++; i > 0 && where[i - 1] < disp; --i) {
            where[i] = where[i - 1];
            at[i] = at[i - 1];
        }
        where[i] = disp;
        at[i] = m;
    }
    if (!n)
        return;
    out.put(" (");
    for (k = 0; k < n; ++k) {
        d_.module(number);
        d_.back(at[k]);
        d_.next(r_);
        fromRecord(f, *source_);
        fullName(*source_, name);
        if (k)
            out.put(", ");
        if (source_->array) {
            out.put(name);
            out.put("()");
            continue;
        }
        left_ = 6;
        maxText_ = 30;
        *work_ = *source_;
        showLine(*work_, name, 1, out);
    }
    out.put(")");
}

/* ------------------------------------------------------------------ */
/* Changing */

/* The runtime gives the string its characters */
const char *Vars::setString(const Var &v, const U8 *s, U16 len)
{
    U16 dg = e_.dgroup();
    if (moduleFlags(v.module) & DMF_FARSTR)
        return "Far strings cannot be changed";
    U16 at = e_.scratch(4 + len);
    if (!e_.atStmt())
        return "Not possible inside a statement";
    if (!at)
        return "Not enough stack for this string";
    U8 d[4];
    d[0] = (U8)len;
    d[1] = (U8)(len >> 8);
    d[2] = (U8)(at + 4);
    d[3] = (U8)((at + 4) >> 8);
    write(dg, at, d, 4);
    write(dg, (U16)(at + 4), s, len);
    U16 args[2];
    args[0] = at;
    args[1] = v.off;
    return e_.call("B$SASS", args, 2, at);
}

const char *Vars::setObject(const Var &v, U16 object)
{
    U16 dg = e_.dgroup();
    if (!e_.atStmt())
        return "Not possible inside a statement";
    if (object) {
        U16 wanted = classAt(v.module, v.type.arg), c = word(dg, object);
        while (c && c != wanted)
            c = word(dg, (U16)(c + 2));         /* its base class */
        if (!c)
            return MISMATCH;
    }
    U16 args[3];
    args[0] = object;
    args[1] = v.seg;
    args[2] = v.off;
    return e_.call("B$OBJS", args, 3);
}

/* ------------------------------------------------------------------ */
/* Values */

const char *convert(Val &v, int base)
{
    U8 b[8];
    Number k;
    if (!isNumeric(v.base) || !isNumeric(base))
        return v.base == base || (isStringType(v.base) && isStringType(base))
               ? 0 : MISMATCH;
    if (v.base == base)
        return 0;
    setNumber(k, 10000);
    if (v.base == TB_CURRENCY && !v.n.special)
        divNumbers(v.n, k, v.n);
    v.base = (U8)base;
    if (base == TB_SINGLE || base == TB_DOUBLE)
        return 0;
    if (v.n.special)
        return OVERFLOW;
    if (base == TB_CURRENCY) {
        mulNumbers(v.n, k, v.n);
        base = TB_NONE;
    }
    if (!fromNumber(v.n, base, b))
        return OVERFLOW;
    toNumber(base, b, v.n);
    return 0;
}

const char *toBytes(const Val &v, int base, U8 *bytes)
{
    Val x = v;
    const char *err = convert(x, base);
    if (err)
        return err;
    return fromNumber(x.n, base == TB_CURRENCY ? TB_NONE : base, bytes)
           ? 0 : OVERFLOW;
}

const char *Vars::load(const Var &v, Val &x)
{
    U8 b[8];
    memset(&x, 0, sizeof x);
    if (v.kind != V_PLACE && v.kind != V_CONST)
        return v.kind == V_NEVER ? "This variable is never used"
                                 : "Not available here";
    x.base = v.type.base;
    x.arg = v.type.arg;
    x.module = v.module;
    x.array = v.array;
    x.place = v.kind == V_PLACE;
    x.seg = v.seg;
    x.off = v.off;
    if (v.array || v.type.base == TB_RECORD)
        return 0;
    if (isNumeric(x.base)) {
        if (x.place)
            read(v.seg, v.off, b, sizeOf(v.module, v.type));
        toNumber(x.base == TB_CURRENCY ? TB_NONE : x.base,
                 x.place ? b : v.data, x.n);
    } else if (x.base == TB_OBJECT) {
        x.object = word(v.seg, v.off);
    } else if (!x.place) {
        x.s = v.data;
        x.len = v.len;
    } else if (x.base == TB_FIXSTR) {
        x.s = (const U8 *)((unsigned long)v.seg << 16 | v.off);
        x.len = v.type.arg;
        note(v.seg, v.off, x.len);
    } else {
        if (moduleFlags(v.module) & DMF_FARSTR)
            return "Far strings cannot be read";
        x.len = word(v.seg, v.off);
        U16 off = word(v.seg, (U16)(v.off + 2));
        x.s = (const U8 *)((unsigned long)e_.dgroup() << 16 | off);
        note(e_.dgroup(), off, x.len);
    }
    return 0;
}

const char *Vars::assign(const Var &v, const Val &x)
{
    U8 b[8];
    int base = v.type.base;
    unsigned i, n;
    if (v.kind != V_PLACE)
        return v.kind == V_CONST ? "A constant cannot be changed"
             : v.kind == V_NEVER ? "This variable is never used"
                                 : "Not available here";
    if (v.array)
        return "Only one element can be changed";
    if (v.fixed)
        return "ME cannot be changed";
    if (x.array)
        return MISMATCH;
    if (isNumeric(base)) {
        const char *err = toBytes(x, base, b);
        if (!err)
            write(v.seg, v.off, b, sizeOf(v.module, v.type));
        return err;
    }
    if (isStringType(base) && isStringType(x.base)) {
        if (base == TB_FIXSTR) {
            for (i = 0; i < v.type.arg; ++i)
                Target::poke(v.seg, (U16)(v.off + i), i < x.len ? x.s[i]
                                                                : ' ');
            return 0;
        }
        if (x.place && x.base == TB_STRING) {
            U16 args[2];                /* of any length */
            args[0] = x.off;
            args[1] = v.off;
            return x.seg == e_.dgroup() ? e_.call("B$SASS", args, 2)
                                        : MISMATCH;
        }
        return setString(v, x.s, x.len);
    }
    if (base == TB_RECORD && x.base == TB_RECORD && x.module == v.module &&
        x.arg == v.type.arg) {
        for (i = 0, n = sizeOf(v.module, v.type); i < n; ++i)
            Target::poke(v.seg, (U16)(v.off + i),
                         Target::byteAt(x.seg, (U16)(x.off + i)));
        return 0;
    }
    if (base == TB_OBJECT && x.base == TB_OBJECT)
        return setObject(v, x.object);
    return MISMATCH;
}

} // namespace b16
