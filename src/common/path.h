/*
 * BASIC-16 - file name helpers (DOS and Unix separators are both accepted).
 */
#ifndef B16_PATH_H
#define B16_PATH_H

namespace b16 {

/* Pointer to the extension's '.' in the last path component, or 0. */
const char *findExt(const char *path);

/*
 * Copies path to out, replacing its extension with ext (".OBJ").
 * Returns false if out (of size bytes) is too small.
 */
bool replaceExt(const char *path, const char *ext, char *out, int size);

/* Copies path to out, adding ext only if path has no extension. */
bool defaultExt(const char *path, const char *ext, char *out, int size);

} // namespace b16

#endif
