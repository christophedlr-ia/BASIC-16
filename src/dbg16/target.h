/*
 * DBG16 - the program being debugged, as DOS and the processor see it:
 * loading, registers, memory, going to it and back (trap.asm). DOS only.
 */
#ifndef B16_TARGET_H
#define B16_TARGET_H

#include "srcmap.h"

struct TRegs {
    unsigned short ax, bx, cx, dx, si, di, bp, sp, ds, es, ss, cs, ip, fl;
};

enum TEvent { EV_INT3 = 1, EV_INT1, EV_EXIT, EV_RETRY };

extern "C" {
extern TRegs __cdecl t_regs;
extern volatile unsigned __cdecl t_running, __cdecl t_brk, __cdecl t_armed,
                                 __cdecl t_detached;
/* called by INT 1Bh while the program runs: no DOS calls there */
void __cdecl t_arm(void);
}

namespace b16 {

class Target {
public:
    Target();
    /* Installs INT 1, 3 and 1Bh; end() puts them back */
    void begin();
    void end();

    /* Loads the program (args: its command line). 0 or DOS's error */
    int load(const char *path, const char *args);
    bool loaded() const { return psp_ != 0; }
    U16 base() const { return (U16)(psp_ + 0x10); }

    /* The program becomes DOS's current one, with its interrupts, and the
       opposite: between the two, no DOS call may be made by the debugger */
    void enter();
    void leave();
    /* Between them: runs up to the next event; step: one instruction */
    int go(bool step);
    /* After EV_EXIT (instead of leave()): its exit code; *kind: 0, or 1
       Ctrl+C, 2 device error, 3 it stays resident */
    int ended(int *kind);
    /* The next go() ends it without its own exit code */
    void abandon();

    static U8 byteAt(U16 seg, U16 off);
    static U16 wordAt(U16 seg, U16 off);
    static void poke(U16 seg, U16 off, U8 b);

private:
    void restoreVectors();

    U16 psp_;                           /* 0: not loaded */
    unsigned long vecs_[256];           /* before it was loaded */
    unsigned long mine_[3], its_[3];    /* INT 9, 23h, 24h */
    unsigned long old1_, old3_, old1b_;
};

} // namespace b16

#endif
