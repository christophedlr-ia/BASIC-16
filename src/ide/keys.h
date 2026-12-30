/*
 * IDE16 - keys: one number for a key with Shift, Ctrl, Alt; names such as
 * "Ctrl+Shift+F5" for the menus and the options.
 */
#ifndef B16_IDE_KEYS_H
#define B16_IDE_KEYS_H

namespace b16 {

typedef unsigned short Key;

enum {
    KEY_NONE = 0,
    KEY_BACK = 8, KEY_TAB = 9, KEY_ENTER = 13, KEY_ESC = 27,
    /* 32 to 255: the character itself; with Ctrl or Alt: a capital */
    KEY_F1 = 0x101,                     /* ... KEY_F1 + 11: F12 */
    KEY_F12 = 0x10C,
    KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_HOME, KEY_END, KEY_PGUP,
    KEY_PGDN, KEY_INS, KEY_DEL,
    KEY_MENU,                           /* Alt pressed and released alone */
    KEY_CODE = 0x1FF,
    KEY_SHIFT = 0x1000, KEY_CTRL = 0x2000, KEY_ALT = 0x4000
};

enum { KEY_NAME = 24 };

/* From AX of INT 16h (function 10h) and the BIOS's shift state */
Key keyFromBios(unsigned ax, unsigned shift);

const char *keyName(Key k, char *buf);
/* KEY_NONE: not a key */
Key keyFromName(const char *name);

/* It writes a character in a text */
inline bool keyIsChar(Key k)
{
    return k >= 32 && k < 256;
}
Key keyUpper(Key k);

} // namespace b16

#endif
