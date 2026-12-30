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

/* bytes: a value of the type base (TB_INTEGER... TB_CURRENCY) in memory.
   TB_NONE: a whole number of 8 bytes, such as a CURRENCY x 10000 */
void numberText(int base, const U8 *bytes, char *buf);
void toNumber(int base, const U8 *bytes, Number &n);
/* False: overflow */
bool fromNumber(const Number &n, int base, U8 *bytes);
/* A BASIC literal (&H, &O, D or E exponent, type suffix), as a value of the
   type base; end: after it. 0, or an error message */
const char *readNumber(const char *text, const char **end, int base,
                       U8 *bytes);

/* The operations of the coprocessor: rounded to 64 bits, to even. The
   operands are not special; r may be one of them. */
void addNumbers(const Number &a, const Number &b, Number &r);
void mulNumbers(const Number &a, const Number &b, Number &r);
void divNumbers(const Number &a, const Number &b, Number &r); /* b not 0 */
void sqrtNumber(const Number &a, Number &r);            /* a not negative */
/* -1, 0 or 1 */
int compareNumbers(const Number &a, const Number &b);
/* FIX, or INT (down) */
void wholeNumber(Number &n, bool down);
void setNumber(Number &n, long v);
/* The 10 bytes of the coprocessor */
void toExtended(const Number &n, U8 *bytes);
void fromExtended(const U8 *bytes, Number &n);

} // namespace b16

#endif
