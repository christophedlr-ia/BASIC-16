/*
 * IDE16 - the program being debugged: the engine of DBG16 (src/dbg16), for
 * the App. Only this file's .cpp knows the engine. Under DOS; elsewhere
 * nothing can be started.
 *
 * The lines are those of the sources when the program was built.
 */
#ifndef B16_IDE_DEBUG_H
#define B16_IDE_DEBUG_H

#include "disk.h"
#include "messages.h"
#include "screen.h"

#include <stdio.h>

namespace b16 {

enum DebugGo { DG_RUN, DG_STEP, DG_NEXT, DG_OUT };

struct DebugPlace {
    char file[PATH_SIZE];               /* a full path */
    int line;                           /* from 1; 0: not in BASIC code */
    int col;                            /* 0: the first statement there */
};

/* Why it has stopped */
struct DebugStop {
    bool ended;
    bool error;                         /* a run-time error */
    bool step;                          /* nothing to say */
    char text[200];
};

class Debug {
public:
    Debug();
    ~Debug();
    static bool here();                 /* on this system */

    /* Loads the program; home: the directory to come back to, dir: that of
       the program and of its sources; always: it writes to the video memory
       itself; wait: for a key at its end. 0, or an error message */
    const char *start(const char *exe, const char *home, const char *dir,
                      const char *args, bool always, bool wait, Display *d,
                      Screen *s);
    /* It is loaded, and stopped */
    bool on() const { return on_; }
    void end();
    void go(DebugGo how);
    DebugStop stop;

    /* Breakpoints: all given again before each go(). line: becomes that of
       the statement. 0, or an error message */
    void clearBreaks();
    const char *addBreak(const char *file, int &line, const char *condition,
                         bool once);
    void catchErrors(bool on);

    /* To stop when it changes; number: for watched(). 0, or an error
       message */
    const char *watch(const char *text, int &number);
    bool watched(int number);           /* still */
    void unwatch(int number);

    /* The calls, the last one first; text: "SUB SHOW (N% = 3)" */
    bool frame(int i, char *text, int size, DebugPlace &p);
    /* The names are seen from this one */
    void select(int i);

    /* The value of an expression, or an error message as a text (false);
       named: "NAME = value". The program may have ended: on() */
    bool value(const char *text, char *buf, int size, bool named);
    void locals(Lines &out);
    /* 0, or an error message */
    const char *set(const char *name, const char *value);

    /* The program's screen, up to a key; out: written there instead */
    bool hasScreen() const;
    void output(FILE *out);

private:
    Debug(const Debug &);
    Debug &operator=(const Debug &);
    struct Parts;
    Parts *p_;                          /* 0: never used */
    bool on_;
};

} // namespace b16

#endif
