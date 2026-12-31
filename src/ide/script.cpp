/*
 * IDE16 - recorded events, for the tests (/KEYS:file). One command per line:
 *
 *   key NAME...           "key Alt+F Down Enter"
 *   type TEXT
 *   scan HEX...           AX of INT 16h, given to the BIOS's own buffer
 *   down, up, move, click, double, right X Y     the mouse, in cells
 *   wheel LINES X Y
 *   pointer X Y           the mouse driver itself goes there
 *   locks N               1: Num Lock, 2: Caps Lock
 *   shot [TITLE]          the screen, as a text (UTF-8)
 *   part Y H [TITLE]      H lines of it, from line Y
 *   colors                its colors: background and color, for how many cells
 *   check                 is each cell what the video card shows?
 *   dump FILE             the picture (PPM)
 *   memory KB             what the texts may still take; -1: no limit
 *   cat FILE              a file: ^M, ^I, ^Z are shown
 *   text FILE             the same, whatever ends the lines of this system
 *   write FILE TEXT       another program changes a file
 *   speed                 how long the display takes (not for a test)
 *
 * At the end, the program ends.
 */
#include "app.h"
#include "text.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

Script::~Script()
{
    if (in_)
        fclose(in_);
    if (out_ && out_ != stdout)
        fclose(out_);
}

bool Script::open(const char *keys, const char *out)
{
    out_ = out[0] ? fopen(out, "wb") : stdout;
    in_ = out_ ? fopen(keys, "r") : 0;
    return in_ != 0;
}

void Script::shot(Screen &s, const char *name, int y0, int h)
{
    char u[8];
    fprintf(out_, "== %s\n", name);
    for (int y = y0; y < s.rows() && y < y0 + h; ++y) {
        int n = s.cols();
        while (n && s.at(n - 1, y).ch == ' ')
            --n;
        for (int x = 0; x < n; ++x)
            fputs(utf8(s.at(x, y).ch, u), out_);
        fputc('\n', out_);
    }
}

void Script::colors(Screen &s)
{
    fprintf(out_, "== colors\n");
    for (int y = 0; y < s.rows(); ++y) {
        for (int x = 0, n; x < s.cols(); x += n) {
            const Cell &c = s.at(x, y);
            for (n = 1; x + n < s.cols() && s.at(x + n, y).fg == c.fg &&
                        s.at(x + n, y).bg == c.bg; ++n)
                ;
            fprintf(out_, "%s%X%X*%d", x ? " " : "", c.bg, c.fg, n);
        }
        fputc('\n', out_);
    }
}

void Script::check(Screen &s, Display &d)
{
    int wrong = 0;
    for (int y = 0; y < s.rows(); ++y)
        for (int x = 0; x < s.cols(); ++x)
            if (!d.check(x, y, s.shown(x, y)))
                ++wrong;
    fprintf(out_, "== check: %d wrong\n", wrong);
}

/* The whole screen; then a text that goes up by one line */
void Script::speed(Screen &s, Display &d)
{
    static const char *const text[4] = {
        "    IF Count > 10 THEN", "        Total& = Total& + Size(Count)", "",
        "    END IF    ' the end"
    };
    int i, y, n = 10;
    U32 t = d.clock();
    for (i = 0; i < n; ++i) {
        s.forget();
        s.flush(-1, -1, false);
    }
    fprintf(out_, "== speed: whole screen %lu ms", (d.clock() - t) / n);
    t = d.clock();
    for (i = 0; i < n; ++i) {
        Rect r;
        r.set(0, 1, s.cols(), s.rows() - 2);
        s.fill(r, ' ', 0x1F);
        for (y = 1; y < s.rows() - 1; ++y)
            s.text(4, y, 0x1F, text[(y + i) & 3]);
        s.flush(-1, -1, false);
    }
    fprintf(out_, ", scrolling %lu ms", (d.clock() - t) / n);
    t = d.clock();
    for (i = 0; i < n; ++i) {
        s.put(5, 5, 'A' + i, 0x1F);
        s.flush(-1, -1, false);
    }
    fprintf(out_, ", one letter %lu ms\n", (d.clock() - t) / n);
}

void Script::next(Event &e, Screen &s, Display &d)
{
    static char *more = 0;              /* the other keys of the line */
    memset(&e, 0, sizeof e);
    if (typed_ && *typed_) {
        e.type = EV_KEY;
        e.key = (U8)*typed_++;
        return;
    }
    typed_ = 0;                         /* the line is used again */
    if (again_) {
        e = later_[--again_];
        return;
    }
    for (;;) {
        char *p = more;
        if (!p) {
            if (!fgets(line_, sizeof line_, in_)) {
                e.type = EV_QUIT;
                return;
            }
            line_[strcspn(line_, "\r\n\x1A")] = '\0';
            p = line_;
        }
        more = 0;
        char word[16];
        int n = 0, x = 0, y = 0, z = 0;
        while (isalpha((U8)*p) && n < 15)
            word[n++] = *p++;
        word[n] = '\0';
        while (*p == ' ')
            ++p;
        if (!n)
            continue;                   /* empty, or # */
        if (strcmp(word, "key") == 0 || strcmp(word, "scan") == 0) {
            char *end = p + strcspn(p, " ");
            char *rest = end + strspn(end, " ");
            *end = '\0';
            if (word[0] == 'k') {
                e.type = EV_KEY;
                e.key = keyFromName(p);
            } else {
                d.stuff((unsigned)strtoul(p, 0, 16), e);
            }
            if (e.type != EV_KEY || !e.key)
                fprintf(out_, "== no such key: %s\n", p);
            if (*rest) {
                /* the word again, before what is left */
                size_t w = strlen(word);
                memmove(line_ + w + 1, rest, strlen(rest) + 1);
                memcpy(line_, word, w);
                line_[w] = ' ';
                more = line_;
            }
            if (e.type != EV_KEY || !e.key)
                continue;
            return;
        }
        if (strcmp(word, "type") == 0) {
            typed_ = p;
            if (!*p)
                continue;
            e.type = EV_KEY;
            e.key = (U8)*typed_++;
            return;
        }
        if (strcmp(word, "shot") == 0) {
            shot(s, p, 0, 1000);
            continue;
        }
        if (strcmp(word, "part") == 0) {
            int k = 0;
            sscanf(p, "%d %d %n", &x, &y, &k);
            shot(s, p + k, x, y);
            x = y = 0;
            continue;
        }
        if (strcmp(word, "colors") == 0) {
            colors(s);
            continue;
        }
        if (strcmp(word, "check") == 0) {
            check(s, d);
            continue;
        }
        if (strcmp(word, "pointer") == 0 && sscanf(p, "%d %d", &x, &y) == 2) {
            d.point(x, y, e);
            fprintf(out_, "== pointer: %s %d %d\n",
                    e.type == EV_MOVE ? "at" : "?", e.x, e.y);
            return;
        }
        if (strcmp(word, "speed") == 0) {
            speed(s, d);
            continue;
        }
        if (strcmp(word, "memory") == 0) {
            long kb = atol(p);
            textMemory = kb < 0 ? -1 : kb * 1024;
            continue;
        }
        bool text = strcmp(word, "text") == 0;
        if (text || strcmp(word, "cat") == 0) {
            FILE *f = fopen(p, "rb");
            int c;
            fprintf(out_, "== %s%s\n", p, f ? "" : ": none");
            while (f && (c = getc(f)) != EOF)
                if (text && c == '\r')
                    ;
                else if (c < 32 && c != '\n')
                    fprintf(out_, "^%c", c + 64);
                else
                    putc(c, out_);
            if (f) {
                fprintf(out_, "<\n");
                fclose(f);
            }
            continue;
        }
        if (strcmp(word, "write") == 0) {
            char *t = strchr(p, ' ');
            if (t)
                *t++ = '\0';
            FILE *f = fopen(p, "wb");
            if (f) {
                fputs(t ? t : "", f);
                fclose(f);
            }
            continue;
        }
        if (strcmp(word, "locks") == 0) {
            locks = atoi(p);
            e.type = EV_NONE;
            return;                     /* drawn again */
        }
        if (strcmp(word, "dump") == 0) {
            FILE *f = fopen(p, "wb");
            if (f) {
                d.dump(f);
                fclose(f);
            }
            continue;
        }
        if (strcmp(word, "wheel") == 0 && sscanf(p, "%d %d %d", &z, &x, &y) == 3)
            e.type = EV_WHEEL;
        else if (sscanf(p, "%d %d", &x, &y) != 2)
            ;
        else if (strcmp(word, "down") == 0 || strcmp(word, "click") == 0 ||
                 strcmp(word, "double") == 0 || strcmp(word, "right") == 0)
            e.type = EV_DOWN;
        else if (strcmp(word, "up") == 0)
            e.type = EV_UP;
        else if (strcmp(word, "move") == 0)
            e.type = EV_MOVE;
        if (e.type == EV_NONE) {
            fprintf(out_, "== not understood: %s\n", line_);
            continue;
        }
        e.x = x;
        e.y = y;
        e.wheel = z;
        e.buttons = (U8)(word[0] == 'r' ? 2 : 1);
        if (word[0] != 'd' && e.type == EV_DOWN || strcmp(word, "double") == 0) {
            later_[0] = e;
            later_[0].type = EV_UP;
            again_ = 1;
            if (word[0] == 'd') {
                later_[1] = e;
                later_[1].twice = true;
                later_[2] = later_[0];
                again_ = 3;
            }
        }
        return;
    }
}

} // namespace b16
