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
