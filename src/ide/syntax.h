/*
 * IDE16 - the kinds of words in a line of BASIC, for its colors. A line is
 * enough: nothing goes on from one line to the next.
 */
#ifndef B16_IDE_SYNTAX_H
#define B16_IDE_SYNTAX_H

namespace b16 {

enum TokenKind { TK_TEXT, TK_KEYWORD, TK_TYPE, TK_STRING, TK_NUMBER,
                 TK_COMMENT, TK_KINDS };

/* The word at s, of a line that begins at "line" and has n bytes from s:
   its length, more than 0. state: 0 at the beginning of the line */
int nextToken(const char *line, const char *s, int n, TokenKind &kind,
              int &state);

/* A letter, digit or _ ; also $ % & ! # @ at the end of a name */
bool isWordChar(char c);

} // namespace b16

#endif
