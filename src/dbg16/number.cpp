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

void toNumber(int base, const U8 *bytes, Number &n)
{
    n.special = false;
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

} // namespace b16
