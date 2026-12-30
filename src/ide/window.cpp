/*
 * IDE16 - windows, lists, texts (see window.h).
 */
#include "window.h"
#include "theme.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

Window::Window(const char *t, int w, int h) : modal(false), light(false),
    sizable(false), leastW(16), leastH(4), number(0), done(false), result(0)
{
    strncpy(title, t, sizeof title - 1);
    title[sizeof title - 1] = '\0';
    r.set(0, 0, w, h);
}

Rect Window::inside() const
{
    Rect i;
    i.set(r.x + 1, r.y + 1, r.w - 2, r.h - 2);
    return i;
}

void Window::center(int cols, int rows)
{
    if (r.w > cols)
        r.w = cols;
    if (r.h > rows - 2)
        r.h = rows - 2;
    r.x = (cols - r.w) / 2;
    r.y = 1 + (rows - 2 - r.h) / 2;
}

/* ------------------------------------------------------------------ */

static int thumb(int h, int pos, int total, int page)
{
    int way = h - 2, last = total - page;
    if (last <= 0 || way <= 1)
        return 0;
    int t = (int)((long)pos * (way - 1) / last);
    return t < 0 ? 0 : t >= way ? way - 1 : t;
}

void drawScroll(Screen &s, int x, int y, int h, int pos, int total, int page,
                int attr)
{
    if (h < 3 || total <= page)
        return;
    int t = thumb(h, pos, total, page);
    s.put(x, y, 0x18, attr);
    for (int i = 0; i < h - 2; ++i)
        s.put(x, y + 1 + i, i == t ? 0xDB : 0xB0, attr);
    s.put(x, y + h - 1, 0x19, attr);
}

int scrollTo(int at, int h, int pos, int total, int page)
{
    int last = total - page;
    if (h < 3 || last <= 0)
        return pos;
    if (at <= 0)
        --pos;
    else if (at >= h - 1)
        ++pos;
    else if (h > 3)
        pos = (int)(((long)(at - 1) * last + (h - 3) / 2) / (h - 3));
    return pos < 0 ? 0 : pos > last ? last : pos;
}

/* ------------------------------------------------------------------ */

void List::show()
{
    int n = items->count();
    if (sel >= n)
        sel = n - 1;
    if (sel < 0)
        sel = 0;
    if (top > sel)
        top = sel;
    if (top < sel - page_ + 1)
        top = sel - page_ + 1;
    if (top > n - page_)
        top = n - page_;
    if (top < 0)
        top = 0;
}

void List::select(int i)
{
    sel = i;
    show();
}

void List::draw(Screen &s, const Rect &r, int attr, int selAttr)
{
    char buf[128];
    int n = items->count();
    if (page_ != r.h) {
        page_ = r.h;
        show();
    }
    for (int i = 0; i < r.h; ++i) {
        int a = top + i == sel && n ? selAttr : attr;
        Rect l;
        l.set(r.x, r.y + i, r.w, 1);
        s.fill(l, ' ', a);
        if (top + i < n) {
            items->item(top + i, buf, sizeof buf);
            s.text(r.x + 1, r.y + i, a, buf, r.w - 2);
        }
    }
    drawScroll(s, r.right(), r.y, r.h, top, n, page_, attr);
}

bool List::key(Key k)
{
    int n = items->count(), i;
    switch (k) {
    case KEY_UP: select(sel - 1); return true;
    case KEY_DOWN: select(sel + 1); return true;
    case KEY_PGUP: select(sel - page_); return true;
    case KEY_PGDN: select(sel + page_); return true;
    case KEY_HOME: select(0); return true;
    case KEY_END: select(n - 1); return true;
    }
    if (keyIsChar(k) && k != ' ')
        for (i = 1; i <= n; ++i) {
            char buf[128];
            const char *p = buf;
            items->item((sel + i) % n, buf, sizeof buf);
            while (*p == ' ')
                ++p;
            if (keyUpper((U8)*p) == keyUpper(k)) {
                select((sel + i) % n);
                return true;
            }
        }
    return false;
}

bool List::mouse(const Event &e, const Rect &r)
{
    int n = items->count();
    if (e.type == EV_WHEEL) {
        int last = n - page_;
        top += e.wheel;
        top = top > last ? last : top;
        top = top < 0 ? 0 : top;
        return false;
    }
    if (e.x == r.right() && e.y >= r.y && e.y < r.bottom()) {
        if (e.type == EV_DOWN || e.type == EV_MOVE) {
            /* (the selection follows) */
            top = scrollTo(e.y - r.y, r.h, top, n, page_);
            if (sel < top)
                sel = top;
            if (sel >= top + page_)
                sel = top + page_ - 1;
        }
        return false;
    }
    if ((e.type == EV_DOWN || e.type == EV_MOVE) && r.has(e.x, e.y) &&
        top + e.y - r.y < n) {
        sel = top + e.y - r.y;
        return e.type == EV_DOWN && e.twice;
    }
    return false;
}

/* ------------------------------------------------------------------ */

TextWindow::TextWindow(const char *t, int w, int h) : Window(t, w, h),
    text_(0), size_(0), used_(0), lines_(0), top_(0)
{
    sizable = true;
}

TextWindow::~TextWindow()
{
    free(text_);
}

void TextWindow::add(const char *line)
{
    int n = strlen(line) + 1;
    if (used_ + n > size_) {
        char *p = (char *)realloc(text_, size_ + n + 1024);
        if (!p)
            return;
        text_ = p;
        size_ += n + 1024;
    }
    memcpy(text_ + used_, line, n);
    used_ += n;
    ++lines_;
}

void TextWindow::scroll(int to)
{
    int last = lines_ - inside().h;
    top_ = to > last ? last : to;
    if (top_ < 0)
        top_ = 0;
}

void TextWindow::draw(Screen &s, bool)
{
    Rect i = inside();
    scroll(top_);                       /* (the size may have changed) */
    const char *p = text_;
    int n;
    for (n = 0; n < top_; ++n)
        p += strlen(p) + 1;
    for (n = 0; n < i.h && top_ + n < lines_; ++n) {
        s.text(i.x + 1, i.y + n, A_WINDOW, p, i.w - 2);
        p += strlen(p) + 1;
    }
    drawScroll(s, r.right() - 1, i.y, i.h, top_, lines_, i.h, A_WINDOW);
}

bool TextWindow::key(Key k)
{
    int page = inside().h;
    switch (k) {
    case KEY_UP: scroll(top_ - 1); return true;
    case KEY_DOWN: scroll(top_ + 1); return true;
    case KEY_PGUP: scroll(top_ - page); return true;
    case KEY_PGDN: scroll(top_ + page); return true;
    case KEY_HOME: scroll(0); return true;
    case KEY_END: scroll(lines_); return true;
    case KEY_ESC: close(0); return true;
    }
    return false;
}

void TextWindow::mouse(const Event &e)
{
    Rect i = inside();
    if (e.type == EV_WHEEL)
        scroll(top_ + e.wheel);
    else if ((e.type == EV_DOWN || e.type == EV_MOVE) &&
             e.x == r.right() - 1)
        scroll(scrollTo(e.y - i.y, i.h, top_, lines_, i.h));
}

const char *TextWindow::hint()
{
    return "\x18\x19 PgUp PgDn Scroll   Esc Close";
}

/* ------------------------------------------------------------------ */

ListWindow::ListWindow(const char *t, Items *items, int w, int h) :
    Window(t, w, h)
{
    modal = light = true;
    list.items = items;
}

void ListWindow::draw(Screen &s, bool)
{
    list.draw(s, inside(), A_WINDOW, A_SELECT);
}

bool ListWindow::key(Key k)
{
    if (k == KEY_ESC)
        close(0);
    else if (k == KEY_ENTER) {
        if (list.items->count())
            close(list.sel + 1);
    } else {
        return list.key(k);
    }
    return true;
}

void ListWindow::mouse(const Event &e)
{
    list.mouse(e, inside());
    /* a click is enough here */
    if (e.type == EV_UP && inside().has(e.x, e.y) &&
        e.y - inside().y < list.items->count() - list.top)
        close(list.sel + 1);
}

} // namespace b16
