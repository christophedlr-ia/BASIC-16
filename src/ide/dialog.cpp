/*
 * IDE16 - dialog boxes (see window.h).
 */
#include "theme.h"
#include "window.h"

#include <string.h>

namespace b16 {

Dialog::Dialog(const char *t, int w, int h) : Window(t, w, h), count_(0),
    focus_(-1), pressed_(-1)
{
    modal = true;
}

int Dialog::add(ControlType t, int x, int y, int w, int h, const char *label)
{
    if (count_ == MAX)
        return MAX - 1;
    Control &c = c_[count_];
    c.type = t;
    c.r.set(x, y, w, h);
    c.label = label;
    c.value = 0;
    c.off = false;
    c.text = 0;
    c.size = c.pos = c.first = 0;
    c.fresh = false;
    if (focus_ < 0 && t != CT_LABEL)
        setFocus(count_);
    return count_++;
}

int Dialog::label(int x, int y, const char *text)
{
    return add(CT_LABEL, x, y, labelSize(text), 1, text);
}

int Dialog::input(int x, int y, int w, const char *name, char *text, int size)
{
    int i = add(CT_INPUT, x, y, w, 1, name);
    c_[i].text = text;
    c_[i].size = size;
    c_[i].pos = strlen(text);
    c_[i].fresh = true;
    return i;
}

int Dialog::check(int x, int y, const char *name, bool on)
{
    int i = add(CT_CHECK, x, y, labelSize(name) + 4, 1, name);
    c_[i].value = on;
    return i;
}

/* The part of "One|Two" after n bars; its length without the & */
static const char *part(const char *s, int n, char *buf, int size)
{
    for (; n && *s; ++s)
        if (*s == '|')
            --n;
    int i = 0;
    while (*s && *s != '|' && i < size - 1)
        buf[i++] = *s++;
    buf[i] = '\0';
    return buf;
}

int Dialog::radio(int x, int y, const char *names, int on)
{
    char buf[80];
    int n = 1, w = 0, i;
    for (const char *p = names; *p; ++p)
        n += *p == '|';
    for (i = 0; i < n; ++i) {
        int l = labelSize(part(names, i, buf, sizeof buf)) + 4;
        w = l > w ? l : w;
    }
    i = add(CT_RADIO, x, y, w, n, names);
    c_[i].value = on;
    return i;
}

int Dialog::list(int x, int y, int w, int h, Items *items)
{
    int i = add(CT_LIST, x, y, w, h, "");
    c_[i].list.items = items;
    return i;
}

int Dialog::colors(int x, int y)
{
    return add(CT_COLORS, x, y, 32, 4, "");
}

int Dialog::button(int x, int y, const char *name, int res)
{
    int i = add(CT_BUTTON, x, y, labelSize(name) + 4, 1, name);
    c_[i].value = res;
    return i;
}

void Dialog::setFocus(int i)
{
    focus_ = i;
    if (c_[i].type == CT_INPUT && c_[i].text) {
        c_[i].fresh = true;
        c_[i].pos = strlen(c_[i].text);
    }
}

Rect Dialog::place(const Control &c) const
{
    Rect p = c.r;
    p.x += r.x + 1;
    p.y += r.y + 1;
    return p;
}

void Dialog::draw(Screen &s, bool active)
{
    char buf[80];
    for (int i = 0; i < count_; ++i) {
        Control &c = c_[i];
        Rect p = place(c);
        bool on = active && i == focus_;
        int attr = c.off ? A_BAR_OFF : A_WINDOW;
        int hot = c.off ? A_BAR_OFF : A_WINDOW_HOT;
        switch (c.type) {
        case CT_LABEL:
            s.label(p.x, p.y, attr, hot, c.label);
            break;
        case CT_INPUT: {
            int len = strlen(c.text);
            s.label(p.x - labelSize(c.label) - 1, p.y, attr, hot, c.label);
            if (c.first > c.pos)
                c.first = c.pos;
            if (c.first < c.pos - p.w + 1)
                c.first = c.pos - p.w + 1;
            s.fill(p, ' ', A_INPUT);
            s.text(p.x, p.y, on && c.fresh && len ? A_SELECT : A_INPUT,
                   c.text + c.first, p.w);
            if (on)
                s.caret(p.x + c.pos - c.first, p.y, false);
            break;
        }
        case CT_CHECK:
            s.text(p.x, p.y, on ? A_SELECT : attr, c.value ? "[x]" : "[ ]");
            s.label(p.x + 4, p.y, attr, hot, c.label);
            break;
        case CT_RADIO:
            for (int k = 0; k < p.h; ++k) {
                s.text(p.x, p.y + k, on && k == c.value ? A_SELECT : attr,
                       k == c.value ? "(\x07)" : "( )");
                s.label(p.x + 4, p.y + k, attr, hot,
                        part(c.label, k, buf, sizeof buf));
            }
            break;
        case CT_LIST:
            c.list.draw(s, p, A_INPUT, on ? A_SELECT : A_TAB_ON);
            break;
        case CT_COLORS:                 /* two rows of eight */
            for (int k = 0; k < 16 && !c.off; ++k) {
                Rect b;
                b.set(p.x + k % 8 * 4, p.y + k / 8 * 2, 4, 2);
                s.fill(b, ' ', k << 4);
                if (k == c.value) {
                    int a = k << 4 | (k == 7 || k == 11 || k > 12 ? 0 : 15);
                    s.put(b.x + 1, b.y, on ? 0x10 : 0xFE, a);
                    s.put(b.x + 2, b.y, on ? 0x11 : 0xFE, a);
                }
            }
            break;
        case CT_BUTTON:
            if (c.off) {
                s.fill(p, ' ', A_BAR_OFF);
                s.label(p.x + 2, p.y, A_BAR_OFF, A_BAR_OFF, c.label);
            } else {
                int a = on ? A_BUTTON_ON : A_BUTTON;
                s.fill(p, ' ', a);
                if (on) {
                    s.put(p.x, p.y, 0x10, a);
                    s.put(p.right() - 1, p.y, 0x11, a);
                }
                s.label(p.x + 2, p.y, a, on ? a : A_BUTTON_HOT, c.label);
            }
            break;
        }
    }
}

void Dialog::move(int step)
{
    int i = focus_;
    if (i < 0)
        return;
    do
        i = (i + step + count_) % count_;
    while (i != focus_ && (c_[i].type == CT_LABEL || c_[i].off));
    setFocus(i);
}

void Dialog::act(int i, bool)
{
    if (c_[i].type == CT_BUTTON)
        close(c_[i].value);
}

/* A letter or a click on it */
void Dialog::press(int i)
{
    Control &c = c_[i];
    if (c.off || c.type == CT_LABEL)
        return;
    setFocus(i);
    if (c.type == CT_CHECK)
        c.value = !c.value;
    if (c.type == CT_CHECK || c.type == CT_BUTTON)
        act(i, false);
}

bool Dialog::inputKey(Control &c, Key k)
{
    int len = strlen(c.text);
    bool fresh = c.fresh;
    c.fresh = false;
    switch (k) {
    case KEY_LEFT: c.pos -= c.pos > 0; return true;
    case KEY_RIGHT: c.pos += c.pos < len; return true;
    case KEY_HOME: c.pos = 0; return true;
    case KEY_END: c.pos = len; return true;
    }
    bool typed = keyIsChar(k);
    if (fresh && (typed || k == KEY_BACK || k == KEY_DEL)) {
        c.text[0] = '\0';
        c.pos = len = 0;
        if (!typed)
            return true;
    }
    if (typed) {
        if (len < c.size - 1) {
            memmove(c.text + c.pos + 1, c.text + c.pos, len - c.pos + 1);
            c.text[c.pos++] = (char)k;
        }
        return true;
    }
    if (k == KEY_BACK || k == KEY_DEL) {
        if (k == KEY_BACK) {
            if (!c.pos)
                return true;
            --c.pos;
        }
        if (c.pos < len)
            memmove(c.text + c.pos, c.text + c.pos + 1, len - c.pos);
        return true;
    }
    c.fresh = fresh;
    return false;
}

bool Dialog::key(Key k)
{
    int i;
    if (k == KEY_ESC) {
        close(0);
        return true;
    }
    if (k == KEY_TAB || k == (KEY_TAB | KEY_SHIFT)) {
        move(k == KEY_TAB ? 1 : -1);
        return true;
    }
    if (focus_ < 0)
        return false;
    Control &c = c_[focus_];
    if (c.type == CT_INPUT && inputKey(c, k))
        return true;
    if (c.type == CT_LIST) {
        int old = c.list.sel;
        if (c.list.key(k)) {
            if (c.list.sel != old)
                act(focus_, false);
            return true;
        }
    }
    if (c.type == CT_RADIO && (k == KEY_UP || k == KEY_DOWN)) {
        int v = c.value + (k == KEY_UP ? -1 : 1);
        if (v >= 0 && v < c.r.h) {
            c.value = v;
            act(focus_, false);
        }
        return true;
    }
    if (c.type == CT_COLORS && (k == KEY_LEFT || k == KEY_RIGHT ||
                                k == KEY_UP || k == KEY_DOWN)) {
        int v = c.value + (k == KEY_LEFT ? -1 : k == KEY_RIGHT ? 1
                                       : k == KEY_UP ? -8 : 8);
        if (v >= 0 && v < 16) {
            c.value = v;
            act(focus_, false);
        }
        return true;
    }
    if (k == ' ' && (c.type == CT_CHECK || c.type == CT_BUTTON)) {
        press(focus_);
        return true;
    }
    if (c.type == CT_BUTTON && (k == KEY_LEFT || k == KEY_UP)) {
        move(-1);
        return true;
    }
    if (c.type == CT_BUTTON && (k == KEY_RIGHT || k == KEY_DOWN)) {
        move(1);
        return true;
    }
    if (k == KEY_ENTER) {
        /* the button that has the focus, or OK, or the first one */
        if (c.type == CT_BUTTON) {
            press(focus_);
            return true;
        }
        int ok = -1;
        for (i = count_ - 1; i >= 0; --i)
            if (c_[i].type == CT_BUTTON && !c_[i].off &&
                (ok < 0 || c_[ok].value != 1 || c_[i].value == 1))
                ok = i;
        if (ok >= 0)
            press(ok);
        return true;
    }
    /* the letters: with Alt, or alone where nothing is typed */
    if (keyIsChar(k) || (k & ~KEY_CODE) == KEY_ALT) {
        Key l = keyUpper((Key)(k & KEY_CODE));
        for (i = 0; i < count_; ++i) {
            char buf[80];
            if (c_[i].type != CT_RADIO) {
                if (labelKey(c_[i].label) == l) {
                    /* (a label stands for the control after it) */
                    press(c_[i].type == CT_LABEL && i + 1 < count_ ? i + 1
                                                                   : i);
                    return true;
                }
                continue;
            }
            for (int n = 0; n < c_[i].r.h; ++n)
                if (labelKey(part(c_[i].label, n, buf, sizeof buf)) == l) {
                    setFocus(i);
                    c_[i].value = n;
                    act(i, false);
                    return true;
                }
        }
    }
    return false;
}

void Dialog::mouse(const Event &e)
{
    int i;
    if (e.type == EV_DOWN) {
        pressed_ = -1;
        for (i = 0; i < count_; ++i) {
            Rect p = place(c_[i]);
            if (c_[i].type == CT_LIST)
                ++p.w;                  /* its scroll bar */
            if (p.has(e.x, e.y) && !c_[i].off && c_[i].type != CT_LABEL)
                break;
        }
        if (i == count_)
            return;
        pressed_ = i;
        setFocus(i);
        if (c_[i].type == CT_INPUT) {
            Control &c = c_[i];
            int p = c.first + e.x - place(c).x, len = strlen(c.text);
            c.pos = p > len ? len : p;
            c.fresh = false;
        }
    }
    if (e.type == EV_WHEEL) {
        for (i = 0; i < count_; ++i)
            if (c_[i].type == CT_LIST && place(c_[i]).has(e.x, e.y))
                c_[i].list.mouse(e, place(c_[i]));
        return;
    }
    if (pressed_ < 0)
        return;
    Control &c = c_[pressed_];
    Rect p = place(c);
    if (c.type == CT_LIST) {
        int old = c.list.sel;
        bool twice = c.list.mouse(e, p);
        if (twice || c.list.sel != old)
            act(pressed_, twice);
    } else if (e.type == EV_UP && p.has(e.x, e.y)) {
        i = pressed_;
        pressed_ = -1;
        if (c.type == CT_RADIO) {
            c.value = e.y - p.y;
            act(i, false);
        } else if (c.type == CT_COLORS) {
            c.value = (e.y - p.y) / 2 * 8 + (e.x - p.x) / 4;
            act(i, false);
        } else if (c.type != CT_INPUT) {
            press(i);
        }
    }
    if (e.type == EV_UP)
        pressed_ = -1;
}

const char *Dialog::hint()
{
    return "Tab Next field   Enter Accept   Esc Cancel";
}

} // namespace b16
