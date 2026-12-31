/*
 * IDE16 - windows over the panels: texts, lists, dialog boxes.
 */
#ifndef B16_IDE_WINDOW_H
#define B16_IDE_WINDOW_H

#include "screen.h"

namespace b16 {

/* A window draws its content; the App draws its frame, moves, resizes and
   closes it */
class Window {
public:
    Window(const char *title, int w, int h);
    virtual ~Window() {}

    virtual void draw(Screen &s, bool active) = 0;
    /* True: it was for the window */
    virtual bool key(Key k) = 0;
    /* In the content; also EV_MOVE and EV_UP until the button is released */
    virtual void mouse(const Event &) {}
    /* For the status bar */
    virtual const char *hint() { return "Esc Close"; }

    Rect inside() const;
    void center(int cols, int rows);
    void close(int r) { result = r; done = true; }

    Rect r;
    char title[60];
    bool modal;                         /* everything else waits */
    bool light;                         /* ... and a click elsewhere closes it */
    bool sizable;
    int leastW, leastH;
    int number;                         /* the order of F6 */
    bool done;
    int result;                         /* 0: cancelled */
};

/* What a list shows */
class Items {
public:
    virtual ~Items() {}
    virtual int count() = 0;
    virtual void item(int i, char *buf, int size) = 0;
};

/* A list with a selected line, and a scroll bar in the column after it */
class List {
public:
    List() : items(0), sel(0), top(0), page_(1) {}
    Items *items;
    int sel, top;
    void draw(Screen &s, const Rect &r, int attr, int selAttr);
    bool key(Key k);                    /* also the first letter of a line */
    /* True: a line was chosen (double click) */
    bool mouse(const Event &e, const Rect &r);
    void select(int i);
private:
    void show();
    int page_;
};

/* Vertical, h lines; pos of 0 to total - page */
void drawScroll(Screen &s, int x, int y, int h, int pos, int total, int page,
                int attr);
/* A click on line at of it: the new pos */
int scrollTo(int at, int h, int pos, int total, int page);

/* A text to read */
class TextWindow : public Window {
public:
    TextWindow(const char *title, int w, int h);
    virtual ~TextWindow();
    void add(const char *line);
    virtual void draw(Screen &s, bool active);
    virtual bool key(Key k);
    virtual void mouse(const Event &e);
    virtual const char *hint();
private:
    void scroll(int to);
    char *text_;
    int size_, used_, lines_, top_;
};

/* Chooses a line; result: its number + 1. Light */
class ListWindow : public Window {
public:
    ListWindow(const char *title, Items *items, int w, int h);
    virtual void draw(Screen &s, bool active);
    virtual bool key(Key k);
    virtual void mouse(const Event &e);
    virtual const char *hint() { return "Enter Choose   Esc Cancel"; }
    List list;
};

/* ------------------------------------------------------------------ */

enum ControlType { CT_LABEL, CT_INPUT, CT_CHECK, CT_RADIO, CT_LIST,
                   CT_COLORS, CT_BUTTON };

struct Control {
    ControlType type;
    Rect r;                             /* from the content's corner */
    const char *label;                  /* "&Name"; radio: "&One|&Two" */
    int value;                          /* check, radio: the choice; button:
                                           the result (0: cancel) */
    bool off;                           /* dimmed */
    char *text;                         /* input: the caller's buffer */
    int size, pos, first;
    bool fresh;                         /* all selected: typing replaces it */
    List list;
};

class Dialog : public Window {
public:
    Dialog(const char *title, int w, int h);

    /* The number of the control */
    int label(int x, int y, const char *text);
    int input(int x, int y, int w, const char *name, char *text, int size);
    int check(int x, int y, const char *name, bool on);
    int radio(int x, int y, const char *names, int on);
    int list(int x, int y, int w, int h, Items *items);
    int colors(int x, int y);           /* 32 x 4; value: the color */
    int button(int x, int y, const char *name, int result);
    Control &at(int i) { return c_[i]; }
    int focus() const { return focus_; }
    void setFocus(int i);

    virtual void draw(Screen &s, bool active);
    virtual bool key(Key k);
    virtual void mouse(const Event &e);
    virtual const char *hint();
    /* A button is pressed: closes with its result. A check, a choice, a
       line of a list has changed; twice: a double click there */
    virtual void act(int i, bool twice);

private:
    enum { MAX = 20 };
    int add(ControlType t, int x, int y, int w, int h, const char *label);
    void move(int step);
    void press(int i);
    bool inputKey(Control &c, Key k);
    Rect place(const Control &c) const;
    Control c_[MAX];
    int count_, focus_, pressed_;
};

} // namespace b16

#endif
