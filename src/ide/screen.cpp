/*
 * IDE16 - the grid of characters (see screen.h).
 */
#include "screen.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

bool Mouse::feed(int x, int y, unsigned buttons, U32 ms, Event &e)
{
    unsigned pressed = buttons & ~buttons_, released = buttons_ & ~buttons;
    memset(&e, 0, sizeof e);
    e.x = x;
    e.y = y;
    if (pressed) {
        e.type = EV_DOWN;
        e.buttons = (U8)pressed;
        if (x == downX_ && y == downY_ && ms - downTime_ < 500) {
            e.twice = true;
            downX_ = -1;                /* a third one is not a second */
        } else {
            downX_ = x;
            downY_ = y;
            downTime_ = ms;
        }
    } else if (released) {
        e.type = EV_UP;
        e.buttons = (U8)released;
    } else if (x != x_ || y != y_) {
        e.type = EV_MOVE;
        e.buttons = (U8)buttons;
    } else {
        return false;
    }
    buttons_ = buttons;
    x_ = x;
    y_ = y;
    return true;
}

void Display::stuff(unsigned ax, Event &e)
{
    e.type = EV_KEY;
    e.key = keyFromBios(ax, 0);
}

void Display::point(int x, int y, Event &e)
{
    e.type = EV_MOVE;
    e.x = x;
    e.y = y;
}

/* ------------------------------------------------------------------ */

Screen::Screen() : d_(0), cols_(0), rows_(0), want_(0), shown_(0), row_(0),
                   caretX_(-1), caretY_(0), block_(false)
{
    clip_.set(0, 0, 0, 0);
}

Screen::~Screen()
{
    free(want_);
    free(shown_);
    free(row_);
}

bool Screen::begin(Display *d)
{
    size_t n = (size_t)d->cols * d->rows * sizeof(Cell);
    free(want_);
    free(shown_);
    free(row_);
    d_ = d;
    cols_ = d->cols;
    rows_ = d->rows;
    want_ = (Cell *)malloc(n);
    shown_ = (Cell *)malloc(n);
    row_ = (Cell *)malloc(cols_ * sizeof(Cell));
    if (!want_ || !shown_ || !row_)
        return false;
    memset(want_, 0, n);
    forget();
    noClip();
    noCaret();
    return true;
}

void Screen::forget()
{
    /* (no cell has these flags) */
    memset(shown_, 0xFF, (size_t)cols_ * rows_ * sizeof(Cell));
}

void Screen::noClip()
{
    clip_.set(0, 0, cols_, rows_);
}

void Screen::clip(const Rect &r)
{
    int x = r.x < 0 ? 0 : r.x, y = r.y < 0 ? 0 : r.y;
    int x2 = r.right() > cols_ ? cols_ : r.right();
    int y2 = r.bottom() > rows_ ? rows_ : r.bottom();
    clip_.set(x, y, x2 > x ? x2 - x : 0, y2 > y ? y2 - y : 0);
}

void Screen::put(int x, int y, int ch, int attr)
{
    if (!clip_.has(x, y))
        return;
    Cell &c = want_[y * cols_ + x];
    c.ch = (U8)ch;
    c.fg = (U8)(attr & 15);
    c.bg = (U8)(attr >> 4 & 15);
}

int Screen::text(int x, int y, int attr, const char *s, int w)
{
    for (; *s && w > 0; --w)
        put(x++, y, (U8)*s++, attr);
    return x;
}

int Screen::label(int x, int y, int attr, int hot, const char *s)
{
    for (; *s; ++s) {
        int a = attr;
        if (*s == '&' && s[1]) {
            ++s;
            a = hot;
        }
        put(x++, y, (U8)*s, a);
    }
    return x;
}

void Screen::fill(const Rect &r, int ch, int attr)
{
    for (int y = r.y; y < r.bottom(); ++y)
        for (int x = r.x; x < r.right(); ++x)
            put(x, y, ch, attr);
}

void Screen::frame(const Rect &r, int attr)
{
    int i, x2 = r.right() - 1, y2 = r.bottom() - 1;
    for (i = r.x + 1; i < x2; ++i) {
        put(i, r.y, 0xC4, attr);
        put(i, y2, 0xC4, attr);
    }
    for (i = r.y + 1; i < y2; ++i) {
        put(r.x, i, 0xB3, attr);
        put(x2, i, 0xB3, attr);
    }
    put(r.x, r.y, 0xDA, attr);
    put(x2, r.y, 0xBF, attr);
    put(r.x, y2, 0xC0, attr);
    put(x2, y2, 0xD9, attr);
}

void Screen::shadow(const Rect &r)
{
    for (int y = r.y + 1; y <= r.bottom(); ++y)
        for (int x = y < r.bottom() ? r.right() : r.x + 2; x < r.right() + 2;
             ++x)
            if (clip_.has(x, y)) {
                Cell &c = want_[y * cols_ + x];
                c.fg = 8;
                c.bg = 0;
            }
}

void Screen::caret(int x, int y, bool block)
{
    if (clip_.has(x, y)) {
        caretX_ = x;
        caretY_ = y;
        block_ = block;
    }
}

void Screen::flush(int mouseX, int mouseY, bool blink)
{
    bool own = d_->caret(caretX_, caretY_, block_);
    for (int y = 0; y < rows_; ++y) {
        Cell *w = want_ + y * cols_, *s = shown_ + y * cols_;
        const Cell *from = w;
        if (y == mouseY || y == caretY_) {
            memcpy(row_, w, cols_ * sizeof(Cell));
            from = row_;
            if (y == caretY_ && caretX_ >= 0 && !own && !blink)
                row_[caretX_].flags = (U8)(block_ ? CELL_BLOCK : CELL_CARET);
            if (y == mouseY && mouseX >= 0 && mouseX < cols_) {
                Cell &c = row_[mouseX];
                c.fg = (U8)(c.fg ^ 15);
                c.bg = (U8)(c.bg ^ 15);
            }
        }
        for (int x = 0; x < cols_;) {
            if (memcmp(from + x, s + x, sizeof(Cell)) == 0) {
                ++x;
                continue;
            }
            int n = 0;
            while (x + n < cols_ &&
                   memcmp(from + x + n, s + x + n, sizeof(Cell)) != 0) {
                s[x + n] = from[x + n];
                ++n;
            }
            d_->draw(x, y, s + x, n);
            x += n;
        }
    }
    d_->flush();
}

/* ------------------------------------------------------------------ */

int labelSize(const char *s)
{
    int n = 0;
    for (; *s; ++s)
        if (*s != '&' || !s[1])
            ++n;
    return n;
}

int labelKey(const char *s)
{
    for (; *s; ++s)
        if (*s == '&' && s[1])
            return keyUpper((Key)(U8)s[1]);
    return 0;
}

const char *utf8(int ch, char *buf)
{
    static const U16 low[32] = {
        0x20, 0x263A, 0x263B, 0x2665, 0x2666, 0x2663, 0x2660, 0x2022,
        0x25D8, 0x25CB, 0x25D9, 0x2642, 0x2640, 0x266A, 0x266B, 0x263C,
        0x25BA, 0x25C4, 0x2195, 0x203C, 0xB6, 0xA7, 0x25AC, 0x21A8,
        0x2191, 0x2193, 0x2192, 0x2190, 0x221F, 0x2194, 0x25B2, 0x25BC
    };
    static const U16 high[128] = {
        0xC7, 0xFC, 0xE9, 0xE2, 0xE4, 0xE0, 0xE5, 0xE7,
        0xEA, 0xEB, 0xE8, 0xEF, 0xEE, 0xEC, 0xC4, 0xC5,
        0xC9, 0xE6, 0xC6, 0xF4, 0xF6, 0xF2, 0xFB, 0xF9,
        0xFF, 0xD6, 0xDC, 0xA2, 0xA3, 0xA5, 0x20A7, 0x192,
        0xE1, 0xED, 0xF3, 0xFA, 0xF1, 0xD1, 0xAA, 0xBA,
        0xBF, 0x2310, 0xAC, 0xBD, 0xBC, 0xA1, 0xAB, 0xBB,
        0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,
        0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
        0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F,
        0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
        0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B,
        0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
        0x3B1, 0xDF, 0x393, 0x3C0, 0x3A3, 0x3C3, 0xB5, 0x3C4,
        0x3A6, 0x398, 0x3A9, 0x3B4, 0x221E, 0x3C6, 0x3B5, 0x2229,
        0x2261, 0xB1, 0x2265, 0x2264, 0x2320, 0x2321, 0xF7, 0x2248,
        0xB0, 0x2219, 0xB7, 0x221A, 0x207F, 0xB2, 0x25A0, 0xA0
    };
    unsigned u = ch < 32 ? low[ch] : ch == 127 ? 0x2302 :
                 ch < 128 ? ch : high[ch - 128];
    char *p = buf;
    if (u < 0x80) {
        *p++ = (char)u;
    } else if (u < 0x800) {
        *p++ = (char)(0xC0 | (u >> 6));
        *p++ = (char)(0x80 | (u & 0x3F));
    } else {
        *p++ = (char)(0xE0 | (u >> 12));
        *p++ = (char)(0x80 | ((u >> 6) & 0x3F));
        *p++ = (char)(0x80 | (u & 0x3F));
    }
    *p = '\0';
    return buf;
}

} // namespace b16
