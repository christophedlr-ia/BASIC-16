/*
 * DBG16 - two screens on one video card (see screens.h).
 */
#include "screens.h"
#include "target.h"

#include <conio.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

enum { PLANE = 65536, GC = 0x3CE, SC = 0x3C4, AT = 0x3C0 };

static U8 *const window = (U8 *)0xA0000;

static U8 in(int port, int i)
{
    outp(port, i);
    return (U8)inp(port + 1);
}

static void out(int port, int i, int v)
{
    outp(port, i);
    outp(port + 1, v);
}

static int crtc(const VideoState &s)
{
    return s.misc & 1 ? 0x3D4 : 0x3B4;
}

static void resetAt()
{
    inp(0x3DA);
    inp(0x3BA);
}

static void setRegisters(const VideoState &s)
{
    int i, c = crtc(s);
    out(SC, 0, 1);
    outp(0x3C2, s.misc);
    for (i = 1; i < 5; ++i)
        out(SC, i, s.seq[i]);
    out(SC, 0, 3);
    out(c, 0x11, s.crt[0x11] & 0x7F);   /* registers 0-7 can be written */
    for (i = 0; i < 25; ++i)
        if (i != 0x11)
            out(c, i, s.crt[i]);
    out(c, 0x11, s.crt[0x11]);
    for (i = 0; i < 9; ++i)
        out(GC, i, s.gc[i]);
    resetAt();
    for (i = 0; i < 21; ++i) {
        outp(AT, i);
        outp(AT, s.at[i]);
    }
    outp(AT, 0x20);
}

/* The planes one by one at A000h, whatever the mode is */
static void planar()
{
    out(SC, 1, in(SC, 1) | 0x20);       /* (the screen is off) */
    out(SC, 2, 15);
    out(SC, 4, 6);
    out(GC, 1, 0);
    out(GC, 3, 0);
    out(GC, 5, 0);
    out(GC, 6, 5);
    out(GC, 8, 255);
}

void Screens::getBios(VideoBios &b)
{
    memcpy(b.a, Target::ptr(0x40, 0x49), sizeof b.a);
    memcpy(b.b, Target::ptr(0x40, 0x84), sizeof b.b);
    memcpy(b.c, Target::ptr(0x40, 0xA8), sizeof b.c);
    b.font1 = *(volatile unsigned long *)Target::ptr(0, 0x1F * 4);
    b.font2 = *(volatile unsigned long *)Target::ptr(0, 0x43 * 4);
}

void Screens::setBios(const VideoBios &b)
{
    memcpy(Target::ptr(0x40, 0x49), b.a, sizeof b.a);
    memcpy(Target::ptr(0x40, 0x84), b.b, sizeof b.b);
    memcpy(Target::ptr(0x40, 0xA8), b.c, sizeof b.c);
    *(volatile unsigned long *)Target::ptr(0, 0x1F * 4) = b.font1;
    *(volatile unsigned long *)Target::ptr(0, 0x43 * 4) = b.font2;
}

void Screens::save(VideoState &s)
{
    int i;
    getBios(s.bios);
    s.misc = (U8)inp(0x3CC);
    for (i = 0; i < 5; ++i)
        s.seq[i] = in(SC, i);
    for (i = 0; i < 9; ++i)
        s.gc[i] = in(GC, i);
    for (i = 0; i < 25; ++i)
        s.crt[i] = in(crtc(s), i);
    for (i = 0; i < 21; ++i) {
        resetAt();
        outp(AT, i | 0x20);
        s.at[i] = (U8)inp(0x3C1);
    }
    resetAt();
    outp(AT, 0x20);
    outp(0x3C7, 0);
    for (i = 0; i < 768; ++i)
        s.dac[i] = (U8)inp(0x3C9);
    planar();
    for (i = 0; i < 4; ++i) {
        out(GC, 4, i);
        memcpy(s.mem + (unsigned)i * PLANE, window, PLANE);
    }
    setRegisters(s);
}

void Screens::restore(const VideoState &s)
{
    int i;
    /* the BIOS knows how to leave a VESA mode; the memory is kept */
    Target::bios(0x10, s.bios.a[0] | 0x80, 0, 0, 0);
    planar();
    for (i = 0; i < 4; ++i) {
        out(SC, 2, 1 << i);
        memcpy(window, s.mem + (unsigned)i * PLANE, PLANE);
    }
    setRegisters(s);
    outp(0x3C6, 255);
    outp(0x3C8, 0);
    for (i = 0; i < 768; ++i)
        outp(0x3C9, s.dac[i]);
    setBios(s.bios);
}

Screens::Screens() : owner_(0), on_(false), always_(false), program_(true),
    known_(false), shown_(0)
{
    mine_.mem = its_.mem = 0;
}

Screens::~Screens()
{
    free(mine_.mem);
    free(its_.mem);
}

bool Screens::begin(bool always)
{
    if ((Target::bios(0x10, 0x1A00, 0, 0, 0) & 0xFF) != 0x1A)
        return false;                   /* no VGA */
    mine_.mem = (U8 *)malloc(4UL * PLANE);
    its_.mem = (U8 *)malloc(4UL * PLANE);
    if (!mine_.mem || !its_.mem)
        return false;
    always_ = always;
    save(its_);
    Target::bios(0x10, 0x0003, 0, 0, 0);
    Target::bios(0x10, 0x1112, 0, 0, 0);
    program_ = false;
    on_ = true;
    return true;
}

bool Screens::begin(bool always, ScreenOwner *owner)
{
    if ((Target::bios(0x10, 0x1A00, 0, 0, 0) & 0xFF) != 0x1A)
        return false;                   /* no VGA */
    if (!its_.mem)
        its_.mem = (U8 *)malloc(4UL * PLANE);
    if (!its_.mem)
        return false;
    owner_ = owner;
    always_ = always;
    known_ = false;
    Target::bios(0x10, 0x0003, 0, 0, 0);
    program_ = on_ = true;
    return true;
}

void Screens::look(void (*wait)(void *), void *arg)
{
    if (!known_ || !owner_)
        return;
    restore(its_);
    wait(arg);
    owner_->back();
}

void Screens::end()
{
    if (owner_) {
        toDebugger();
        on_ = false;
        return;
    }
    toProgram();
    on_ = false;
}

void Screens::toProgram()
{
    if (!on_ || program_)
        return;
    if (!owner_)
        save(mine_);
    restore(its_);
    program_ = true;
    ++shown_;
}

void Screens::toDebugger()
{
    if (!on_ || !program_)
        return;
    save(its_);
    known_ = true;
    if (owner_)
        owner_->back();
    else
        restore(mine_);
    program_ = false;
}

void Screens::run()
{
    if (!on_ || program_)
        return;
    getBios(mine_.bios);
    setBios(its_.bios);
}

void Screens::stopped()
{
    if (!on_ || program_)
        return;
    getBios(its_.bios);
    setBios(mine_.bios);
}

} // namespace b16
