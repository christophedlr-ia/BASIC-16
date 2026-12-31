/*
 * IDE16 - lines that move (see marks.h).
 */
#include "marks.h"

#include <stdlib.h>

namespace b16 {

int lineAfter(const LineMove &m, int line)
{
    if (line < m.a)
        return line;
    if (line > m.b)
        return line + m.added - (m.b - m.a);
    if (line == m.b && m.tail)          /* pushed down, or pulled up */
        return m.a + m.added;
    if (line == m.a && (m.a == m.b || !m.head))
        return m.a;
    return -1;
}

int lineBefore(const LineMove &m, int line)
{
    if (line < m.a)
        return line;
    if (line > m.a + m.added)
        return line - m.added + (m.b - m.a);
    if (line == m.a + m.added && m.tail)
        return m.b;
    if (line == m.a && (m.a == m.b ? !m.tail : !m.head))
        return m.a;
    return -1;
}

LineLog::~LineLog()
{
    free(move_);
}

void LineLog::add(const LineMove &m)
{
    if (n_ == room_) {
        int want = room_ * 2 + 32;
        LineMove *p = (LineMove *)realloc(move_, want * sizeof(LineMove));
        if (!p)
            return;
        move_ = p;
        room_ = want;
    }
    move_[n_++] = m;
}

int LineLog::now(int line) const
{
    for (int i = 0; i < n_; ++i) {
        int l = lineAfter(move_[i], line);
        line = l < 0 ? move_[i].a : l;
    }
    return line;
}

int LineLog::then(int line) const
{
    for (int i = n_ - 1; i >= 0 && line >= 0; --i)
        line = lineBefore(move_[i], line);
    return line;
}

} // namespace b16
