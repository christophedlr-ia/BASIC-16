/*
 * DBG16 - the commands, named as GDB's, read from the keyboard or a file.
 */
#ifndef B16_COMMANDS_H
#define B16_COMMANDS_H

#include "engine.h"

namespace b16 {

class Commands {
public:
    Commands(Engine &e, FILE *out);
    void setArgs(const char *args);

    /* Reads commands up to "quit" (false) or the end of the file (true).
       ask: a person types them; else they are shown */
    bool read(FILE *in, bool ask);
    /* False: quit */
    bool execute(char *line);

private:
    void say(const char *format, ...);
    void go(GoMode mode, const char *arg);
    void run(const char *args, bool first);
    void showStop();
    void showPlace(const Place &p);
    bool showLines(const SrcFile *f, unsigned from, unsigned to,
                   const Place *mark);
    void where();
    /* "[file:]line[.column]", or a procedure or public name; 0: here */
    bool location(const char *text, U16 &seg, U16 &off, Place &p);
    void place(char *buf, U16 seg, U16 off, const Place &p);
    void setBreak(const char *arg, bool temporary);
    void change(const char *arg, int what);
    void info(const char *arg);
    void list(const char *arg);
    void help();
    int openSource(const char *name);

    Engine &e_;
    FILE *out_;
    char args_[128];
    char last_[8];                      /* what an empty line repeats */
    char start_[80];                    /* directory at the start */
    char dir_[80];                      /* "directory" */
    /* the procedure and file of the last stop shown */
    const Proc *proc_;
    const SrcFile *file_;
    Place here_;
    const SrcFile *listFile_;           /* list */
    unsigned listLine_;
};

} // namespace b16

#endif
