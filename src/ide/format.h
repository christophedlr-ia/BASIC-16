/*
 * IDE16 - what is done to a line of BASIC when the cursor leaves it: its
 * words and blanks put in order, and its syntax checked by the compiler's
 * own parser. The meaning never changes: the compiler's lexer must read the
 * same words before and after, or the line is left as it is.
 */
#ifndef B16_IDE_FORMAT_H
#define B16_IDE_FORMAT_H

#include "text.h"

namespace b16 {

enum { LINE_ROOM = 256 };               /* BC reads 253 characters */

/* The lines that "_" joins to this one */
void joinedLines(const Text &t, int line, int &first, int &last);

/* Reserved words in capitals, blanks around operators and after commas; no
   blank is taken away. False: nothing to change. out: LINE_ROOM bytes */
bool formatLine(const Text &t, int line, char *out, int &n);

/* An error of syntax in this line and those joined to it, whatever is
   around it; 0: none was found. at, col: where, from 0 */
const char *checkLine(const Text &t, int line, int &at, int &col);

} // namespace b16

#endif
