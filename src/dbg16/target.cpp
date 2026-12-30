/*
 * DBG16 - the program being debugged (see target.h).
 */
#include "target.h"

#include <dos.h>
#include <i86.h>
#include <string.h>

static const unsigned char image[] = {
#include "trap.inc"
};

volatile TLow *t_low;

namespace b16 {

enum { FL_TRAP = 0x100, FL_INT = 0x200, LOW_SIZE = 2048 };

static const U8 swapped[] = { 0x09, 0x21, 0x23, 0x24 };

/* The registers of DPMI's calls of real mode */
#pragma pack(push, 1)
struct Real {
    unsigned long edi, esi, ebp, zero, ebx, edx, ecx, eax;
    U16 fl, es, ds, fs, gs, ip, cs, sp, ss;
};
#pragma pack(pop)

static U16 lowSeg_, lowUsed_;
static U8 *lowBase_;
static U8 *words_;                      /* lowWord()'s, used in turn */
enum { WORDS = 8 };

/* function: 300h, an interrupt; 301h, a routine that returns by RETF */
static void dpmi(int function, int n, Real &x)
{
    union REGS r;
    memset(&r, 0, sizeof r);
    r.w.ax = (U16)function;
    r.w.bx = (U16)n;
    r.x.edi = (unsigned)&x;
    struct SREGS s;
    segread(&s);
    s.es = s.ds;
    int386x(0x31, &r, &r, &s);
}

static void clear(Real &x)
{
    memset(&x, 0, sizeof x);            /* (SS:SP = 0: DPMI gives a stack) */
}

/* DOS, as real mode sees it */
static U16 dos(U16 ax, U16 bx, U16 *bxOut = 0)
{
    Real x;
    clear(x);
    x.eax = ax;
    x.ebx = bx;
    dpmi(0x300, 0x21, x);
    if (bxOut)
        *bxOut = (U16)x.ebx;
    return (U16)x.eax;
}

U16 Target::bios(int n, U16 ax, U16 bx, U16 cx, U16 dx)
{
    Real x;
    clear(x);
    x.eax = ax;
    x.ebx = bx;
    x.ecx = cx;
    x.edx = dx;
    dpmi(0x300, n, x);
    return (U16)x.eax;
}

static void callLow(U16 off)
{
    Real x;
    clear(x);
    x.cs = lowSeg_;
    x.ip = off;
    dpmi(0x301, 0, x);
}

static unsigned long getVec(unsigned n)
{
    return *(volatile unsigned long *)(n * 4);
}

static void setVec(unsigned n, unsigned long v)
{
    _disable();
    *(volatile unsigned long *)(n * 4) = v;
    _enable();
}

static unsigned long lowVec(U16 off)
{
    return (unsigned long)lowSeg_ << 16 | off;
}

static void setPsp(U16 psp)
{
    dos(0x5000, psp);
}

static U16 getPsp()
{
    U16 psp;
    dos(0x6200, 0, &psp);
    return psp;
}

U8 *Target::lowRoom(unsigned n)
{
    if (!lowBase_ || lowUsed_ + n > LOW_SIZE)
        return 0;
    U8 *p = lowBase_ + lowUsed_;
    lowUsed_ = (U16)(lowUsed_ + n);
    return p;
}

U8 *Target::lowWord(U16 w)
{
    static int next;
    U8 *p = words_ + 2 * next;
    next = (next + 1) % WORDS;
    *(U16 *)p = w;
    return p;
}

U16 Target::lowSeg() { return lowSeg_; }
U16 Target::lowOff(const U8 *p) { return (U16)(p - lowBase_); }

U8 Target::byteAt(U16 seg, U16 off)
{
    return *(volatile U8 *)ptr(seg, off);
}

U16 Target::wordAt(U16 seg, U16 off)
{
    return (U16)(byteAt(seg, off) | byteAt(seg, (U16)(off + 1)) << 8);
}

void Target::poke(U16 seg, U16 off, U8 b)
{
    *(volatile U8 *)ptr(seg, off) = b;
}

Target::Target() : psp_(0)
{
    union REGS r;
    memset(&r, 0, sizeof r);
    r.w.ax = 0x100;                     /* a block of DOS memory */
    r.w.bx = LOW_SIZE / 16;
    int386(0x31, &r, &r);
    if (r.x.cflag)
        return;
    lowSeg_ = r.w.ax;
    lowBase_ = ptr(lowSeg_, 0);
    memset(lowBase_, 0, LOW_SIZE);
    memcpy(lowBase_, image, sizeof image);
    lowUsed_ = (sizeof image + 15) & ~15;
    t_low = (volatile TLow *)lowBase_;
    words_ = lowRoom(2 * WORDS);
}

/* DOS/32A looks at INT 21h in real mode: a program that ends there (4Ch) is
   taken for its own, and it ends itself, with our memory. The program must
   not see this handler, but the one it jumps to: JMP FAR CS:[n]. */
static unsigned long realDos()
{
    unsigned long v = getVec(0x21);
    U16 seg = (U16)(v >> 16), psp = getPsp();
    const U8 *p = Target::ptr(seg, (U16)v);
    /* in the memory of the extender, that is ours? (its size: before it) */
    if (seg < psp || seg - psp >= Target::wordAt((U16)(psp - 1), 3))
        return v;                       /* a DPMI host: no such handler */
    for (int i = 0; i < 64; ++i)
        if (p[i] == 0x2E && p[i + 1] == 0xFF && p[i + 2] == 0x2E)
            return *(unsigned long *)Target::ptr(seg, *(U16 *)(p + i + 3));
    return v;
}

void Target::begin()
{
    dos_ = realDos();
    t_low->psp = getPsp();
    old1_ = getVec(1);
    old3_ = getVec(3);
    old1b_ = getVec(0x1B);
    for (int i = 0; i < 4; ++i)
        old21_[i] = getVec(0x21 + i);
    t_low->old1b = old1b_;
    setVec(1, lowVec(t_low->int1));
    setVec(3, lowVec(t_low->int3));
    setVec(0x1B, lowVec(t_low->int1b));
    t_low->old10 = getVec(0x10);
    setVec(0x10, lowVec(t_low->int10));
    setVec(0x23, lowVec(t_low->int23));
    setVec(0x24, lowVec(t_low->int24));
}

void Target::end()
{
    setVec(1, old1_);
    setVec(3, old3_);
    setVec(0x1B, old1b_);
    screens.end();
    setVec(0x10, t_low->old10);
    /* DOS changes 22h for each program, and the extender takes its own
       handlers away when a program ends: it would warn of the difference */
    for (int i = 0; i < 4; ++i)
        setVec(0x21 + i, old21_[i]);
}

/* The parameters of DOS's function 4B01h */
struct Block {
    U16 env;
    U16 tail, tailSeg, fcb1, fcb1Seg, fcb2, fcb2Seg;
    U16 sp, ss, ip, cs;
};

int Target::load(const char *path, const char *args)
{
    enum { PATH = 130, TAIL = 130, FCBS = 74 };
    static U8 *room;
    if (!room)
        room = lowRoom(PATH + TAIL + FCBS + sizeof(Block));
    if (!room || strlen(path) >= PATH)
        return room ? 3 : 8;
    U8 *tail = room + PATH, *fcb = tail + TAIL;
    Block &block = *(Block *)(fcb + FCBS);

    size_t n = strlen(args);
    if (n > 125)
        n = 125;
    strcpy((char *)room, path);
    memset(fcb, 0, FCBS);
    memset(&block, 0, sizeof block);
    /* a copy of our environment, for which the extender has put a selector
       in our PSP: DPMI tells its address */
    union REGS r;
    memset(&r, 0, sizeof r);
    r.w.ax = 6;
    r.w.bx = wordAt(t_low->psp, 0x2C);
    int386(0x31, &r, &r);
    block.env = (U16)(((unsigned long)r.w.cx << 16 | r.w.dx) >> 4);
    tail[0] = (U8)(n ? n + 1 : 0);
    tail[1] = ' ';
    memcpy(tail + 2, args, n);
    tail[1 + tail[0]] = '\r';
    block.tail = lowOff(tail);
    block.fcb1 = lowOff(fcb);
    block.fcb2 = (U16)(block.fcb1 + 37);
    block.tailSeg = block.fcb1Seg = block.fcb2Seg = lowSeg_;

    _disable();
    memcpy(vecs_, ptr(0, 0), sizeof vecs_);
    _enable();
    t_low->path = lowOff(room);
    t_low->block = lowOff((U8 *)&block);
    callLow(t_low->load);
    if (t_low->event)
        return t_low->event;
    psp_ = getPsp();                    /* the program is the current one */
    /* where it goes to at its end */
    *(unsigned long *)ptr(psp_, 0x0A) = lowVec(t_low->end);
    setPsp(t_low->psp);

    memset((void *)&t_low->regs, 0, sizeof(TRegs));
    t_regs.ss = block.ss;
    t_regs.ax = wordAt(block.ss, block.sp);
    t_regs.sp = (U16)(block.sp + 2);
    t_regs.cs = block.cs;
    t_regs.ip = block.ip;
    t_regs.ds = t_regs.es = psp_;
    t_regs.fl = 0x0202;
    for (int i = 0; i < SWAPPED; ++i)
        its_[i] = swapped[i] == 0x21 ? dos_ : getVec(swapped[i]);
    return 0;
}

void Target::enter()
{
    for (int i = 0; i < SWAPPED; ++i) {
        mine_[i] = getVec(swapped[i]);
        setVec(swapped[i], its_[i]);
    }
    setPsp(psp_);
    screens.run();
}

void Target::leave()
{
    screens.stopped();
    setPsp(t_low->psp);
    for (int i = 0; i < SWAPPED; ++i) {
        its_[i] = getVec(swapped[i]);
        setVec(swapped[i], mine_[i]);
    }
}

int Target::go(bool step)
{
    if (step)
        t_regs.fl |= FL_TRAP;
    int ev;
    for (;;) {
        t_low->lazy = screens.on() && !screens.program();
        callLow(t_low->go);
        ev = t_low->event;
        if (ev != EV_SCREEN)
            break;
        screens.toProgram();
        /* the interrupt goes on: its return address is still there */
        t_regs.sp -= 6;
        t_regs.cs = (U16)(t_low->old10 >> 16);
        t_regs.ip = (U16)t_low->old10;
        t_regs.fl &= (U16)~(FL_TRAP | FL_INT);
    }
    t_regs.fl &= (U16)~FL_TRAP;
    return ev;
}

/* A program that did not end by itself, or badly, may leave interrupts that
   point into its memory: they get their old handlers back. */
void Target::restoreVectors()
{
    for (unsigned n = 0; n < 256; ++n) {
        unsigned long v = getVec(n);
        unsigned long linear = ((v >> 16) << 4) + (v & 0xFFFF);
        if (v != vecs_[n] && linear >= (unsigned long)psp_ << 4 &&
            linear < 0xA0000UL)
            setVec(n, vecs_[n]);
    }
}

int Target::ended(int *kind)
{
    screens.stopped();
    for (int i = 0; i < SWAPPED; ++i)
        setVec(swapped[i], mine_[i]);
    U16 ax = dos(0x4D00, 0);
    *kind = ax >> 8;
    if (*kind != 3)
        restoreVectors();
    psp_ = 0;
    return ax & 0xFF;
}

void Target::abandon()
{
    t_regs.cs = psp_;                   /* INT 20h is there */
    t_regs.ip = 0;
}

} // namespace b16
