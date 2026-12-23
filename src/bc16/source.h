/*
 * BASIC-16 - source line readers.
 *
 * A reader returns one physical line at a time, without its line end.
 * CR, LF and CR LF all end a line; Ctrl-Z (1Ah) ends the file, as in DOS.
 */
#ifndef B16_SOURCE_H
#define B16_SOURCE_H

#include <stdio.h>

namespace b16 {

class Source {
public:
    virtual ~Source() {}
    /*
     * Reads the next line into buf (size bytes, NUL-terminated). Characters
     * that do not fit are skipped and *truncated is set. Returns false at
     * end of file. *len receives the full length of the line.
     */
    virtual bool readLine(char *buf, int size, int *len, bool *truncated) = 0;
};

/* Reads lines from a NUL-terminated string (unit tests). */
class StringSource : public Source {
public:
    explicit StringSource(const char *text) : p_(text) {}
    bool readLine(char *buf, int size, int *len, bool *truncated);

private:
    const char *p_;
};

/* Reads lines from an open file (binary mode); closes it if owned. */
class FileSource : public Source {
public:
    explicit FileSource(FILE *f, bool own = false) : f_(f), own_(own), eof_(false) {}
    ~FileSource();
    bool readLine(char *buf, int size, int *len, bool *truncated);

private:
    FileSource(const FileSource &);
    FileSource &operator=(const FileSource &);

    FILE *f_;
    bool own_;
    bool eof_;
};

} // namespace b16

#endif
