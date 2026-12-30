/* DBG16's numbers (src/dbg16/number.h) */
#include "test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/bc16/types.h"
#include "../../src/dbg16/number.h"

using namespace b16;

/* text -> a value of the type -> text */
static const char *turn(int base, const char *s)
{
    static char buf[NUMBER_TEXT];
    U8 b[8];
    const char *end = s, *err = readNumber(s, &end, base, b);
    if (err)
        return err;
    if (*end)
        return end;
    numberText(base, b, buf);
    return buf;
}

TEST(num_text)
{
    CHECK_STR(turn(TB_INTEGER, "-32768"), "-32768");
    CHECK_STR(turn(TB_INTEGER, "32768"), "Overflow");
    CHECK_STR(turn(TB_INTEGER, "&HFFFF"), "-1");
    CHECK_STR(turn(TB_LONG, "&HFFFF&"), "65535");
    CHECK_STR(turn(TB_LONG, "&HFFFFFFFF"), "-1");
    CHECK_STR(turn(TB_LONG, "&O17"), "15");
    CHECK_STR(turn(TB_LONG, "-2147483648"), "-2147483648");
    CHECK_STR(turn(TB_LONG, "2147483648"), "Overflow");
    /* to even, as BASIC */
    CHECK_STR(turn(TB_INTEGER, "2.5"), "2");
    CHECK_STR(turn(TB_INTEGER, "3.5"), "4");
    CHECK_STR(turn(TB_INTEGER, "2.5000000000000000000000001"), "3");
    CHECK_STR(turn(TB_INTEGER, "0"), "0");
    /* as PRINT writes them */
    CHECK_STR(turn(TB_SINGLE, "0.1"), ".1");
    CHECK_STR(turn(TB_SINGLE, "-1234567"), "-1234567");
    CHECK_STR(turn(TB_SINGLE, "12345678"), "1.234568E+07");
    CHECK_STR(turn(TB_SINGLE, ".0001234"), ".0001234");
    CHECK_STR(turn(TB_SINGLE, "1.234567E-5"), "1.234567E-05");
    CHECK_STR(turn(TB_SINGLE, "1E39"), "Overflow");
    CHECK_STR(turn(TB_SINGLE, "3.402823E38"), "3.402823E+38");
    CHECK_STR(turn(TB_SINGLE, "1E-60"), "0");
    CHECK_STR(turn(TB_SINGLE, "9999999.9"), "1E+07");
    CHECK_STR(turn(TB_DOUBLE, "3.14159265358979#"), "3.14159265358979");
    CHECK_STR(turn(TB_DOUBLE, "1D300"), "1D+300");
    CHECK_STR(turn(TB_DOUBLE, "4.94065645841247D-324"),
              "4.94065645841247D-324");
    CHECK_STR(turn(TB_DOUBLE, "1D309"), "Overflow");
    CHECK_STR(turn(TB_DOUBLE, "123456789012345"), "123456789012345");
    CHECK_STR(turn(TB_CURRENCY, "-1.5@"), "-1.5");
    CHECK_STR(turn(TB_CURRENCY, ".0001"), ".0001");
    CHECK_STR(turn(TB_CURRENCY, "0.00015"), ".0002");
    CHECK_STR(turn(TB_CURRENCY, "0.00025"), ".0002");
    CHECK_STR(turn(TB_CURRENCY, "922337203685477.5807"),
              "922337203685477.5807");
    CHECK_STR(turn(TB_CURRENCY, "922337203685477.5808"), "Overflow");
    CHECK_STR(turn(TB_CURRENCY, "0"), "0");
    CHECK_STR(turn(TB_CURRENCY, "100"), "100");
    CHECK_STR(turn(TB_INTEGER, "x"), "Not a number");
}

/* Against the C library */
TEST(num_double)
{
    static const char *const list[] = {
        "0.1", "1.7976931348623157E308", "2.2250738585072014E-308",
        "2.2250738585072011E-308", "5E-324", "123456789.987654321",
        "9007199254740993", "1E23", "8.5E-40", "3.0000001", "1.17549435E-38",
        "16777217", "1.00000005960464477539", "7.0064923216240861E-46" };
    for (int i = 0; i < sizeof list / sizeof list[0]; ++i) {
        U8 b[8], c[8];
        const char *end;
        double d = strtod(list[i], 0);
        CHECK(readNumber(list[i], &end, TB_DOUBLE, b) == 0);
        CHECK(memcmp(b, &d, 8) == 0);
        Number n;
        toNumber(TB_DOUBLE, b, n);
        CHECK(fromNumber(n, TB_DOUBLE, c) && memcmp(b, c, 8) == 0);
        if (d < 3E38) {
            volatile float f = (float)d;
            float g = f;
            CHECK(fromNumber(n, TB_SINGLE, c));
            CHECK(memcmp(c, &g, 4) == 0);
        }
        if (d < 9E14 && d > 1E-4) {
            CHECK(fromNumber(n, TB_CURRENCY, c));
            __int64 q;
            memcpy(&q, c, 8);
            CHECK(q == (__int64)(d * 10000 + 0.5));
            /* and back: 15 digits are the same */
            toNumber(TB_CURRENCY, c, n);
            double h;
            CHECK(fromNumber(n, TB_DOUBLE, (U8 *)&h));
            CHECK(h == q / 10000.0);
        }
    }
}

/* A number from a double, and back */
static Number num(double d)
{
    Number n;
    toNumber(TB_DOUBLE, (const U8 *)&d, n);
    return n;
}

static double dbl(const Number &n)
{
    double d = -1;
    fromNumber(n, TB_DOUBLE, (U8 *)&d);
    return d;
}

static U64 seed = 12345;
static U64 next()
{
    seed = seed * ((U64)0x5851F42DUL << 32 | 0x4C957F2DUL) + 1013904223UL;
    return seed ^ seed >> 29;
}

/* Values whose exact results have few bits: compared with C's. The others:
   checked by their definition (a / b * b is a but for the last bit) */
TEST(num_arith)
{
    Number r;
    static const double v[] = { 0, 1, -1, .5, 3, -7, 1000000, 1E15, .1, -.3,
                                123456.789, 1E-20, -2E20, 65535, 4294967296.0 };
    enum { N = sizeof v / sizeof v[0] };
    for (int i = 0; i < N; ++i)
        for (int k = 0; k < N; ++k) {
            double a = v[i], b = v[k];
            volatile double c;
            c = a + b;
            addNumbers(num(a), num(b), r);
            CHECK(dbl(r) == c);
            c = a * b;
            mulNumbers(num(a), num(b), r);
            CHECK(dbl(r) == c);
            CHECK(compareNumbers(num(a), num(b)) ==
                  (a < b ? -1 : a > b ? 1 : 0));
            if (b != 0) {
                c = a / b;
                divNumbers(num(a), num(b), r);
                CHECK(dbl(r) == c);
            }
        }
    for (int j = 0; j < 300; ++j) {
        Number a, b, q, one;
        a.neg = (j & 1) != 0;
        b.neg = (j & 2) != 0;
        a.special = b.special = false;
        a.m = next() | (U64)1 << 63;
        b.m = next() | (U64)1 << 63;
        a.e = (int)(next() % 40) - 80;
        b.e = (int)(next() % 40) - 80;
        /* (a + b) - b: exact when nothing was lost */
        addNumbers(a, b, r);
        CHECK(r.m >> 63);
        divNumbers(a, b, q);
        mulNumbers(q, b, r);
        CHECK(r.neg == a.neg);
        b.neg = !a.neg;
        r.neg = a.neg;
        q = a;
        q.neg = !a.neg;
        addNumbers(r, q, r);            /* the error */
        CHECK(!r.m || r.e + 63 <= a.e + 1);
        /* the root of a square */
        a.neg = false;
        mulNumbers(a, a, r);
        sqrtNumber(r, q);
        CHECK(q.e == a.e && (q.m == a.m || q.m == a.m + 1 || q.m == a.m - 1));
        a.m &= ~(U64)0xFFFFFFFFUL;      /* 32 bits: exact */
        mulNumbers(a, a, r);
        sqrtNumber(r, q);
        CHECK(q.e == a.e && q.m == a.m);
        U8 x[10];
        toExtended(a, x);
        fromExtended(x, b);
        CHECK(b.m == a.m && b.e == a.e && !b.neg);
        setNumber(one, 1);
        addNumbers(a, one, r);
        CHECK(compareNumbers(a, r) <= 0);
    }
    sqrtNumber(num(2), r);
    CHECK(r.m == ((U64)0xB504F333UL << 32 | 0xF9DE6484UL));
    divNumbers(num(1), num(10), r);
    CHECK(r.m == ((U64)0xCCCCCCCCUL << 32 | 0xCCCCCCCDUL));
    static const double w[] = { 2.5, -2.5, -3, .25, -.25, 0, 1E300, -7.999 };
    static const double down[] = { 2, -3, -3, 0, -1, 0, 1E300, -8 };
    static const double fix[] = { 2, -2, -3, 0, 0, 0, 1E300, -7 };
    for (int z = 0; z < 8; ++z) {
        r = num(w[z]);
        wholeNumber(r, true);
        CHECK(dbl(r) == down[z]);
        r = num(w[z]);
        wholeNumber(r, false);
        CHECK(dbl(r) == fix[z]);
    }
}

/* The short ways of small numbers give what the long ones do */
TEST(num_small)
{
    static const long v[] = { 0, 1, -1, 2, 255, 256, 32767, -32768L, 65535,
                              70000, -70001, 2147483647L, -2147483647L - 1 };
    for (int i = 0; i < sizeof v / sizeof v[0]; ++i) {
        __int64 w = v[i];
        U8 a[8], b[8];
        Number n, k;
        setNumber(n, v[i]);
        toNumber(TB_NONE, (const U8 *)&w, k);
        CHECK(n.neg == k.neg && n.m == k.m && n.e == k.e && !n.special);
        CHECK(fromNumber(n, TB_LONG, a) && fromNumber(k, TB_NONE, b));
        CHECK(memcmp(a, b, 4) == 0);
        CHECK(fromNumber(n, TB_INTEGER, a) ==
              (v[i] >= -32768L && v[i] <= 32767));
        for (int d = 1; d < 9; ++d) {
            /* v / d, rounded to even: both ways, and C's */
            Number q, by;
            double x = (double)v[i] / (1 << d);
            CHECK(dbl(num(x)) == x);
            setNumber(by, 1L << d);
            divNumbers(n, by, q);
            CHECK(fromNumber(q, TB_LONG, a) && fromNumber(q, TB_NONE, b));
            CHECK(memcmp(a, b, 4) == 0);
        }
        float f = (float)v[i];
        toNumber(TB_SINGLE, (const U8 *)&f, n);
        CHECK(dbl(n) == (double)f);
    }
    static const U8 tiny[4] = { 1, 0, 0, 0 };   /* 2^-149 */
    Number t;
    toNumber(TB_SINGLE, tiny, t);
    CHECK(t.m == (U64)1 << 63 && t.e == -149 - 63);
}
