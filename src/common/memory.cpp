/*
 * BASIC-16 - a full memory (see memory.h).
 */
#include "memory.h"

#include <new.h>
#include <stdio.h>
#include <stdlib.h>

namespace b16 {

static const char *message = 0;

void outOfMemory()
{
    if (message) {
        printf("%s\n", message);
        fflush(stdout);
        exit(2);
    }
}

void memoryMessage(const char *line)
{
    message = line;
    set_new_handler(outOfMemory);
}

} // namespace b16
