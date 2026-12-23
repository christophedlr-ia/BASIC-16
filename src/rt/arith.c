/*
 * BASIC-16 runtime: LONG multiplication and division.
 *
 * No overflow check, as in BC 7.1's runtime without /D: the product keeps
 * its low 32 bits. The divisor is pushed first.
 */
#include "rt.h"

#pragma aux (bcproc) B_MUI4 "B$MUI4"
long __far B_MUI4(long a, long b)
{
    return (long)((unsigned long)a * (unsigned long)b);
}

static long divide(long b, long a, int rem)
{
    if (!b)
        rt_error(E_DIVZERO);
    if (b == -1)                    /* -2147483648 \ -1 wraps */
        return rem ? 0 : (long)(0 - (unsigned long)a);
    return rem ? a % b : a / b;
}

#pragma aux (bcproc) B_DVI4 "B$DVI4"
long __far B_DVI4(long b, long a)
{
    return divide(b, a, 0);
}

#pragma aux (bcproc) B_RMI4 "B$RMI4"
long __far B_RMI4(long b, long a)
{
    return divide(b, a, 1);
}
