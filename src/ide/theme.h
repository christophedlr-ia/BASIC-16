/*
 * IDE16 - the colors: 16 in the palette, and what each part uses.
 */
#ifndef B16_IDE_THEME_H
#define B16_IDE_THEME_H

#include "screen.h"

namespace b16 {

/* Background * 16 + color */
enum Attr {
    A_TEXT = 0x1F, A_WEAK = 0x17, A_FAINT = 0x18,
    A_FRAME = 0x17, A_FRAME_ON = 0x1F,
    A_TAB_ON = 0x70,
    A_KEYWORD = 0x1E, A_TYPE = 0x1B, A_STRING = 0x1A, A_NUMBER = 0x1D,
    A_COMMENT = 0x17,
    A_SELECT = 0x3F, A_SELECT_ON = 0x70,        /* ... on a colored line */
    A_BREAK = 0x1C, A_STOP = 0x1E,              /* in the margin */
    A_BREAK_LINE = 0x4F, A_STOP_LINE = 0x3F,
    A_BAR = 0x70, A_BAR_HOT = 0x74, A_BAR_OFF = 0x78,   /* menus, status */
    A_BAR_SELECT = 0x3F, A_BAR_SELECT_OFF = 0x38,
    A_WINDOW = 0x70, A_WINDOW_HOT = 0x74,
    A_INPUT = 0x1F,
    A_BUTTON = 0x1F, A_BUTTON_ON = 0x3F, A_BUTTON_HOT = 0x1E
};

extern const U8 thePalette[16][3];

} // namespace b16

#endif
