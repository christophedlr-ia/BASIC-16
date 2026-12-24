/*
 * BASIC-16 runtime: OPEN "COMn:speed,parity,data,stop,options".
 *
 * Received bytes come through an interrupt (comint.asm) into a ring of
 * 512 bytes; bytes are sent directly.
 */
#include "file.h"

typedef struct Port {
    ushort base;
    char *ring;
    ushort head, tail;
    ushort event;                   /* ON COM(n) is active */
    ushort count;
} Port;
extern volatile Port com_port[2];
#pragma aux com_port "*"
extern void __far com_isr1(void);
extern void __far com_isr2(void);
#pragma aux com_isr1 "*"
#pragma aux com_isr2 "*"

static ushort old_vec[2][2];
static uchar old_mask;
static ushort cts_wait[2];

static uchar inp(ushort port);
#pragma aux inp = "in al,dx" parm [dx] value [al]
static void outp(ushort port, uchar v);
#pragma aux outp = "out dx,al" parm [dx] [al]
static void cli(void);
#pragma aux cli = "cli"
static void sti(void);
#pragma aux sti = "sti"

#define TICKS (*(volatile ushort __far *)MK_FP(0x40, 0x6C))

/* waits up to ms for the modem lines in mask; 0: they did not come */
static int wait_lines(ushort base, uchar mask, ushort ms)
{
    ushort start = TICKS, ticks = ms / 55 + 1;
    while ((inp(base + 6) & mask) != mask)
        if ((ushort)(TICKS - start) > ticks)
            return 0;
    return 1;
}

static ushort number(const char **p)
{
    ushort v = 0;
    while (**p >= '0' && **p <= '9')
        v = v * 10 + (*(*p)++ - '0');
    return v;
}

static char upper(char c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

static void bad(File *f)
{
    file_free(f);
    rt_error(64);                   /* Bad file name */
}

void com_open(File *f, const char *p, int num)
{
    static const ushort speeds[] =
        { 75, 110, 150, 300, 600, 1200, 1800, 2400, 4800, 9600, 19200 };
    volatile Port *q = &com_port[num - 1];
    ushort speed = 300, stop = 0, cd = 0, cs = 1000, ds = 1000, op = 0;
    ushort base = *(ushort __far *)MK_FP(0x40, (num - 1) * 2), i;
    uchar parity = 'E', data = 7, rs = 0, op_given = 0, lcr, irq;
    char *ring;
    Regs r;
    int field;

    for (field = 0; *p; ++field) {
        char c = upper(*p), d;
        if (c == ',') {
            ++p;
            continue;
        }
        if (field == 0) {
            speed = number(&p);
            for (i = 0; i < 11 && speeds[i] != speed; ++i)
                ;
            if (i == 11)
                bad(f);
        } else if (field == 1) {
            parity = c;
            ++p;
            if (c != 'N' && c != 'E' && c != 'O' && c != 'S' && c != 'M')
                bad(f);
        } else if (field == 2) {
            data = (uchar)number(&p);
            if (data < 5 || data > 8)
                bad(f);
        } else if (field == 3) {
            stop = number(&p);
            if (*p == '.') {
                ++p;
                number(&p);
                stop = 2;
            }
            if (stop < 1 || stop > 2)
                bad(f);
        } else {
            /* options */
            d = upper(p[1]);
            p += d >= 'A' && d <= 'Z' ? 2 : 1;
            if (c == 'C' && d == 'D')
                cd = number(&p);
            else if (c == 'C' && d == 'S')
                cs = number(&p);
            else if (c == 'D' && d == 'S')
                ds = number(&p);
            else if (c == 'O' && d == 'P') {
                op = number(&p);
                op_given = 1;
            } else if (c == 'R' && d == 'S')
                rs = 1;
            else if ((c == 'R' || c == 'T') && d == 'B')
                number(&p);         /* (the buffers have a fixed size) */
            else if (c == 'B' && d == 'I') {
                if (upper(*p) == 'N')
                    ++p;
            } else if (c == 'A' && d == 'S') {
                if (upper(*p) == 'C')
                    ++p;
            } else if (!(c == 'L' && d == 'F') && !(c == 'P' && d == 'E'))
                bad(f);
        }
        if (*p == ',')
            ++p;
        else if (*p)
            bad(f);
    }
    if (!base) {
        file_free(f);
        rt_error(68);               /* Device unavailable */
    }
    if (q->base) {
        file_free(f);
        rt_error(55);
    }
    if (!stop)
        stop = speed <= 110 ? 2 : 1;
    ring = (char *)near_alloc(512);
    if (!ring) {
        file_free(f);
        rt_error(E_MEMORY);
    }
    f->buf = ring;
    f->h = num - 1;
    cts_wait[num - 1] = cs;

    lcr = (data - 5) | (stop == 2 ? 4 : 0) |
          (parity == 'E' ? 0x18 : parity == 'O' ? 0x08 :
           parity == 'S' ? 0x38 : parity == 'M' ? 0x28 : 0);
    i = (ushort)(115200UL / speed);
    outp(base + 3, 0x80);
    outp(base, (uchar)i);
    outp(base + 1, (uchar)(i >> 8));
    outp(base + 3, lcr);
    outp(base + 1, 0);
    outp(base + 4, rs ? 0x09 : 0x0B);       /* DTR, RTS, OUT2 */
    if (!op_given)
        op = (cd > ds ? cd : ds) * 10;
    lcr = (cd ? 0x80 : 0) | (ds ? 0x20 : 0);
    if (lcr && !wait_lines(base, lcr, op)) {
        outp(base + 4, 0);
        file_free(f);
        rt_error(24);               /* Device timeout */
    }
    q->ring = ring;
    q->head = q->tail = q->count = 0;
    irq = num == 1 ? 4 : 3;
    r.ax = 0x3508 + irq;
    dos_call(&r);
    old_vec[num - 1][0] = r.bx;
    old_vec[num - 1][1] = r.es;
    {
        void __far *v = num == 1 ? (void __far *)com_isr1
                                 : (void __far *)com_isr2;
        r.ax = 0x2508 + irq;
        r.dx = (ushort)(unsigned long)v;
        r.ds = (ushort)((unsigned long)v >> 16);
        r.es = rt_ds;
        r.bp = 0;
        rt_intr(0x21, &r);
    }
    cli();
    q->base = base;
    inp(base);
    outp(base + 1, 1);
    old_mask = inp(0x21);
    outp(0x21, old_mask & ~(1 << irq));
    sti();
}

void com_close(File *f)
{
    volatile Port *q = &com_port[f->h];
    uchar irq = f->h ? 3 : 4;
    Regs r;
    if (!q->base)
        return;
    cli();
    outp(0x21, inp(0x21) | (1 << irq));
    outp(q->base + 1, 0);
    outp(q->base + 4, 0);
    q->base = 0;
    sti();
    r.ax = 0x2508 + irq;
    r.dx = old_vec[f->h][0];
    r.ds = old_vec[f->h][1];
    r.es = rt_ds;
    r.bp = 0;
    rt_intr(0x21, &r);
}

int com_avail(File *f)
{
    volatile Port *q = &com_port[f->h];
    return (q->head - q->tail) & 511;
}

int com_getc(File *f)
{
    volatile Port *q = &com_port[f->h];
    int c;
    Regs r;
    while (q->head == q->tail) {
        r.ax = 0x0B00;              /* Ctrl+C */
        dos_call(&r);
    }
    c = (uchar)q->ring[q->tail];
    q->tail = (q->tail + 1) & 511;
    return c;
}

void com_write(Dev *d, const char *p, ushort n)
{
    File *f = (File *)d;
    ushort base = com_port[f->h].base, start;
    while (n--) {
        if (cts_wait[f->h] && !wait_lines(base, 0x10, cts_wait[f->h]))
            rt_error(24);
        start = TICKS;
        while (!(inp(base + 5) & 0x20))
            if ((ushort)(TICKS - start) > 91)
                rt_error(24);
        outp(base, *p++);
    }
}
