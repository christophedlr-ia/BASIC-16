/*
 * DBG16 - the program being debugged (see target.h).
 */
#include "target.h"

#include <dos.h>
#include <i86.h>
#include <stdlib.h>
#include <string.h>

extern "C" {
extern void __far *__cdecl t_old1b;
extern unsigned __cdecl t_psp;
int __cdecl t_go(void);
int __cdecl t_load(const char __far *path, void __far *block);
/* interrupt handlers and the return from the program: only addresses */
void __cdecl t_int3(void);
void __cdecl t_int1(void);
void __cdecl t_int1b(void);
void __cdecl t_int23(void);
void __cdecl t_int24(void);
void __cdecl t_end(void);
}

namespace b16 {

enum { FL_TRAP = 0x100 };

static const U8 swapped[3] = { 0x09, 0x23, 0x24 };

static unsigned long getVec(unsigned n)
{
    return *(unsigned long __far *)MK_FP(0, n * 4);
}

static void setVec(unsigned n, unsigned long v)
{
    _disable();
    *(unsigned long __far *)MK_FP(0, n * 4) = v;
    _enable();
}

static void setPsp(U16 psp)
{
    union REGS r;
    r.h.ah = 0x50;
    r.x.bx = psp;
    int86(0x21, &r, &r);
}

U8 Target::byteAt(U16 seg, U16 off)
{
    return *(U8 __far *)MK_FP(seg, off);
}

U16 Target::wordAt(U16 seg, U16 off)
{
    return (U16)(byteAt(seg, off) | byteAt(seg, (U16)(off + 1)) << 8);
}

void Target::poke(U16 seg, U16 off, U8 b)
{
    *(U8 __far *)MK_FP(seg, off) = b;
}

Target::Target() : psp_(0) {}

void Target::begin()
{
    t_psp = _psp;
    old1_ = getVec(1);
    old3_ = getVec(3);
    old1b_ = getVec(0x1B);
    t_old1b = (void __far *)old1b_;
    setVec(1, (unsigned long)(void __far *)t_int1);
    setVec(3, (unsigned long)(void __far *)t_int3);
    setVec(0x1B, (unsigned long)(void __far *)t_int1b);
    /* (DOS puts these two back when the debugger ends) */
    setVec(0x23, (unsigned long)(void __far *)t_int23);
    setVec(0x24, (unsigned long)(void __far *)t_int24);
}

void Target::end()
{
    setVec(1, old1_);
    setVec(3, old3_);
    setVec(0x1B, old1b_);
}

int Target::load(const char *path, const char *args)
{
    static char tail[130];
    static char fcb[2][37];
    static struct {
        unsigned env;
        char __far *tail;
        char __far *fcb1, __far *fcb2;
        unsigned sp, ss, ip, cs;
    } block;

    size_t n = strlen(args);
    if (n > 125)
        n = 125;
    tail[0] = (char)(n ? n + 1 : 0);
    tail[1] = ' ';
    memcpy(tail + 2, args, n);
    tail[1 + tail[0]] = '\r';
    block.env = 0;
    block.tail = tail;
    block.fcb1 = fcb[0];
    block.fcb2 = fcb[1];

    _disable();
    memcpy(vecs_, MK_FP(0, 0), sizeof vecs_);
    _enable();
    int err = t_load(path, &block);
    if (err)
        return err;
    union REGS r;
    r.h.ah = 0x62;                      /* the program is the current one */
    int86(0x21, &r, &r);
    psp_ = r.x.bx;
    /* where it goes to at its end */
    *(void __far *__far *)MK_FP(psp_, 0x0A) = (void __far *)t_end;
    setPsp((U16)_psp);

    memset(&t_regs, 0, sizeof t_regs);
    t_regs.ss = block.ss;
    t_regs.ax = wordAt((U16)block.ss, (U16)block.sp);
    t_regs.sp = block.sp + 2;
    t_regs.cs = block.cs;
    t_regs.ip = block.ip;
    t_regs.ds = t_regs.es = psp_;
    t_regs.fl = 0x0202;
    for (int i = 0; i < 3; ++i)
        its_[i] = getVec(swapped[i]);
    return 0;
}

void Target::enter()
{
    for (int i = 0; i < 3; ++i) {
        mine_[i] = getVec(swapped[i]);
        setVec(swapped[i], its_[i]);
    }
    setPsp(psp_);
}

void Target::leave()
{
    setPsp((U16)_psp);
    for (int i = 0; i < 3; ++i) {
        its_[i] = getVec(swapped[i]);
        setVec(swapped[i], mine_[i]);
    }
}

int Target::go(bool step)
{
    if (step)
        t_regs.fl |= FL_TRAP;
    int ev = t_go();
    t_regs.fl &= ~FL_TRAP;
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
    for (int i = 0; i < 3; ++i)
        setVec(swapped[i], mine_[i]);
    union REGS r;
    r.h.ah = 0x4D;
    int86(0x21, &r, &r);
    *kind = r.h.ah;
    if (r.h.ah != 3)
        restoreVectors();
    psp_ = 0;
    return r.h.al;
}

void Target::abandon()
{
    t_regs.cs = psp_;                   /* INT 20h is there */
    t_regs.ip = 0;
}

} // namespace b16
