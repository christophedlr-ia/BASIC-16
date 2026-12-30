/*
 * IDE16 - files and directories (see disk.h).
 */
#include "../common/platform.h"
#include "disk.h"
#include "text.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#ifdef B16_HOST_UNIX
#include <dirent.h>
#include <unistd.h>
#else
#include <direct.h>
#include <dos.h>
#include <io.h>
#endif

namespace b16 {

static bool separator(char c)
{
#ifdef B16_HOST_UNIX
    return c == '/';
#else
    return c == '\\' || c == '/' || c == ':';
#endif
}

const char *fileName(const char *path)
{
    const char *p = path + strlen(path);
    while (p > path && !separator(p[-1]))
        --p;
    return p;
}

/* Without ".", ".." and "//" (_fullpath leaves them): a file has only one
   path. Only a root ends with a separator */
static void tidy(char *path)
{
#ifdef B16_HOST_UNIX
    char *root = path + 1;
#else
    char *root = path + (path[1] == ':' ? 3 : 1);
#endif
    char *to = root;
    const char *p = root;
    while (*p) {
        size_t n = 0, next;
        while (p[n] && !separator(p[n]))
            ++n;
        for (next = n; p[next] && separator(p[next]);)
            ++next;                     /* ("to" may overwrite them) */
        bool last = !p[next];
        if (n == 2 && p[0] == '.' && p[1] == '.') {
            if (to > root)
                --to;
            while (to > root && !separator(to[-1]))
                --to;
        } else if (n && !(n == 1 && p[0] == '.')) {
            memmove(to, p, n);
            to += n;
            *to++ = B16_PATH_SEP;
        }
        if (last)
            break;
        p += next;
    }
    if (to > root)
        --to;
    *to = '\0';
}

bool fullPath(const char *dir, const char *name, char *out)
{
    char t[PATH_SIZE * 2];
    if (strlen(dir) + strlen(name) + 2 > PATH_SIZE)
        return false;
#ifdef B16_HOST_UNIX
    bool alone = name[0] == '/';
#else
    /* "\X": from the root of the directory's drive */
    bool alone = name[0] && name[1] == ':';
    if (name[0] == '\\' || name[0] == '/') {
        sprintf(t, "%.2s%s", dir, name);
        return _fullpath(out, t, PATH_SIZE) != 0;
    }
#endif
    if (alone)
        strcpy(t, name);
    else
        sprintf(t, "%s%c%s", dir, B16_PATH_SEP, name);
    if (!_fullpath(out, t, PATH_SIZE))
        return false;
    tidy(out);
#ifdef B16_HOST_DOS
    strupr(out);
#endif
    return true;
}

bool isDirectory(const char *path)
{
    struct stat s;
    return stat(path, &s) == 0 && S_ISDIR(s.st_mode);
}

bool fileExists(const char *path)
{
    struct stat s;
    return stat(path, &s) == 0;
}

bool FileMark::operator==(const FileMark &m) const
{
    return time == m.time && size == m.size;
}

FileMark fileMark(const char *path)
{
    struct stat s;
    FileMark m;
    bool ok = stat(path, &s) == 0;
    m.time = ok ? (long)s.st_mtime : 0;
    m.size = ok ? (long)s.st_size : -1;
    return m;
}

void currentDirectory(char *out)
{
    if (!getcwd(out, PATH_SIZE))
        strcpy(out, ".");
}

static bool matchOne(const char *p, const char *e, const char *s)
{
    for (; p < e; ++p, ++s) {
        if (*p == '*') {
            /* (*.* also takes the names without a point) */
            if (e - p == 3 && p[1] == '.' && p[2] == '*')
                return true;
            for (;; ++s) {
                if (matchOne(p + 1, e, s))
                    return true;
                if (!*s)
                    return false;
            }
        }
        if (!*s || (*p != '?' && toupper((U8)*p) != toupper((U8)*s)))
            return false;
    }
    return !*s;
}

bool matches(const char *p, const char *name)
{
    for (;;) {
        const char *e = p + strcspn(p, "; ");
        if (e > p && matchOne(p, e, name))
            return true;
        if (!*e)
            return false;
        p = e + 1;
    }
}

/* ------------------------------------------------------------------ */

const char *readFile(Text &t, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return "Cannot read the file";
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);
    const char *err = 0;
    int first = getc(f);
    rewind(f);
    /* (QBX's File, Save As... offers both formats) */
    if (first == 0xFC)
        err = "This file is in QBX's own format: save it as Text in QBX";
    else if (!t.load(f, size))
        err = "Out of memory: the file is too big";
    else if (ferror(f))
        err = "Cannot read the file";
    fclose(f);
    if (err)
        t.clear();
    return err;
}

const char *writeFile(Text &t, const char *path)
{
    char temp[PATH_SIZE + 16];
    const char *name = fileName(path), *target = temp;
    struct stat s;
    bool old = stat(path, &s) == 0;
    if (old && S_ISDIR(s.st_mode))
        return "This is a directory";
    if (old && access(path, 2) != 0)
        return "The file is read-only";
    sprintf(temp, "%.*sB16SAVE.$$$", (int)(name - path), path);
#ifdef B16_HOST_UNIX
    /* a link keeps what it leads to */
    struct stat l;
    if (old && lstat(path, &l) == 0 && S_ISLNK(l.st_mode))
        target = path;
#endif
    FILE *f = fopen(target, "wb");
    if (!f)
        return "Cannot write in this directory";
    bool ok = t.write(f);
    ok = fflush(f) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    if (!ok) {
        if (target == temp)
            remove(temp);
        return "The disk is full: the file is not saved";
    }
    if (target == path)
        return 0;
#ifdef B16_HOST_UNIX
    if (old)
        chmod(temp, s.st_mode & 0777);
#else
    if (old && remove(path) != 0) {
        remove(temp);
        return "The old file cannot be replaced";
    }
#endif
    if (rename(temp, path) != 0) {
#ifdef B16_HOST_UNIX
        remove(temp);
        return "The old file cannot be replaced";
#else
        return "The text is in B16SAVE.$$$: it could not be renamed";
#endif
    }
    return 0;
}

/* ------------------------------------------------------------------ */

void Names::clear()
{
    free(text_);
    free(name_);
    text_ = 0;
    name_ = 0;
    used_ = size_ = n_ = room_ = 0;
}

void Names::add(const char *s)
{
    int len = strlen(s) + 1, i;
    if (used_ + len > size_) {
        char *t = (char *)realloc(text_, size_ + len + 2048);
        if (!t)
            return;
        text_ = t;
        size_ += len + 2048;
    }
    if (n_ == room_) {
        int *q = (int *)realloc(name_, (room_ + 128) * sizeof(int));
        if (!q)
            return;
        name_ = q;
        room_ += 128;
    }
    memcpy(text_ + used_, s, len);
    for (i = n_++; i && stricmp_a(at(i - 1), s) > 0; --i)
        name_[i] = name_[i - 1];
    name_[i] = used_;
    used_ += len;
}

void Names::item(int i, char *buf, int size)
{
    strncpy(buf, at(i), size - 1);
    buf[size - 1] = '\0';
}

void Names::read(const char *dir, const char *patterns, bool dirs, bool drives)
{
    clear();
#ifdef B16_HOST_UNIX
    drives = false;
    DIR *d = opendir(dir);
    struct dirent64 *e;
    char p[PATH_SIZE * 2];
    if (d) {
        while ((e = readdir64(d)) != 0) {
            if (strcmp(e->d_name, ".") == 0 ||
                strlen(dir) + strlen(e->d_name) + 2 > PATH_SIZE ||
                (e->d_name[0] == '.' && strcmp(e->d_name, "..") != 0))
                continue;
            sprintf(p, "%s/%s", dir, e->d_name);
            if (isDirectory(p) != dirs)
                continue;
            if (dirs || matches(patterns, e->d_name))
                add(e->d_name);
        }
        closedir(d);
    }
#else
    char p[PATH_SIZE + 8];
    size_t len = strlen(dir);
    sprintf(p, "%s%s*.*", dir, len && separator(dir[len - 1]) ? "" : "\\");
    struct find_t f;
    unsigned rc = _dos_findfirst(p, dirs ? _A_SUBDIR | _A_HIDDEN : _A_RDONLY,
                                 &f);
    for (; rc == 0; rc = _dos_findnext(&f)) {
        bool sub = (f.attrib & _A_SUBDIR) != 0;
        if (sub != dirs || strcmp(f.name, ".") == 0)
            continue;
        if (dirs || matches(patterns, f.name))
            add(f.name);
    }
    if (drives) {
        /* a drive exists if it can be made the current one */
        unsigned was, now, last;
        char n[8];
        _dos_getdrive(&was);
        for (unsigned i = 1; i <= 26; ++i) {
            _dos_setdrive(i, &last);
            _dos_getdrive(&now);
            if (now == i) {
                sprintf(n, "[-%c-]", 'A' + i - 1);
                add(n);
            }
        }
        _dos_setdrive(was, &last);
    }
#endif
}

} // namespace b16
