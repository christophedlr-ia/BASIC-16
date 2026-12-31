/*
 * IDE16 - displays, keyboard and mouse of DOS: VESA mode 105h (1024 x 768,
 * drawn with the card's 8 x 16 font) and VGA text. 32-bit program, flat
 * model: a real-mode address is a pointer.
 */
#include "../common/platform.h"
#ifdef B16_HOST_DOS

#include "screen.h"

#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdlib.h>
#include <string.h>

namespace b16 {

/* The registers of DPMI's function 0300h */
#pragma pack(push, 1)
struct Real {
    U32 edi, esi, ebp, zero, ebx, edx, ecx, eax;
    U16 flags, es, ds, fs, gs, ip, cs, sp, ss;
};
#pragma pack(pop)

static void realInt(int n, Real &x)
{
    union REGS r;
    struct SREGS s;
    memset(&r, 0, sizeof r);
    segread(&s);
    r.w.ax = 0x300;
    r.h.bl = (U8)n;
    r.x.edi = (U32)&x;
    s.es = s.ds;
    int386x(0x31, &r, &r, &s);
}

static U16 video(U16 ax, U16 bx = 0, U16 cx = 0, U16 dx = 0, Real *out = 0,
                 U16 es = 0, U16 di = 0)
{
    Real x;
    memset(&x, 0, sizeof x);
    x.eax = ax;
    x.ebx = bx;
    x.ecx = cx;
    x.edx = dx;
    x.es = es;
    x.edi = di;
    realInt(0x10, x);
    if (out)
        *out = x;
    return (U16)x.eax;
}

static U8 *const bda = (U8 *)0x400;

/* ------------------------------------------------------------------ */

/* DPMI 200h, 201h: the vector of INT 24h in real mode */
static void real24(int f, unsigned long &v)
{
    union REGS r;
    memset(&r, 0, sizeof r);
    r.w.ax = (U16)f;
    r.h.bl = 0x24;
    r.w.cx = (U16)(v >> 16);
    r.w.dx = (U16)v;
    int386(0x31, &r, &r);
    if (f == 0x200)
        v = (unsigned long)r.w.cx << 16 | r.w.dx;
}

static int _far critical(unsigned, unsigned, unsigned _far *)
{
    return _HARDERR_FAIL;
}

class DosDisplay : public Display {
public:
    virtual bool open();
    virtual void close();
    virtual void resume() { mode(); }
    virtual void pause();
    virtual void palette(const U8 (*rgb)[3]);
    virtual bool poll(Event &e);
    virtual void idle();
    virtual U32 clock() { return *(volatile U32 *)(bda + 0x6C) * 55; }
    virtual int locks();
    virtual void stuff(unsigned ax, Event &e);
    virtual void point(int x, int y, Event &e);

protected:
    DosDisplay() : cellH_(16), mouse_(false), alt_(false), oldRows_(24) {}
    virtual bool mode() = 0;
    int cellH_;                         /* the mouse's units in a cell */

private:
    void startMouse();
    bool mouse_, alt_;
    int oldRows_;
    unsigned long vector_;              /* INT 24h, in real mode */
    void (__interrupt __far *old24_)();
    Mouse m_;
};

bool DosDisplay::open()
{
    /* a disk that is not ready: an error, not DOS's question */
    real24(0x200, vector_);
    old24_ = _dos_getvect(0x24);
    _harderr(critical);
    oldRows_ = bda[0x84];
    if (!mode())
        return false;
    startMouse();
    return true;
}

void DosDisplay::close()
{
    union REGS r;
    _dos_setvect(0x24, old24_);
    real24(0x201, vector_);
    if (mouse_) {
        memset(&r, 0, sizeof r);
        int386(0x33, &r, &r);
    }
    video(3);
    if (oldRows_ >= 42)
        video(oldRows_ >= 49 ? 0x1112 : 0x1111);
}

void DosDisplay::pause()
{
    static const char text[] = "\r\nPress any key to return to BASIC-16";
    union REGS r;
    int i;
    for (i = 0; text[i]; ++i) {         /* in graphics modes too */
        memset(&r, 0, sizeof r);
        r.h.ah = 0x0E;
        r.h.al = text[i];
        r.h.bl = 15;
        int386(0x10, &r, &r);
    }
    /* not a key pressed too late for the program */
    *(volatile U16 *)(bda + 0x1A) = *(volatile U16 *)(bda + 0x1C);
    memset(&r, 0, sizeof r);
    int386(0x16, &r, &r);
}

void DosDisplay::startMouse()
{
    union REGS r;
    mouse_ = false;
    if (*(U32 *)(0x33 * 4) == 0)        /* no driver */
        return;
    memset(&r, 0, sizeof r);
    int386(0x33, &r, &r);
    if (r.w.ax != 0xFFFF)
        return;
    mouse_ = true;
    memset(&r, 0, sizeof r);
    r.w.ax = 7;
    r.w.dx = (U16)(cols * 8 - 1);
    int386(0x33, &r, &r);
    memset(&r, 0, sizeof r);
    r.w.ax = 8;
    r.w.dx = (U16)(rows * cellH_ - 1);
    int386(0x33, &r, &r);
    memset(&r, 0, sizeof r);            /* the wheel, if it is known */
    r.w.ax = 0x11;
    int386(0x33, &r, &r);
}

void DosDisplay::palette(const U8 (*rgb)[3])
{
    outp(0x3C8, 0);
    for (int i = 0; i < 16; ++i)
        for (int k = 0; k < 3; ++k)
            outp(0x3C9, rgb[i][k]);
}

int DosDisplay::locks()
{
    U8 s = bda[0x17];
    return (s & 0x20 ? NUM : 0) | (s & 0x40 ? CAPS : 0);
}

void DosDisplay::stuff(unsigned ax, Event &e)
{
    union REGS r;
    memset(&r, 0, sizeof r);
    r.w.ax = 0x0500;
    r.w.cx = (U16)ax;
    int386(0x16, &r, &r);
    if (!poll(e) || e.type != EV_KEY)
        e.type = EV_NONE;
}

void DosDisplay::point(int x, int y, Event &e)
{
    union REGS r;
    memset(&r, 0, sizeof r);
    r.w.ax = 4;
    r.w.cx = (U16)(x * 8 + 4);
    r.w.dx = (U16)(y * cellH_ + cellH_ / 2);
    int386(0x33, &r, &r);
    if (!poll(e))
        e.type = EV_NONE;
}

bool DosDisplay::poll(Event &e)
{
    union REGS r;
    U8 shift = bda[0x17];
    memset(&e, 0, sizeof e);
    if (*(volatile U16 *)(bda + 0x1A) != *(volatile U16 *)(bda + 0x1C)) {
        memset(&r, 0, sizeof r);
        r.w.ax = 0x1000;
        int386(0x16, &r, &r);
        alt_ = false;
        e.key = keyFromBios(r.w.ax, shift);
        e.type = e.key ? EV_KEY : EV_NONE;
        return e.key != KEY_NONE;
    }
    if (mouse_) {
        memset(&r, 0, sizeof r);
        r.w.ax = 3;
        int386(0x33, &r, &r);
        if (r.h.bh) {
            e.type = EV_WHEEL;
            e.wheel = (signed char)r.h.bh * 3;
            e.x = r.w.cx / 8;
            e.y = r.w.dx / cellH_;
            return true;
        }
        if (m_.feed(r.w.cx / 8, r.w.dx / cellH_, r.w.bx & 3, clock(), e)) {
            if (e.type != EV_MOVE)
                alt_ = false;
            return true;
        }
    }
    /* Alt alone, pressed then released (not with Ctrl: AltGr) */
    if ((shift & 0x0F) == 8) {
        if (!(bda[0x96] & 8))           /* the left one */
            alt_ = true;
    } else {
        bool was = alt_ && !(shift & 0x0F);
        alt_ = false;
        if (was) {
            e.type = EV_KEY;
            e.key = KEY_MENU;
            return true;
        }
    }
    return false;
}

void DosDisplay::idle()
{
    union REGS r;
    memset(&r, 0, sizeof r);
    r.w.ax = 0x1680;                    /* Windows, some DOS: our turn ends */
    int386(0x2F, &r, &r);
}

/* ------------------------------------------------------------------ */

class VgaText : public DosDisplay {
public:
    VgaText(int lines) { cols = 80; rows = lines; cellH_ = 8; }
    virtual void draw(int x, int y, const Cell *c, int n);
    virtual bool caret(int x, int y, bool block);
    virtual bool check(int x, int y, const Cell &c);
protected:
    virtual bool mode();
private:
    static U16 word(const Cell &c)
    {
        return (U16)(c.ch | (c.fg | c.bg << 4) << 8);
    }
    U16 *at(int x, int y) { return (U16 *)0xB8000 + y * 80 + x; }
};

bool VgaText::mode()
{
    if ((video(0x1A00) & 0xFF) != 0x1A)
        return false;                   /* no VGA */
    video(3);
    if (rows == 50)
        video(0x1112);
    video(0x1003);                      /* 16 backgrounds, no blinking */
    for (int i = 0; i < 16; ++i)        /* color i is number i of the DAC */
        video(0x1000, (U16)(i << 8 | i));
    return true;
}

void VgaText::draw(int x, int y, const Cell *c, int n)
{
    volatile U16 *p = at(x, y);
    while (n--)
        *p++ = word(*c++);
}

bool VgaText::check(int x, int y, const Cell &c)
{
    return *at(x, y) == word(c);
}

bool VgaText::caret(int x, int y, bool block)
{
    if (x < 0) {
        video(0x0100, 0, 0x2000);
    } else {
        /* (the BIOS adapts the lines to the font) */
        video(0x0100, 0, (U16)(block ? 0x0007 : 0x0607));
        video(0x0200, 0, 0, (U16)(y << 8 | x));
    }
    return true;
}

/* ------------------------------------------------------------------ */

class Vesa : public DosDisplay {
public:
    Vesa(bool banks) : banks_(banks), known_(false), lfb_(0) { cols = 128; rows = 48; }
    virtual void draw(int x, int y, const Cell *c, int n);
    virtual bool caret(int, int, bool) { return false; }
    virtual bool check(int x, int y, const Cell &c);
    virtual bool dump(FILE *f);
protected:
    virtual bool mode();
private:
    bool find();
    enum { MODE = 0x105 };
    U8 *at(U32 offset);
    static void line(const Cell &c, int l, U32 *two);

    bool banks_;                        /* not the linear memory */
    bool known_;                        /* find() has worked */
    U8 *lfb_;
    U32 pitch_, gran_;
    U32 window_;
    int bank_;
    static U8 font_[4096];
};

U8 Vesa::font_[4096];

/* 4 points of a line of a character: FFh for each one that is set */
static U32 nibble[16];

/* The points of line l that the caret inverts */
static unsigned caretBits(unsigned flags, int l)
{
    return ((flags & CELL_CARET) && l >= 13 && l < 15) ||
           ((flags & CELL_BLOCK) && l >= 2 && l < 15) ? 0xFF : 0;
}

bool Vesa::mode()
{
    if (!known_ && !find())
        return false;
    known_ = true;
    bank_ = -1;
    return video(0x4F02, (U16)(MODE | (lfb_ ? 0x4000 : 0))) == 0x004F;
}

/* Its memory, its font */
bool Vesa::find()
{
    union REGS r;
    Real x;
    int i, k;
    /* a buffer in low memory for the BIOS */
    memset(&r, 0, sizeof r);
    r.w.ax = 0x100;
    r.w.bx = 16;
    int386(0x31, &r, &r);
    if (r.w.cflag & 1)
        return false;
    U16 seg = r.w.ax, sel = r.w.dx;
    const U8 *info = (const U8 *)((U32)seg << 4);
    bool ok = video(0x4F01, 0, MODE, 0, 0, seg) == 0x004F;
    unsigned attr = *(U16 *)info;
    pitch_ = *(U16 *)(info + 16);
    gran_ = *(U16 *)(info + 4) * 1024UL;
    window_ = (U32)*(U16 *)(info + 8) << 4;
    U32 phys = *(U32 *)(info + 40);
    memset(&r, 0, sizeof r);
    r.w.ax = 0x101;
    r.w.dx = sel;
    int386(0x31, &r, &r);
    if (!ok || !(attr & 1))
        return false;
    bool linear = (attr & 0x80) && phys && !banks_;
    if (linear ? pitch_ % 4 : (attr & 0x40) || !gran_ || !window_ ||
                              pitch_ % 8)
        return false;
    if (linear) {
        memset(&r, 0, sizeof r);
        r.w.ax = 0x800;
        r.w.bx = (U16)(phys >> 16);
        r.w.cx = (U16)phys;
        U32 size = pitch_ * 768;
        r.w.si = (U16)(size >> 16);
        r.w.di = (U16)size;
        int386(0x31, &r, &r);
        if (r.w.cflag & 1)
            return false;
        lfb_ = (U8 *)((U32)r.w.bx << 16 | r.w.cx);
    }
    video(0x1130, 0x600, 0, 0, &x);
    memcpy(font_, (U8 *)(((U32)x.es << 4) + (U16)x.ebp), sizeof font_);
    for (i = 0; i < 16; ++i)
        for (k = 0; k < 4; ++k)
            if (i & (8 >> k))
                ((U8 *)&nibble[i])[k] = 0xFF;
    return true;
}

U8 *Vesa::at(U32 offset)
{
    if (lfb_)
        return lfb_ + offset;
    int b = (int)(offset >> 16);
    if (b != bank_) {
        U16 pos = (U16)((U32)b * 65536UL / gran_);
        video(0x4F05, 0, 0, pos);
        video(0x4F05, 1, 0, pos);       /* (a window of its own for reading) */
        bank_ = b;
    }
    return (U8 *)(window_ + (offset & 0xFFFF));
}

void Vesa::line(const Cell &c, int l, U32 *two)
{
    unsigned bits = font_[c.ch * 16 + l];
    bits ^= caretBits(c.flags, l);
    U32 f = c.fg * 0x01010101UL, b = c.bg * 0x01010101UL;
    U32 m = nibble[bits >> 4];
    two[0] = (f & m) | (b & ~m);
    m = nibble[bits & 15];
    two[1] = (f & m) | (b & ~m);
}

void Vesa::draw(int x, int y, const Cell *c, int n)
{
    U32 o = (U32)y * 16 * pitch_ + x * 8;
    U32 two[2];
    if (lfb_) {
        /* the usual case, a cell after the other: the colors and the
           address are computed once */
        for (; n--; ++c, o += 8) {
            U32 *p = (U32 *)(lfb_ + o);
            U32 step = pitch_ / 4;
            const U8 *g = font_ + c->ch * 16;
            U32 b = c->bg * 0x01010101UL, x = c->fg * 0x01010101UL ^ b;
            for (int l = 0; l < 16; ++l, p += step) {
                unsigned bits = g[l];
                if (c->flags)
                    bits ^= caretBits(c->flags, l);
                p[0] = b ^ (x & nibble[bits >> 4]);
                p[1] = b ^ (x & nibble[bits & 15]);
            }
        }
        return;
    }
    for (int l = 0; l < 16; ++l, o += pitch_)
        for (int i = 0; i < n; ++i) {
            volatile U32 *p = (volatile U32 *)at(o + i * 8);
            line(c[i], l, two);
            p[0] = two[0];
            p[1] = two[1];
        }
}

bool Vesa::check(int x, int y, const Cell &c)
{
    U32 o = (U32)y * 16 * pitch_ + x * 8;
    U32 two[2];
    for (int l = 0; l < 16; ++l, o += pitch_) {
        line(c, l, two);
        if (memcmp(at(o), two, 8) != 0)
            return false;
    }
    return true;
}

bool Vesa::dump(FILE *f)
{
    int i;
    fprintf(f, "P6 1024 768 63\n");
    U8 rgb[256][3];
    outp(0x3C7, 0);
    for (i = 0; i < 768; ++i)
        rgb[i / 3][i % 3] = (U8)inp(0x3C9);
    static U8 row[1024], out[1024 * 3];
    for (int y = 0; y < 768; ++y) {
        for (i = 0; i < 1024; i += 8)
            memcpy(row + i, at(y * pitch_ + i), 8);
        for (i = 0; i < 1024; ++i)
            memcpy(out + i * 3, rgb[row[i]], 3);
        fwrite(out, 1, sizeof out, f);
    }
    return true;
}

/* ------------------------------------------------------------------ */

Display *newDisplay(DisplayKind kind, bool, bool banks)
{
    switch (kind) {
    case DK_VESA: return new Vesa(banks);
    case DK_VGA50: return new VgaText(50);
    case DK_VGA25: return new VgaText(25);
    }
    return 0;
}

} // namespace b16
#endif
