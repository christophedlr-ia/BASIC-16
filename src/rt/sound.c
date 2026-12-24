/*
 * BASIC-16 runtime: SOUND, PLAY and PLAY(n).
 *
 * Notes go into a ring that the timer interrupt plays (timer.asm). As
 * observed with BC 7.1: in the foreground (MF, the default), a note of
 * PLAY waits until nothing plays, and SOUND until its turn is next; in the
 * background (MB), both just queue. PLAY(0) counts the note being played.
 */
#include "rt.h"

typedef struct Note {
    ushort div;                     /* timer divisor, 0: silence */
    unsigned long len, gate;        /* in interrupts of 1 / 291.3 s */
} Note;
#define NRING 64

extern Note mus_ring[NRING];
extern volatile ushort mus_head, mus_tail, mus_on;
extern volatile unsigned long mus_left;
#pragma aux mus_ring "*"
#pragma aux mus_head "*"
#pragma aux mus_tail "*"
#pragma aux mus_on "*"
#pragma aux mus_left "*"
void __far tm_hook(int on);
void __far tm_speed(int fast);
#pragma aux tm_hook "*" parm [ax] modify [ax]
#pragma aux tm_speed "*" parm [ax] modify [ax]
long __far fp_long(const void *d);
#pragma aux fp_long "*" parm [si] value [dx ax]
void __far fp_double(const void *s, void *d);
#pragma aux fp_double "*" parm [si] [di]

static uchar running, back;
static uchar octave = 4, length = 4, tempo = 120, style = 7;

extern void (*snd_wait)(void);      /* screen.c: BEEP waits */

static void check_break(void)
{
    Regs r;
    r.ax = 0x0B00;
    dos_call(&r);
}

static void wait_idle(void)
{
    while (running && (mus_on || mus_head != mus_tail))
        check_break();
}

static void stop(void)
{
    mus_head = mus_tail;
    mus_on = 0;
    if (running) {
        running = 0;
        tm_speed(0);
        tm_hook(0);
    }
}

static void add(ushort div, unsigned long len, unsigned long gate)
{
    ushort next = (mus_head + 1) & (NRING - 1);
    static uchar known;
    if (!known) {
        known = 1;
        rt_on_exit(stop);
        snd_wait = wait_idle;
    }
    if (!running) {
        running = 1;
        tm_hook(1);
        tm_speed(1);
    }
    while (next == mus_tail)
        check_break();              /* the ring is full */
    mus_ring[mus_head].div = div;
    mus_ring[mus_head].len = len ? len : 1;
    mus_ring[mus_head].gate = gate;
    mus_head = next;
    /* an idle player takes it at once: PLAY(0) is right */
}

/* SOUND f, d (d in ticks, a SINGLE) */
#pragma aux (bcproc) B_SOND "B$SOND"
void __far B_SOND(int f, unsigned long d)
{
    unsigned long bits = d;
    long n;
    if ((f != 0 && f < 37) || f < 0)
        rt_error(E_FUNC);
    if ((bits & 0x80000000UL) && (bits & 0x7FFFFFFFUL))
        rt_error(E_FUNC);
    /* x 16: the exponent + 4 */
    if (bits & 0x7F800000UL)
        bits += 4UL << 23;
    {
        ushort q[4];
        fp_double(&bits, q);
        n = fp_long(q);
    }
    if (n < 0 || n > 65535L * 16)
        rt_error(E_FUNC);
    if (!(d & 0x7FFFFFFFUL)) {
        stop();
        return;
    }
    if (!back)
        while (running && mus_head != mus_tail)
            check_break();
    add(f && f != 32767 ? (ushort)(1193182UL / f) : 0, n, 0);
}

#pragma aux (bcproc) B_FPLY "B$FPLY"
int __far B_FPLY(int n)
{
    (void)n;
    return ((mus_head - mus_tail) & (NRING - 1)) + (mus_on ? 1 : 0);
}

/* ------------------------------------------------------------------ */
/* PLAY */

/* divisors of octave 0 (C = 65.4 Hz): each octave halves them */
static const ushort divisors[12] = {
    18242, 17218, 16252, 15340, 14479, 13666,
    12899, 12175, 11492, 10847, 10238, 9664
};

static const char *p, *end;         /* the string being played */

static char upper(char c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

static char next_char(void)
{
    while (p < end && (*p == ' ' || *p == ';'))
        ++p;
    return p < end ? upper(*p) : 0;
}

/* a number, or "=" and VARPTR$(variable); -1 if there is none */
static long number(void)
{
    char c = next_char();
    long v = 0;
    if (c == '=') {
        ushort q[4];
        const ushort *x;
        uchar type;
        if (end - p < 4)
            rt_error(E_FUNC);
        type = p[1];
        x = *(const ushort **)(p + 2);
        p += 4;
        switch (type) {
        case 2:
            return *(const int *)x;
        case 20:
            return *(const long *)x;
        case 4:
            fp_double(x, q);
            return fp_long(q);
        case 8:
            return fp_long(x);
        }
        rt_error(E_FUNC);
    }
    if (c < '0' || c > '9')
        return -1;
    while (p < end && *p >= '0' && *p <= '9') {
        if (v < 100000L)
            v = v * 10 + (*p - '0');
        ++p;
    }
    return v;
}

static int arg(int lo, int hi)
{
    long v = number();
    if (v < lo || v > hi)
        rt_error(E_FUNC);
    return (int)v;
}

/* a note (1-84, 0: a pause) of 1/len */
static void note(int n, int len)
{
    /* a whole note: 4 x 60 / tempo seconds x 291.3 interrupts */
    unsigned long t = 69913UL * 4 / tempo / len, dot = t;
    ushort div = 0;
    while (p < end && *p == '.') {
        dot /= 2;
        t += dot;
        ++p;
    }
    t = (t + 2) / 4;
    if (n) {
        --n;
        div = divisors[n % 12] >> (n / 12);
    }
    if (!back)
        wait_idle();
    add(div, t, style == 8 ? 0 : t - t * style / 8);
}

static void play(const char *s, ushort n, int depth)
{
    static const char scale[7] = { 9, 11, 0, 2, 4, 5, 7 };
    const char *save_p = p, *save_end = end;
    if (depth > 8)
        rt_error(E_FUNC);
    p = s;
    end = s + n;
    for (;;) {
        char c = next_char();
        int k, len;
        if (!c)
            break;
        ++p;
        if (c >= 'A' && c <= 'G') {
            long v;
            k = scale[c - 'A'];
            if (p < end && (*p == '#' || *p == '+' || *p == '-')) {
                int d = *p++ == '-' ? -1 : 1;
                k += d;
                /* only the black keys */
                if (k < 0 || !(0x54A & (1 << k)))
                    rt_error(E_FUNC);
            }
            len = length;
            if (p < end && (*p >= '0' && *p <= '9' || *p == '=')) {
                v = number();
                if (v < 0 || v > 64)
                    rt_error(E_FUNC);
                if (v)
                    len = (int)v;
            }
            note(octave * 12 + k + 1, len);
            continue;
        }
        switch (c) {
        case 'N':
            note(arg(0, 84), length);
            break;
        case 'O':
            octave = (uchar)arg(0, 6);
            break;
        case '>':
            if (octave < 6)
                ++octave;
            break;
        case '<':
            if (octave)
                --octave;
            break;
        case 'L':
            length = (uchar)arg(1, 64);
            break;
        case 'P':
            k = arg(0, 64);
            if (k)
                note(0, k);
            break;
        case 'T': {
            /* (a byte, as in QBX: T300 is T44) */
            k = arg(0, 32767) & 0xFF;
            if (k < 32)
                rt_error(E_FUNC);
            tempo = (uchar)k;
            break;
        }
        case 'M':
            c = next_char();
            ++p;
            if (c == 'F') {
                while (running && mus_head != mus_tail)
                    check_break();
                back = 0;
            } else if (c == 'B')
                back = 1;
            else if (c == 'N')
                style = 7;
            else if (c == 'L')
                style = 8;
            else if (c == 'S')
                style = 6;
            else
                rt_error(E_FUNC);
            break;
        case 'X': {
            SD *x;
            if (end - p < 3 || *p != 3)
                rt_error(E_FUNC);
            x = *(SD **)(p + 1);
            p += 3;
            play(x->p, x->len, depth + 1);
            break;
        }
        default:
            rt_error(E_FUNC);
        }
    }
    p = save_p;
    end = save_end;
}

#pragma aux (bcproc) B_SPLY "B$SPLY"
void __far B_SPLY(SD *s)
{
    play(s->p, s->len, 0);
    str_done(s);
}
