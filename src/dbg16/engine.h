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
    SR_WATCH,                           /* Judge::changed() */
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

/* GO_RESULT: up to the END of the procedure, where its result is set, or
   as GO_FINISH if it is left in another way */
enum GoMode { GO_RUN, GO_STEP, GO_NEXT, GO_FINISH, GO_RESULT };

/* A procedure, or the module level, that is running */
struct Frame {
    U16 seg, off;                       /* where, relative to the program */
    Place at;
    const Proc *proc;                   /* 0: the module level */
    const Module *module;
    U16 bp;                             /* 0: unknown */
};

struct Breakpoint {
    int number;                         /* 0: free */
    bool enabled, temporary;
    bool conditional;                   /* Judge::holds() decides */
    U16 seg, off;
    long hits, ignore;                  /* stops passed over first */
};

/* Decides, while the program runs, whether it stops: conditions and watched
   values (watch.h). holds() and changed() may use the engine as if the
   program had stopped, and call its procedures. */
class Judge {
public:
    Judge() : watching(false) {}
    virtual ~Judge() {}
    /* The condition of a breakpoint */
    virtual bool holds(int number) = 0;
    /* watching: at each statement; look() only reads memory (no DOS call):
       true if changed() must be asked */
    bool watching;
    virtual bool look() = 0;
    virtual bool changed() = 0;
};

/* Values for the coprocessor's stack: x[0] goes to it first; out: what is
   on its top at the end comes to x[0] */
struct Fpu {
    int in;
    bool out;
    U8 x[2][10];
};

class Engine {
public:
    enum { MAX_BREAKS = 32 };

    Engine();
    void begin() { target_.begin(); }
    /* Before the debugger ends */
    void end();
    /* The .EXE is no longer needed: it may be built again */
    void close();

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
    /* Stopped at a statement, not inside one (an error) */
    bool atStmt() const { return loaded() && atStmt_; }

    /* The frame where the program is stopped; then the one that called it */
    bool frame(Frame &f) const;
    bool caller(Frame &f) const;
    /* At the END of the procedure: its result is set */
    bool atEnd() const;
    /* The procedure goes on at its END. False: it has none (DEF FN x = y) */
    bool leaveProc();
    /* Calls a public routine of the program (BC's convention: far, words
       pushed in this order, removed by the routine). Only atStmt().
       below: from scratch(), if it was used. 0, or an error message */
    const char *call(const char *name, const U16 *args, int n, U16 below = 0,
                     Fpu *fpu = 0);
    /* The same for a procedure of the program (seg: relative), with our
       runtime only: its errors and Ctrl+Break end it, and are returned */
    const char *callProc(const Proc *q, const U16 *args, int n, U16 below,
                         Fpu *fpu = 0);
    bool canCall() const { return points_[PT_BARRIER].known; }
    /* The registers after it */
    const TRegs &after() const { return after_; }
    /* The offset of n bytes that call() leaves alone, below what the program
       has on its stack; 0: no room */
    U16 scratch(unsigned n) const;
    DbgFile &info() { return dbg_; }
    U16 dgroup() const { return abs((U16)dbg_.dgroup()); }
    /* Ends it, as the END statement does */
    void kill();

    /* Number, 0: too many */
    int addBreak(U16 seg, U16 off, bool temporary);
    /* For something else that has numbers with the breakpoints */
    int newNumber() { return ++lastBreak_; }
    Judge *judge;
    Screens &screens() { return target_.screens; }
    Breakpoint *findBreak(int number);
    const Breakpoint *breaks() const { return breaks_; }
    bool catchErrors;
    bool canCatch() const { return points_[PT_TRAP].known; }

    /* A public name of the program */
    bool publicAt(const char *name, U16 &seg, U16 &off);
    /* The text of a run-time error, from the runtime; "" if unknown */
    void errorText(int code, char *buf, int size) const;

    void armAll();

    U16 abs(U16 seg) const { return (U16)(seg + target_.base()); }
    U16 rel(U16 seg) const { return (U16)(seg - target_.base()); }

private:
    enum {
        PT_FATAL, PT_TRAP, PT_INT23, PT_CHAIN, PT_CHAIN2, PT_STOP,
        PT_END,                         /* no INT 3 there: see kill() */
        PT_MESSAGES,
        PT_FRAME,                       /* data: BP of the current frame */
        PT_STACK,                       /* data: the end of the stack */
        PT_BARRIER,                     /* data: see err.c */
        PT_LEAVE,                       /* rt_leave() */
        PT_COUNT
    };
    /* A place that is not a statement */
    struct Point {
        bool known;
        U8 orig;
        U16 seg, off;
    };

    bool arm(U16 seg, U16 off, U8 &orig);
    bool disarm(U16 seg, U16 off, U8 &orig);
    void armStmt(const Place &p);
    void armPoints();
    void disarmAll();
    U8 *origAt(U16 seg, U16 off);
    void ended();
    bool pixels(U16 seg, U16 off);
    void armPixels();
    bool needsScreen() const;
    const char *callAt(U16 seg, U16 off, const U16 *args, int n, U16 below,
                       bool guard, Fpu *fpu);
    void pushCall(U16 seg, U16 off, const U16 *args, int n, U16 cs, U16 ip);
    enum Verdict { V_NO, V_YES, V_GONE };
    Verdict ask(int number, U16 seg, U16 off, bool stmt, GoMode mode);
    static bool afterCall(U16 seg, U16 off);
    bool findReturn(unsigned long minSp);
    void setStop(StopReason r, U16 seg, U16 off, bool after);

    Target target_;
    FILE *f_;
    DbgFile dbg_;
    SrcMap map_;
    char path_[128];
    Point points_[PT_COUNT];
    enum { PIXELS = 8 };
    Point pixels_[PIXELS];              /* they use the video memory */
    Point defSeg_;                      /* data: DEF SEG's segment */
    Breakpoint breaks_[MAX_BREAKS];
    U8 breakOrig_[MAX_BREAKS];          /* those not at a statement */
    int lastBreak_;
    Stop stop_;
    bool fresh_;                        /* the instruction at CS:IP has not
                                           been met yet: a stop there counts */
    bool atStmt_;                       /* stopped in BASIC code */
    bool inside_;                       /* a Judge works, within go() */
    bool touched_;                      /* ... and has called something */
    TRegs after_;
    /* the return of the procedure that a step goes over */
    bool retOn_;
    U16 retSeg_, retOff_, retFrame_;
    U8 retOrig_;
};

} // namespace b16

#endif
