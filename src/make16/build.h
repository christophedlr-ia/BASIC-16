/*
 * MAKE16 - building a project: what has changed is compiled by BC16, then
 * all is linked by LINK16. The current directory is that of the project.
 */
#ifndef B16_BUILD_H
#define B16_BUILD_H

#include "project.h"
#include "scan.h"

namespace b16 {

class Builder {
public:
    /* path: the project or the source, in the current directory; tools:
       the directory of BC16 and LINK16, "" or with its separator */
    Builder(Project &p, const char *path, const char *tools);
    ~Builder();

    bool all;                           /* even what has not changed */
    /* The .EXE; 0: done, 1: errors in the program, 2: other errors */
    int make();
    /* One source file only, always */
    int compile(const char *name);

private:
    /* What is remembered of the last build (.BLD): "obj", "bi" or "exe" */
    struct Entry {
        Entry *next;
        char kind;                      /* 'o', 'b', 'e' */
        Sum from, how;                  /* the text; the command, the tool */
        long size, time;                /* of the file that was written */
        char name[PRJ_NAME];
    };
    Entry *entry(char kind, const char *name, bool create);
    bool fresh(char kind, const char *name, Sum from, Sum how);
    void remember(char kind, const char *name, Sum from, Sum how);
    void forget(char kind, const char *name);
    void loadState();
    void saveState();

    int declarations(int i);
    int object(int i, bool always);
    int link();
    int checkNames();
    void addSwitches(const char *s);
    void add(const char *s);
    bool begin(const char *tool);
    int run();
    Sum commandSum();

    Project &p_;
    char path_[PRJ_NAME], state_[PRJ_NAME];
    char tools_[PRJ_NAME];
    char program_[PRJ_NAME + 16];
    char *args_[64];
    int nargs_;
    char text_[1024];                   /* of the arguments */
    int used_;
    bool tooLong_;
    bool compiled_;                     /* something was */
    Entry *entries_;
};

} // namespace b16

#endif
