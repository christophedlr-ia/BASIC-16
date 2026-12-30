/*
 * IDE16 - keys (see keys.h).
 */
#include "keys.h"
#include "../common/platform.h"

#include <stdio.h>
#include <string.h>

namespace b16 {

typedef unsigned char U8;

static const struct {
    const char *name;
    Key key;
} names[] = {
    { "Backspace", KEY_BACK }, { "Tab", KEY_TAB }, { "Enter", KEY_ENTER },
    { "Esc", KEY_ESC }, { "Space", ' ' }, { "Up", KEY_UP },
    { "Down", KEY_DOWN }, { "Left", KEY_LEFT }, { "Right", KEY_RIGHT },
    { "Home", KEY_HOME }, { "End", KEY_END }, { "PgUp", KEY_PGUP },
    { "PgDn", KEY_PGDN }, { "Ins", KEY_INS }, { "Del", KEY_DEL },
    { "Alt", KEY_MENU }
};

enum { NAMES = sizeof names / sizeof names[0] };

Key keyUpper(Key k)
{
    return k >= 'a' && k <= 'z' ? (Key)(k - 32) : k;
}

const char *keyName(Key k, char *buf)
{
    unsigned code = k & KEY_CODE;
    int i;
    buf[0] = '\0';
    if (!code)
        return buf;
    if (k & KEY_CTRL)
        strcat(buf, "Ctrl+");
    if (k & KEY_ALT)
        strcat(buf, "Alt+");
    if (k & KEY_SHIFT)
        strcat(buf, "Shift+");
    char *p = buf + strlen(buf);
    for (i = 0; i < NAMES; ++i)
        if (names[i].key == code)
            return strcat(buf, names[i].name);
    if (code >= KEY_F1 && code <= KEY_F12)
        sprintf(p, "F%u", code - KEY_F1 + 1);
    else
        sprintf(p, "%c", (int)code);
    return buf;
}

Key keyFromName(const char *s)
{
    static const struct {
        const char *name;
        Key bit;
    } mods[] = {
        { "Ctrl+", KEY_CTRL }, { "Alt+", KEY_ALT }, { "Shift+", KEY_SHIFT }
    };
    Key bits = 0;
    int i;
    for (i = 0; i < 3; ++i) {
        const char *m = mods[i].name;
        size_t n = strlen(m), k = 0;
        while (k < n && s[k] && ((s[k] ^ m[k]) & 0xDF) == 0)
            ++k;
        if (k == n && s[n]) {
            bits |= mods[i].bit;
            s += n;
            i = -1;                     /* in any order */
        }
    }
    if (!s[0])
        return KEY_NONE;
    if (!s[1]) {
        Key c = (U8)s[0];
        return (Key)(bits | (bits & (KEY_CTRL | KEY_ALT) ? keyUpper(c) : c));
    }
    for (i = 0; i < NAMES; ++i)
        if (stricmp_a(names[i].name, s) == 0)
            return (Key)(bits | names[i].key);
    if ((s[0] == 'F' || s[0] == 'f') && s[1] >= '1' && s[1] <= '9') {
        int n = s[1] - '0';
        if (s[2] >= '0' && s[2] <= '9' && !s[3])
            n = n * 10 + s[2] - '0';
        else if (s[2])
            return KEY_NONE;
        if (n <= 12)
            return (Key)(bits | (KEY_F1 + n - 1));
    }
    return KEY_NONE;
}

Key keyFromBios(unsigned ax, unsigned shift)
{
    /* the cursor pad: alone, with Ctrl, with Alt */
    static const struct {
        U8 plain, ctrl, alt;
        Key key;
    } pad[] = {
        { 0x47, 0x77, 0x97, KEY_HOME }, { 0x48, 0x8D, 0x98, KEY_UP },
        { 0x49, 0x84, 0x99, KEY_PGUP }, { 0x4B, 0x73, 0x9B, KEY_LEFT },
        { 0x4D, 0x74, 0x9D, KEY_RIGHT }, { 0x4F, 0x75, 0x9F, KEY_END },
        { 0x50, 0x91, 0xA0, KEY_DOWN }, { 0x51, 0x76, 0xA1, KEY_PGDN },
        { 0x52, 0x92, 0xA2, KEY_INS }, { 0x53, 0x93, 0xA3, KEY_DEL }
    };
    static const char row1[] = "QWERTYUIOP", row2[] = "ASDFGHJKL",
                      row3[] = "ZXCVBNM", digits[] = "1234567890-=";
    unsigned c = ax & 0xFF, s = (ax >> 8) & 0xFF;
    Key sh = shift & 3 ? KEY_SHIFT : 0;
    int i;

    if (c == 0 || (c == 0xE0 && s)) {
        for (i = 0; i < sizeof pad / sizeof pad[0]; ++i) {
            if (s == pad[i].plain)
                return (Key)(pad[i].key | sh);
            if (s == pad[i].ctrl)
                return (Key)(pad[i].key | KEY_CTRL | sh);
            if (s == pad[i].alt)
                return (Key)(pad[i].key | KEY_ALT | sh);
        }
        if (s >= 0x3B && s <= 0x44)
            return (Key)(KEY_F1 + s - 0x3B);
        if (s >= 0x54 && s <= 0x71) {
            static const Key bits[3] = { KEY_SHIFT, KEY_CTRL, KEY_ALT };
            unsigned n = s - 0x54;
            return (Key)((KEY_F1 + n % 10) | bits[n / 10] |
                         (n >= 10 ? sh : 0));
        }
        if (s >= 0x85 && s <= 0x8C) {
            static const Key bits[4] = { 0, KEY_SHIFT, KEY_CTRL, KEY_ALT };
            unsigned n = s - 0x85;
            return (Key)((KEY_F1 + 10 + n % 2) | bits[n / 2] |
                         (n >= 4 ? sh : 0));
        }
        if (s >= 0x10 && s <= 0x19)
            return (Key)(row1[s - 0x10] | KEY_ALT | sh);
        if (s >= 0x1E && s <= 0x26)
            return (Key)(row2[s - 0x1E] | KEY_ALT | sh);
        if (s >= 0x2C && s <= 0x32)
            return (Key)(row3[s - 0x2C] | KEY_ALT | sh);
        if (s >= 0x78 && s <= 0x83)
            return (Key)(digits[s - 0x78] | KEY_ALT | sh);
        switch (s) {
        case 0x01: return KEY_ESC | KEY_ALT;
        case 0x0E: return KEY_BACK | KEY_ALT;
        case 0x0F: return KEY_TAB | KEY_SHIFT;
        case 0x1C: case 0xA6: return KEY_ENTER | KEY_ALT;
        case 0x94: return (Key)(KEY_TAB | KEY_CTRL | sh);
        case 0xA5: return KEY_TAB | KEY_ALT;
        }
        return KEY_NONE;
    }
    if (c == 0x7F && s == 0x0E)
        return (Key)(KEY_BACK | KEY_CTRL | sh);
    if (c == 0x0A)
        return (Key)(KEY_ENTER | KEY_CTRL | sh);
    if (c < 32) {
        bool ctrl = (shift & 4) != 0;
        if (c == KEY_ESC)
            return KEY_ESC;
        if ((c == KEY_BACK && s == 0x0E) || (c == KEY_TAB && s == 0x0F) ||
            (c == KEY_ENTER && (s == 0x1C || s == 0xE0)) || !ctrl)
            return (Key)(c | sh);
        return (Key)((c + 64) | KEY_CTRL | sh);
    }
    return (Key)c;
}

} // namespace b16
