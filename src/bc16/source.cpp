#include "source.h"

namespace b16 {

enum { CTRL_Z = 0x1A };

/* Appends c to buf if it fits. */
static void put(char *buf, int size, int *n, bool *truncated, char c)
{
    if (*n + 1 < size)
        buf[*n] = c;
    else
        *truncated = true;
    ++*n;
}

bool StringSource::readLine(char *buf, int size, int *len, bool *truncated)
{
    *truncated = false;
    if (*p_ == '\0' || *p_ == CTRL_Z)
        return false;

    int n = 0;
    while (*p_ && *p_ != '\r' && *p_ != '\n' && *p_ != CTRL_Z)
        put(buf, size, &n, truncated, *p_++);
    if (*p_ == '\r')
        ++p_;
    if (*p_ == '\n')
        ++p_;
    buf[n < size ? n : size - 1] = '\0';
    *len = n;
    return true;
}

FileSource::~FileSource()
{
    if (own_ && f_)
        fclose(f_);
}

bool FileSource::readLine(char *buf, int size, int *len, bool *truncated)
{
    *truncated = false;
    if (eof_)
        return false;

    int n = 0;
    int c = getc(f_);
    if (c == EOF || c == CTRL_Z) {
        eof_ = true;
        return false;
    }
    while (c != EOF && c != '\r' && c != '\n' && c != CTRL_Z) {
        put(buf, size, &n, truncated, (char)c);
        c = getc(f_);
    }
    if (c == '\r') {
        c = getc(f_);
        if (c != '\n' && c != EOF)
            ungetc(c, f_);
    }
    if (c == EOF || c == CTRL_Z)
        eof_ = true;
    buf[n < size ? n : size - 1] = '\0';
    *len = n;
    return true;
}

} // namespace b16
