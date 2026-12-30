/* IDE16: keys, layout of the panels, mouse (src/ide) */
#include "test.h"

#include <string.h>

#include "../../src/ide/commands.h"
#include "../../src/ide/layout.h"
#include "../../src/ide/messages.h"

using namespace b16;

static const char *bios(unsigned ax, unsigned shift)
{
    static char buf[KEY_NAME];
    return keyName(keyFromBios(ax, shift), buf);
}

TEST(ide_bios_keys)
{
    CHECK_STR(bios(0x1E61, 0), "a");
    CHECK_STR(bios(0x1E41, 1), "A");
    CHECK_STR(bios(0x1E01, 4), "Ctrl+A");
    CHECK_STR(bios(0x1E00, 8), "Alt+A");
    CHECK_STR(bios(0x3920, 0), "Space");
    /* the same codes: Ctrl+H, I, M and Backspace, Tab, Enter */
    CHECK_STR(bios(0x0E08, 0), "Backspace");
    CHECK_STR(bios(0x2308, 4), "Ctrl+H");
    CHECK_STR(bios(0x0F09, 0), "Tab");
    CHECK_STR(bios(0x1709, 4), "Ctrl+I");
    CHECK_STR(bios(0x1C0D, 0), "Enter");
    CHECK_STR(bios(0xE00D, 0), "Enter");
    CHECK_STR(bios(0x320D, 4), "Ctrl+M");
    CHECK_STR(bios(0x0E7F, 4), "Ctrl+Backspace");
    CHECK_STR(bios(0x0E00, 8), "Alt+Backspace");
    CHECK_STR(bios(0x0F00, 1), "Shift+Tab");
    CHECK_STR(bios(0x9400, 4), "Ctrl+Tab");
    CHECK_STR(bios(0x3B00, 0), "F1");
    CHECK_STR(bios(0x5D00, 1), "Shift+F10");
    CHECK_STR(bios(0x6500, 4), "Ctrl+F8");
    CHECK_STR(bios(0x6B00, 8), "Alt+F4");
    CHECK_STR(bios(0x8600, 0), "F12");
    CHECK_STR(bios(0x8800, 1), "Shift+F12");
    CHECK_STR(bios(0x48E0, 0), "Up");
    CHECK_STR(bios(0x4800, 1), "Shift+Up");
    CHECK_STR(bios(0x7300, 5), "Ctrl+Shift+Left");
    CHECK_STR(bios(0x92E0, 4), "Ctrl+Ins");
    CHECK_STR(bios(0x5300, 2), "Shift+Del");
    /* a letter of the code page whose number is E0h */
    CHECK_STR(bios(0x00E0, 0), "\xE0");
    CHECK_STR(bios(0xFE00, 0), "");
}

TEST(ide_key_names)
{
    char buf[KEY_NAME];
    CHECK_INT(keyFromName("ctrl+shift+f5"), KEY_CTRL | KEY_SHIFT | (KEY_F1 + 4));
    CHECK_INT(keyFromName("Shift+Ctrl+F5"), KEY_CTRL | KEY_SHIFT | (KEY_F1 + 4));
    CHECK_INT(keyFromName("Ctrl+n"), KEY_CTRL | 'N');
    CHECK_INT(keyFromName("Ctrl++"), KEY_CTRL | '+');
    CHECK_INT(keyFromName("n"), 'n');
    CHECK_INT(keyFromName("F"), 'F');
    CHECK_INT(keyFromName("F12"), KEY_F12);
    CHECK_INT(keyFromName("F13"), KEY_NONE);
    CHECK_INT(keyFromName("F1x"), KEY_NONE);
    CHECK_INT(keyFromName("Ctrl+"), KEY_NONE);
    CHECK_INT(keyFromName(""), KEY_NONE);
    /* every default key is written as it is read, and has one command */
    Keymap m;
    for (int i = 1; i < C_COUNT; ++i) {
        CHECK_STR(keyName(m.key(i), buf), command(i).key);
        if (m.key(i))
            CHECK_INT(m.find(m.key(i)), i);
    }
}

TEST(ide_menus)
{
    /* each command once; no letter twice in a menu */
    int seen[C_COUNT];
    memset(seen, 0, sizeof seen);
    for (int m = 0; m < menuCount; ++m) {
        char letters[32];
        int n = 0;
        for (const signed char *p = menus[m].items; *p >= 0; ++p) {
            if (!*p)
                continue;
            ++seen[*p];
            int k = labelKey(command(*p).title);
            CHECK(k != 0);
            CHECK(memchr(letters, k, n) == 0);
            letters[n++] = (char)k;
        }
    }
    for (int i = 1; i < C_COUNT; ++i)
        CHECK_INT(seen[i], 1);
}

TEST(ide_layout)
{
    Layout l;
    Rect all;
    char buf[LAYOUT_TEXT];
    all.set(0, 1, 128, 46);
    CHECK(l.parse(defaultLayout(48)));
    l.format(buf);
    CHECK_STR(buf, "V-12(H26(V14(1,2),3),4)");
    l.place(all);
    CHECK_INT(l.rect(P_EDIT).x, 26);
    CHECK_INT(l.rect(P_EDIT).w, 102);
    CHECK_INT(l.rect(P_EDIT).h, 34);
    CHECK_INT(l.rect(P_STRUCT).y, 15);
    CHECK_INT(l.rect(P_BOTTOM).y, 35);
    /* a hidden panel gives its place to its neighbour */
    l.show(P_STRUCT, false);
    l.place(all);
    CHECK_INT(l.rect(P_PROJECT).h, 34);
    l.show(P_PROJECT, false);
    l.place(all);
    CHECK_INT(l.rect(P_EDIT).w, 128);
    CHECK_INT(l.border(26, 10), -1);
    l.format(buf);
    CHECK_STR(buf, "V-12(H26(V14(1!,2!),3),4)");
    CHECK(l.parse(buf));
    CHECK(!l.shown(P_PROJECT));
    /* not layouts: nothing changes */
    CHECK(!l.parse(""));
    CHECK(!l.parse("3"));
    CHECK(!l.parse("V5(1,1)"));
    CHECK(!l.parse("V-12(H26(V14(1,2),3),4)x"));
    CHECK(!l.parse("V-12(H26(V14(1,2),3),4"));
    CHECK(!l.parse("V-12(H26(V0(1,2),3),4)"));
    CHECK(!l.parse("V1(V1(V1(V1(V1(V1(V1(V1(V1(1,2),3),4),1),2),3),4),1),2)"));
    CHECK(!l.shown(P_PROJECT));
    /* the editor cannot be hidden */
    CHECK(l.parse("H20(V10(4,1),V9(3!,2))"));
    CHECK(l.shown(P_EDIT));
}

TEST(ide_mouse)
{
    Mouse m;
    Event e;
    CHECK(m.feed(5, 5, 0, 1000, e) && e.type == EV_MOVE);
    CHECK(!m.feed(5, 5, 0, 1010, e));
    CHECK(m.feed(5, 5, 1, 1020, e) && e.type == EV_DOWN && !e.twice);
    CHECK(m.feed(5, 5, 0, 1080, e) && e.type == EV_UP);
    CHECK(m.feed(5, 5, 1, 1200, e) && e.type == EV_DOWN && e.twice);
    CHECK(m.feed(5, 5, 0, 1250, e) && e.type == EV_UP);
    /* a third click begins again; too late; elsewhere */
    CHECK(m.feed(5, 5, 1, 1300, e) && !e.twice);
    CHECK(m.feed(5, 5, 0, 1310, e));
    CHECK(m.feed(5, 5, 1, 1900, e) && !e.twice);
    CHECK(m.feed(5, 5, 0, 1910, e));
    CHECK(m.feed(6, 5, 1, 1950, e) && e.type == EV_DOWN && !e.twice);
    CHECK(m.feed(7, 5, 1, 1960, e) && e.type == EV_MOVE && e.buttons == 1);
}

/* The messages of BC16, LINK16 and MAKE16 */
TEST(ide_messages)
{
    Message m;
    CHECK(parseMessage("SUB/A.BAS(12,5) : error : Type mismatch", m));
    CHECK_STR(m.file, "SUB/A.BAS");
    CHECK_INT(m.line, 12);
    CHECK_INT(m.col, 5);
    CHECK(!m.warning);
    CHECK_STR(m.text, "Type mismatch");
    CHECK(parseMessage("A.BAS(3) : warning : x : y", m));
    CHECK(m.warning);
    CHECK_INT(m.line, 3);
    CHECK_INT(m.col, 0);
    CHECK_STR(m.text, "x : y");
    CHECK(parseMessage("A.OBJ(A.BAS) : error L2029: 'F' : unresolved external",
                       m));
    CHECK_STR(m.file, "A.OBJ");
    CHECK_INT(m.line, 0);
    CHECK(parseMessage("LINK16 : fatal error L1093: A.OBJ : not found", m));
    CHECK_STR(m.file, "");
    CHECK(!parseMessage("A.EXE : made", m));
    CHECK(!parseMessage("A.EXE : errors were made", m));
    CHECK(!parseMessage(" : error : x", m));
    CHECK(!parseMessage("BC16 /NOLOGO A.BAS,A.OBJ;", m));
    CHECK(!parseMessage("", m));
}
