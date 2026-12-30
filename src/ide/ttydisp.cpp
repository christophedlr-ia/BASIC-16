/*
 * IDE16 - displays of Linux: a terminal (UTF-8, 24-bit colors, xterm's
 * mouse), and one that shows nothing, for the tests.
 */
#include "../common/platform.h"
#ifdef B16_HOST_UNIX

#include "screen.h"

#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <sys/types.h>
#include <termios.h>
#include <unistd.h>

namespace b16 {

static U32 now()
{
    struct timeval t;
    gettimeofday(&t, 0);
    return (U32)t.tv_sec * 1000 + t.tv_usec / 1000;
}

class NoDisplay : public Display {
public:
    NoDisplay(int c, int r) { cols = c; rows = r; }
    virtual bool open() { return true; }
    virtual void close() {}
    virtual void palette(const U8 (*)[3]) {}
    virtual void draw(int, int, const Cell *, int) {}
    virtual bool caret(int, int, bool) { return false; }
    virtual bool poll(Event &) { return false; }
    virtual void idle() {}
    virtual U32 clock() { return now(); }
};

class Tty : public Display {
public:
    Tty() : count_(0), at_(0), drawn_(true) { memset(rgb_, 0, sizeof rgb_); }
    virtual bool open();
    virtual void close();
    virtual void palette(const U8 (*rgb)[3])
    {
        memcpy(rgb_, rgb, sizeof rgb_);
    }
    virtual void draw(int x, int y, const Cell *c, int n);
    virtual bool caret(int x, int y, bool block);
    virtual void flush();
    virtual bool poll(Event &e);
    virtual void idle() { wait(50); }
    virtual U32 clock() { return now(); }

private:
    bool size(int &c, int &r);
    bool wait(int ms);
    int next(int ms);                   /* a byte, -1: none */
    bool sequence(Event &e);

    struct termios old_;
    U8 rgb_[16][3];
    U8 in_[256];
    int count_, at_;
    int caretX_, caretY_;
    bool drawn_;                        /* the caret must be put back */
    Mouse m_;
};

bool Tty::size(int &c, int &r)
{
    struct winsize w;
    if (ioctl(1, TIOCGWINSZ, &w) != 0 || w.ws_col < 80 || w.ws_row < 24)
        return false;
    c = w.ws_col;
    r = w.ws_row;
    return true;
}

bool Tty::open()
{
    struct termios t;
    if (!isatty(0) || !isatty(1) || !size(cols, rows) ||
        tcgetattr(0, &old_) != 0)
        return false;
    t = old_;
    t.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    t.c_oflag &= ~OPOST;
    t.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    tcsetattr(0, TCSAFLUSH, &t);
    /* the other screen; the mouse, also when it moves */
    printf("\x1B[?1049h\x1B[?1003h\x1B[?1006h\x1B[2J");
    caretX_ = -1;
    return true;
}

void Tty::close()
{
    printf("\x1B[?1006l\x1B[?1003l\x1B[0m\x1B[?25h\x1B[?1049l");
    fflush(stdout);
    tcsetattr(0, TCSAFLUSH, &old_);
}

void Tty::draw(int x, int y, const Cell *c, int n)
{
    int fg = -1, bg = -1;
    char u[8];
    drawn_ = true;
    printf("\x1B[%d;%dH", y + 1, x + 1);
    for (; n--; ++c) {
        if (c->fg != fg || c->bg != bg) {
            const U8 *f = rgb_[fg = c->fg], *b = rgb_[bg = c->bg];
            printf("\x1B[38;2;%d;%d;%d;48;2;%d;%d;%dm", f[0] * 255 / 63,
                   f[1] * 255 / 63, f[2] * 255 / 63, b[0] * 255 / 63,
                   b[1] * 255 / 63, b[2] * 255 / 63);
        }
        printf("%s", utf8(c->ch, u));
    }
}

bool Tty::caret(int x, int y, bool)
{
    if (x != caretX_ || y != caretY_)
        drawn_ = true;
    caretX_ = x;
    caretY_ = y;
    return true;
}

void Tty::flush()
{
    if (!drawn_)
        return;
    drawn_ = false;
    if (caretX_ < 0)
        printf("\x1B[?25l");
    else
        printf("\x1B[%d;%dH\x1B[?25h", caretY_ + 1, caretX_ + 1);
    fflush(stdout);
}

bool Tty::wait(int ms)
{
    fd_set set;
    struct timeval t;
    if (at_ < count_)
        return true;
    FD_ZERO(&set);
    FD_SET(0, &set);
    t.tv_sec = 0;
    t.tv_usec = ms * 1000L;
    return select(1, &set, 0, 0, &t) > 0;
}

int Tty::next(int ms)
{
    if (at_ >= count_) {
        at_ = count_ = 0;
        if (!wait(ms))
            return -1;
        int n = read(0, in_, sizeof in_);
        if (n <= 0)
            return -1;
        count_ = n;
    }
    return in_[at_++];
}

/* After ESC [ or ESC O */
bool Tty::sequence(Event &e)
{
    static const struct {
        char end;
        int number;                     /* before '~' */
        Key key;
    } keys[] = {
        { 'A', 0, KEY_UP }, { 'B', 0, KEY_DOWN }, { 'C', 0, KEY_RIGHT },
        { 'D', 0, KEY_LEFT }, { 'H', 0, KEY_HOME }, { 'F', 0, KEY_END },
        { 'P', 0, KEY_F1 }, { 'Q', 0, KEY_F1 + 1 }, { 'R', 0, KEY_F1 + 2 },
        { 'S', 0, KEY_F1 + 3 }, { 'Z', 0, KEY_TAB | KEY_SHIFT },
        { '~', 1, KEY_HOME }, { '~', 2, KEY_INS }, { '~', 3, KEY_DEL },
        { '~', 4, KEY_END }, { '~', 5, KEY_PGUP }, { '~', 6, KEY_PGDN },
        { '~', 15, KEY_F1 + 4 }, { '~', 17, KEY_F1 + 5 },
        { '~', 18, KEY_F1 + 6 }, { '~', 19, KEY_F1 + 7 },
        { '~', 20, KEY_F1 + 8 }, { '~', 21, KEY_F1 + 9 },
        { '~', 23, KEY_F1 + 10 }, { '~', 24, KEY_F1 + 11 }
    };
    int v[3] = { 0, 0, 0 }, n = 0, c;
    bool mouse = false;
    while ((c = next(20)) >= 0) {
        if (c == '<')
            mouse = true;
        else if (c >= '0' && c <= '9') {
            if (n < 3 && v[n] < 10000)
                v[n] = v[n] * 10 + c - '0';
        } else if (c == ';')
            ++n;
        else
            break;
    }
    if (c < 0)
        return false;
    if (mouse) {
        int x = v[1] - 1, y = v[2] - 1, b = v[0] & 3;
        if (v[0] & 64) {
            e.type = EV_WHEEL;
            e.wheel = b ? 3 : -3;
            e.x = x;
            e.y = y;
            return true;
        }
        unsigned bits = b == 0 ? 1 : b == 2 ? 2 : 0;
        return m_.feed(x, y, c == 'M' ? bits : 0, now(), e);
    }
    for (int i = 0; i < sizeof keys / sizeof keys[0]; ++i)
        if (keys[i].end == c && (c != '~' || keys[i].number == v[0])) {
            int m = v[1] ? v[1] - 1 : 0;
            e.type = EV_KEY;
            e.key = (Key)(keys[i].key | (m & 1 ? KEY_SHIFT : 0) |
                          (m & 2 ? KEY_ALT : 0) | (m & 4 ? KEY_CTRL : 0));
            return true;
        }
    return false;
}

bool Tty::poll(Event &e)
{
    int c, w, h;
    memset(&e, 0, sizeof e);
    if (size(w, h) && (w != cols || h != rows)) {
        cols = w;
        rows = h;
        e.type = EV_RESIZE;
        return true;
    }
    if ((c = next(0)) < 0)
        return false;
    e.type = EV_KEY;
    if (c == 27) {
        c = next(20);
        if (c < 0) {
            e.key = KEY_ESC;
        } else if (c == '[' || c == 'O') {
            e.type = EV_NONE;
            return sequence(e);
        } else if (c == 127) {
            e.key = KEY_BACK | KEY_ALT;
        } else if (c >= 32) {
            e.key = (Key)(keyUpper((Key)c) | KEY_ALT);
        } else {
            e.key = (Key)c;
        }
    } else if (c == 127) {
        e.key = KEY_BACK;
    } else if (c < 32 && c != KEY_TAB && c != KEY_ENTER && c != KEY_BACK) {
        e.key = c ? (Key)((c + 64) | KEY_CTRL) : (Key)(' ' | KEY_CTRL);
    } else if (c >= 0xC0) {
        /* UTF-8: the character of the code page, if it has it */
        char u[8], t[8];
        int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1, i = 0;
        u[i++] = (char)c;
        while (n-- && (c = next(20)) >= 0)
            u[i++] = (char)c;
        u[i] = '\0';
        for (i = 128; i < 256 && strcmp(utf8(i, t), u) != 0; ++i)
            ;
        e.key = i < 256 ? (Key)i : KEY_NONE;
    } else {
        e.key = (Key)c;
    }
    return e.key != KEY_NONE;
}

Display *newDisplay(DisplayKind kind, bool test, bool)
{
    if (!test)
        return kind == DK_TTY ? new Tty : 0;
    switch (kind) {
    case DK_VESA: return new NoDisplay(128, 48);
    case DK_VGA50: return new NoDisplay(80, 50);
    case DK_VGA25: return new NoDisplay(80, 25);
    }
    return 0;
}

} // namespace b16
#endif
