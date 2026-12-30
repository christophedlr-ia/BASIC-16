/*
 * MAKE16 - a project: a text file (.PRJ), "name = value" on each line:
 *
 *   exe = SHOP.EXE           default: the name of the project
 *   compile = /AH            switches of BC16 for all files
 *   link = /STACK:4096       switches of LINK16
 *   runtime = qbx            default: b16
 *   debug = on               debugging information (/ZI, /CO)
 *   file = MAIN.BAS /D       the main module first; its own switches
 *   file = ASM.OBJ           .BAS and .CLS are compiled, .OBJ and .LIB
 *                            linked, the others only belong to it
 *
 * A line that begins with ' or # is a remark. A QBX .MAK is read too: the
 * names of the modules. Also used by the IDE.
 */
#ifndef B16_PROJECT_H
#define B16_PROJECT_H

namespace b16 {

enum { PRJ_NAME = 128, PRJ_SWITCHES = 80 };

enum FileKind { FK_SOURCE, FK_CLASS, FK_OBJECT, FK_LIBRARY, FK_OTHER };

struct ProjectFile {
    char name[PRJ_NAME];                /* from the project's directory */
    char switches[PRJ_SWITCHES];
    FileKind kind() const;
};

class Project {
public:
    Project();
    ~Project();
    void clear();
    /* A .PRJ or a .MAK. False: error() */
    bool load(const char *path);
    bool save(const char *path);
    /* The options of another one (MAKE16 /O): its files are left out */
    bool loadOptions(const char *path);
    const char *error() const { return error_; }

    int count() const { return n_; }
    ProjectFile &at(int i) { return *file_[i]; }
    int find(const char *name) const;   /* -1: not there */
    /* False: no memory, or a name that is too long */
    bool add(const char *name, const char *switches = "");
    void remove(int i);
    void toFront(int i);                /* it becomes the main module */

    /* The .EXE: exe, or name (a path) with .EXE */
    bool exeName(const char *path, char *out, int size) const;

    char exe[PRJ_NAME];
    char compile[PRJ_SWITCHES], link[PRJ_SWITCHES];
    bool qbx, debug;

private:
    Project(const Project &);
    Project &operator=(const Project &);
    bool read(const char *path, bool files);
    bool line(char *s, bool files);
    ProjectFile **file_;
    int n_, room_;
    char error_[PRJ_NAME + 80];
};

bool isProjectName(const char *path);   /* .PRJ or .MAK */

} // namespace b16

#endif
