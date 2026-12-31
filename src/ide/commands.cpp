/*
 * IDE16 - commands (see commands.h and cmdlist.h).
 */
#include "commands.h"
#include "screen.h"

namespace b16 {

static const Command table[C_COUNT] = {
    { "", "", "", "", false },
#define CMD(id, name, title, key, help) { name, title, key, help, true },
#define CMD0(id, name, title, key, help) { name, title, key, help, false },
#include "cmdlist.h"
#undef CMD
#undef CMD0
};

const Command &command(int id)
{
    return table[id];
}

typedef signed char S8;

static const S8 mFile[] = { C_NEW, C_OPEN, C_CLOSE, 0, C_SAVE, C_SAVEAS,
                            C_SAVEALL, 0, C_EXIT, -1 };
static const S8 mEdit[] = { C_UNDO, C_REDO, 0, C_CUT, C_COPY, C_PASTE,
                            C_CLEAR, C_SELALL, 0, C_NEWSUB, C_NEWFN,
                            C_FORMAT, -1 };
static const S8 mView[] = { C_SUBS, C_OUTPUT, 0, C_PROJECT, C_STRUCT,
                            C_BOTTOM, 0, C_NUMBERS, C_RESET, -1 };
static const S8 mSearch[] = { C_FIND, C_FINDSEL, C_AGAIN, C_CHANGE, 0, C_GOTO,
                              -1 };
static const S8 mProject[] = { C_PRJNEW, C_PRJADD, C_PRJDEL, C_PRJMAIN, 0,
                               C_PRJCLOSE, -1 };
static const S8 mBuild[] = { C_COMPILE, C_MAKE, C_REBUILD, 0, C_NEXTERR,
                             C_PREVERR, -1 };
static const S8 mDebug[] = { C_START, C_CONT, C_STEP, C_NEXT, C_STEPOUT,
                             C_TOCURSOR, C_ENDPROG, 0, C_BREAK, C_CONDITION,
                             C_CLEARBP, C_CATCH, 0, C_WATCH, C_EVAL,
                             C_SETVALUE, C_WHERE, -1 };
static const S8 mOptions[] = { C_DISPLAY, C_KEYS, C_COLORS, C_EDITOR,
                               C_COMPILER, -1 };
static const S8 mWindow[] = { C_NEXTWIN, C_PREVWIN, C_NEXTTAB, 0, C_MOVE,
                              C_SIZE, C_ZOOM, C_CLOSEWIN, 0, C_LIST, -1 };
static const S8 mHelp[] = { C_CONTENTS, C_INDEX, C_TOPIC, C_HELPKEYS, 0, C_ABOUT, -1 };

const MenuDef menus[] = {
    { "&File", mFile }, { "&Edit", mEdit }, { "&View", mView },
    { "&Search", mSearch }, { "&Project", mProject }, { "&Build", mBuild },
    { "&Debug", mDebug }, { "&Options", mOptions }, { "&Window", mWindow },
    { "&Help", mHelp }
};
const int menuCount = sizeof menus / sizeof menus[0];

void Keymap::reset()
{
    keys_[0] = KEY_NONE;
    for (int i = 1; i < C_COUNT; ++i)
        keys_[i] = standard(i);
}

int Keymap::find(Key k) const
{
    if (k != KEY_NONE)
        for (int i = 1; i < C_COUNT; ++i)
            if (keys_[i] == k)
                return i;
    return C_NONE;
}

void Keymap::settle()
{
    for (int i = 1; i < C_COUNT; ++i)
        for (int k = i + 1; k < C_COUNT; ++k)
            if (keys_[i] && keys_[i] == keys_[k])
                keys_[keys_[i] == standard(i) ? i : k] = KEY_NONE;
}

const char *Keymap::set(int id, Key k, int &other)
{
    unsigned code = k & KEY_CODE, bits = k & (KEY_CTRL | KEY_ALT);
    other = C_NONE;
    if (k != KEY_NONE) {
        if (!bits && k != standard(id) &&
            (code < KEY_F1 || (code > KEY_F12 && !(k & KEY_SHIFT)) ||
             code == KEY_MENU))
            return "This key is needed to type and to move";
        if (bits == KEY_ALT && !(k & KEY_SHIFT))
            for (int i = 0; i < menuCount; ++i)
                if (labelKey(menus[i].title) == (int)code)
                    return "This key opens a menu";
        other = find(k);
        if (other == id)
            other = C_NONE;
        if (other)
            return "This key belongs to another command";
    }
    keys_[id] = k;
    return 0;
}

} // namespace b16
