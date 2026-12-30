/*
 * DBG16 - the program being debugged, as DOS and the processor see it:
 * loading, registers, memory, going to it and back (trap.asm). DOS only:
 * a 32-bit program that calls real mode through its extender (DPMI).
 */
#ifndef B16_TARGET_H
#define B16_TARGET_H

#include "screens.h"
#include "srcmap.h"

struct TRegs {
    unsigned short ax, bx, cx, dx, si, di, bp, sp, ds, es, ss, cs, ip, fl;
};

enum TEvent { EV_INT3 = 1, EV_INT1, EV_EXIT, EV_RETRY, EV_BREAK,
              EV_SCREEN /* (go() deals with it) */ };

/* The start of trap.asm, in DOS memory */
#pragma pack(push, 1)
struct TLow {
    unsigned short go, load, int1, int3, int1b, int23, int24, end, int10;
    TRegs regs;
    unsigned short running, brk, armed, detached;
    unsigned long old1b;
    unsigned short psp, event, path, block, lazy;
    unsigned long old10;
};
#pragma pack(pop)
extern volatile TLow *t_low;
#define t_regs     (*(TRegs *)&t_low->regs)
#define t_brk      (t_low->brk)
#define t_armed    (t_low->armed)
#define t_detached (t_low->detached)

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

    /* An address of the program, for the debugger */
    static U8 *ptr(U16 seg, U16 off)
        { return (U8 *)(((unsigned long)seg << 4) + off); }
    /* A place in DOS memory, that has an address of the program's kind: n
       bytes (0: there are no more); a word, for a short time */
    static U8 *lowRoom(unsigned n);
    static U8 *lowWord(U16 w);
    static U16 lowSeg();
    static U16 lowOff(const U8 *p);

    /* An interrupt of the BIOS; its AX */
    static U16 bios(int n, U16 ax, U16 bx, U16 cx, U16 dx);

    Screens screens;

    static U8 byteAt(U16 seg, U16 off);
    static U16 wordAt(U16 seg, U16 off);
    static void poke(U16 seg, U16 off, U8 b);

private:
    void restoreVectors();

    U16 psp_;                           /* 0: not loaded */
    unsigned long vecs_[256];           /* before it was loaded */
    enum { SWAPPED = 4 };
    unsigned long mine_[SWAPPED], its_[SWAPPED];    /* INT 9, 21h, 23h, 24h */
    unsigned long old1_, old3_, old1b_, old21_[4];
    unsigned long dos_;                 /* INT 21h without the extender */
};

} // namespace b16

#endif
