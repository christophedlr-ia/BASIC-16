/*
 * IDE16 - the project: its menu, its panel, its options, and what is
 * remembered from one time to the next (.SES).
 */
#include "../common/path.h"
#include "../common/platform.h"
#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

void ProjectItems::item(int i, char *buf, int)
{
    const ProjectFile &f = p_.at(i);
    /* the main module first, with its mark */
    sprintf(buf, "%c %.60s", i == 0 && f.kind() <= FK_CLASS ? 0x10 : ' ',
            f.name);
}

/* The name of a file as the project writes it: from its directory */
bool App::fromProject(const char *path, char *out, int size) const
{
    size_t n = strlen(prjDir_);
    bool in = strncmp(path, prjDir_, n) == 0 &&
              (path[n] == B16_PATH_SEP || (n && prjDir_[n - 1] == B16_PATH_SEP));
    if (in)
        path += path[n] == B16_PATH_SEP ? n + 1 : n;
    if (strlen(path) >= (size_t)size)
        return false;
    strcpy(out, path);
    return true;
}

bool App::saveProject()
{
    if (prj_.save(prjPath_))
        return true;
    ask("Project", "The project file cannot be written", "&OK");
    return false;
}

static void directoryOf(const char *path, char *out)
{
    int n = (int)(fileName(path) - path);
    memcpy(out, path, n);
    out[n] = '\0';
    /* a root keeps its separator */
    if (n > 1 && out[n - 2] != ':')
        out[n - 1] = '\0';
}

/* A .PRJ, or a .MAK, from which a .PRJ is made */
bool App::openProject(const char *path)
{
    char prj[PATH_SIZE], line[80];
    Project *p = new Project;
    const char *ext = findExt(path);
    bool mak = ext && stricmp_a(ext, ".MAK") == 0;
    strcpy(prj, path);
    if (mak)
        replaceExt(path, ".PRJ", prj, sizeof prj);
    if (mak && fileExists(prj)) {
        sprintf(line, "%.30s exists already. Open it?", fileName(prj));
        if (ask("Open", line, "&Yes|&No") != 1) {
            delete p;
            return false;
        }
        mak = false;
    }
    bool ok = p->load(mak ? path : prj);
    if (!ok) {
        const char *e = p->error(), *at = strstr(e, " : ");
        sprintf(line, "%.60s", at ? at + 3 : "The project cannot be read");
        ask(fileName(path), line, "&OK");
    }
    if (ok && (!hasPrj_ || closeProject())) {
        endDebug(0);
        breaks_.n = watches_.n = 0;
        strcpy(prjPath_, prj);
        directoryOf(prj, prjDir_);
        strcpy(dir_, prjDir_);
        ok = prj_.load(mak ? path : prj);
        hasPrj_ = true;
        prjList_.sel = prjList_.top = 0;
        if (mak)
            saveProject();
        loadSession();
        layout_.show(P_PROJECT, true);
    } else {
        ok = false;
    }
    delete p;
    return ok;
}

/* False: a file has changed, and it stays open */
bool App::closeProject()
{
    /* what is open is written before the files are closed */
    if (!leave("Close Project"))
        return false;
    endDebug(0);
    saveSession();
    breaks_.n = watches_.n = 0;
    while (docs_)
        dropDoc(0);
    prj_.clear();
    hasPrj_ = false;
    runArgs_[0] = '\0';
    lines_.clear();
    errors_.clear();
    return true;
}

void App::sessionName(char *out) const
{
    replaceExt(prjPath_, ".SES", out, PATH_SIZE);
}

void App::saveSession()
{
    char name[PATH_SIZE], file[PATH_SIZE];
    if (!hasPrj_)
        return;
    sessionName(name);
    FILE *f = fopen(name, "w");
    if (!f)
        return;                         /* (a read-only disk: nothing lost) */
    fprintf(f, "' BASIC-16: what was open\n");
    if (runArgs_[0])
        fprintf(f, "args = %s\n", runArgs_);
    for (int i = 0; i < docs_; ++i) {
        const Editor *e = docList_[i];
        if (e->path[0] && fromProject(e->path, file, sizeof file))
            fprintf(f, "%s = %d %d %s\n", i == doc_ ? "current" : "open",
                    e->cur.line + 1, e->cur.col + 1, file);
    }
    saveMarks(f);
    fclose(f);
}

void App::loadSession()
{
    char name[PATH_SIZE], line[PATH_SIZE + 40], path[PATH_SIZE];
    int current = -1;
    bool any = false;
    sessionName(name);
    runArgs_[0] = '\0';
    FILE *f = fopen(name, "r");
    while (f && fgets(line, sizeof line, f)) {
        int l, c, n = 0;
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "args = ", 7) == 0) {
            sprintf(runArgs_, "%.79s", line + 7);
            continue;
        }
        if (loadMark(line))
            continue;
        char *p = strchr(line, '=');
        if (!p || sscanf(p + 1, "%d %d %n", &l, &c, &n) < 2 || !n ||
            !fullPath(prjDir_, p + 1 + n, path) || !fileExists(path) ||
            !openFile(path))
            continue;
        any = true;
        Pos at;
        at.set(l - 1, c - 1);
        docList_[doc_]->select(at, at);
        if (line[0] == 'c')
            current = doc_;
    }
    if (f)
        fclose(f);
    if (current >= 0)
        openAt(current);
    /* the first time: the main module */
    if (!any && prj_.count() && prj_.at(0).kind() <= FK_CLASS &&
        fullPath(prjDir_, prj_.at(0).name, path) && fileExists(path))
        openFile(path);
}

/* ------------------------------------------------------------------ */

void App::newProject()
{
    char path[PATH_SIZE], line[80], name[PRJ_NAME];
    if (!askFile("New Project", "", "*.PRJ", ".PRJ", path))
        return;
    if (!isProjectName(path) || stricmp_a(findExt(path), ".MAK") == 0) {
        ask("New Project", "The name of a project ends with .PRJ", "&OK");
        return;
    }
    if (fileExists(path)) {
        sprintf(line, "%.30s exists already. Replace it?", fileName(path));
        if (ask("New Project", line, "&Yes|&No") != 1)
            return;
    }
    if (hasPrj_ && !closeProject())
        return;
    endDebug(0);
    prj_.clear();
    prj_.debug = true;
    strcpy(prjPath_, path);
    directoryOf(path, prjDir_);
    /* the sources that are open may be its first files */
    int n = 0, i;
    for (i = 0; i < docs_; ++i)
        n += docList_[i]->path[0] != '\0';
    if (n && ask("New Project", "Add the files that are open?",
                 "&Yes|&No") == 1)
        for (i = 0; i < docs_; ++i)
            if (docList_[i]->path[0] &&
                fromProject(docList_[i]->path, name, sizeof name))
                prj_.add(name);
    if (!saveProject())
        return;
    hasPrj_ = true;
    prjList_.sel = prjList_.top = 0;
    showPanel(P_PROJECT, true);
}

void App::addToProject()
{
    char path[PATH_SIZE], name[PRJ_NAME];
    if (!askFile("Add File", "", "*.BAS;*.CLS;*.BI;*.OBJ;*.LIB", ".BAS",
                 path))
        return;
    if (!fromProject(path, name, sizeof name)) {
        ask("Add File", "This name is too long", "&OK");
        return;
    }
    if (prj_.find(name) >= 0) {
        ask("Add File", "This file is already in the project", "&OK");
        return;
    }
    /* a new one is created: it opens empty, and is saved with the others */
    const char *ext = findExt(path);
    bool text = !ext || (stricmp_a(ext, ".OBJ") && stricmp_a(ext, ".LIB"));
    if (text ? !fileExists(path) && !openFile(path) : false)
        return;
    if (!prj_.add(name)) {
        ask("Add File", "Out of memory", "&OK");
        return;
    }
    saveProject();
    prjList_.sel = prj_.count() - 1;
}

void App::removeFromProject()
{
    char line[100];
    int i = prjList_.sel;
    sprintf(line, "Remove %.40s? It stays on the disk", prj_.at(i).name);
    if (ask("Remove File", line, "&Yes|&No") != 1)
        return;
    prj_.remove(i);
    saveProject();
    prjList_.select(i);
}

/* The selected file of the panel */
void App::openSelected()
{
    char path[PATH_SIZE];
    int i = prjList_.sel;
    if (i >= prj_.count())
        return;
    FileKind k = prj_.at(i).kind();
    if (k == FK_OBJECT || k == FK_LIBRARY) {
        ask("Project", "This file is only linked: it has no text", "&OK");
        return;
    }
    if (fullPath(prjDir_, prj_.at(i).name, path))
        openFile(path);
}

/* The switches: of the project, else of the files compiled alone */
void App::compilerDialog()
{
    Project &p = hasPrj_ ? prj_ : alone_;
    char compile[PRJ_SWITCHES], link[PRJ_SWITCHES], exe[PRJ_NAME];
    char args[sizeof runArgs_];
    strcpy(compile, p.compile);
    strcpy(link, p.link);
    strcpy(exe, p.exe);
    strcpy(args, runArgs_);
    Dialog d(hasPrj_ ? "Compiler and Linker: Project"
                     : "Compiler and Linker: Files Alone", 64, 17);
    int y = 1;
    d.input(21, y, 38, "&BC16 Switches:", compile, sizeof compile);
    d.input(21, y += 2, 38, "&LINK16 Switches:", link, sizeof link);
    if (hasPrj_)
        d.input(21, y += 2, 38, "&EXE File:", exe, sizeof exe);
    d.input(21, y += 2, 38, "Program &Arguments:", args, sizeof args);
    int debug = d.check(3, y += 2, "&Debugging Information", p.debug);
    int runtime = d.radio(34, y, "BASIC-16 &Runtime|&QBX Runtime", p.qbx);
    y += 3;
    d.button(18, y, "OK", 1);
    d.button(32, y, "Cancel", 0);
    d.r.h = y + 4;
    d.center(s_.cols(), s_.rows());
    if (!exec(d))
        return;
    strcpy(p.compile, compile);
    strcpy(p.link, link);
    strcpy(p.exe, exe);
    strcpy(runArgs_, args);
    p.debug = d.at(debug).value != 0;
    p.qbx = d.at(runtime).value != 0;
    if (hasPrj_)
        saveProject();
}

bool App::projectEnabled(int c) const
{
    int n = hasPrj_ ? ((Project &)prj_).count() : 0;
    switch (c) {
    case C_PRJNEW: return true;
    case C_PRJDEL: return n > 0 && prjList_.sel < n;
    case C_PRJMAIN:
        return n > 0 && prjList_.sel > 0 && prjList_.sel < n &&
               ((Project &)prj_).at(prjList_.sel).kind() <= FK_CLASS;
    }
    return hasPrj_;
}

void App::projectCommand(int c)
{
    switch (c) {
    case C_PRJNEW: newProject(); break;
    case C_PRJADD: addToProject(); break;
    case C_PRJDEL: removeFromProject(); break;
    case C_PRJMAIN:
        prj_.toFront(prjList_.sel);
        saveProject();
        prjList_.select(0);
        break;
    case C_PRJCLOSE: closeProject(); break;
    }
}

} // namespace b16
