/*
 * DBG16 - the engine: breakpoints, steps, errors. It knows nothing of the
 * commands and prints nothing, so that another program (the IDE) can use it.
 *
 * A breakpoint is an INT 3 over the first byte of a statement. To step, INT
 * 3 is written over all statements: the program runs at its speed up to the
 * next one. A step over procedures goes on until SP is back at its level;
 * the statements met below lose their INT 3, so that a loop there is not
 * slowed down, until the procedure called returns.
 */
#ifndef B16_ENGINE_H
#define B16_ENGINE_H

#include "srcmap.h"
#include "target.h"

namespace b16 {

enum StopReason {
    SR_NONE,
    SR_BREAK,                           /* a breakpoint: number */
    SR_STEP,
    SR_CTRLBREAK,
    SR_STOP,                            /* the STOP statement */
    SR_ERROR,                           /* a run-time error, not trapped */
    SR_CATCH,                           /* any error (catchErrors) */
    SR_INT3,                            /* an INT 3 of the program */
    SR_END                              /* the program has ended: code */
};

struct Stop {
    StopReason reason;
    int number;                         /* breakpoint */
    bool temporary;
    int code;                           /* error, exit code */
    int kind;                           /* SR_END: see Target::ended() */
    bool chained;                       /* SR_END: of another program */
    /* where: relative to the program, and its statement if it has one */
    U16 seg, off;
    Place at;
};

enum GoMode { GO_RUN, GO_STEP, GO_NEXT, GO_FINISH };

struct Breakpoint {
    int number;                         /* 0: free */
    bool enabled, temporary;
    U16 seg, off;
};

class Engine {
public:
    enum { MAX_BREAKS = 32 };

    Engine();
    void begin() { target_.begin(); }
    /* Before the debugger ends */
    void end();

    /* The program to debug. 0, or an error message */
    const char *open(const char *path);
    const char *path() const { return path_; }
    bool hasInfo() const { return map_.runs() != 0; }
    const SrcMap &map() const { return map_; }

    /* 0, or an error message */
    const char *load(const char *args);
    bool loaded() const { return target_.loaded(); }
    /* Runs it; the reason is in stop(). GO_FINISH: only if canFinish() */
    void go(GoMode mode, long count);
    bool canFinish() const;
    const Stop &stop() const { return stop_; }
    /* Ends it, as the END statement does */
    void kill();

    /* Number, 0: too many */
    int addBreak(U16 seg, U16 off, bool temporary);
    Breakpoint *findBreak(int number);
    const Breakpoint *breaks() const { return breaks_; }
    bool catchErrors;
    bool canCatch() const { return points_[PT_TRAP].known; }

    /* A public name of the program */
    bool publicAt(const char *name, U16 &seg, U16 &off);
    /* The text of a run-time error, from the runtime; "" if unknown */
    void errorText(int code, char *buf, int size) const;

    void armAll();                      /* (t_arm) */

private:
    enum {
        PT_FATAL, PT_TRAP, PT_INT23, PT_CHAIN, PT_CHAIN2, PT_STOP,
        PT_END,                         /* no INT 3 there: see kill() */
        PT_MESSAGES,
        PT_COUNT
    };
    /* A place that is not a statement */
    struct Point {
        bool known;
        U8 orig;
        U16 seg, off;
    };

    U16 abs(U16 seg) const { return (U16)(seg + target_.base()); }
    U16 rel(U16 seg) const { return (U16)(seg - target_.base()); }
    bool arm(U16 seg, U16 off, U8 &orig);
    bool disarm(U16 seg, U16 off, U8 &orig);
    void armStmt(const Place &p);
    void armPoints();
    void disarmAll();
    U8 *origAt(U16 seg, U16 off);
    bool findReturn(unsigned long minSp);
    void setStop(StopReason r, U16 seg, U16 off, bool after);

    Target target_;
    FILE *f_;
    DbgFile dbg_;
    SrcMap map_;
    char path_[128];
    Point points_[PT_COUNT];
    Breakpoint breaks_[MAX_BREAKS];
    U8 breakOrig_[MAX_BREAKS];          /* those not at a statement */
    int lastBreak_;
    Stop stop_;
    bool fresh_;                        /* the instruction at CS:IP has not
                                           been met yet: a stop there counts */
    bool atStmt_;                       /* stopped in BASIC code */
    /* the return of the procedure that a step goes over */
    bool retOn_;
    U16 retSeg_, retOff_, retFrame_;
    U8 retOrig_;
};

} // namespace b16

#endif
