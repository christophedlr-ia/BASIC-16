/*
 * DBG16 - the variables of the program: found by name, written as text,
 * changed. Prints nothing: the text goes to a Sink. The names and the types
 * are read from the .EXE each time, since the program needs the memory.
 */
#ifndef B16_VARS_H
#define B16_VARS_H

#include "engine.h"
#include "number.h"
#include "../bc16/types.h"

namespace b16 {

struct Sink {
    virtual void put(const char *text) = 0;
};

enum ValueKind {
    V_PLACE,                            /* in memory, at seg:off */
    V_CONST,                            /* CONST: data, len */
    V_NEVER,                            /* never used: it has no place */
    V_LOST,                             /* its frame is not known */
    V_SHARED                            /* (a SHARED statement) */
};

/* A variable, or a part of one. It is big: not on the stack */
struct Var {
    enum { DIMS = 60, DATA = 256 };
    U8 kind, flags;                     /* DVF_ */
    bool fixed;                         /* it may not be changed (ME) */
    U16 module;                         /* that numbers the type */
    TypeRef type;
    U16 seg, off;                       /* a string: of its descriptor */
    char name[42];
    /* an array: seg:off is the first element, or its descriptor */
    bool array, descriptor;
    bool rowMajor;
    U8 dims;
    U16 esize;
    U16 lower[DIMS], count[DIMS];       /* the first one varies fastest */
    U8 len;
    U8 data[DATA];                      /* a number: as in memory */
};

/* The value of an expression (eval.h) */
struct Val {
    U8 base;                            /* TB_; TB_OBJECT, arg 0: NOTHING */
    bool array;
    bool place;                         /* a variable, at seg:off */
    bool constant;                      /* the compiler knows it */
    U16 module, arg;                    /* as in Var */
    U16 seg, off;                       /* an array: of its descriptor */
    Number n;                           /* a CURRENCY: 10000 times its value */
    const U8 *s;                        /* text: anywhere in memory; an
                                           array: its descriptor, if the
                                           program has none (len bytes) */
    U16 len;
    U16 object;
};

/* To the type base; a SINGLE or DOUBLE keeps the precision of the
   coprocessor. 0, or an error message */
const char *convert(Val &v, int base);
/* The same, as bytes in memory */
const char *toBytes(const Val &v, int base, U8 *bytes);

/* A parameter: the address of its value, or its value (DST_FRAME), is at
   [bp + off]; of a DEF FN: its value is at seg:off */
struct Param {
    TypeRef type;
    U8 flags, storage;
    bool array;
    U16 seg, off;
};

/* Told what parts of the program's memory are read */
struct Tracker {
    virtual void note(U16 seg, U16 off, U16 len) = 0;
};

class Eval;

class Vars {
public:
    explicit Vars(Engine &e);
    ~Vars();
    void setEval(Eval *e) { eval_ = e; }
    bool ready() const { return work_ && source_ && field_ && slots_; }

    /* "[::]NAME[(I, ...)][.NAME...]", as seen from f; p: after it.
       ::NAME is a variable of the module level. 0, or an error message */
    const char *find(const char *&p, const Frame &f, Var &v);
    /* After this error of find(), p is at the name that was not found, and v
       is the object that has no such field (or nothing, if first) */
    static bool missing(const char *err, bool &first);
    /* The rest of find(), after a value: "[(I, ...)][.NAME...]" */
    const char *follow(const char *&p, const Frame &f, Var &v);
    /* The result of the FUNCTION or DEF FN */
    bool result(const Frame &f, Var &v);
    const char *load(const Var &v, Val &x);
    const char *assign(const Var &v, const Val &x);
    void show(const Val &x, Sink &out);

    /* "NAME = value" */
    void line(const Var &v, const char *name, Sink &out);
    void show(const Var &v, Sink &out);
    /* All variables of the procedure, or of the module level */
    void list(const Frame &f, bool module, Sink &out);
    /* "(X = 1, S$ = "a")": the parameters */
    void params(const Frame &f, Sink &out);

    /* A few variables, taken before the program came */
    enum { SLOTS = 5 };
    Var *slot() { return used_ < SLOTS ? &slots_[used_++] : 0; }
    void release() { --used_; }

    Tracker *tracker;                   /* or 0 */
    bool framed;                        /* set when a frame was needed */

private:
    friend class Eval;
    /* a TYPE or CLASS, whose elements next() then reads */
    struct Known {
        unsigned long at;
        U16 module, number, size;
        U8 tag;
    };
    enum { SHORT = 20 };                /* names that the caches keep */
    /* what lookup() has found lately, for expressions that are evaluated
       again and again */
    struct Found {
        char name[SHORT];
        char suffix;
        bool array, global, field;      /* field: of ME */
        U8 tag, len;                    /* the record */
        const Proc *proc;
        const Module *module;
        U8 data[44];
    };
    /* ... and member() */
    struct Element {
        char name[SHORT];
        char suffix;
        U8 tag, dims;
        TypeRef type;
        U16 module, number, disp;
    };
    Vars(const Vars &);
    Vars &operator=(const Vars &);

    unsigned moduleFlags(U16 module);
    bool type(U16 module, int tag, U16 number);
    bool classOf(U16 object, U16 &module, U16 &number);
    U16 classAt(U16 module, U16 number);
    unsigned sizeOf(U16 module, TypeRef t);
    bool enterProc(const Frame &f);
    bool fromRecord(const Frame &f, Var &v);
    const char *lookup(const char *name, char suffix, bool array,
                       bool global, const Frame &f, Var &v);
    bool me(const Frame &f, Var &v);
    const char *member(Var &v, const char *name, char suffix);
    const char *bounds(Var &v);
    const char *element(Var &v, const long *subs, int n);
    U16 word(U16 seg, U16 off);
    void read(U16 seg, U16 off, U8 *to, unsigned n);
    void note(U16 seg, U16 off, U16 len)
    {
        if (tracker)
            tracker->note(seg, off, len);
    }
    int params(const Proc *q, Param *list, int max, TypeRef &result);
    U16 classNamed(U16 module, const char *name);
    U16 findClassAt(const char *name);
    const char *subscripts(const char *&p, const Frame &f, Var &v);

    bool spend(Sink &out);
    void item(U16 module, TypeRef t, U16 seg, U16 off, int depth, Sink &out);
    void text(U16 seg, U16 off, const U8 *data, U16 len, Sink &out);
    void elements(const Var &v, int dim, int depth, Sink &out);
    void body(U16 module, U16 seg, U16 off, int depth, bool &first,
              Sink &out);
    void showLimits(Var &v, Sink &out);
    void showLine(Var &v, const char *name, int depth, Sink &out);

    const char *setString(const Var &v, const U8 *s, U16 len);
    const char *setObject(const Var &v, U16 object);

    Engine &e_;
    DbgFile &d_;
    DbgRecord r_;
    enum { KNOWN = 8 };
    Known known_[KNOWN];
    int nextKnown_;
    /* what type() found */
    U16 size_, base_;
    char typeName_[42];
    U16 flagsOf_, flags_;
    U16 class_, classModule_, classNumber_;     /* the last classOf() */
    /* taken at the start: the program may take the rest of the memory */
    Var *work_, *source_, *field_;
    Var *slots_;
    int used_;
    Eval *eval_;
    enum { CACHE = 12 };
    Found found_[CACHE];
    Element elements_[CACHE];
    int nextFound_, nextElement_;
    const Proc *meProc_;                /* me() */
    TypeRef meType_;
    U16 meModule_;
    U16 index_[Var::DIMS];
    int left_;                          /* items that may still be shown */
    int maxText_;
};

} // namespace b16

#endif
