/*
 * MAKE16 - what a source file depends on.
 */
#ifndef B16_SCAN_H
#define B16_SCAN_H

#include <stdio.h>

namespace b16 {

typedef unsigned long Sum;              /* CRC-32 */

Sum addSum(Sum s, const void *data, int n);

/* What was read of a source file and of its $INCLUDE files */
struct Scan {
    Sum sum;                            /* of all of them */
    bool needsE, needsX, needsV;        /* ON ERROR, RESUME [NEXT], ON event:
                                           switches that BC asks for */
    int files;
    char missing[80];                   /* an $INCLUDE file, or "" */
};

/* False: cannot be opened. include: read the $INCLUDE files too */
bool scanFile(const char *name, bool include, Scan &s);

/* One line (tests); the name of the file it includes, or "" */
void scanLine(const char *line, Scan &s, char *include, int size);

} // namespace b16

#endif
