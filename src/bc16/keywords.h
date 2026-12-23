#ifndef B16_KEYWORDS_H
#define B16_KEYWORDS_H

namespace b16 {

enum Keyword {
    KW_NONE = 0,
#define KW(id, text) KW_##id,
#include "kwlist.h"
#undef KW
    KW_COUNT
};

/*
 * Looks up a reserved word. name need not be NUL-terminated (len chars)
 * and is case-insensitive. Returns KW_NONE if it is not reserved.
 */
Keyword findKeyword(const char *name, int len);

/* Upper-case spelling of a keyword ("LEFT$"). */
const char *keywordText(Keyword kw);

} // namespace b16

#endif
