/*
 * IDE16 - the help (see help.h).
 */
#include "help.h"
#include "syntax.h"
#include "theme.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

/* As typed on a keyboard: capitals do not count */
static int compare(const char *a, const char *b, int n)
{
    for (int i = 0; i < n; ++i) {
        int x = toupper((U8)a[i]), y = toupper((U8)b[i]);
        if (x != y || !x)
            return x - y;
    }
    return 0;
}

Help::~Help()
{
    free(text_);
    free(line_);
    free(page_);
    free(name_);
}

int Help::order(const void *a, const void *b)
{
    const char *x = ((const Name *)a)->text, *y = ((const Name *)b)->text;
    return compare(x, y, strlen(x) + 1);
}

bool Help::load(FILE *f)
{
    int size, n, lines = 1, i, k;
    char *p;
    if (fseek(f, 0, SEEK_END) != 0 || (size = (int)ftell(f)) <= 0 ||
        fseek(f, 0, SEEK_SET) != 0 || (text_ = (char *)malloc(size + 1)) == 0)
        return false;
    /* (without the CR, if any) */
    size = (int)fread(text_, 1, size, f);
    for (i = n = 0; i < size; ++i)
        if (text_[i] != '\r')
            lines += (text_[n++] = text_[i]) == '\n';
    text_[n] = '\0';
    if ((line_ = (const char **)malloc(lines * sizeof *line_)) == 0)
        return false;
    for (i = 0, p = text_; i < lines; ++i) {
        line_[i] = p;
        if ((p = strchr(p, '\n')) != 0)
            *p++ = '\0';
    }
    /* pages, names: counted, then taken */
    for (int pass = 0; pass < 2; ++pass) {
        pages_ = names_ = 0;
        for (i = 0; i + 1 < lines; ++i) {
            if (strncmp(line_[i], "= ", 2) != 0 || (i && line_[i - 1][0]) ||
                strncmp(line_[i + 1], "# ", 2) != 0)
                continue;
            if (pass) {
                HelpPage &g = page_[pages_];
                g.title = line_[i + 1] + 2;
                g.first = i + 2;
                for (k = g.first; k < lines; ++k)
                    if (!line_[k][0] && k + 2 < lines &&
                        strncmp(line_[k + 1], "= ", 2) == 0 &&
                        strncmp(line_[k + 2], "# ", 2) == 0)
                        break;
                while (k > g.first && !line_[k - 1][0])
                    --k;
                g.count = k - g.first;
            }
            for (p = (char *)line_[i] + 2; p; ++names_) {
                char *next = strstr(p, ", ");
                if (pass) {
                    if (next)
                        *next = '\0';
                    name_[names_].text = p;
                    name_[names_].page = pages_;
                }
                p = next ? next + 2 : 0;
            }
            ++pages_;
        }
        if (!pages_)
            return false;
        if (!pass) {
            page_ = (HelpPage *)malloc(pages_ * sizeof *page_);
            name_ = (Name *)malloc(names_ * sizeof *name_);
            if (!page_ || !name_) {
                pages_ = names_ = 0;
                return false;
            }
        }
    }
    qsort(name_, names_, sizeof *name_, order);
    return true;
}

void Help::item(int i, char *buf, int size)
{
    sprintf(buf, "%.*s", size - 1, name_[i].text);
}

int Help::find(const char *name, int n, bool word) const
{
    for (int i = 0; i < names_; ++i) {
        const char *t = name_[i].text;
        if ((int)strlen(t) != n || compare(t, name, n) != 0)
            continue;
        while (word && *t && !islower((U8)*t))
            ++t;
        if (!word || !*t)
            return name_[i].page;
    }
    return -1;
}

int Help::nearest(const char *name) const
{
    int i = 0, n = strlen(name) + 1;
    while (i < names_ - 1 && compare(name_[i].text, name, n) < 0)
        ++i;
    return i;
}

static bool letter(char c)
{
    return isalnum((U8)c) || c == '_';
}

/* The word that has column i, or ends there: "LEFT$", "$INCLUDE" */
static bool wordAt(const char *s, int n, int i, int &from, int &to)
{
    if (i >= n || !letter(s[i])) {
        if (i > 0 && i <= n && (letter(s[i - 1]) ||
                                (s[i - 1] == '$' && i > 1 && letter(s[i - 2]))))
            --i;
        if (i < n && s[i] == '$' && i > 0 && letter(s[i - 1]))
            --i;
        else if (i + 1 < n && s[i] == '$')
            ++i;
        if (i >= n || !letter(s[i]))
            return false;
    }
    for (from = i; from > 0 && letter(s[from - 1]); --from)
        ;
    for (to = i; to < n && letter(s[to]); ++to)
        ;
    if (to < n && s[to] == '$')
        ++to;
    if (from > 0 && s[from - 1] == '$')
        --from;
    return to - from < 40;
}

int Help::find(const char *s, int n, int col, char *buf, int size) const
{
    char t[140];
    int a, b, c, d, e, g, p;
    buf[0] = '\0';
    if (!wordAt(s, n, col, a, b)) {     /* an operator */
        for (; col < n && s[col] == ' '; ++col)
            ;
        return col < n && strchr("\\^?'", s[col]) ? find(s + col, 1, true)
                                                  : -1;
    }
    sprintf(buf, "%.*s", b - a < size ? b - a : size - 1, s + a);
    /* the words around it */
    for (c = a; c > 0 && s[c - 1] == ' '; --c)
        ;
    bool before = c < a && wordAt(s, n, c, c, d) && d <= a;
    for (e = b; e < n && s[e] == ' '; ++e)
        ;
    bool after = e > b && e < n && letter(s[e]) && wordAt(s, n, e, e, g);
    /* "LINE INPUT", from either of them */
    int from = a, to = b;
    if (before) {
        sprintf(t, "%.*s %.*s", d - c, s + c, b - a, s + a);
        if (find(t, strlen(t), true) >= 0)
            from = c;
    }
    if (from == a && after) {
        sprintf(t, "%.*s %.*s", b - a, s + a, g - e, s + e);
        if (find(t, strlen(t), true) >= 0)
            to = g;
    }
    if (from == a)
        sprintf(t, "%.*s", to - from, s + from);
    if (to != b || from != a)
        sprintf(t, "%.*s %.*s", (from == a ? b : d) - from, s + from,
                (from == a ? g - e : b - a), s + (from == a ? e : a));
    int k = strlen(t);
    for (e = to; e < n && s[e] == ' '; ++e)
        ;
    if (e < n && (s[e] == '#' || s[e] == '(')) {
        /* a file, a picture or a function */
        const char *const more[] = { " #", " function", "(n)", " graphics" };
        int first = s[e] == '#' ? 0 : 1, last = s[e] == '#' ? 0 : 3;
        for (int i = first; i <= last; ++i) {
            if (i && i < 3 && e > to)
                continue;               /* SCREEN (...): the statement */
            strcpy(t + k, more[i]);
            if ((p = find(t, strlen(t))) >= 0)
                return p;
        }
        t[k] = '\0';
    }
    if ((p = find(t, k, true)) >= 0 || (p = find(s + a, b - a, true)) >= 0)
        return p;
    if (b < n && s[b - 1] != '$') {
        sprintf(t, "%.*s$", b - a, s + a);
        return find(t, strlen(t), true);
    }
    return -1;
}

int plainLine(const char *s, char *out, int size, LinkSpan *link, int *links)
{
    int n = 0, lost = 0, count = 0;
    bool plain = *s == '|' || *s == '>';
    for (; *s && n < size - 1; ++s) {
        if (!plain && *s == '{') {
            if (link) {
                link[count].col = n;
                link[count].name = s + 1;
            }
            ++lost;
        } else if (!plain && *s == '}') {
            if (link)
                link[count].len = n - link[count].col;
            ++lost;
            if (++count == LINE_LINKS)
                link = 0;
        } else {
            out[n++] = *s;
            /* what comes after in a column stays there */
            if (*s == ' ' && s[1] == ' ')
                for (; lost && n < size - 1; --lost)
                    out[n++] = ' ';
        }
    }
    out[n] = '\0';
    if (links)
        *links = count < LINE_LINKS ? count : LINE_LINKS;
    return n;
}

/* ------------------------------------------------------------------ */

HelpWindow::HelpWindow(const Help &help, HelpWindow **owner, int rows) :
    Window("Help", 78, rows), help_(help), owner_(owner), pasts_(0), links_(0)
{
    *owner_ = this;
    sizable = true;
    leastW = 30;
    leastH = 6;
    at_.page = -1;
    at_.top = 0;
    at_.link = -1;
}

void HelpWindow::open(const Place &p)
{
    const HelpPage &g = help_.page(p.page);
    at_ = p;
    links_ = 0;
    sprintf(title, "Help: %.50s", g.title);
    for (int i = 0; i < g.count; ++i) {
        char buf[128];
        LinkSpan at[LINE_LINKS];
        int n;
        plainLine(help_.line(g.first + i), buf, sizeof buf, at, &n);
        for (int k = 0; k < n && links_ < LINKS; ++k) {
            Link &l = link_[links_++];
            l.line = i;
            l.col = at[k].col;
            l.len = at[k].len;
            l.page = help_.find(at[k].name, l.len);
        }
    }
}

void HelpWindow::go(int page, const char *text)
{
    Place p;
    if (at_.page >= 0 && at_.page != page) {
        if (pasts_ == PAST)
            memmove(past_, past_ + 1, --pasts_ * sizeof past_[0]);
        past_[pasts_++] = at_;
    }
    p.page = page;
    p.top = 0;
    p.link = -1;
    const HelpPage &g = help_.page(page);
    for (int i = 0; text && *text && i < g.count; ++i)
        if (compare(help_.line(g.first + i), text, strlen(text)) == 0) {
            p.top = i;
            break;
        }
    open(p);
}

void HelpWindow::back()
{
    if (pasts_) {
        Place p = past_[--pasts_];
        open(p);
    }
}

void HelpWindow::follow(int link)
{
    at_.link = link;                    /* to be found again */
    if (link_[link].page >= 0)
        go(link_[link].page);
}

char *HelpWindow::programs(int &n) const
{
    const HelpPage &g = help_.page(at_.page);
    char *t = 0;
    n = 0;
    for (int pass = 0; pass < 2; ++pass) {
        int k = 0;
        for (int i = 0; i < g.count; ++i) {
            const char *s = help_.line(g.first + i);
            if (*s != '|')
                continue;
            s += s[1] ? 2 : 1;
            if (pass) {
                strcpy(t + k, s);
                strcat(t + k, "\n");
            }
            k += strlen(s) + 1;
        }
        if (!k || (!pass && (t = (char *)malloc(k + 1)) == 0))
            return 0;
        n = k;
    }
    return t;
}

void HelpWindow::scroll(int to)
{
    int last = help_.page(at_.page).count - inside().h;
    at_.top = to > last ? last : to;
    if (at_.top < 0)
        at_.top = 0;
}

void HelpWindow::nextLink(int by)
{
    int i = at_.link, h = inside().h;
    if (!links_)
        return;
    if (i >= 0)
        i = (i + by + links_) % links_;
    else if (by > 0)                    /* the first one that is seen */
        for (i = 0; i < links_ - 1 && link_[i].line < at_.top; ++i)
            ;
    else
        i = links_ - 1;
    at_.link = i;
    if (link_[i].line < at_.top)
        scroll(link_[i].line);
    else if (link_[i].line >= at_.top + h)
        scroll(link_[i].line - h + 1);
}

void HelpWindow::draw(Screen &s, bool active)
{
    const U8 colors[TK_KINDS] = { A_TEXT, A_KEYWORD, A_TYPE, A_STRING,
                                  A_NUMBER, A_COMMENT };
    const HelpPage &g = help_.page(at_.page);
    Rect in = inside();
    char buf[128];
    int x = in.x + 1, w = in.w - 2, n, i;
    scroll(at_.top);                    /* (the size may have changed) */
    for (n = 0; n < in.h && at_.top + n < g.count; ++n) {
        const char *t = help_.line(g.first + at_.top + n);
        int y = in.y + n, len = plainLine(t, buf, sizeof buf);
        if (*t == '|') {                /* as in the editor */
            Rect r;
            TokenKind kind;
            int state = 0, l;
            r.set(x, y, w, 1);
            s.fill(r, ' ', A_TEXT);
            for (i = 2; i < len; i += l) {
                l = nextToken(buf + 2, buf + i, len - i, kind, state);
                char part[128];
                sprintf(part, "%.*s", l, buf + i);
                if (i - 1 < w)
                    s.text(x + i - 1, y, colors[kind], part, w - i + 1);
            }
        } else if (*t == '>') {
            s.put(x, y, 0xB3, A_WINDOW);
            if (len > 2)
                s.text(x + 2, y, A_WINDOW, buf + 2, w - 2);
        } else if (t[0] == '!' && t[1] == ' ') {
            int bright = (A_WINDOW & 0xF0) | 15;
            s.text(x, y, (A_WINDOW >> 4) == 15 ? A_WINDOW : bright, buf + 2,
                   w);
        } else {
            s.text(x, y, A_WINDOW, buf, w);
        }
    }
    for (i = 0; i < links_; ++i) {
        const Link &l = link_[i];
        int y = in.y + l.line - at_.top;
        if (y < in.y || y >= in.bottom() || l.col >= w)
            continue;
        plainLine(help_.line(g.first + l.line), buf, sizeof buf);
        buf[l.col + l.len] = '\0';
        s.text(x + l.col, y, active && i == at_.link ? A_SELECT
                                                     : A_WINDOW_HOT,
               buf + l.col, w - l.col);
    }
    drawScroll(s, r.right() - 1, in.y, in.h, at_.top, g.count, in.h, A_WINDOW);
}

bool HelpWindow::key(Key k)
{
    int page = inside().h;
    switch (k) {
    case KEY_UP: scroll(at_.top - 1); return true;
    case KEY_DOWN: scroll(at_.top + 1); return true;
    case KEY_PGUP: scroll(at_.top - page); return true;
    case KEY_PGDN: scroll(at_.top + page); return true;
    case KEY_HOME: scroll(0); return true;
    case KEY_END: scroll(help_.page(at_.page).count); return true;
    case KEY_TAB: nextLink(1); return true;
    case KEY_TAB | KEY_SHIFT: nextLink(-1); return true;
    case KEY_BACK: back(); return true;
    case KEY_ENTER:
        if (at_.link >= 0)
            follow(at_.link);
        return true;
    case KEY_ESC: close(0); return true;
    }
    return false;
}

void HelpWindow::mouse(const Event &e)
{
    Rect in = inside();
    if (e.type == EV_WHEEL) {
        scroll(at_.top + e.wheel);
    } else if ((e.type == EV_DOWN || e.type == EV_MOVE) &&
               e.x == r.right() - 1) {
        scroll(scrollTo(e.y - in.y, in.h, at_.top,
                        help_.page(at_.page).count, in.h));
    } else if (e.type == EV_DOWN) {
        int x = e.x - in.x - 1, y = e.y - in.y + at_.top;
        for (int i = 0; i < links_; ++i)
            if (link_[i].line == y && x >= link_[i].col &&
                x < link_[i].col + link_[i].len) {
                follow(i);
                return;
            }
    }
}

const char *HelpWindow::hint()
{
    return pasts_ ? "Tab Next link   Enter Follow   Backsp. Back   Esc Close"
                  : "Tab Next link   Enter Follow   Esc Close";
}

} // namespace b16
