/*
 * BASIC-16 - platform layer.
 *
 * The tools build both as 16-bit DOS programs (wpp, large model) and as
 * Linux host programs (wpp386, -bt=linux). Everything that differs between
 * the two lives here.
 */
#ifndef B16_PLATFORM_H
#define B16_PLATFORM_H

#if defined(__LINUX__) || defined(__unix__)
#define B16_HOST_UNIX 1
#define B16_PATH_SEP '/'
#else
#define B16_HOST_DOS 1
#define B16_PATH_SEP '\\'
#endif

namespace b16 {

/* Case-insensitive ASCII comparison (DOS names and BASIC keywords). */
int stricmp_a(const char *a, const char *b);

/* True if c is a command-line switch prefix on this platform. */
bool isSwitchChar(char c);

} // namespace b16

#endif
