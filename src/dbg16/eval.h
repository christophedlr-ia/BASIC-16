/*
 * DBG16 - expressions: the operators and precedences of BASIC, its functions
 * that need nothing else than their arguments, and the FUNCTIONs, DEF FNs,
 * methods and properties of the program, which are run in it. An expression
 * is evaluated from its text each time: Vars remembers where the names are.
 *
 * It is not the compiler's parser: with Sema, that would take 100 KB from
 * the program, and its constants need the coprocessor. The types of the
 * results come from the same functions (bc16/types.h).
 */
#ifndef B16_EVAL_H
#define B16_EVAL_H

#include "vars.h"

namespace b16 {

extern const char NO_PAREN[];

void blanks(const char *&p);
/* A name in upper case (up to 41 letters, digits, _, and periods if dots)
   and its type suffix, or 0 */
bool getName(const char *&p, char *name, char &suffix, bool dots);

class Eval {
public:
    Eval(Engine &e, Vars &v);
    ~Eval();

    /* text: an expression and nothing else, seen from f. If it is only a
       variable, lone (if not 0) becomes this variable and *isLone is set:
       v is then not used. 0, or an error message. release() must be called
       when v is no longer needed (it may hold an object). */
    const char *run(const char *text, const Frame &f, Val &v, Var *lone = 0,
                    bool *isLone = 0);
    void release();
    /* "X = value": X may be a property. done is set if it was one, else x
       is the variable to change and v its value. */
    const char *assignment(const char *text, const Frame &f, Var &x, Val &v,
                           bool &done, const char *&end);
    /* "NAME [arguments]" or "NAME(arguments)": a procedure; v: its result */
    const char *call(const char *text, const Frame &f, Val &v);

    /* A subscript; p: after it */
    const char *whole(const char *&p, const Frame &f, long &v);

    bool pure;                          /* no procedure may be called */

private:
    enum { VALUES = 24, POOL = 1024, RECORD = 256, OBJECTS = 6,
           MAX_ARGS = 16, DEPTH = 24 };
    Eval(const Eval &);
    Eval &operator=(const Eval &);

    void begin(const Frame &f);
    Val *push();
    char *room(unsigned n);
    const char *own(Val &v);
    const char *expr(const char *&p, int level, Val &v);
    const char *primary(const char *&p, Val &v);
    const char *number(const char *&p, Val &v);
    const char *name(const char *&p, Val &v);
    const char *variable(const char *&p, Var &w, Val &v);
    const char *describe(Var &w, Val &v);
    const char *typeOf(const char *&p, Val &v);
    const char *builtin(const char *&p, int id, Val &v);
    const char *math(const char *entry, Val &a, const Val *y);
    const char *limits(const char *&p, bool upper, Val &v);
    const char *arguments(const char *&p, char close);
    const char *operate(int op, Val &a, Val &b);
    const char *compute(int op, Val &a, Val &b);
    const char *texts(int op, Val &a, Val &b);
    const char *power(Val &a, Val &b);
    const char *round(Val &v);

    /* A member of the object me, or a procedure if me is 0; 0: none.
       kind: "", "GET." or "SET." */
    const Proc *procedure(const char *name, const Val *me, const char *kind);
    const char *methodOf(const char *&p, Var &w, bool first, const Proc *&q,
                         Val *&me, bool sub);
    const char *invoke(const Proc *q, const Val *me, int first, Val &v);

    Engine &e_;
    Vars &vars_;
    const Frame *f_;
    Val *vals_;
    int top_, depth_;
    char *pool_;
    unsigned used_;
    U8 *record_;                        /* a record that was returned */
    U16 objects_[OBJECTS];              /* objects that were returned */
    int nobjects_;
    const char *start_;
    Var *lone_;
    bool isLone_;
};

} // namespace b16

#endif
