/*
 * IDE16 - the Build menu: MAKE16 does the work, its messages are shown;
 * running the program.
 */
#include "../common/path.h"
#include "../common/platform.h"
#include "../common/spawn.h"
#include "app.h"
#include "theme.h"

#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

static const char outFile[] = "B16BUILD.$$$";
static const char optFile[] = "B16BUILD.PRJ";

/* The source to compile alone: the current file. False: there is none (the
   reason was shown) */
bool App::sourceAlone()
{
    Editor *e = docList_[doc_];
    if (!e->path[0] && !saveDoc(doc_, true))
        return false;
    const char *x = findExt(e->path);
    if (x && (stricmp_a(x, ".BAS") == 0 || stricmp_a(x, ".CLS") == 0))
        return true;
    ask("Build", "The current file is not a .BAS or .CLS", "&OK");
    return false;
}

/* Runs MAKE16 with its output in lines_. Its exit code; < 0: it did not
   run */
int App::make16(const char *dir, char **args)
{
    char tool[PATH_SIZE];
    int rc = -1;
    lines_.clear();
    errors_.clear();
    changeDirectory(dir);
    fflush(stdout);
    fflush(stderr);
    int out = ::open(outFile, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out >= 0) {
        int was = dup(1), err = dup(2);
        dup2(out, 1);
        dup2(out, 2);
        ::close(out);
#ifdef B16_HOST_UNIX
        sprintf(tool, "%smake16", tools_);
#else
        sprintf(tool, "%sMAKE16.EXE", tools_);
#endif
        /* (MAKE16 looks for the others where it is itself) */
        args[0] = fileExists(tool) ? tool : tool + strlen(tools_);
        rc = runProgram(args[0], args);
        dup2(was, 1);
        dup2(err, 2);
        ::close(was);
        ::close(err);
    }
    FILE *f = fopen(outFile, "r");
    if (f) {
        lines_.read(f, script.on());
        fclose(f);
    }
    ::remove(outFile);
    changeDirectory(start_);
    if (out < 0)
        lines_.add("IDE16 : fatal error : cannot write in the directory of "
                   "the program");
    else if (rc < 0)
        lines_.add(rc == -2 ? "IDE16 : fatal error : not enough memory for "
                              "MAKE16"
                            : "IDE16 : fatal error : MAKE16 not found");
    return rc;
}

/* C_COMPILE, C_MAKE, C_REBUILD. True: no error */
bool App::build(int what)
{
    char name[PRJ_NAME + 4], only[PRJ_NAME + 4], dir[PATH_SIZE];
    char opt[24];
    char *args[8];
    int n = 0, i;
    if (!endDebug("Build"))
        return false;
    if (hasPrj_ && what == C_COMPILE) {
        /* a file that does not belong to the project is compiled alone */
        if (!docs_ || !docList_[doc_]->path[0] ||
            !fromProject(docList_[doc_]->path, name, PRJ_NAME) ||
            prj_.find(name) < 0) {
            ask("Compile", "The current file is not in the project", "&OK");
            return false;
        }
    }
    if (!hasPrj_ && !sourceAlone())
        return false;
    /* the tools read the disk */
    int doc = doc_;
    for (i = 0; i < docs_; ++i)
        if (docList_[i]->path[0] &&
            (docList_[i]->text.modified() || !fileExists(docList_[i]->path)) &&
            !saveDoc(i, false))
            return false;
    doc_ = doc;

    const char *path = hasPrj_ ? prjPath_ : docList_[doc_]->path;
    int len = (int)(fileName(path) - path);
    if (strlen(path + len) >= PRJ_NAME) {
        ask("Build", "This name is too long", "&OK");
        return false;
    }
    sprintf(dir, "%.*s", len, path);
    if (len > 1 && dir[len - 2] != ':')
        dir[len - 1] = '\0';
#ifdef B16_HOST_UNIX
    const char *sw = "-";
#else
    const char *sw = "/";
#endif
    static char logo[] = "/NOLOGO", all[] = "/A", tool[] = "MAKE16";
    logo[0] = all[0] = sw[0];
    args[n++] = tool;
    args[n++] = logo;
    if (what == C_REBUILD)
        args[n++] = all;
    if (what == C_COMPILE) {
        if (hasPrj_)
            fromProject(docList_[doc_]->path, name, PRJ_NAME);
        sprintf(only, "%sC:%s", sw, hasPrj_ ? name : path + len);
        args[n++] = only;
    }
    if (!hasPrj_) {
        changeDirectory(dir);
        alone_.save(optFile);
        changeDirectory(start_);
        sprintf(opt, "%sO:%s", sw, optFile);
        args[n++] = opt;
    }
    strcpy(name, path + len);
    args[n++] = name;
    args[n] = 0;

    note("Building...");
    draw();
    s_.flush(mouseX_, mouseY_, false);
    int rc = make16(dir, args);
    if (!hasPrj_) {
        changeDirectory(dir);
        ::remove(optFile);
        changeDirectory(start_);
    }
    s_.forget();                        /* a tool may have written over it */
    errors_.find(lines_.count());
    buildList_.select(lines_.count() - 1);
    errorList_.select(0);
    strcpy(buildDir_, dir);
    if (rc == 0) {
        /* the last line says what was made */
        tab_ = errors_.count() ? T_ERRORS : T_BUILD;
        note(what == C_COMPILE ? "Compiled without errors"
             : lines_.count() ? lines_.at(lines_.count() - 1) : "");
        return true;
    }
    tab_ = errors_.count() ? T_ERRORS : T_BUILD;
    layout_.show(P_BOTTOM, true);
    if (zoomed_)
        zoom(false);
    /* the first error, not a warning */
    Message m;
    for (i = 0; errors_.get(i, m) && m.warning; ++i)
        ;
    if (i < errors_.count()) {
        errorList_.select(i);
        goToError(i);
    }
    return false;
}

/* The place of a message, if it has one; its text in the status bar */
void App::goToError(int i)
{
    char path[PATH_SIZE], text[sizeof note_];
    Message m;
    if (!errors_.get(i, m))
        return;
    sprintf(text, "%.*s", (int)sizeof text - 1, m.text);
    if (m.line && fullPath(buildDir_, m.file, path) && fileExists(path) &&
        openFile(path)) {
        Pos p;
        Editor *e = docList_[doc_];
        p.set(m.line - 1, m.col ? m.col - 1 : 0);
        e->select(p, p);
    } else {
        tab_ = T_ERRORS;
        showPanel(P_BOTTOM, true);
    }
    note(text);
}

void App::nextError(int by)
{
    int n = errors_.count();
    errorList_.select((errorList_.sel + by + n) % n);
    goToError(errorList_.sel);
}

/* ------------------------------------------------------------------ */

#ifdef B16_HOST_UNIX

/* A DOS program: DOSBox shows it */
void App::runExe(const char *dir, const char *exe)
{
    char mount[PATH_SIZE + 16], line[PRJ_NAME + 100];
    static char *args[] = { "dosbox", "-c", 0, "-c", "C:", "-c", 0, "-c",
                            "PAUSE", "-c", "EXIT", 0 };
    if (script.on()) {
        note("Programs run under DOS");
        return;
    }
    sprintf(mount, "MOUNT C \"%s\"", dir);
    sprintf(line, "%s %s", exe, runArgs_);
    args[2] = mount;
    args[6] = line;
    /* its messages would be written over the screen */
    int was = dup(1), err = dup(2), out = ::open("/dev/null", O_WRONLY);
    dup2(out, 1);
    dup2(out, 2);
    int rc = runProgram("dosbox", args);
    dup2(was, 1);
    dup2(err, 2);
    ::close(was);
    ::close(err);
    ::close(out);
    s_.forget();
    if (rc < 0)
        ask("Start", "DOSBox was not found: it runs DOS programs here",
            "&OK");
}

#else

void App::runExe(const char *dir, const char *exe)
{
    char *args[3];
    char line[80];
    args[0] = (char *)exe;
    args[1] = runArgs_[0] ? runArgs_ : 0;
    args[2] = 0;
    d_->close();
    changeDirectory(dir);
    int rc = runProgram(exe, args);
    changeDirectory(start_);
    if (rc >= 0 && !script.on())
        d_->pause();
    if (!d_->open()) {
        /* it was open a moment ago: any other one will do */
        const char *err = setDisplay(DK_VGA25);
        if (err) {
            quit_ = true;
            return;
        }
    }
    d_->palette(thePalette);
    s_.forget();
    if (rc < 0) {
        ask("Start", rc == -2 ? "Not enough memory for the program"
                              : "The program cannot be run", "&OK");
    } else {
        sprintf(line, "The program ended (exit code %d)", rc);
        note(line);
    }
}

#endif

void App::start()
{
    char exe[PRJ_NAME];
    bool begun;
    if (startDebug(begun)) {
        if (begun)
            debugGo(DG_RUN, false);
        return;
    }
    const char *path = hasPrj_ ? prjPath_ : docList_[doc_]->path;
    if ((hasPrj_ ? prj_ : alone_).exeName(fileName(path), exe, sizeof exe))
        runExe(buildDir_, exe);
}

bool App::buildEnabled(int c) const
{
    switch (c) {
    case C_NEXTERR: case C_PREVERR: return ((Errors &)errors_).count() > 0;
    case C_COMPILE: return docs_ > 0;
    }
    return hasPrj_ || docs_ > 0;
}

void App::buildCommand(int c)
{
    switch (c) {
    case C_COMPILE: case C_MAKE: case C_REBUILD: build(c); break;
    case C_NEXTERR: nextError(1); break;
    case C_PREVERR: nextError(-1); break;
    case C_CONT:
        if (debug_.on())
            debugGo(DG_RUN, false);
        else
            start();
        break;
    case C_START: start(); break;
    }
}

} // namespace b16
