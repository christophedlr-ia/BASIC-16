/*
 * IDE16 - commands, menus, and the keys of the commands.
 */
#ifndef B16_IDE_COMMANDS_H
#define B16_IDE_COMMANDS_H

#include "keys.h"

namespace b16 {

enum CmdId {
    C_NONE,
#define CMD(id, name, title, key, help) id,
#define CMD0(id, name, title, key, help) id,
#include "cmdlist.h"
#undef CMD
#undef CMD0
    C_COUNT
};

struct Command {
    const char *name, *title, *key, *help;
    bool ready;
};

const Command &command(int id);

/* menus[i].items: commands, 0: a line, ended by -1 */
struct MenuDef {
    const char *title;
    const signed char *items;
};
extern const MenuDef menus[];
extern const int menuCount;             /* the last one is on the right */

class Keymap {
public:
    Keymap() { reset(); }
    void reset();
    Key key(int id) const { return keys_[id]; }
    int find(Key k) const;              /* C_NONE */
    /* 0, or why it cannot be. other: the command that has this key */
    const char *set(int id, Key k, int &other);
    /* From the options file: whatever other commands have; then settle():
       of two commands with the same key, the one that was changed keeps it */
    void force(int id, Key k) { keys_[id] = k; }
    void settle();
    static Key standard(int id) { return keyFromName(command(id).key); }
private:
    Key keys_[C_COUNT];
};

} // namespace b16

#endif
