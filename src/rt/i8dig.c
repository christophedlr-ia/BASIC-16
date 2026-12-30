/*
 * BASIC-16 runtime: the digits of a DOUBLE for i8out.asm.
 */
#include "rt.h"

static struct {
    ushort sign;
    ushort count;
    int exp;
    char n;
    char digits[21];
} r;

#pragma aux (bcproc) i8_digits "*"
void *__far i8_digits(const void *v)
{
    int nd, ie, neg, i;
    num_digits(8, v, r.digits, &nd, &ie, &neg);
    while (nd > 0 && r.digits[nd - 1] == '0')
        --nd;
    for (i = nd; i < 17; ++i)
        r.digits[i] = '0';
    r.sign = nd && neg ? '-' : ' ';
    r.count = (ushort)nd;
    r.exp = nd ? ie : 0;
    r.n = (char)(nd ? nd : 1);
    return &r;
}
