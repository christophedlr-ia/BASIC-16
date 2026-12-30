/*
 * DBG16 - numbers (see number.h).
 */
#include "number.h"

#include <string.h>

#include "../bc16/types.h"

namespace b16 {

/* A big whole number, low word first. There is one: it is large, and the
   stack is small. 5^1074 x 2^53 needs 160 words. */
enum { WORDS = 172, DIGITS = 800 };
static U16 big[WORDS];
static int used;
static char digits[DIGITS];

static void bigSet(U64 v)
{
    for (used = 0; v; v >>= 16)
        big[used++] = (U16)v;
}

static void bigMul(U16 f, U16 add)
{
    unsigned long c = add;
    for (int i = 0; i < used; ++i) {
        c += (unsigned long)big[i] * f;
        big[i] = (U16)c;
        c >>= 16;
    }
    if (c && used < WORDS)
        big[used++] = (U16)c;
}

static U16 bigDiv(U16 d)
{
    unsigned long r = 0;
    for (int i = used - 1; i >= 0; --i) {
        r = r << 16 | big[i];
        big[i] = (U16)(r / d);
        r %= d;
    }
    while (used && !big[used - 1])
        --used;
    return (U16)r;
}

/* big x 2^(16 n) */
static void bigShift(int n)
{
    if (!used)
        return;
    memmove(big + n, big, used * sizeof(U16));
    memset(big, 0, n * sizeof(U16));
    used += n;
}

/* n = big x 2^e; lost: big was a little more */
static void bigNumber(Number &n, int e, bool lost)
{
    n.m = 0;
    n.e = 0;
    if (!used)
        return;
    int i, low = used - 4;
    for (i = used - 1; i >= low; --i)
        n.m = n.m << 16 | (i >= 0 ? big[i] : 0);
    n.e = e + low * 16;
    U16 next = low > 0 ? big[low - 1] : 0;
    for (i = low - 2; i >= 0; --i)
        if (big[i])
            lost = true;
    while (!(n.m >> 63)) {
        n.m = n.m << 1 | (next >> 15);
        next <<= 1;
        --n.e;
    }
    if (lost || next)
        n.m |= 1;
}

/* n x 2^-s for a value m, rounded to even */
static U64 shifted(U64 m, int s)
{
    if (s <= 0)
        return m;
    if (s > 64)
        return 0;
    U64 half = (U64)1 << (s - 1);
    U64 rest = s == 64 ? m : m & (((U64)1 << s) - 1);
    U64 q = s == 64 ? 0 : m >> s;
    if (rest > half || (rest == half && (q & 1)))
        ++q;
    return q;
}

/* ------------------------------------------------------------------ */

static U64 load(const U8 *b, int size)
{
    U64 v = 0;
    while (size--)
        v = v << 8 | b[size];
    return v;
}

static void store(U8 *b, int size, U64 v)
{
    for (; size--; v >>= 8)
        *b++ = (U8)v;
}

static int sizeOf(int base)
{
    return base == TB_INTEGER ? 2 : base == TB_LONG || base == TB_SINGLE ? 4
                                                                         : 8;
}

/* A whole number in size bytes: its sign, and its size */
static U64 whole(const U8 *b, int size, bool &neg)
{
    U64 v = load(b, size);
    neg = (b[size - 1] & 0x80) != 0;
    if (neg) {
        v = 0 - v;
        if (size < 8)
            v &= ((U64)1 << size * 8) - 1;
    }
    return v;
}

/* v x 2^e, without the 64-bit shifts, which are slow on a 8086: conditions
   are evaluated again and again */
static void small(Number &n, unsigned long v, int e)
{
    n.m = 0;
    n.e = 0;
    if (!v)
        return;
    while (!(v >> 24)) {
        v <<= 8;
        e -= 8;
    }
    while (!(v & 0x80000000UL)) {
        v <<= 1;
        --e;
    }
    n.m = (U64)v << 32;
    n.e = e - 32;
}

void toNumber(int base, const U8 *bytes, Number &n)
{
    n.special = false;
    if (base == TB_INTEGER || base == TB_LONG) {
        unsigned long v = bytes[0] | (unsigned)bytes[1] << 8;
        if (base == TB_LONG)
            v |= (unsigned long)(bytes[2] | (unsigned)bytes[3] << 8) << 16;
        else if (v & 0x8000U)
            v |= 0xFFFF0000UL;
        n.neg = (v & 0x80000000UL) != 0;
        small(n, n.neg ? (0 - v) & 0xFFFFFFFFUL : v, 0);
        return;
    }
    if (base == TB_SINGLE) {
        unsigned long v = bytes[0] | (unsigned)bytes[1] << 8 |
                          (unsigned long)(bytes[2] | (unsigned)bytes[3] << 8)
                              << 16;
        int x = (int)(v >> 23) & 255;
        if (x != 255) {
            n.neg = (bytes[3] & 0x80) != 0;
            v &= 0x7FFFFFUL;
            if (x)
                v |= 0x800000UL;
            else
                x = 1;
            small(n, v, x - 127 - 23);
            return;
        }
    }
    if (base == TB_SINGLE || base == TB_DOUBLE) {
        int p = base == TB_SINGLE ? 23 : 52;
        int max = base == TB_SINGLE ? 255 : 2047;
        U64 v = load(bytes, sizeOf(base));
        int x = (int)(v >> p) & max;
        n.neg = (bytes[sizeOf(base) - 1] & 0x80) != 0;
        n.special = x == max;
        v &= ((U64)1 << p) - 1;
        if (x)
            v |= (U64)1 << p;
        else
            x = 1;
        bigSet(v);
        bigNumber(n, x - max / 2 - p, false);
        return;
    }
    bigSet(whole(bytes, sizeOf(base), n.neg));
    if (base == TB_CURRENCY) {
        bigShift(5);
        bool lost = bigDiv(10000) != 0;
        bigNumber(n, -80, lost);
    } else {
        bigNumber(n, 0, false);
    }
}

bool fromNumber(const Number &n, int base, U8 *bytes)
{
    int size = sizeOf(base);
    if ((base == TB_INTEGER || base == TB_LONG) && !n.special &&
        n.e >= -63 && n.e <= -32 && !(n.m & 0xFFFFFFFFUL)) {
        /* the same as below, with 32 bits */
        unsigned long v = (unsigned long)(n.m >> 32);
        int s = -32 - n.e;
        if (s) {
            unsigned long half = 1UL << (s - 1);
            unsigned long rest = v & ((half << 1) - 1);
            v >>= s;
            if (rest > half || (rest == half && (v & 1)))
                ++v;
        }
        unsigned long top = base == TB_INTEGER ? 0x8000UL : 0x80000000UL;
        if (v > top || (v == top && !n.neg))
            return false;
        if (n.neg)
            v = 0 - v;
        for (; size--; v >>= 8)
            *bytes++ = (U8)v;
        return true;
    }
    if (n.special && base != TB_SINGLE && base != TB_DOUBLE)
        return false;
    if (base == TB_SINGLE || base == TB_DOUBLE) {
        int p = base == TB_SINGLE ? 24 : 53;
        int max = base == TB_SINGLE ? 255 : 2047;
        U64 v = 0;
        if (n.special) {
            v = (U64)max << (p - 1);
            if (n.m << 1)               /* a NaN: only its kind is kept */
                v |= (U64)1 << (p - 2);
        } else if (n.m) {
            int x = n.e + 63 + max / 2; /* the exponent as it is stored */
            int s = 64 - p;
            if (x < 1) {
                s += 1 - x;
                x = 1;
            }
            v = shifted(n.m, s);
            /* (the high bit of v adds 1 to the exponent) */
            v += (U64)(x - 1) << (p - 1);
            if ((v >> (p - 1)) >= (U64)max)
                return false;
        }
        if (n.neg)
            v |= (U64)1 << (size * 8 - 1);
        store(bytes, size, v);
        return true;
    }
    Number q = n;
    if (base == TB_CURRENCY) {
        bigSet(n.m);
        bigMul(10000, 0);
        bigNumber(q, n.e, false);
    }
    if (q.m && q.e > 0)
        return false;
    U64 v = shifted(q.m, -q.e);
    U64 top = (U64)1 << (size * 8 - 1);
    if (v > top || (v == top && !q.neg))
        return false;
    store(bytes, size, q.neg ? 0 - v : v);
    return true;
}

/* ------------------------------------------------------------------ */
/* Text */

/* The digits of big, the first one first: their number */
static int bigDigits()
{
    int n = 0, i;
    while (used) {
        U16 r = bigDiv(10000);
        for (i = 0; i < 4; ++i, r /= 10)
            digits[n++] = (char)('0' + r % 10);
    }
    while (n && digits[n - 1] == '0')
        --n;
    for (i = 0; i < n / 2; ++i) {
        char c = digits[i];
        digits[i] = digits[n - 1 - i];
        digits[n - 1 - i] = c;
    }
    return n;
}

/* As the runtime's fmt_float(): fixed notation when the digits fit */
static void floatText(const Number &v, int prec, char letter, char *p)
{
    int i, e = v.e, nd, ie;
    U64 m = v.m;
    if (!m) {
        strcpy(p, "0");
        return;
    }
    while (!(m & 1)) {
        m >>= 1;
        ++e;
    }
    bigSet(m);
    ie = 0;
    if (e < 0) {                        /* m x 5^-e / 10^-e */
        ie = e;
        for (i = -e; i >= 6; i -= 6)
            bigMul(15625, 0);
        for (; i > 0; --i)
            bigMul(5, 0);
    } else {
        for (i = e; i >= 15; i -= 15)
            bigMul(0x8000, 0);
        bigMul((U16)(1 << i), 0);
    }
    nd = bigDigits();
    ie += nd;                           /* 0.d1d2... x 10^ie */
    if (nd > prec) {
        bool up = digits[prec] >= '5';
        nd = prec;
        for (i = prec - 1; up && i >= 0; --i) {
            up = digits[i] == '9';
            digits[i] = up ? '0' : (char)(digits[i] + 1);
        }
        if (up) {
            digits[0] = '1';
            ++ie;
        }
    }
    while (nd > 1 && digits[nd - 1] == '0')
        --nd;
    if (ie > prec || (ie <= 0 && nd - ie > prec)) {
        *p++ = digits[0];
        if (nd > 1) {
            *p++ = '.';
            for (i = 1; i < nd; ++i)
                *p++ = digits[i];
        }
        *p++ = letter;
        i = ie - 1;
        *p++ = i < 0 ? '-' : '+';
        if (i < 0)
            i = -i;
        if (i >= 100)
            *p++ = (char)('0' + i / 100);
        *p++ = (char)('0' + i / 10 % 10);
        *p++ = (char)('0' + i % 10);
    } else {
        for (i = 0; i < ie; ++i)
            *p++ = i < nd ? digits[i] : '0';
        if (nd > ie) {
            *p++ = '.';
            for (i = ie; i < nd; ++i)
                *p++ = i < 0 ? '0' : digits[i];
        }
    }
    *p = '\0';
}

void numberText(int base, const U8 *bytes, char *buf)
{
    Number n;
    if (base == TB_SINGLE || base == TB_DOUBLE) {
        toNumber(base, bytes, n);
        if (n.neg)
            *buf++ = '-';
        if (n.special)
            strcpy(buf, !(n.m << 1) ? "1.#INF"
                      : n.neg && !(n.m << 2) ? "1.#IND" : "1.#QNAN");
        else
            floatText(n, base == TB_SINGLE ? 7 : 15,
                      base == TB_SINGLE ? 'E' : 'D', buf);
        return;
    }
    bool neg;
    bigSet(whole(bytes, sizeOf(base), neg));
    if (neg)
        *buf++ = '-';
    int nd = bigDigits(), point = nd, i;
    if (base == TB_CURRENCY) {
        point = nd - 4;
        while (nd > 0 && nd > point && digits[nd - 1] == '0')
            --nd;
    }
    if (!nd)
        *buf++ = '0';
    for (i = 0; i < point; ++i)
        *buf++ = digits[i];
    if (nd > point && nd) {
        *buf++ = '.';
        for (i = point; i < nd; ++i)
            *buf++ = i < 0 ? '0' : digits[i];
    }
    *buf = '\0';
}

static int hexDigit(char c)
{
    return c >= '0' && c <= '9' ? c - '0'
         : c >= 'A' && c <= 'F' ? c - 'A' + 10
         : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 99;
}

const char *readNumber(const char *p, const char **end, int base, U8 *bytes)
{
    static const char overflow[] = "Overflow", bad[] = "Not a number";
    Number n;
    n.neg = false;
    n.special = false;
    if (*p == '-' || *p == '+')
        n.neg = *p++ == '-';
    while (*p == ' ')
        ++p;
    if (*p == '&') {
        int radix = 8;
        unsigned long v = 0;
        ++p;
        if (*p == 'H' || *p == 'h')
            radix = 16, ++p;
        else if (*p == 'O' || *p == 'o')
            ++p;
        if (hexDigit(*p) >= radix)
            return bad;
        for (; hexDigit(*p) < radix; ++p) {
            if (v >> (radix == 16 ? 28 : 29))
                return overflow;
            v = v * radix + hexDigit(*p);
        }
        /* 16 bits are an INTEGER, unless & follows */
        bool isLong = v > 0xFFFFUL || *p == '&';
        if (*p == '&' || *p == '%')
            ++p;
        U8 b[4];
        bool neg = n.neg;
        store(b, 4, v);
        toNumber(isLong ? TB_LONG : TB_INTEGER, b, n);
        n.neg = n.neg != neg;
    } else {
        int x = 0, xs = 0, any = 0;
        bool point = false, lost = false;
        used = 0;
        for (;; ++p) {
            if (*p == '.' && !point) {
                point = true;
                continue;
            }
            if (*p < '0' || *p > '9')
                break;
            any = 1;
            if (used < 10) {
                if (!used && *p != '0')
                    big[used++] = 0;
                bigMul(10, (U16)(*p - '0'));
                x -= point;
            } else {                    /* over 40 digits */
                lost = lost || *p != '0';
                x += !point;
            }
        }
        if (!any)
            return bad;
        if (*p == 'E' || *p == 'e' || *p == 'D' || *p == 'd') {
            bool neg = false;
            ++p;
            if (*p == '-' || *p == '+')
                neg = *p++ == '-';
            for (; *p >= '0' && *p <= '9'; ++p)
                if (xs < 1000)
                    xs = xs * 10 + (*p - '0');
            x += neg ? -xs : xs;
        }
        if (*p && strchr("%&!#@", *p))
            ++p;
        if (used && x > 330)
            return overflow;
        if (x < -400)
            used = 0;
        int e = 0;
        if (used) {
            /* a CURRENCY is rounded in base 10 */
            if (base == TB_CURRENCY)
                x += 4;
            for (; x > 0; --x)
                bigMul(10, 0);
            if (x < 0) {
                int s = (-x * 10 / 3 + 64) / 16 + 1;
                bigShift(s);
                e = -16 * s;
                for (; x <= -4; x += 4)
                    lost = bigDiv(10000) != 0 || lost;
                for (; x < 0; ++x)
                    lost = bigDiv(10) != 0 || lost;
            }
        }
        bool neg = n.neg;
        bigNumber(n, e, lost);
        n.neg = neg;
        if (base == TB_CURRENCY) {
            U64 v;
            if (n.m && n.e > 0)
                return overflow;
            v = shifted(n.m, -n.e);
            if (v >> 63)
                return overflow;
            store(bytes, 8, neg ? 0 - v : v);
            *end = p;
            return 0;
        }
    }
    *end = p;
    return fromNumber(n, base, bytes) ? 0 : overflow;
}

/* ------------------------------------------------------------------ */
/* Arithmetic */

static const U64 HIGH = (U64)1 << 63;

/* (hi, lo) x 2^e, lo being below 1; hi is not 0 */
static void rounded(U64 hi, U64 lo, int e, Number &r)
{
    while (!(hi & HIGH)) {
        hi = hi << 1 | lo >> 63;
        lo <<= 1;
        --e;
    }
    if (lo > HIGH || (lo == HIGH && (hi & 1)))
        if (++hi == 0) {
            hi = HIGH;
            ++e;
        }
    r.m = hi;
    r.e = e;
}

static void setZero(Number &r)
{
    r.neg = r.special = false;
    r.m = 0;
    r.e = 0;
}

void addNumbers(const Number &x, const Number &y, Number &r)
{
    bool swap = !x.m || (y.m && (y.e > x.e || (y.e == x.e && y.m > x.m)));
    const Number a = swap ? y : x, b = swap ? x : y;    /* |a| >= |b| */
    r = a;
    if (!b.m) {
        if (!a.m)
            setZero(r);
        return;
    }
    int d = a.e - b.e;
    U64 hi = 0, lo;
    if (d == 0) {
        hi = b.m;
        lo = 0;
    } else if (d < 64) {
        hi = b.m >> d;
        lo = b.m << (64 - d);
    } else {
        lo = d == 64 ? b.m : 1;
    }
    if (d > 64 && d < 128)
        lo |= b.m >> (d - 64);
    if (a.neg == b.neg) {
        hi += a.m;
        if (hi < a.m) {
            lo = lo >> 1 | (lo & 1) | hi << 63;
            hi = hi >> 1 | HIGH;
            ++r.e;
        }
    } else {
        hi = a.m - hi - (lo != 0);
        lo = 0 - lo;
        if (!hi) {
            if (!lo) {
                setZero(r);
                return;
            }
            hi = lo;
            lo = 0;
            r.e -= 64;
        }
    }
    rounded(hi, lo, r.e, r);
}

void mulNumbers(const Number &a, const Number &b, Number &r)
{
    if (!a.m || !b.m) {
        setZero(r);
        return;
    }
    U64 al = a.m & 0xFFFFFFFFUL, ah = a.m >> 32;
    U64 bl = b.m & 0xFFFFFFFFUL, bh = b.m >> 32;
    U64 low = al * bl, x = ah * bl, y = al * bh;
    U64 mid = (low >> 32) + (x & 0xFFFFFFFFUL) + (y & 0xFFFFFFFFUL);
    int e = a.e + b.e + 64;
    r.neg = a.neg != b.neg;
    r.special = false;
    rounded(ah * bh + (x >> 32) + (y >> 32) + (mid >> 32),
            mid << 32 | (low & 0xFFFFFFFFUL), e, r);
}

void divNumbers(const Number &a, const Number &b, Number &r)
{
    if (!a.m) {
        setZero(r);
        return;
    }
    U64 rem = a.m, q = 0, by = b.m;
    int bits = 64, e = a.e - b.e;
    if (rem >= by) {
        rem -= by;
        q = 1;
        bits = 63;
    }
    e -= bits;
    while (bits--) {
        bool c = (rem & HIGH) != 0;
        rem <<= 1;
        q <<= 1;
        if (c || rem >= by) {
            rem -= by;
            q |= 1;
        }
    }
    r.neg = a.neg != b.neg;
    r.special = false;
    /* the rest, compared with a half */
    U64 other = by - rem;
    rounded(q, !rem ? 0 : rem > other ? HIGH + 1 : rem == other ? HIGH : 1,
            e, r);
}

void sqrtNumber(const Number &a, Number &r)
{
    U64 root = 0, rem = 0, from = a.m;
    unsigned top = 0;                   /* above rem */
    int e = a.e, i;
    if (!a.m) {
        setZero(r);
        return;
    }
    /* from x 2^64 (or 2^63) has a root of 64 bits */
    bool odd = (e & 1) != 0;
    e -= odd ? 63 : 64;
    for (i = 0; i < 64; ++i) {
        unsigned two;
        if (!odd) {
            two = (unsigned)(from >> 62);
            from <<= 2;
        } else if (i == 0) {
            two = (unsigned)(from >> 63);
            from <<= 1;
        } else {
            two = (unsigned)(from >> 62);
            from <<= 2;
        }
        top = top << 2 | (unsigned)(rem >> 62);
        rem = rem << 2 | two;
        unsigned ttop = (unsigned)(root >> 62);
        U64 t = root << 2 | 1;
        root <<= 1;
        if (top > ttop || (top == ttop && rem >= t)) {
            top -= ttop + (rem < t);
            rem -= t;
            root |= 1;
        }
    }
    r.neg = r.special = false;
    /* (a rest above the root is above a half; a half is not possible) */
    rounded(root, top || rem > root ? HIGH + 1 : rem ? 1 : 0, e / 2, r);
}

int compareNumbers(const Number &a, const Number &b)
{
    int r;
    if (!a.m || !b.m) {
        if (!a.m && !b.m)
            return 0;
        return (a.m ? a.neg : !b.neg) ? -1 : 1;
    }
    if (a.neg != b.neg)
        return a.neg ? -1 : 1;
    r = a.e != b.e ? (a.e < b.e ? -1 : 1)
      : a.m != b.m ? (a.m < b.m ? -1 : 1) : 0;
    return a.neg ? -r : r;
}

void setNumber(Number &n, long v)
{
    U8 b[4];
    store(b, 4, (U64)(__int64)v);
    n.special = false;
    toNumber(TB_LONG, b, n);
}

void wholeNumber(Number &n, bool down)
{
    if (n.special || !n.m || n.e >= 0)
        return;
    bool neg = n.neg, lost = true;
    if (n.e <= -64) {
        setZero(n);
    } else {
        U64 mask = ((U64)1 << -n.e) - 1;
        lost = (n.m & mask) != 0;
        n.m &= ~mask;
    }
    if (down && neg && lost) {
        Number one;
        setNumber(one, -1);
        addNumbers(n, one, n);
    }
}

void toExtended(const Number &n, U8 *b)
{
    int x = n.special ? 0x7FFF : n.m ? n.e + 63 + 0x3FFF : 0;
    store(b, 8, n.m);
    b[8] = (U8)x;
    b[9] = (U8)(x >> 8 | (n.neg ? 0x80 : 0));
}

void fromExtended(const U8 *b, Number &n)
{
    int x = (b[9] & 0x7F) << 8 | b[8];
    n.neg = (b[9] & 0x80) != 0;
    n.special = x == 0x7FFF;
    n.m = load(b, 8);
    n.e = x - 0x3FFF - 63;
    if (!(n.m & HIGH))                  /* 0, or far too small */
        setZero(n);
}

} // namespace b16
