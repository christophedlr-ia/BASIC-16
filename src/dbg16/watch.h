/*
 * DBG16 - conditions of breakpoints and watched expressions: the judge of
 * the engine. Prints nothing.
 *
 * An expression is not evaluated at each statement: the memory that it read
 * the last time is compared first.
 */
#ifndef B16_WATCH_H
#define B16_WATCH_H

#include "eval.h"

namespace b16 {

enum { EXPR_TEXT = 80 };                /* with its 0 */

struct Watch {
    enum { CELLS = 16, SHOWN = 60 };
    /* memory: its bytes, or a sum of them if it is long */
    struct Cell {
        U16 seg, off, len;
        unsigned long value;
    };
    int number;                         /* 0: free */
    bool enabled;
    bool framed;                        /* it needs the frame f */
    bool fresh;                         /* no value yet */
    bool always;                        /* too many cells */
    bool hit;                           /* it stopped the program */
    bool gone;                          /* its procedure has returned */
    Frame f;
    U16 back[3];                        /* what is at BP: for another call */
    U8 kind;                            /* the value */
    U16 len, object;
    unsigned long sum;
    Number n;
    char text[EXPR_TEXT], condition[EXPR_TEXT];
    char shown[SHOWN], old[SHOWN];
    int ncells;
    Cell cells[CELLS];
};

class Watcher : public Judge, private Tracker {
public:
    enum { WATCHES = 6, CONDITIONS = 16 };
    Watcher(Engine &e, Vars &v, Eval &x);
    ~Watcher();

    /* condition: "" for none. 0, or an error message */
    const char *setCondition(Breakpoint &b, const char *condition);
    const char *condition(int number) const;
    /* What went wrong in the last condition, which then holds; or 0 */
    const char *trouble() const { return trouble_; }

    const char *add(const char *text, const char *condition, const Frame &f,
                    Watch *&w);
    Watch *watch(int i) { return &watches_[i]; }
    Watch *find(int number);
    /* After a change of enabled or number */
    void update();
    /* The program starts again */
    void restart();

    virtual bool holds(int number);
    virtual bool look();
    virtual bool changed();

private:
    struct Condition {
        int number;
        char text[EXPR_TEXT];
    };
    Watcher(const Watcher &);
    Watcher &operator=(const Watcher &);
    virtual void note(U16 seg, U16 off, U16 len);
    static unsigned long bytes(U16 seg, U16 off, U16 len);
    bool alive(const Watch &w) const;
    bool moved(const Watch &w) const;
    const char *evaluate(Watch &w);
    bool isTrue(const char *text, const Frame &f, const char *&err);

    Engine &e_;
    Vars &vars_;
    Eval &eval_;
    Watch *watches_, *noting_;
    Condition *conditions_;
    const char *trouble_;
    char troubleText_[80];
};

} // namespace b16

#endif
