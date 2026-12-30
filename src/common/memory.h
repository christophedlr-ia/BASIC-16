/*
 * BASIC-16 - what the tools do when the memory is full.
 */
#ifndef B16_MEMORY_H
#define B16_MEMORY_H

namespace b16 {

/* From now on, a "new" that fails, or outOfMemory(), prints this line and
   ends the program with the exit code 2 */
void memoryMessage(const char *line);

/* Does not return, unless there is no message (the unit tests) */
void outOfMemory();

} // namespace b16

#endif
