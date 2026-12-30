/*
 * MAKE16 - building (see build.h).
 */
#include "build.h"
#include "../bc16/clsdecl.h"
#include "../common/path.h"
#include "../common/platform.h"
#include "../common/spawn.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

namespace b16 {

static const char stateHead[] = "B16BLD 1";
static const char answers[] = "B16LINK.$$$";    /* a response file */
static const char runtime[] = "B16RT.LIB";

enum { COMMAND = 120 };                 /* what DOS takes */

/* size -1: no file */
static void mark(const char *name, long &size, long &time)
{
    struct stat s;
    bool ok = stat(name, &s) == 0;
    size = ok ? (long)s.st_size : -1;
    time = ok ? (long)s.st_mtime : 0;
}

static bool exists(const char *name)
{
    long size, time;
    mark(name, size, time);
    return size >= 0;
}

Builder::Builder(Project &p, const char *path, const char *tools) :
    all(false), p_(p), nargs_(0), used_(0),
    tooLong_(false), compiled_(false), entries_(0)
{
    strcpy(path_, path);
    strcpy(tools_, tools);
    if (!replaceExt(path, ".BLD", state_, sizeof state_))
        state_[0] = '\0';
    loadState();
}

Builder::~Builder()
{
    while (entries_) {
        Entry *e = entries_;
        entries_ = e->next;
        delete e;
    }
}

/* ------------------------------------------------------------------ */

void Builder::loadState()
{
    char line[PRJ_NAME + 80], name[PRJ_NAME + 80], kind;
    FILE *f = fopen(state_, "r");
    if (!f)
        return;
    if (fgets(line, sizeof line, f) &&
        strncmp(line, stateHead, sizeof stateHead - 1) == 0)
        while (fgets(line, sizeof line, f)) {
            Sum from, how;
            long size, time;
            if (sscanf(line, "%c %lx %lx %ld %ld %s", &kind, &from, &how,
                       &size, &time, name) != 6 || strlen(name) >= PRJ_NAME)
                continue;
            Entry *e = entry(kind, name, true);
            e->from = from;
            e->how = how;
            e->size = size;
            e->time = time;
        }
    fclose(f);
}

void Builder::saveState()
{
    FILE *f = fopen(state_, "w");
    if (!f)
        return;                         /* all is compiled the next time */
    fprintf(f, "%s\n", stateHead);
    for (Entry *e = entries_; e; e = e->next)
        if (e->size >= 0)
            fprintf(f, "%c %08lx %08lx %ld %ld %s\n", e->kind, e->from,
                    e->how, e->size, e->time, e->name);
    fclose(f);
}

Builder::Entry *Builder::entry(char kind, const char *name, bool create)
{
    Entry **p = &entries_;
    for (; *p; p = &(*p)->next)
        if ((*p)->kind == kind && stricmp_a((*p)->name, name) == 0)
            return *p;
    if (!create)
        return 0;
    Entry *e = new Entry;
    memset(e, 0, sizeof *e);
    e->kind = kind;
    e->size = -1;
    strcpy(e->name, name);
    *p = e;
    return e;
}

bool Builder::fresh(char kind, const char *name, Sum from, Sum how)
{
    long size, time;
    Entry *e = entry(kind, name, false);
    if (!e || e->size < 0 || e->from != from || e->how != how)
        return false;
    mark(name, size, time);
    return size == e->size && time == e->time;
}

void Builder::remember(char kind, const char *name, Sum from, Sum how)
{
    Entry *e = entry(kind, name, true);
    e->from = from;
    e->how = how;
    mark(name, e->size, e->time);
}

void Builder::forget(char kind, const char *name)
{
    Entry *e = entry(kind, name, false);
    if (e)
        e->size = -1;
}

/* ------------------------------------------------------------------ */

void Builder::add(const char *s)
{
    int n = (int)strlen(s) + 1;
    if (used_ + n > (int)sizeof text_ || nargs_ >= 62) {
        tooLong_ = true;
        return;
    }
    args_[nargs_++] = strcpy(text_ + used_, s);
    args_[nargs_] = 0;
    used_ += n;
}

/* "/E /AH": each one, as this system writes them */
void Builder::addSwitches(const char *s)
{
    char w[PRJ_SWITCHES];
    while (*s) {
        while (*s == ' ' || *s == '\t')
            ++s;
        int n = 0;
        while (*s && *s != ' ' && *s != '\t') {
            char c = *s++;
#ifdef B16_HOST_UNIX
            if (c == '/')
                c = '-';
#endif
            if (n < PRJ_SWITCHES - 1)
                w[n++] = c;
        }
        w[n] = '\0';
        if (n)
            add(w);
    }
}

bool Builder::begin(const char *tool)
{
    nargs_ = used_ = 0;
    tooLong_ = false;
#ifdef B16_HOST_UNIX
    char low[16];
    int i = 0;
    for (; tool[i]; ++i)
        low[i] = (char)(tool[i] >= 'A' && tool[i] <= 'Z' ? tool[i] + 32
                                                         : tool[i]);
    low[i] = '\0';
    sprintf(program_, "%s%s", tools_, low);
#else
    sprintf(program_, "%s%s.EXE", tools_, tool);
#endif
    if (!tools_[0] || !exists(program_))
        memmove(program_, program_ + strlen(tools_), strlen(program_) -
                                                    strlen(tools_) + 1);
    add(tool);
    addSwitches("/NOLOGO");
    return true;
}

/* The command, and the tool itself */
Sum Builder::commandSum()
{
    long m[2];
    mark(program_, m[0], m[1]);
    Sum s = addSum(0, m, sizeof m);
    return addSum(s, text_, used_);
}

/* The exit code */
int Builder::run()
{
    int n = 0, i;
    for (i = 1; i < nargs_; ++i)
        n += (int)strlen(args_[i]) + 1;
    if (tooLong_ || n > COMMAND) {
        printf("MAKE16 : fatal error : the command line of %s is too long "
               "for %s\n", args_[0], args_[nargs_ - 1]);
        return 2;
    }
    for (i = 0; i < nargs_; ++i)
        printf("%s%s", i ? " " : "", args_[i]);
    printf("\n");
    fflush(stdout);
    int rc = runProgram(program_, args_);
    if (rc < 0) {
        printf("MAKE16 : fatal error : cannot run %s: %s\n", program_,
               rc == -2 ? "not enough memory" : "not found");
        rc = 2;
    }
    return rc;
}

/* A switch of BC16 among those already given */
static bool given(char **args, int n, const char *name)
{
    for (int i = 1; i < n; ++i)
        if (isSwitchChar(args[i][0]) && stricmp_a(args[i] + 1, name) == 0)
            return true;
    return false;
}

/* The .BI of a .CLS, when its text has changed */
int Builder::declarations(int i)
{
    const char *name = p_.at(i).name;
    char bi[PRJ_NAME], line[2 * PRJ_NAME + 4];
    Scan s;
    if (!scanFile(name, false, s) ||
        !replaceExt(name, ".BI", bi, sizeof bi))
        return 0;                       /* its compilation will tell */
    FILE *f = fopen(bi, "r");
    if (f) {
        /* one written by hand is the user's own */
        bool ours = fgets(line, sizeof line, f) &&
                    strncmp(line, declMark, strlen(declMark)) == 0;
        fclose(f);
        if (!ours)
            return 0;
    }
    begin("BC16");
    addSwitches("/ZB");
    Sum how = commandSum();
    if (!all && fresh('b', bi, s.sum, how))
        return 0;
    sprintf(line, "%s,%s;", name, bi);
    add(line);
    int rc = run();
    if (rc)
        forget('b', bi);
    else
        remember('b', bi, s.sum, how);
    return rc;
}

int Builder::object(int i, bool always)
{
    ProjectFile &pf = p_.at(i);
    char obj[PRJ_NAME], line[2 * PRJ_NAME + 4];
    Scan s;
    if (!scanFile(pf.name, true, s)) {
        printf("MAKE16 : fatal error : cannot open %s\n", pf.name);
        return 2;
    }
    if (!replaceExt(pf.name, ".OBJ", obj, sizeof obj)) {
        printf("MAKE16 : fatal error : file name too long: %s\n", pf.name);
        return 2;
    }
    begin("BC16");
    addSwitches(p_.compile);
    addSwitches(pf.switches);
    if (p_.debug && !given(args_, nargs_, "ZI"))
        addSwitches("/ZI");
    /* what QBX's own environment also adds by itself */
    bool x = given(args_, nargs_, "X");
    if (s.needsX && !x)
        addSwitches("/X");
    else if (s.needsE && !x && !given(args_, nargs_, "E"))
        addSwitches("/E");
    if (s.needsV && !given(args_, nargs_, "V") && !given(args_, nargs_, "W"))
        addSwitches("/V");
    sprintf(line, "%s,%s;", pf.name, obj);
    add(line);
    Sum how = commandSum();
    if (!always && fresh('o', obj, s.sum, how))
        return 0;
    compiled_ = true;
    remove(obj);
    int rc = run();
    if (rc) {
        /* half an object must not be taken for a good one */
        remove(obj);
        forget('o', obj);
    } else {
        remember('o', obj, s.sum, how);
    }
    return rc;
}

/* A.BAS and A.CLS would write the same A.OBJ */
int Builder::checkNames()
{
    char a[PRJ_NAME], b[PRJ_NAME];
    int sources = 0;
    for (int i = 0; i < p_.count(); ++i) {
        if (p_.at(i).kind() > FK_CLASS)
            continue;
        ++sources;
        replaceExt(p_.at(i).name, ".OBJ", a, sizeof a);
        for (int k = 0; k < i; ++k)
            if (p_.at(k).kind() <= FK_CLASS &&
                replaceExt(p_.at(k).name, ".OBJ", b, sizeof b) &&
                stricmp_a(a, b) == 0) {
                printf("MAKE16 : fatal error : %s and %s would both give "
                       "%s\n", p_.at(k).name, p_.at(i).name, a);
                return 2;
            }
    }
    if (!sources) {
        printf("MAKE16 : fatal error : no source file in %s\n", path_);
        return 2;
    }
    return 0;
}

int Builder::link()
{
    char exe[PRJ_NAME], name[PRJ_NAME], lib[PRJ_NAME + 16];
    int i;
    long m[2];
    if (!p_.exeName(path_, exe, sizeof exe)) {
        printf("MAKE16 : fatal error : file name too long\n");
        return 2;
    }
    begin("LINK16");
    addSwitches("/BATCH");
    if (!p_.qbx)
        addSwitches("/NOD");
    if (p_.debug)
        addSwitches("/CO");
    addSwitches(p_.link);
    Sum how = commandSum(), from = 0;
    int switches = nargs_;
    FILE *f = fopen(answers, "w");
    if (!f) {
        printf("MAKE16 : fatal error : cannot write %s\n", answers);
        return 2;
    }
    char one[512];
    int n = 0;
    bool fits = true;
    /* the objects, the main module first; then the libraries, ours last */
    for (int pass = 0; pass < 2; ++pass) {
        bool some = false;
        for (i = 0; i <= p_.count(); ++i) {
            if (i < p_.count()) {
                FileKind k = p_.at(i).kind();
                if (k == FK_OTHER || (k == FK_LIBRARY) != (pass == 1))
                    continue;
                strcpy(lib, p_.at(i).name);
                if (k <= FK_CLASS) {
                    replaceExt(p_.at(i).name, ".OBJ", name, sizeof name);
                    strcpy(lib, name);
                }
            } else {
                if (pass == 0 || p_.qbx)
                    break;
                sprintf(lib, "%s%s", tools_, runtime);
                if (!tools_[0] || !exists(lib))
                    strcpy(lib, runtime);
            }
            mark(lib, m[0], m[1]);
            from = addSum(from, lib, (int)strlen(lib) + 1);
            from = addSum(from, m, sizeof m);
            fprintf(f, "%s%s", some ? "+\n" : "", lib);
            if (n + strlen(lib) + 2 < sizeof one)
                n += sprintf(one + n, "%s%s", some ? "+" : "", lib);
            else
                fits = false;
            some = true;
        }
        if (pass == 0) {
            fprintf(f, "\n%s\nNUL\n", exe);
            if (n + strlen(exe) + 8 < sizeof one)
                n += sprintf(one + n, ",%s,NUL,", exe);
            else
                fits = false;
        }
    }
    fprintf(f, ";\n");
    if (n + 2 < (int)sizeof one)
        strcpy(one + n, ";");
    bool written = !ferror(f);
    written = fclose(f) == 0 && written;
    from = addSum(from, exe, (int)strlen(exe));
    int rc = 0;
    if (!all && !compiled_ && fresh('e', exe, from, how)) {
        printf("%s : up to date\n", exe);
    } else if (!written) {
        printf("MAKE16 : fatal error : cannot write %s\n", answers);
        rc = 2;
    } else {
        for (i = 1; i < switches; ++i)
            n += (int)strlen(args_[i]) + 1;
        if (fits && n < COMMAND) {
            add(one);
        } else {
            char at[16];
            sprintf(at, "@%s", answers);
            add(at);
        }
        remove(exe);
        rc = run();
        if (rc) {
            remove(exe);
            forget('e', exe);
        } else {
            remember('e', exe, from, how);
            printf("%s : made\n", exe);
        }
    }
    remove(answers);
    return rc;
}

int Builder::make()
{
    int worst = checkNames(), i, rc, bad = 0;
    if (worst)
        return worst;
    /* all the .BI first: any source may include them */
    for (i = 0; i < p_.count(); ++i)
        if (p_.at(i).kind() == FK_CLASS &&
            (rc = declarations(i)) > worst)
            worst = rc;
    for (i = 0; i < p_.count(); ++i)
        if (p_.at(i).kind() <= FK_CLASS && (rc = object(i, all)) != 0) {
            ++bad;
            if (rc > worst)
                worst = rc;
        }
    if (worst)
        printf("\nNot linked: %d file%s with errors\n", bad,
               bad == 1 ? "" : "s");
    else
        worst = link();
    saveState();
    return worst;
}

int Builder::compile(const char *name)
{
    int i = p_.find(name), rc = 0;
    if (i < 0 || p_.at(i).kind() > FK_CLASS) {
        printf("MAKE16 : fatal error : %s is not a source file of %s\n",
               name, path_);
        return 2;
    }
    for (int k = 0; !rc && k < p_.count(); ++k)
        if (p_.at(k).kind() == FK_CLASS)
            rc = declarations(k);
    if (!rc)
        rc = object(i, true);
    saveState();
    return rc;
}

} // namespace b16
