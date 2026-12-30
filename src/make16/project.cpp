/*
 * MAKE16 - projects (see project.h).
 */
#include "project.h"
#include "../common/path.h"
#include "../common/platform.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

static bool hasExt(const char *name, const char *ext)
{
    const char *e = findExt(name);
    return e && stricmp_a(e, ext) == 0;
}

bool isProjectName(const char *path)
{
    return hasExt(path, ".PRJ") || hasExt(path, ".MAK");
}

FileKind ProjectFile::kind() const
{
    return hasExt(name, ".BAS") ? FK_SOURCE
         : hasExt(name, ".CLS") ? FK_CLASS
         : hasExt(name, ".OBJ") ? FK_OBJECT
         : hasExt(name, ".LIB") ? FK_LIBRARY : FK_OTHER;
}

Project::Project() : file_(0), n_(0), room_(0)
{
    clear();
}

Project::~Project()
{
    clear();
    free(file_);
}

void Project::clear()
{
    while (n_)
        delete file_[--n_];
    exe[0] = compile[0] = link[0] = error_[0] = '\0';
    qbx = debug = false;
}

int Project::find(const char *name) const
{
    for (int i = 0; i < n_; ++i)
        if (stricmp_a(file_[i]->name, name) == 0)
            return i;
    return -1;
}

bool Project::add(const char *name, const char *switches)
{
    if (strlen(name) >= PRJ_NAME || strlen(switches) >= PRJ_SWITCHES)
        return false;
    if (n_ == room_) {
        ProjectFile **p = (ProjectFile **)realloc(file_, (room_ + 32) *
                                                         sizeof *file_);
        if (!p)
            return false;
        file_ = p;
        room_ += 32;
    }
    ProjectFile *f = new ProjectFile;
    if (!f)
        return false;
    strcpy(f->name, name);
    /* either separator, as this system wants it: / would begin a switch */
    for (char *p = f->name; *p; ++p)
        if (*p == '/' || *p == '\\')
            *p = B16_PATH_SEP;
    strcpy(f->switches, switches);
    file_[n_++] = f;
    return true;
}

void Project::remove(int i)
{
    delete file_[i];
    --n_;
    for (; i < n_; ++i)
        file_[i] = file_[i + 1];
}

void Project::toFront(int i)
{
    ProjectFile *f = file_[i];
    for (; i > 0; --i)
        file_[i] = file_[i - 1];
    file_[0] = f;
}

bool Project::exeName(const char *path, char *out, int size) const
{
    return exe[0] ? defaultExt(exe, ".EXE", out, size)
                  : replaceExt(path, ".EXE", out, size);
}

/* Without the blanks around it */
static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t')
        ++s;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        --e;
    *e = '\0';
    return s;
}

static bool copy(char *to, const char *s, int size)
{
    if ((int)strlen(s) >= size)
        return false;
    strcpy(to, s);
    return true;
}

bool Project::line(char *s, bool files)
{
    char *v = strchr(s, '=');
    if (!v)
        return false;
    *v++ = '\0';
    s = trim(s);
    v = trim(v);
    if (stricmp_a(s, "file") == 0) {
        char *sw = v;
        while (*sw && *sw != ' ' && *sw != '\t')
            ++sw;
        if (*sw)
            *sw++ = '\0';
        return *v && (!files || add(v, trim(sw)));
    }
    if (stricmp_a(s, "exe") == 0)
        return !files || copy(exe, v, sizeof exe);
    if (stricmp_a(s, "compile") == 0)
        return copy(compile, v, sizeof compile);
    if (stricmp_a(s, "link") == 0)
        return copy(link, v, sizeof link);
    bool on = stricmp_a(v, "on") == 0;
    if (stricmp_a(s, "debug") == 0) {
        debug = on;
        return on || stricmp_a(v, "off") == 0;
    }
    if (stricmp_a(s, "runtime") == 0) {
        qbx = stricmp_a(v, "qbx") == 0;
        return qbx || stricmp_a(v, "b16") == 0;
    }
    return false;
}

bool Project::read(const char *path, bool files)
{
    char buf[PRJ_NAME + PRJ_SWITCHES + 40], was[60];
    bool mak = hasExt(path, ".MAK"), ok = true;
    FILE *f = fopen(path, "r");
    if (!f) {
        sprintf(error_, "cannot open %.*s", PRJ_NAME, path);
        return false;
    }
    for (int n = 1; ok && fgets(buf, sizeof buf, f); ++n) {
        char *s = buf;
        s[strcspn(s, "\r\n\x1A")] = '\0';
        s = trim(s);
        sprintf(was, "%.50s", s);
        if (!*s || *s == '\'' || *s == '#')
            continue;
        ok = mak ? add(s) : line(s, files);
        if (ok && mak && !findExt(file_[n_ - 1]->name) &&
            strlen(s) + 5 < PRJ_NAME)
            strcat(file_[n_ - 1]->name, ".BAS");
        if (!ok)
            sprintf(error_, "%.*s(%d) : not understood: %s", PRJ_NAME, path,
                    n, was);
    }
    fclose(f);
    return ok;
}

bool Project::load(const char *path)
{
    clear();
    return read(path, true);
}

bool Project::loadOptions(const char *path)
{
    return read(path, false);
}

bool Project::save(const char *path)
{
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "' BASIC-16 project\n");
        if (exe[0])
            fprintf(f, "exe = %s\n", exe);
        if (compile[0])
            fprintf(f, "compile = %s\n", compile);
        if (link[0])
            fprintf(f, "link = %s\n", link);
        if (qbx)
            fprintf(f, "runtime = qbx\n");
        if (debug)
            fprintf(f, "debug = on\n");
        for (int i = 0; i < n_; ++i)
            fprintf(f, "file = %s%s%s\n", file_[i]->name,
                    file_[i]->switches[0] ? " " : "", file_[i]->switches);
        bool ok = !ferror(f);
        if (fclose(f) == 0 && ok)
            return true;
    }
    sprintf(error_, "cannot write %.*s", PRJ_NAME, path);
    return false;
}

} // namespace b16
