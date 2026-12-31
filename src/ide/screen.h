/*
 * IDE16 - the screen as a grid of characters. Everything is drawn again in
 * one grid; only the cells that differ from what is shown go to the Display:
 * a VESA mode, the VGA's text, a Linux terminal, or nothing (tests).
 */
#ifndef B16_IDE_SCREEN_H
#define B16_IDE_SCREEN_H

#include "keys.h"

#include <stdio.h>

namespace b16 {

typedef unsigned char U8;
typedef unsigned short U16;
typedef unsigned long U32;

/* fg, bg: 0-15, in the palette of the theme (theme.h) */
struct Cell {
    U8 ch;                              /* code page 437 */
    U8 fg, bg;
    U8 flags;                           /* CELL_... */
};

enum { CELL_CARET = 1, CELL_BLOCK = 2 };    /* the text cursor is there */

struct Rect {
    int x, y, w, h;
    void set(int x_, int y_, int w_, int h_) { x = x_; y = y_; w = w_; h = h_; }
    int right() const { return x + w; }     /* the first column after it */
    int bottom() const { return y + h; }
    bool has(int px, int py) const
    {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

enum EventType {
    EV_NONE, EV_KEY, EV_DOWN, EV_UP, EV_MOVE, EV_WHEEL, EV_RESIZE,
    EV_QUIT                             /* no more events */
};

struct Event {
    EventType type;
    Key key;
    int x, y;                           /* the mouse, in cells */
    U8 buttons;                         /* 1 left, 2 right (EV_UP: left ones) */
    bool twice;                         /* EV_DOWN: a double click */
    int wheel;                          /* lines, > 0: down */
};

/* Turns the state of a mouse into events */
class Mouse {
public:
    Mouse() : x_(-1), y_(-1), buttons_(0), downX_(-1), downY_(-1),
              downTime_(0) {}
    /* ms: any clock. False: nothing new */
    bool feed(int x, int y, unsigned buttons, U32 ms, Event &e);
private:
    int x_, y_;
    unsigned buttons_;
    int downX_, downY_;
    U32 downTime_;
};

enum DisplayKind { DK_AUTO, DK_VESA, DK_VGA50, DK_VGA25, DK_TTY };

class Display {
public:
    Display() : cols(0), rows(0) {}
    virtual ~Display() {}
    int cols, rows;
    virtual bool open() = 0;
    virtual void close() = 0;
    /* Another program had the screen, the display was not closed: its mode
       again. No DOS memory is taken: that program may have it all */
    virtual void resume() {}
    /* Closed: waits for a key, on the screen of a program that has ended */
    virtual void pause() {}
    /* 16 colors, 0 to 63 for red, green, blue */
    virtual void palette(const U8 (*rgb)[3]) = 0;
    virtual void draw(int x, int y, const Cell *c, int n) = 0;
    /* The card's own cursor (x < 0: none). False: it has none, the cells'
       flags show it */
    virtual bool caret(int x, int y, bool block) = 0;
    virtual void flush() {}
    /* The next event, if there is one */
    virtual bool poll(Event &e) = 0;
    /* Until something may have happened */
    virtual void idle() = 0;
    virtual U32 clock() = 0;            /* ms */
    enum { NUM = 1, CAPS = 2 };
    virtual int locks() { return 0; }
    /* For the tests: the cell is what the card shows; a key as the keyboard
       gives it to the BIOS; the mouse goes to a cell; the picture */
    virtual bool check(int, int, const Cell &) { return true; }
    virtual void stuff(unsigned ax, Event &e);
    virtual void point(int x, int y, Event &e);
    virtual bool dump(FILE *) { return false; }
};

/* 0: not on this system. test: nothing is shown, only the size counts */
Display *newDisplay(DisplayKind kind, bool test, bool banks);

class Screen {
public:
    Screen();
    ~Screen();
    /* The display is open; false: no memory */
    bool begin(Display *d);
    int cols() const { return cols_; }
    int rows() const { return rows_; }

    /* Drawing. attr: background * 16 + color */
    void clip(const Rect &r);
    void noClip();
    void put(int x, int y, int ch, int attr);
    /* Up to w characters; returns the column after */
    int text(int x, int y, int attr, const char *s, int w = 1000);
    /* "&File": the letter after & has the attribute hot */
    int label(int x, int y, int attr, int hot, const char *s);
    void fill(const Rect &r, int ch, int attr);
    void frame(const Rect &r, int attr);
    void shadow(const Rect &r);
    void caret(int x, int y, bool block);
    void noCaret() { caretX_ = -1; }

    /* What differs goes to the display. mouse x < 0: not shown; blink: the
       caret is not shown now, if the display has none of its own */
    void flush(int mouseX, int mouseY, bool blink);
    /* All of it next time */
    void forget();

    const Cell &at(int x, int y) const { return want_[y * cols_ + x]; }
    const Cell &shown(int x, int y) const { return shown_[y * cols_ + x]; }

private:
    Display *d_;
    int cols_, rows_;
    Cell *want_, *shown_, *row_;
    Rect clip_;
    int caretX_, caretY_;
    bool block_;
};

/* Length of a label, without its & */
int labelSize(const char *s);
/* Its letter, a capital; 0: none */
int labelKey(const char *s);

/* Code page 437 in UTF-8 */
const char *utf8(int ch, char *buf);

} // namespace b16

#endif
