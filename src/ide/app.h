/*
 * IDE16 - the application: menus, panels, windows, status bar, events.
 */
#ifndef B16_IDE_APP_H
#define B16_IDE_APP_H

#include "commands.h"
#include "debug.h"
#include "outline.h"
#include "edit.h"
#include "help.h"
#include "layout.h"
#include "messages.h"
#include "screen.h"
#include "window.h"
#include "../make16/project.h"

#include <stdio.h>

namespace b16 {

/* Recorded keys and clicks, for the tests (script.cpp) */
class Script {
public:
    Script() : in_(0), out_(0), locks(0), typed_(0), again_(0) {}
    ~Script();
    bool open(const char *keys, const char *out);
    bool on() const { return in_ != 0; }
    /* The next event; EV_QUIT at the end */
    void next(Event &e, Screen &s, Display &d);
    int locks;
    FILE *out() const { return out_; }
private:
    void shot(Screen &s, const char *name, int y0, int h);
    void colors(Screen &s);
    void check(Screen &s, Display &d);
    void speed(Screen &s, Display &d);
    FILE *in_, *out_;
    char line_[160];
    const char *typed_;                 /* what is left of "type" */
    int again_;                         /* events left of a click */
    Event later_[4];
};

class ProjectItems : public Items {
public:
    ProjectItems(Project &p) : p_(p) {}
    virtual int count() { return p_.count(); }
    virtual void item(int i, char *buf, int size);
private:
    Project &p_;
};

struct Break {
    char file[PATH_SIZE];               /* App::fileKey() */
    int line;                           /* from 0 */
    char condition[80];
    bool on;
    const char *trouble;                /* why the program does not have it */
};

class BreakItems : public Items {
public:
    enum { MAX = 32 };
    BreakItems() : n(0) {}
    Break at[MAX];
    int n;
    int find(const char *file, int line) const;     /* -1 */
    bool add(const char *file, int line);
    void remove(int i);
    virtual int count() { return n; }
    virtual void item(int i, char *buf, int size);
};

struct WatchItem {
    char text[80];
    bool stops;                         /* the program, when it changes */
    int number;                         /* Debug::watch() */
    char value[200];
};

class WatchItems : public Items {
public:
    enum { MAX = 32, STOPS = 6 };
    WatchItems() : n(0) {}
    WatchItem at[MAX];
    int n;
    WatchItem *add(const char *text, bool stops);
    void remove(int i);
    virtual int count() { return n; }
    virtual void item(int i, char *buf, int size);
};

/* What has moved in a file since the program was built */
struct MovedFile {
    MovedFile *next;
    LineLog log;
    char file[PATH_SIZE];
};

/* The tabs of the bottom panel */
enum { T_WATCHES, T_LOCALS, T_CALLS, T_BREAKS, T_BUILD, T_ERRORS };

class App : private EditorWatcher {
public:
    App();
    ~App();
    /* 0, or an error message; kind: DK_AUTO: the one of the options, or the
       best one */
    const char *begin(DisplayKind kind, bool test, bool banks,
                      const char *options);
    /* Where MAKE16 is: beside this program */
    void tools(const char *program);
    /* A file of the command line */
    void open(const char *name);
    void run();
    /* 0, or an error message (the options could not be written) */
    const char *end();
    Script script;

    /* A window until it is closed; its result, 0 if it was cancelled */
    int exec(Window &w);
    /* A window that stays; the App deletes it */
    void show(Window *w);
    /* Buttons "&Yes|&No": 1, 2...; 0: Esc */
    int ask(const char *title, const char *text, const char *buttons,
            bool low = false);
    void shownPath(const char *path, char *out) const;

    void run(int cmd);
    bool enabled(int cmd) const;
    bool checked(int cmd) const;
    Keymap keys;

private:
    friend class SwitchList;
    friend class KeyDialog;
    friend class ColorDialog;
    enum { WINDOWS = 16, DOCS = 64, MARKS = BreakItems::MAX + 2 };

    /* app.cpp */
    bool next(Event &e);                /* false: leave */
    void dispatch(const Event &e);
    void key(Key k);
    void down(const Event &e);
    void drag(const Event &e);
    Window *top() const { return windows_ ? win_[windows_ - 1] : 0; }
    Window *current() const;
    void raise(int i);
    void push(Window *w);
    void remove(Window *w);
    void closeDone();
    void step(int by);
    void focusPanel(int p);
    void leavePanel();
    void showPanel(int p, bool on);
    void zoom(bool on);
    void arrange(bool size);
    void moveWindow(Window *w, int x, int y);
    void sizeWindow(Window *w, int cols, int rows);
    void fitWindows();

    /* docs.cpp */
    bool editing() const;               /* the keys go to a text */
    void openAt(int i);
    Editor *newDoc();
    void dropDoc(int i);
    bool openFile(const char *path);
    bool saveDoc(int i, bool as);
    bool closeDoc(int i);
    bool leave(const char *title);
    /* The name of a file; false: cancelled */
    bool askFile(const char *title, const char *name, const char *pattern,
                 const char *ext, char *path);
    int finderDialog(bool change);
    void findNext();
    void change();
    void goToLine();
    bool clip();
    bool docEnabled(int cmd) const;
    void docCommand(int cmd);
    void checkFull();

    /* source.cpp */
    bool basic(const Editor &e) const;  /* a source file, by its name */
    void settle(int doc, bool all);     /* the lines typed in and left */
    void formatLines();
    const Outline &outline();           /* of the current file */
    void outlineList();                 /* F2 */
    void newProcedure(bool function);
    void sourceCommand(int cmd);

    /* helpcmd.cpp */
    bool readHelp();
    void showHelp(int page, const char *text = 0);
    void helpIndex(const char *name);
    void helpTopic();
    void helpCommand(int cmd);
    void copyHelp();

    /* projects.cpp */
    bool openProject(const char *path);
    bool closeProject();
    bool saveProject();
    void sessionName(char *out) const;
    void saveSession();
    void loadSession();
    bool fromProject(const char *path, char *out, int size) const;
    void newProject();
    void addToProject();
    void removeFromProject();
    void openSelected();
    void compilerDialog();
    bool projectEnabled(int cmd) const;
    void projectCommand(int cmd);

    /* build.cpp */
    bool sourceAlone();
    int make16(const char *dir, char **args);
    bool build(int what);
    void goToError(int i);
    void nextError(int by);
    void runExe(const char *dir, const char *exe);
    void start();
    bool buildEnabled(int cmd) const;
    void buildCommand(int cmd);

    /* stops.cpp */
    virtual void moved(Editor &e, const LineMove &m);
    void fileKey(const Editor &e, char *out) const;
    void renamed(const char *was, const char *now);
    void unmarked(const char *file);
    MovedFile *movedFile(const char *file, bool make);
    int marks(LineMark *m) const;       /* of the current file */
    bool startDebug(bool &begun);
    void debugGo(DebugGo how, bool toCursor);
    void stopped(bool first);
    void showFrame(int i, bool go);
    void refresh();
    void ended();
    bool endDebug(const char *title);   /* title: asks first */
    void toggleBreak();
    void conditionDialog();
    void watchDialog(int i);            /* -1: a new one */
    void evaluate();
    void setDialog();
    void askExpression(char *buf, int size);
    bool bottomKey(Key k);
    bool debugEnabled(int cmd) const;
    void debugCommand(int cmd);
    void saveMarks(FILE *f) const;
    bool loadMark(const char *line);    /* true: it was one */

    /* A message in the status bar, up to the next key */
    void note(const char *text);
    /* The list of a panel, 0: it has none now; where it is */
    List *listOf(int p);
    Rect listRect(int p) const;
    void choose(int p);                 /* its selected line */

    /* draw.cpp */
    void draw();
    void drawBar();
    void drawStatus();
    void drawPanel(int p);
    void showTab();
    Rect textRect() const;
    void drawWindow(Window *w, bool active);
    void drawMenu();
    void place();
    Rect panelRect(int p) const;
    bool panelShown(int p) const;
    int tabCount(int p) const;
    const char *tabName(int p, int i, char *buf) const;
    /* The column of tab i of a panel; its end */
    int tabAt(int p, int i, int &end) const;
    int menuX(int m) const;
    int menuAt(int x) const;
    Rect menuRect(int m) const;
    int itemCount(int m) const;

    /* menu.cpp: the command that was chosen */
    int menu(int open, bool mouse);
    void menuMove(int by);

    /* options.cpp */
    const char *setDisplay(DisplayKind k);
    void takeLayout();
    void keepLayout();
    void load();
    bool save();
    void displayDialog();
    void keyDialog();
    void changeKey(int what, int id);
    void editorDialog();
    void colorDialog();
    void helpKeys();
    void about();
    void list();

    Display *d_;
    Screen s_;
    DisplayKind kind_;
    bool test_, banks_;
    char options_[128];                 /* the file; "": none */

    Layout layout_;
    struct { int cols, rows; char text[LAYOUT_TEXT]; } kept_[4];
    int panel_;                         /* the current one */
    bool inPanel_;                      /* it has the focus, not a window */
    bool zoomed_;
    int tab_;                           /* of the bottom panel */

    Editor *docList_[DOCS];
    int docs_, doc_;
    int firstTab_;                      /* the first file whose tab is seen */
    char dir_[PATH_SIZE], start_[PATH_SIZE];
    char tools_[PATH_SIZE];             /* with its separator, or "" */
    Finder finder_;
    char *clip_;
    int clipSize_;
    bool numbers_;
    bool format_, check_;               /* the lines that are left */
    Outline outline_;
    const Editor *outlined_;            /* whose outline it is */
    long version_;                      /* ... Text::version() */
    List outlineList_;
    Help help_;
    HelpWindow *helpWin_;               /* 0: not open */

    bool hasPrj_;
    Project prj_, alone_;               /* alone_: without project */
    char prjPath_[PATH_SIZE], prjDir_[PATH_SIZE];
    ProjectItems prjItems_;
    List prjList_;
    char runArgs_[80];                  /* of the program */
    Lines lines_;                       /* what the tools answered */
    Errors errors_;
    List buildList_, errorList_;
    char buildDir_[PATH_SIZE];

    Debug debug_;
    BreakItems breaks_;
    WatchItems watches_;
    Lines locals_, calls_;
    List breakList_, watchList_, localList_, callList_;
    MovedFile *moved_;
    bool catch_;                        /* stop at all errors */
    bool fresh_;                        /* loaded, not stopped yet */
    int frame_;                         /* the call that is looked at */
    /* the statement where it is stopped, and that of frame_, as the text is
       now; line -1: none */
    struct { char file[PATH_SIZE]; int line, col; } stopAt_, frameAt_;
    char note_[120];

    Window *win_[WINDOWS];              /* the last one is above */
    int windows_;
    int lastWindow_;                    /* the number given to it */

    int menu_, item_;                   /* open; -1 */
    const char *message_;               /* in the status bar */
    bool dirty_, quit_;
    int mouseX_, mouseY_;
    enum { D_NONE, D_MOVE, D_SIZE, D_BORDER, D_WINDOW, D_TEXT,
           D_SCROLL, D_LIST } drag_;
    int dragX_, dragY_, border_;
};

} // namespace b16

#endif
