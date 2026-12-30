/*
 * BASIC-16 - running another program (MAKE16, IDE16): 32-bit DOS and Unix.
 */
#ifndef B16_SPAWN_H
#define B16_SPAWN_H

namespace b16 {

/* Waits for its end: its exit code; -1: not found, -2: no memory. args: the
   name, the arguments, 0. A program without directory is looked for in
   PATH */
int runProgram(const char *path, char **args);

/* The current directory, and under DOS the current drive */
bool changeDirectory(const char *path);

} // namespace b16

#endif
