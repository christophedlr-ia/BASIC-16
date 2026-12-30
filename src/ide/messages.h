/*
 * IDE16 - what the tools answered: the lines of the Build tab, and the
 * errors found in them.
 */
#ifndef B16_IDE_MESSAGES_H
#define B16_IDE_MESSAGES_H

#include "window.h"

#include <stdio.h>

namespace b16 {

struct Message {
    char file[64];                      /* as the tool names it, or "" */
    int line, col;                      /* from 1; 0: not known */
    bool warning;
    const char *text;                   /* in the line itself */
};

/* "FILE(line,col) : error : text", "FILE(mod) : error L2029: text",
   "TOOL : fatal error : text"... False: not a message */
bool parseMessage(const char *line, Message &m);

/* Lines of text, one under the other */
class Lines : public Items {
public:
    Lines() : text_(0), line_(0), used_(0), size_(0), n_(0), room_(0) {}
    virtual ~Lines() { clear(); }
    void clear();
    void add(const char *s);
    /* tests: the same text on all systems */
    void read(FILE *f, bool tests);
    const char *at(int i) const { return text_ + line_[i]; }
    virtual int count() { return n_; }
    virtual void item(int i, char *buf, int size);
private:
    char *text_;
    int *line_;
    int used_, size_, n_, room_;
};

/* The messages among some lines */
class Errors : public Items {
public:
    Errors(const Lines &lines) : lines_(lines), at_(0), n_(0), room_(0) {}
    virtual ~Errors() { clear(); }
    void clear();
    void find(int lines);               /* among the first ones */
    bool get(int i, Message &m) const;
    int of(int line) const;             /* -1: this line is not one */
    virtual int count() { return n_; }
    virtual void item(int i, char *buf, int size);
private:
    const Lines &lines_;
    int *at_;
    int n_, room_;
};

} // namespace b16

#endif
