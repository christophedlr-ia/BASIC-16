/*
 * IDE16 - the menus, while one is open.
 */
#include "app.h"

namespace b16 {

/* To the next item that is not a line */
void App::menuMove(int by)
{
    int n = itemCount(menu_);
    do
        item_ = (item_ + by + n) % n;
    while (!menus[menu_].items[item_]);
}

int App::menu(int open, bool mouse)
{
    Event e;
    int chosen = C_NONE, i;
    bool pressed = mouse;               /* the button is still down */
    bool same = mouse;                  /* ... on the title that opened it */
    menu_ = open;
    item_ = mouse ? -1 : 0;
    while (menu_ >= 0 && next(e)) {
        Rect r = menuRect(menu_);
        int done = 0;
        if (e.type == EV_KEY) {
            Key k = e.key;
            pressed = false;
            switch (k) {
            case KEY_ESC: case KEY_MENU: menu_ = -1; continue;
            case KEY_LEFT: case KEY_RIGHT:
                menu_ = (menu_ + (k == KEY_LEFT ? menuCount - 1 : 1)) %
                        menuCount;
                item_ = 0;
                continue;
            case KEY_DOWN:
                menuMove(1);
                continue;
            case KEY_UP:
                if (item_ < 0)
                    item_ = 0;
                menuMove(-1);
                continue;
            case KEY_HOME: item_ = 0; continue;
            case KEY_END: item_ = itemCount(menu_) - 1; continue;
            case KEY_ENTER:
                done = item_ >= 0;
                break;
            default:
                if ((k & ~KEY_CODE) == KEY_ALT) {
                    for (i = 0; i < menuCount; ++i)
                        if (labelKey(menus[i].title) == (k & KEY_CODE)) {
                            menu_ = i;
                            item_ = 0;
                        }
                    continue;
                }
                for (i = 0; i < itemCount(menu_); ++i) {
                    int c = menus[menu_].items[i];
                    if (c && labelKey(command(c).title) == keyUpper(k)) {
                        item_ = i;
                        done = 1;
                        break;
                    }
                }
                if (!done && (i = keys.find(k)) != C_NONE && enabled(i)) {
                    menu_ = -1;         /* the key of a command */
                    return i;
                }
            }
        } else if (e.type == EV_DOWN || e.type == EV_MOVE ||
                   e.type == EV_UP) {
            int m = e.y == 0 ? menuAt(e.x) : -1;
            bool in = r.has(e.x, e.y);
            if (e.type == EV_DOWN) {
                pressed = true;
                same = m == menu_;
                if (m < 0 && !in) {
                    menu_ = -1;
                    continue;
                }
                if (same)
                    continue;           /* closed when it is released */
            }
            if (e.type == EV_UP) {
                pressed = false;
                if (m == menu_ && same && !mouse)
                    menu_ = -1;
                mouse = same = false;
                if (m < 0 && !in && menu_ >= 0)
                    menu_ = -1;
            }
            if (menu_ < 0)
                continue;
            if (m >= 0 && m != menu_ && (pressed || e.type == EV_DOWN)) {
                menu_ = m;
                item_ = -1;
                same = false;
                mouse = true;
                continue;
            }
            if (!in || e.y == r.y || e.y == r.bottom() - 1)
                continue;
            i = e.y - r.y - 1;
            item_ = menus[menu_].items[i] ? i : -1;
            done = e.type == EV_UP && item_ >= 0;
        }
        if (done) {
            int c = menus[menu_].items[item_];
            if (!enabled(c))
                continue;
            chosen = c;
            menu_ = -1;
        }
    }
    menu_ = -1;
    return chosen;
}

} // namespace b16
