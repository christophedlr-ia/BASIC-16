/*
 * IDE16 - the text of a file: lines, undo and redo. Lines that are not
 * changed are written back byte for byte, with their own line ends.
 */
#ifndef B16_IDE_TEXT_H
#define B16_IDE_TEXT_H

#include "marks.h"

#include <stdio.h>

namespace b16 {

struct Pos {
    int line, col;                      /* from 0; col: bytes */
    void set(int l, int c) { line = l; col = c; }
};

inline bool operator==(const Pos &a, const Pos &b)
{
    return a.line == b.line && a.col == b.col;
}
inline bool operator<(const Pos &a, const Pos &b)
{
    return a.line < b.line || (a.line == b.line && a.col < b.col);
}

/* What the texts may still take (tests: a full memory); < 0: no limit */
extern long textMemory;

class Text {
public:
    Text();
    ~Text();
    /* False: no memory; the text is empty then */
    bool load(FILE *f, long size);
    bool write(FILE *f);
    void clear();

    int count() const { return count_; }
    const char *line(int i) const { return line_[i].s; }    /* no '\0' */
    int length(int i) const { return line_[i].len; }
    Pos end() const;
    Pos fit(Pos p) const;

    /* Replaces what is from a to b by n bytes; '\n' ends a line ('\r' before
       it is left out). end: after them. False: no memory, nothing changes */
    bool replace(Pos a, Pos b, const char *s, int n, Pos &end);
    /* The same for a key: goes with the one before, if it is next to it */
    bool type(Pos a, Pos b, const char *s, int n, Pos &end);
    /* The next key begins another step of undo */
    void apart() { typing_ = 0; }
    /* All changes between them are one step */
    void beginGroup() { apart(); ++group_; ++open_; }
    void endGroup() { apart(); --open_; }

    bool canUndo() const { return at_ > 0; }
    bool canRedo() const { return at_ < edits_; }
    /* from, to: what has come back. False: no memory */
    bool undo(Pos &from, Pos &to);
    bool redo(Pos &from, Pos &to);

    bool modified() const { return at_ != savedAt_; }
    void saved() { savedAt_ = at_; apart(); }

    /* Another number after each change */
    long version() const { return version_; }

    LineWatcher *watcher;               /* or 0 */

    /* A copy with '\n' between the lines, to be freed; 0: no memory */
    char *copy(Pos a, Pos b, int &n) const;

private:
    struct Line {
        char *s;
        int len;
        unsigned char end;              /* 0: none, 1: LF, 2: CR LF */
        unsigned char own;              /* allocated alone */
    };
    /* What is from "at" to "end" now was, or will be, "other" */
    struct Edit {
        Pos at, end;
        char *other;
        int n;
        int group;
    };
    char *take(Pos a, Pos b, int &n) const;
    bool change(Pos a, Pos b, const char *s, int n, bool raw, Pos &end);
    bool turn(Edit &e);
    void forget(int from);
    void dropLine(Line &l);

    Line *line_;
    int count_, room_;
    char *block_;                       /* the file as it was read */
    unsigned char lineEnd_;             /* of new lines */
    Edit *edit_;
    int edits_, editRoom_, at_, savedAt_, group_, open_;
    long version_;
    int typing_;                        /* 0, 1: characters, 2: Backspace,
                                           3: Del */
};

} // namespace b16

#endif
