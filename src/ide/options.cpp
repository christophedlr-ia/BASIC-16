/*
 * IDE16 - the options: their file, their dialog boxes; the lists and texts
 * about them.
 */
#include "../common/platform.h"
#include "../common/version.h"
#include "app.h"
#include "theme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

static const struct {
    DisplayKind kind;
    const char *name;
} kinds[] = {
    { DK_VESA, "vesa" }, { DK_VGA50, "vga50" }, { DK_VGA25, "vga25" },
    { DK_TTY, "terminal" }
};

/* ------------------------------------------------------------------ */

const char *App::setDisplay(DisplayKind k)
{
    Display *n = newDisplay(k, test_, banks_), *old = d_;
    if (!n)
        return "This display does not exist on this system";
    if (old) {
        keepLayout();
        old->close();
    }
    if (!n->open()) {
        delete n;
        if (old && old->open()) {
            old->palette(thePalette);
            s_.forget();
        }
        return k == DK_VESA ? "This needs a VESA card with 1 MB of memory"
             : k == DK_TTY ? "This needs a terminal of 80 x 24 or more"
                           : "This needs a VGA card";
    }
    delete old;
    d_ = n;
    kind_ = k;
    d_->palette(thePalette);
    if (!s_.begin(d_))
        return "Out of memory";
    takeLayout();
    mouseX_ = -1;
    fitWindows();
    return 0;
}

/* Each size of the screen has its layout */
void App::takeLayout()
{
    for (int i = 0; i < 4; ++i)
        if (kept_[i].cols == s_.cols() && kept_[i].rows == s_.rows() &&
            layout_.parse(kept_[i].text))
            return;
    layout_.parse(defaultLayout(s_.rows()));
}

void App::keepLayout()
{
    int i;
    if (!s_.cols())
        return;
    for (i = 0; i < 3; ++i)
        if (!kept_[i].cols ||
            (kept_[i].cols == s_.cols() && kept_[i].rows == s_.rows()))
            break;
    kept_[i].cols = s_.cols();
    kept_[i].rows = s_.rows();
    layout_.format(kept_[i].text);
}

/* ------------------------------------------------------------------ */
/* The file: lines "name = value"; those not understood are left out */

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t')
        ++s;
    char *e = s + strlen(s);
    while (e > s && (U8)e[-1] <= ' ')
        --e;
    *e = '\0';
    return s;
}

void App::load()
{
    char line[160];
    FILE *f = options_[0] ? fopen(options_, "r") : 0;
    int n = 0, i;
    if (!f)
        return;
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (line[0] == '#' || !eq)
            continue;
        *eq = '\0';
        char *name = trim(line), *value = trim(eq + 1);
        if (strcmp(name, "display") == 0) {
            for (i = 0; i < sizeof kinds / sizeof kinds[0]; ++i)
                if (stricmp_a(value, kinds[i].name) == 0)
                    kind_ = kinds[i].kind;
        } else if (strcmp(name, "numbers") == 0) {
            numbers_ = stricmp_a(value, "off") != 0;
        } else if (strcmp(name, "format") == 0) {
            format_ = stricmp_a(value, "off") != 0;
        } else if (strcmp(name, "check") == 0) {
            check_ = stricmp_a(value, "off") != 0;
        } else if (strcmp(name, "tab") == 0) {
            i = atoi(value);
            if (i == 2 || i == 4 || i == 8)
                Editor::step = i;
        } else if (strncmp(name, "color ", 6) == 0) {
            int c, b = 0;
            for (i = 0; i < TINTS; ++i)
                if (stricmp_a(name + 6, tintDefs[i].name) == 0)
                    break;
            if (i < TINTS &&
                sscanf(value, "%d on %d", &c, &b) == 1 + tintDefs[i].back &&
                c >= 0 && c < 16 && b >= 0 && b < 16)
                tints[i] = (U8)(b << 4 | c);
        } else if (strncmp(name, "layout ", 7) == 0) {
            Layout l;
            int c, r;
            if (n < 4 && sscanf(name + 7, "%dx%d", &c, &r) == 2 &&
                strlen(value) < LAYOUT_TEXT && l.parse(value)) {
                kept_[n].cols = c;
                kept_[n].rows = r;
                strcpy(kept_[n++].text, value);
            }
        } else if (strncmp(name, "key ", 4) == 0) {
            for (i = 1; i < C_COUNT; ++i)
                if (strcmp(name + 4, command(i).name) == 0) {
                    Key k = keyFromName(value);
                    int other;
                    if (k == KEY_NONE && stricmp_a(value, "none") != 0)
                        break;
                    if (keys.set(i, k, other) && other)
                        keys.force(i, k);
                }
        }
    }
    fclose(f);
    keys.settle();
    if (!applyTints())
        resetTints();
}

bool App::save()
{
    static char buf[8192];
    char *p = buf;
    char k[KEY_NAME];
    int i;
    if (!options_[0])
        return true;
    p += sprintf(p, "# BASIC-16: options of IDE16\n");
    for (i = 0; i < sizeof kinds / sizeof kinds[0]; ++i)
        if (kinds[i].kind == kind_)
            p += sprintf(p, "display = %s\n", kinds[i].name);
    if (!numbers_)
        p += sprintf(p, "numbers = off\n");
    if (!format_)
        p += sprintf(p, "format = off\n");
    if (!check_)
        p += sprintf(p, "check = off\n");
    if (Editor::step != 4)
        p += sprintf(p, "tab = %d\n", Editor::step);
    for (i = 0; i < TINTS; ++i)
        if (tints[i] != tintDefs[i].first) {
            p += sprintf(p, "color %s = %d", tintDefs[i].name, tints[i] & 15);
            if (tintDefs[i].back)
                p += sprintf(p, " on %d", tints[i] >> 4);
            p += sprintf(p, "\n");
        }
    for (i = 0; i < 4; ++i)
        if (kept_[i].cols)
            p += sprintf(p, "layout %dx%d = %s\n", kept_[i].cols,
                         kept_[i].rows, kept_[i].text);
    for (i = 1; i < C_COUNT; ++i)
        if (keys.key(i) != Keymap::standard(i))
            p += sprintf(p, "key %s = %s\n", command(i).name,
                         keys.key(i) ? keyName(keys.key(i), k) : "none");
    /* the file is only written when it changes */
    static char old[8192];
    FILE *f = fopen(options_, "r");
    size_t n = 0;
    if (f) {
        n = fread(old, 1, sizeof old - 1, f);
        fclose(f);
    }
    old[n] = '\0';
    if (strcmp(old, buf) == 0)
        return true;
    if ((f = fopen(options_, "w")) == 0)
        return false;
    bool ok = fputs(buf, f) >= 0;
    return fclose(f) == 0 && ok;
}

/* ------------------------------------------------------------------ */

void App::displayDialog()
{
    static const DisplayKind choice[] = { DK_VESA, DK_VGA50, DK_VGA25 };
    int i, now = 0;
    if (kind_ == DK_TTY) {
        ask("Display", "BASIC-16 runs in a terminal: it takes its size",
            "&OK");
        return;
    }
    for (i = 0; i < 3; ++i)
        if (choice[i] == kind_)
            now = i;
    Dialog d("Display", 50, 9);
    int r = d.radio(3, 1, "&Graphics, 1024 x 768: 128 x 48 characters|"
                    "&Text, 80 x 50 characters|Text, &80 x 25 characters",
                    now);
    d.button(12, 5, "OK", 1);
    d.button(24, 5, "Cancel", 0);
    d.center(s_.cols(), s_.rows());
    if (exec(d) && d.at(r).value != now) {
        const char *err = setDisplay(choice[d.at(r).value]);
        if (err)
            ask("Display", err, "&OK");
    }
}

/* ------------------------------------------------------------------ */

/* "File      Save                    Shift+F12": less than 80 characters */
static void commandLine(const Keymap &m, int id, char *buf)
{
    char t[40], k[KEY_NAME];
    char *p = t;
    for (const char *s = command(id).title; *s; ++s)
        if (*s != '&')
            *p++ = *s;
    *p = '\0';
    const char *area = command(id).name;
    int n = strchr(area, '.') - area;
    sprintf(buf, "%c%-9.*s%-24s%s", area[0] - 32, n - 1, area + 1, t,
            keyName(m.key(id), k));
}

class CommandItems : public Items {
public:
    CommandItems(const Keymap &m) : m_(m) {}
    virtual int count() { return C_COUNT - 1; }
    virtual void item(int i, char *buf, int)
    {
        commandLine(m_, i + 1, buf);
    }
private:
    const Keymap &m_;
};

/* Waits for one key, whatever it is */
class KeyWindow : public Window {
public:
    KeyWindow() : Window("New Key", 44, 5), pressed(KEY_NONE)
    {
        modal = true;
    }
    virtual void draw(Screen &s, bool)
    {
        s.text(r.x + 3, r.y + 2, A_WINDOW, "Press the new key, or Esc");
    }
    virtual bool key(Key k)
    {
        pressed = k;
        close(k != KEY_ESC);
        return true;
    }
    virtual const char *hint() { return "Esc Cancel"; }
    Key pressed;
};

enum { KD_CHANGE = 1, KD_REMOVE, KD_STANDARD, KD_ALL };

/* It stays while a key is changed */
class KeyDialog : public Dialog {
public:
    KeyDialog(App &a, int rows) : Dialog("Keyboard", 66, rows), a_(a) {}
    virtual void act(int i, bool twice)
    {
        Control &c = at(i);
        if (c.type == CT_BUTTON && !c.value) {
            close(0);
        } else if (c.type == CT_BUTTON || twice) {
            a_.changeKey(twice ? KD_CHANGE : c.value, at(0).list.sel + 1);
            setFocus(0);
        }
    }
    virtual const char *hint()
    {
        return "Enter Change the key   Tab Next field   Esc Close";
    }
private:
    App &a_;
};

void App::keyDialog()
{
    CommandItems items(keys);
    int h = s_.rows() < 40 ? 20 : 30;
    KeyDialog d(*this, h);
    d.list(1, 1, 61, h - 6, &items);
    d.button(1, h - 4, "C&hange...", KD_CHANGE);
    d.button(16, h - 4, "&Remove", KD_REMOVE);
    d.button(27, h - 4, "&Default", KD_STANDARD);
    d.button(39, h - 4, "&All Default", KD_ALL);
    d.button(55, h - 4, "Close", 0);
    d.center(s_.cols(), s_.rows());
    exec(d);
}

/* what: KD_... */
void App::changeKey(int what, int id)
{
    Key k = KEY_NONE;
    int other;
    if (what == KD_ALL) {
        if (ask("Keyboard", "Give all commands their first keys?",
                "&Yes|&No") == 1)
            keys.reset();
        return;
    }
    if (what == KD_STANDARD)
        k = Keymap::standard(id);
    if (what == KD_CHANGE) {
        KeyWindow w;
        w.center(s_.cols(), s_.rows());
        if (!exec(w))
            return;
        k = w.pressed;
    }
    const char *err = keys.set(id, k, other);
    if (err) {
        char text[100], line[100];
        strcpy(text, err);
        if (other) {
            commandLine(keys, other, line);
            line[34] = '\0';
            sprintf(text, "This key belongs to \"%s\"", trim(line + 10));
        }
        ask("Keyboard", text, "&OK");
    }
}

/* ------------------------------------------------------------------ */

void App::helpKeys()
{
    char line[128], k[KEY_NAME];
    TextWindow *w = new TextWindow("Keys", 60, s_.rows() < 40 ? 18 : 30);
    if (!w)
        return;
    for (int m = 0; m < menuCount; ++m) {
        bool any = false;
        for (const signed char *p = menus[m].items; *p >= 0; ++p) {
            if (!*p || !keys.key(*p))
                continue;
            if (!any) {
                if (m)
                    w->add("");
                w->add(menus[m].title + 1);
                any = true;
            }
            const char *t = command(*p).title;
            sprintf(line, "  %-18s", keyName(keys.key(*p), k));
            char *q = line + strlen(line);
            for (; *t; ++t)
                if (*t != '&')
                    *q++ = *t;
            *q = '\0';
            w->add(line);
        }
    }
    w->center(s_.cols(), s_.rows());
    /* not quite over the one before */
    moveWindow(w, w->r.x + 2 * (windows_ % 4), w->r.y + windows_ % 4);
    show(w);
}

void App::about()
{
    Dialog d("About", 62, 10);
    d.label(3, 1, "BASIC-16 Version " B16_VERSION);
    d.label(3, 2, B16_COPYRIGHT);
    d.label(3, 4, "This product uses DOS/32 Advanced DOS Extender");
    d.label(3, 5, "technology.");
    d.button(26, 7, "OK", 1);
    d.center(s_.cols(), s_.rows());
    exec(d);
}

/* ------------------------------------------------------------------ */

/* Panels (with their tabs), files and windows, to go to one */
class SwitchList : public Items {
public:
    SwitchList(App &a) : a_(a), windows_(a.windows_) {}
    int files() const { return a_.docs_ ? a_.docs_ : 1; }
    virtual int count()
    {
        return 2 + files() + a_.tabCount(P_BOTTOM) + windows_;
    }
    virtual void item(int i, char *buf, int)
    {
        char t[40];
        int n = a_.tabCount(P_BOTTOM);
        if (i < 2) {
            strcpy(buf, i ? "Structure" : "Project");
        } else if ((i -= 2) < files()) {
            strcpy(buf, a_.docs_ ? a_.tabName(P_EDIT, i, t) : "Editor");
        } else if ((i -= files()) < n) {
            strcpy(buf, a_.tabName(P_BOTTOM, i, t));
        } else {
            sprintf(buf, "%s (window)", a_.win_[i - n]->title);
        }
    }
private:
    App &a_;
    int windows_;                       /* without the list itself */
};

void App::list()
{
    SwitchList items(*this);
    int n = items.count(), f = items.files(), tabs = tabCount(P_BOTTOM);
    ListWindow w("Go to", &items, 40, n + 2);
    w.center(s_.cols(), s_.rows());
    w.list.sel = !inPanel_ ? n - 1 : panel_ == P_BOTTOM ? 2 + f + tab_
               : panel_ == P_EDIT ? 2 + doc_ : panel_ - 1;
    int i = exec(w) - 1;
    if (i < 0)
        return;
    if (i < 2) {
        showPanel(i + 1, true);
    } else if ((i -= 2) < f) {
        openAt(i);
    } else if ((i -= f) < tabs) {
        tab_ = i;
        showPanel(P_BOTTOM, true);
    } else if (i - tabs < windows_) {
        raise(i - tabs);
    }
}

} // namespace b16
