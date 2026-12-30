/*
 * IDE16 - files and directories.
 */
#ifndef B16_IDE_DISK_H
#define B16_IDE_DISK_H

#include "window.h"

namespace b16 {

class Text;

enum { PATH_SIZE = 260 };

const char *fileName(const char *path);     /* its last part */
/* name, from the directory dir if it is relative. False: too long */
bool fullPath(const char *dir, const char *name, char *out);
bool isDirectory(const char *path);
bool fileExists(const char *path);
/* To see that another program has changed a file: DOS only knows the time
   to 2 seconds, so the size counts too */
struct FileMark {
    long time, size;                    /* size -1: no file */
    bool operator==(const FileMark &m) const;
};
FileMark fileMark(const char *path);
void currentDirectory(char *out);
/* "*.BAS;*.BI", capitals or not */
bool matches(const char *patterns, const char *name);

/* 0, or an error message */
const char *readFile(Text &t, const char *path);
/* The old file is only replaced once the new one is complete */
const char *writeFile(Text &t, const char *path);

/* The names in a directory, sorted */
class Names : public Items {
public:
    Names() : text_(0), name_(0), used_(0), size_(0), n_(0), room_(0) {}
    virtual ~Names() { clear(); }
    void clear();
    /* dirs: the directories, and the drives if drives; else the files */
    void read(const char *dir, const char *patterns, bool dirs, bool drives);
    const char *at(int i) const { return text_ + name_[i]; }
    virtual int count() { return n_; }
    virtual void item(int i, char *buf, int size);
private:
    void add(const char *name);
    char *text_;
    int *name_;
    int used_, size_, n_, room_;
};

} // namespace b16

#endif
