/*
 * BASIC-16 - QBX lexer.
 *
 * Splits the source into tokens, logical line by logical line. The rules
 * follow what the real BC 7.1 accepts (see the wiki page "Lexical Rules"):
 *
 * - a physical line holds at most LEX_PHYS_MAX characters;
 * - '_' outside strings and comments continues the logical line on the next
 *   physical line, and the rest of its own physical line is ignored;
 * - identifiers: a letter, then letters, digits and '.', at most 40
 *   characters (a longer name is split into two tokens), then an optional
 *   type suffix % & ! # @ $;
 * - reserved words are case-insensitive; some include '$' (LEFT$); any
 *   other suffix after a reserved word is an invalid character;
 * - comments ('...' and REM ...) run to the end of the logical line and are
 *   returned as T_COMMENT, so the parser can read metacommands in them;
 * - a string may be left unterminated at the end of the line;
 * - blanks inside a decimal number are ignored, except in a line number
 *   ("1 2" is 12); the token text is the number without them.
 *
 * Token text points into the lexer's line buffer: it stays valid until the
 * token following the end of its line (T_EOL) is fetched with next() or
 * peek(). Copy what must be kept longer.
 */
#ifndef B16_LEXER_H
#define B16_LEXER_H

#include "diag.h"
#include "keywords.h"
#include "source.h"

namespace b16 {

enum {
    LEX_PHYS_MAX = 253,     /* longest physical line accepted by BC 7.1 */
    LEX_BUF_SIZE = 1024,    /* logical line, continuations included */
    LEX_MAX_SEGMENTS = 16,  /* physical lines in one logical line */
    LEX_IDENT_MAX = 40,
    LEX_MAX_INCLUDE = 8,    /* nested $INCLUDE files */
    LEX_NAME_SIZE = 128
};

enum TokKind {
    T_EOF,
    T_EOL,
    T_IDENT,      /* text/len: name without suffix; suffix */
    T_KEYWORD,    /* keyword; text/len as written */
    T_NUMBER,     /* ntype; ival (integer, long) or text/len (others) */
    T_STRING,     /* text/len: characters between the quotes */
    T_COMMENT,    /* text/len: after ' or REM; keyword is KW_REM for REM */
    T_PLUS, T_MINUS, T_STAR, T_SLASH, T_BACKSLASH, T_CARET,
    T_EQ, T_NE, T_LT, T_LE, T_GT, T_GE,
    T_LPAREN, T_RPAREN, T_COMMA, T_SEMICOLON, T_COLON, T_HASH, T_DOT
};

enum NumType { NT_INTEGER, NT_LONG, NT_SINGLE, NT_DOUBLE, NT_CURRENCY };

struct Token {
    TokKind kind;
    Keyword keyword;
    char suffix;        /* type suffix character, or 0 */
    NumType ntype;
    long ival;
    const char *text;
    int len;
    int line;           /* physical line, from 1 */
    int col;            /* column, from 1 */
    bool bol;           /* first token of its logical line */
};

class Lexer {
public:
    Lexer(Source &src, Diag &diag);
    ~Lexer();

    /* Advances to the next token and returns it. */
    const Token &next();
    /* Returns the token after the current one without consuming it. */
    const Token &peek();
    const Token &current() const { return cur_; }

    /*
     * For DATA: returns the raw text that follows the current token, up to
     * a ':' outside quotes or the end of the line, and skips it. The text
     * stays valid like token text. Must not be called after peek().
     */
    void rawStatement(const char **text, int *len);

    /*
     * $INCLUDE: reads src before the rest of the current source, from the
     * next line on. The lexer owns src and deletes it at its end. name is
     * copied and given to Diag while src is read. Returns false (and
     * deletes src) when too many files are nested.
     */
    bool pushSource(Source *src, const char *name);
    int includeDepth() const { return nInc_; }

    /*
     * mark(), at the end of a line, notes the place of the next one, and
     * rewind(), at the end of a later line, goes back there. In between,
     * the source of the mark ends the input (T_EOF).
     */
    void mark();
    void rewind();

    static const char *kindName(TokKind k);

private:
    Lexer(const Lexer &);
    Lexer &operator=(const Lexer &);

    enum State { NEED_LINE, IN_LINE, AT_EOF };

    struct Segment {
        int start;      /* offset in buf_ */
        int line;       /* physical line number */
    };

    struct Included {
        Source *src;           /* the source that was interrupted */
        int physLine;
        const char *diagFile;
        char name[LEX_NAME_SIZE];
    };

    void scan(Token &t);
    bool readPhysical(char *buf, int size, int *len, bool *truncated);
    bool readLogicalLine();
    bool appendPhysical(int at);
    void position(Token &t, int offset) const;
    void report(int offset, DiagCode code);

    void scanIdent(Token &t);
    void scanNumber(Token &t);
    int skipNumBlanks(int p, bool merge) const;
    void scanRadix(Token &t);
    bool scanSymbol(Token &t);

    Source *src_;
    Diag &diag_;
    Included inc_[LEX_MAX_INCLUDE];
    int nInc_;
    bool marked_;
    int markInc_;
    long markPos_;
    int markLine_;
    State state_;
    bool bol_;
    int physLine_;

    char buf_[LEX_BUF_SIZE];
    int len_;
    int pos_;
    Segment seg_[LEX_MAX_SEGMENTS];
    int segCount_;

    Token cur_;
    Token ahead_;
    bool hasAhead_;
};

} // namespace b16

#endif
