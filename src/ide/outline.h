/*
 * IDE16 - what a source file declares: procedures, classes and their
 * members, types, variables. Found by its first words, line by line, so
 * that a program with errors has one too.
 */
#ifndef B16_IDE_OUTLINE_H
#define B16_IDE_OUTLINE_H

#include "text.h"
#include "window.h"

namespace b16 {

enum OutlineKind { OL_SUB, OL_FUNCTION, OL_DEF, OL_PROPERTY, OL_CLASS,
                   OL_TYPE, OL_CONST, OL_VAR };

struct OutlineItem {
    int line, last;                     /* last: its END, or the same */
    unsigned char kind, depth;          /* depth: 1 in a class or a type */
    char name[46];
};

class Outline : public Items {
public:
    Outline() : item_(0), n_(0), room_(0) {}
    virtual ~Outline();
    void scan(const Text &t);
    void clear() { n_ = 0; }
    const OutlineItem &at(int i) const { return item_[i]; }
    /* The one that the line belongs to, or comes after; -1 */
    int of(int line) const;
    /* The class around a line; -1 */
    int classOf(int line) const;
    /* A procedure or a class (not in one), whatever the capitals; -1 */
    int find(const char *name) const;
    virtual int count() { return n_; }
    virtual void item(int i, char *buf, int size);
    static const char *kindName(int kind);      /* "SUB"; "": a variable */
private:
    void add(int line, int kind, int depth, const char *s, int len,
             bool array);
    void names(const char *s, int n, int line, int kind, int depth);
    OutlineItem *item_;
    int n_, room_;
};

} // namespace b16

#endif
