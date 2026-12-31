/*
 * IDE16 - lines that move when a text changes: breakpoints follow their
 * statement, and the lines of the program that runs, as it was built, are
 * found in the text as it is now.
 */
#ifndef B16_IDE_MARKS_H
#define B16_IDE_MARKS_H

namespace b16 {

/* The lines from a to b have become the lines from a to a + added */
struct LineMove {
    int a, b, added;
    bool head;                          /* a: nothing before the change */
    bool tail;                          /* b: nothing before what is left */
};

/* Where the line is after it; -1: it is no more */
int lineAfter(const LineMove &m, int line);
/* Where it was before; -1: it is a new one */
int lineBefore(const LineMove &m, int line);

/* Told of each change of a text that moves lines */
class LineWatcher {
public:
    virtual ~LineWatcher() {}
    virtual void moved(const LineMove &m) = 0;
};

/* All changes since some moment */
class LineLog {
public:
    LineLog() : move_(0), n_(0), room_(0) {}
    ~LineLog();
    void add(const LineMove &m);
    /* Now; a line that is no more: where it was */
    int now(int line) const;
    /* At that moment; -1: it did not exist */
    int then(int line) const;
private:
    LineLog(const LineLog &);
    LineLog &operator=(const LineLog &);
    LineMove *move_;
    int n_, room_;
};

} // namespace b16

#endif
