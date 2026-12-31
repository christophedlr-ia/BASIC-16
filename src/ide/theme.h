/*
 * IDE16 - the colors: 16 in the palette, and what each part uses.
 */
#ifndef B16_IDE_THEME_H
#define B16_IDE_THEME_H

#include "screen.h"

namespace b16 {

/* What the user gives a color to (Options, Colors) */
enum Tint {
    TI_TEXT, TI_KEYWORDS, TI_TYPES, TI_STRINGS, TI_NUMS, TI_COMMENTS, TI_LINES,
    TI_FRAMES, TI_ACTIVE, TI_SELECTION, TI_BREAKLINE, TI_BREAKMARK, TI_STOPLINE,
    TI_STOPMARK, TI_MENUS, TI_LETTERS, TI_DIMMED, TI_CHOSEN, TI_FIELDS, TI_BUTTONS,
    TINTS
};
struct TintDef {
    const char *name;                   /* small letters: in the options */
    U8 first;                           /* background * 16 + color */
    bool back;                          /* it has its own background */
};
extern const TintDef tintDefs[TINTS];
extern U8 tints[TINTS];
/* Makes the attributes; false: something could not be seen */
bool applyTints();
void resetTints();

/* What the screen uses: background * 16 + color */
enum Attr {
    I_TEXT, I_WEAK, I_FAINT, I_FRAME, I_FRAME_ON, I_TAB_ON, I_KEYWORD, I_TYPE,
    I_STRING, I_NUMBER, I_COMMENT, I_SELECT, I_SELECT_ON, I_BREAK, I_STOP,
    I_BREAK_LINE, I_STOP_LINE, I_BAR, I_BAR_HOT, I_BAR_OFF, I_BAR_SELECT,
    I_BAR_SELECT_OFF, I_WINDOW, I_WINDOW_HOT, I_INPUT, I_BUTTON, I_BUTTON_ON,
    I_BUTTON_HOT, ATTRS
};
extern U8 attrs[ATTRS];
#define A_TEXT attrs[I_TEXT]
#define A_WEAK attrs[I_WEAK]
#define A_FAINT attrs[I_FAINT]
#define A_FRAME attrs[I_FRAME]
#define A_FRAME_ON attrs[I_FRAME_ON]
#define A_TAB_ON attrs[I_TAB_ON]
#define A_KEYWORD attrs[I_KEYWORD]
#define A_TYPE attrs[I_TYPE]
#define A_STRING attrs[I_STRING]
#define A_NUMBER attrs[I_NUMBER]
#define A_COMMENT attrs[I_COMMENT]
#define A_SELECT attrs[I_SELECT]
#define A_SELECT_ON attrs[I_SELECT_ON]          /* ... on a colored line */
#define A_BREAK attrs[I_BREAK]                  /* in the margin */
#define A_STOP attrs[I_STOP]
#define A_BREAK_LINE attrs[I_BREAK_LINE]
#define A_STOP_LINE attrs[I_STOP_LINE]
#define A_BAR attrs[I_BAR]                      /* menus, status */
#define A_BAR_HOT attrs[I_BAR_HOT]
#define A_BAR_OFF attrs[I_BAR_OFF]
#define A_BAR_SELECT attrs[I_BAR_SELECT]
#define A_BAR_SELECT_OFF attrs[I_BAR_SELECT_OFF]
#define A_WINDOW attrs[I_WINDOW]
#define A_WINDOW_HOT attrs[I_WINDOW_HOT]
#define A_INPUT attrs[I_INPUT]
#define A_BUTTON attrs[I_BUTTON]
#define A_BUTTON_ON attrs[I_BUTTON_ON]
#define A_BUTTON_HOT attrs[I_BUTTON_HOT]

extern const U8 thePalette[16][3];

} // namespace b16

#endif
