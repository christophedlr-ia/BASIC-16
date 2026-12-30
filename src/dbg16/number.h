/*
 * DBG16 - numbers as text, and between the types of BASIC. Whole numbers
 * only are used to compute: the coprocessor belongs to the program that is
 * stopped, and may not be there. The conversions are exact (rounded once,
 * to even); the text is what PRINT writes, without its leading space.
 * Portable.
 */
#ifndef B16_NUMBER_H
#define B16_NUMBER_H

#include "srcmap.h"

namespace b16 {

typedef unsigned __int64 U64;

/* (-1 if neg) x m x 2^e; m has its high bit set, or is 0. The low bit of m
   is also set when something smaller was lost. */
struct Number {
    bool neg;
    U64 m;
    int e;
    bool special;                       /* an infinity or a NaN */
};

enum { NUMBER_TEXT = 40 };              /* room for any number, and a 0 */

/* bytes: a value of the type base (TB_INTEGER... TB_CURRENCY) in memory */
void numberText(int base, const U8 *bytes, char *buf);
void toNumber(int base, const U8 *bytes, Number &n);
/* False: overflow */
bool fromNumber(const Number &n, int base, U8 *bytes);
/* A BASIC literal (&H, &O, D or E exponent, type suffix), as a value of the
   type base; end: after it. 0, or an error message */
const char *readNumber(const char *text, const char **end, int base,
                       U8 *bytes);

} // namespace b16

#endif
