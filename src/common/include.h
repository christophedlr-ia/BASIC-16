/*
 * BASIC-16 - where $INCLUDE files are found: BC16 and MAKE16 must agree.
 */
#ifndef B16_INCLUDE_H
#define B16_INCLUDE_H

#include <stdio.h>

namespace b16 {

/* As named, then in each directory of the INCLUDE environment variable
   (';'-separated), as BC 7.1 does. On a Unix host, also in upper, then in
   lower case. 0: not found */
FILE *openInclude(const char *name);

} // namespace b16

#endif
