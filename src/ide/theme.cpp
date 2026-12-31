/*
 * IDE16 - the colors (see theme.h).
 */
#include "theme.h"

namespace b16 {

const TintDef tintDefs[TINTS] = {
    { "text", 0x1F, true }, { "keywords", 14, false },
    { "types", 11, false }, { "strings", 10, false },
    { "numbers", 13, false }, { "comments", 7, false },
    { "line numbers", 8, false }, { "frames", 7, false },
    { "active frame", 15, false }, { "selection", 0x3F, true },
    { "breakpoint line", 0x4F, true }, { "breakpoint mark", 12, false },
    { "current statement", 0x3F, true }, { "statement mark", 14, false },
    { "menus and windows", 0x70, true }, { "letters of menus", 4, false },
    { "dimmed words", 8, false }, { "chosen item", 0x3F, true },
    { "fields and buttons", 0x1F, true }, { "letters of buttons", 14, false }
};

/* The color of one tint on the background of another */
static const U8 made[ATTRS][2] = {
    { TI_TEXT, TI_TEXT }, { TI_FRAMES, TI_TEXT }, { TI_LINES, TI_TEXT },
    { TI_FRAMES, TI_TEXT }, { TI_ACTIVE, TI_TEXT }, { TI_MENUS, TI_MENUS },
    { TI_KEYWORDS, TI_TEXT }, { TI_TYPES, TI_TEXT }, { TI_STRINGS, TI_TEXT },
    { TI_NUMS, TI_TEXT }, { TI_COMMENTS, TI_TEXT },
    { TI_SELECTION, TI_SELECTION }, { TI_MENUS, TI_MENUS },
    { TI_BREAKMARK, TI_TEXT }, { TI_STOPMARK, TI_TEXT },
    { TI_BREAKLINE, TI_BREAKLINE }, { TI_STOPLINE, TI_STOPLINE },
    { TI_MENUS, TI_MENUS }, { TI_LETTERS, TI_MENUS },
    { TI_DIMMED, TI_MENUS }, { TI_CHOSEN, TI_CHOSEN },
    { TI_DIMMED, TI_CHOSEN }, { TI_MENUS, TI_MENUS },
    { TI_LETTERS, TI_MENUS }, { TI_FIELDS, TI_FIELDS },
    { TI_FIELDS, TI_FIELDS }, { TI_CHOSEN, TI_CHOSEN },
    { TI_BUTTONS, TI_FIELDS }
};

U8 tints[TINTS], attrs[ATTRS];

bool applyTints()
{
    bool seen = true;
    for (int i = 0; i < ATTRS; ++i) {
        int c = tints[made[i][0]] & 15, b = tints[made[i][1]] >> 4;
        attrs[i] = (U8)(b << 4 | c);
        seen = seen && c != b;
    }
    return seen;
}

void resetTints()
{
    for (int i = 0; i < TINTS; ++i)
        tints[i] = tintDefs[i].first;
    applyTints();
}

} // namespace b16
