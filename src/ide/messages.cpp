/*
 * IDE16 - messages of the tools (see messages.h).
 */
#include "messages.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

bool parseMessage(const char *line, Message &m)
{
    static const char *const words[] = { "error", "fatal error",
                                         "severe error", "warning" };
    const char *p = strstr(line, " : ");
    int i, k = 0;
    m.file[0] = '\0';
    m.line = m.col = 0;
    if (!p || p == line)
        return false;
    for (i = 0; i < 4; ++i) {
        k = strlen(words[i]);
        if (strncmp(p + 3, words[i], k) == 0 &&
            (p[3 + k] == ' ' || p[3 + k] == ':'))
            break;
    }
    if (i == 4)
        return false;
    m.warning = i == 3;
    m.text = p + 3 + k;
    while (*m.text == ' ' || *m.text == ':')
        ++m.text;
    /* the place: "(12,5)" or "(12)"; "(MODULE)" is one of the linker */
    const char *e = p, *open = p;
    if (e[-1] == ')')
        while (open > line && *open != '(')
            --open;
    if (*open == '(') {
        char *q;
        long l = strtol(open + 1, &q, 10), c = 0;
        if (q > open + 1 && *q == ',')
            c = strtol(q + 1, &q, 10);
        if (*q == ')' && isdigit((U8)open[1])) {
            m.line = (int)l;
            m.col = (int)c;
        }
        e = open;
    }
    int n = (int)(e - line);
    if (n >= (int)sizeof m.file)
        n = sizeof m.file - 1;
    /* the name of a tool is not a file */
    if (*open == '(' || memchr(line, '.', n)) {
        memcpy(m.file, line, n);
        m.file[n] = '\0';
    }
    return true;
}

/* ------------------------------------------------------------------ */

void Lines::clear()
{
    free(text_);
    free(line_);
    text_ = 0;
    line_ = 0;
    used_ = size_ = n_ = room_ = 0;
}

void Lines::add(const char *s)
{
    int len = strlen(s) + 1;
    if (used_ + len > size_) {
        char *t = (char *)realloc(text_, used_ + len + 4096);
        if (!t)
            return;
        text_ = t;
        size_ = used_ + len + 4096;
    }
    if (n_ == room_) {
        int *q = (int *)realloc(line_, (room_ + 128) * sizeof(int));
        if (!q)
            return;
        line_ = q;
        room_ += 128;
    }
    memcpy(text_ + used_, s, len);
    line_[n_++] = used_;
    used_ += len;
}

/* A command line as DOS has it, the runtime without its directory */
static void same(char *s)
{
    char *p, *q;
    if (strncmp(s, "BC16 ", 5) != 0 && strncmp(s, "LINK16 ", 7) != 0)
        return;
    for (p = s; (p = strstr(p, " -")) != 0; ++p)
        p[1] = '/';
    if ((p = strstr(s, "B16RT.LIB")) != 0) {
        for (q = p; q > s && q[-1] != ',' && q[-1] != '+'; --q)
            ;
        memmove(q, p, strlen(p) + 1);
    }
}

void Lines::read(FILE *f, bool tests)
{
    char buf[256];
    bool blank = true;
    while (fgets(buf, sizeof buf, f)) {
        buf[strcspn(buf, "\r\n")] = '\0';
        if (tests)
            same(buf);
        /* one empty line at most, none at the beginning */
        if (buf[0] || !blank)
            add(buf);
        blank = !buf[0];
    }
}

void Lines::item(int i, char *buf, int size)
{
    strncpy(buf, at(i), size - 1);
    buf[size - 1] = '\0';
}

/* ------------------------------------------------------------------ */

void Errors::clear()
{
    free(at_);
    at_ = 0;
    n_ = room_ = 0;
}

void Errors::find(int lines)
{
    Message m;
    clear();
    for (int i = 0; i < lines; ++i) {
        if (!parseMessage(lines_.at(i), m))
            continue;
        if (n_ == room_) {
            int *q = (int *)realloc(at_, (room_ + 64) * sizeof(int));
            if (!q)
                return;
            at_ = q;
            room_ += 64;
        }
        at_[n_++] = i;
    }
}

bool Errors::get(int i, Message &m) const
{
    return i >= 0 && i < n_ && parseMessage(lines_.at(at_[i]), m);
}

int Errors::of(int line) const
{
    for (int i = 0; i < n_; ++i)
        if (at_[i] == line)
            return i;
    return -1;
}

void Errors::item(int i, char *buf, int size)
{
    strncpy(buf, lines_.at(at_[i]), size - 1);
    buf[size - 1] = '\0';
}

} // namespace b16
