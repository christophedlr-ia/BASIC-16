#include "lexer.h"

namespace b16 {

static bool isLetter(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static bool isDigit(char c)
{
    return c >= '0' && c <= '9';
}

/* BC 7.1 accepts control characters as blanks. */
static bool isBlank(char c)
{
    return (unsigned char)c <= ' ';
}

static int digitValue(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return 99;
}

static bool isNumSuffix(char c)
{
    return c == '%' || c == '&' || c == '!' || c == '#' || c == '@';
}

/* Two's complement wrap of a 16-bit pattern. */
static long wrap16(unsigned long v)
{
    return v >= 0x8000UL ? (long)v - 0x10000L : (long)v;
}

/* Two's complement wrap of a 32-bit pattern, without overflow. */
static long wrap32(unsigned long v)
{
    return v >= 0x80000000UL ? -(long)(0xFFFFFFFFUL - v) - 1 : (long)v;
}

Lexer::Lexer(Source &src, Diag &diag)
    : src_(&src), diag_(diag), nInc_(0), marked_(false), markInc_(0), markPos_(0), markLine_(0), state_(NEED_LINE), bol_(true), physLine_(0),
      len_(0), pos_(0), segCount_(0), hasAhead_(false)
{
    buf_[0] = '\0';
    cur_.kind = T_EOL;
    cur_.keyword = KW_NONE;
    cur_.suffix = 0;
    cur_.ntype = NT_INTEGER;
    cur_.ival = 0;
    cur_.text = 0;
    cur_.len = 0;
    cur_.line = 0;
    cur_.col = 0;
    cur_.bol = false;
}

const Token &Lexer::next()
{
    if (hasAhead_) {
        cur_ = ahead_;
        hasAhead_ = false;
    } else {
        scan(cur_);
    }
    return cur_;
}

const Token &Lexer::peek()
{
    if (!hasAhead_) {
        scan(ahead_);
        hasAhead_ = true;
    }
    return ahead_;
}

void Lexer::rawStatement(const char **text, int *len)
{
    int start = pos_;
    bool quoted = false;
    if (state_ == IN_LINE) {
        while (pos_ < len_ && (quoted || buf_[pos_] != ':')) {
            if (buf_[pos_] == '"')
                quoted = !quoted;
            ++pos_;
        }
    }
    *text = buf_ + start;
    *len = pos_ - start;
}

Lexer::~Lexer()
{
    while (nInc_ > 0) {
        delete src_;
        --nInc_;
        src_ = inc_[nInc_].src;
        diag_.setFile(inc_[nInc_].diagFile);
    }
}

bool Lexer::pushSource(Source *src, const char *name)
{
    if (nInc_ == LEX_MAX_INCLUDE) {
        delete src;
        return false;
    }
    Included &i = inc_[nInc_++];
    i.src = src_;
    i.physLine = physLine_;
    i.diagFile = diag_.file();
    int n = 0;
    while (name[n] && n < LEX_NAME_SIZE - 1) {
        i.name[n] = name[n];
        ++n;
    }
    i.name[n] = '\0';
    src_ = src;
    physLine_ = 0;                      /* see readPhysical() */
    return true;
}

void Lexer::mark()
{
    marked_ = true;
    markInc_ = nInc_;
    markPos_ = src_->tell();
    markLine_ = physLine_;
}

void Lexer::rewind()
{
    while (nInc_ > markInc_) {
        delete src_;
        --nInc_;
        src_ = inc_[nInc_].src;
        diag_.setFile(inc_[nInc_].diagFile);
    }
    src_->seek(markPos_);
    physLine_ = markLine_;
    state_ = NEED_LINE;
    hasAhead_ = false;
    marked_ = false;
}

/* Reads a physical line, returning to the including file at the end of an
   $INCLUDE file. */
bool Lexer::readPhysical(char *buf, int size, int *len, bool *truncated)
{
    for (;;) {
        /* an $INCLUDE file starts: the line that names it is analyzed */
        if (nInc_ > 0 && physLine_ == 0)
            diag_.setFile(inc_[nInc_ - 1].name);
        if (src_->readLine(buf, size, len, truncated))
            return true;
        if (nInc_ == 0 || (marked_ && nInc_ == markInc_))
            return false;
        delete src_;
        --nInc_;
        src_ = inc_[nInc_].src;
        physLine_ = inc_[nInc_].physLine;
        diag_.setFile(inc_[nInc_].diagFile);
    }
}

bool Lexer::readLogicalLine()
{
    segCount_ = 0;
    len_ = 0;
    pos_ = 0;
    return appendPhysical(0);
}

/*
 * Reads the next physical line into buf_ at offset at (replacing what
 * follows). Returns false at end of file.
 */
bool Lexer::appendPhysical(int at)
{
    int len;
    bool truncated;
    if (!readPhysical(buf_ + at, LEX_BUF_SIZE - at, &len, &truncated))
        return false;
    ++physLine_;

    if (segCount_ == LEX_MAX_SEGMENTS) {
        /* Too many continuations: the last segment absorbs the error. */
        len_ = at;
        buf_[at] = '\0';
        report(at, D_LINE_TOO_LONG);
        return true;
    }
    seg_[segCount_].start = at;
    seg_[segCount_].line = physLine_;
    ++segCount_;

    if (len > LEX_PHYS_MAX || truncated) {
        len_ = at;
        buf_[at] = '\0';
        report(at, D_LINE_TOO_LONG);
    } else {
        len_ = at + len;
    }
    return true;
}

void Lexer::position(Token &t, int offset) const
{
    int i = segCount_ - 1;
    while (i > 0 && seg_[i].start > offset)
        --i;
    if (i < 0) {
        t.line = physLine_;
        t.col = 1;
        return;
    }
    t.line = seg_[i].line;
    t.col = offset - seg_[i].start + 1;
}

void Lexer::report(int offset, DiagCode code)
{
    Token t;
    position(t, offset);
    diag_.report(t.line, t.col, code);
}

void Lexer::scan(Token &t)
{
    t.keyword = KW_NONE;
    t.suffix = 0;
    t.ntype = NT_INTEGER;
    t.ival = 0;
    t.text = 0;
    t.len = 0;

    for (;;) {
        if (state_ == AT_EOF) {
            t.kind = T_EOF;
            t.line = physLine_;
            t.col = 1;
            t.bol = false;
            return;
        }
        if (state_ == NEED_LINE) {
            if (!readLogicalLine()) {
                state_ = AT_EOF;
                continue;
            }
            state_ = IN_LINE;
            bol_ = true;
        }

        while (pos_ < len_ && isBlank(buf_[pos_]))
            ++pos_;

        if (pos_ >= len_) {
            t.kind = T_EOL;
            position(t, pos_);
            t.bol = bol_;
            bol_ = false;
            state_ = NEED_LINE;
            return;
        }

        char c = buf_[pos_];
        if (c == '_') {
            /* Line continuation: the rest of this physical line is ignored. */
            buf_[pos_] = '\0';
            len_ = pos_;
            appendPhysical(pos_);
            continue;
        }

        position(t, pos_);
        t.bol = bol_;

        if (isLetter(c)) {
            scanIdent(t);
        } else if (isDigit(c) || (c == '.' && pos_ + 1 < len_ && isDigit(buf_[pos_ + 1]))) {
            scanNumber(t);
        } else if (c == '&') {
            /* BC reads a lone '&' as an octal constant without digits. */
            scanRadix(t);
        } else if (c == '"') {
            int start = ++pos_;
            while (pos_ < len_ && buf_[pos_] != '"')
                ++pos_;
            t.kind = T_STRING;
            t.text = buf_ + start;
            t.len = pos_ - start;
            if (pos_ < len_)
                ++pos_;             /* closing quote (optional at EOL) */
        } else if (c == '\'') {
            t.kind = T_COMMENT;
            t.text = buf_ + pos_ + 1;
            t.len = len_ - pos_ - 1;
            pos_ = len_;
        } else if (!scanSymbol(t)) {
            report(pos_, D_INVALID_CHAR);
            ++pos_;
            continue;
        }
        bol_ = false;
        return;
    }
}

void Lexer::scanIdent(Token &t)
{
    int start = pos_;
    int n = 0;
    while (pos_ < len_ && n < LEX_IDENT_MAX &&
           (isLetter(buf_[pos_]) || isDigit(buf_[pos_]) || buf_[pos_] == '.')) {
        ++pos_;
        ++n;
    }
    t.text = buf_ + start;

    char sfx = pos_ < len_ ? buf_[pos_] : '\0';
    bool hasSuffix = isNumSuffix(sfx) || sfx == '$';

    Keyword kw = KW_NONE;
    if (sfx == '$')
        kw = findKeyword(buf_ + start, n + 1);
    if (kw != KW_NONE) {
        ++pos_;
        ++n;
    } else {
        kw = findKeyword(buf_ + start, n);
        if (kw == KW_NONE) {
            t.kind = T_IDENT;
            t.len = n;
            if (hasSuffix) {
                t.suffix = sfx;
                ++pos_;
            }
            return;
        }
        /*
         * Checked with BC 7.1 on reserved word + suffix:
         *   $      makes an ordinary identifier (PRINT$, TYPE$, InP$);
         *   % !    Invalid character;
         *   # & @  left alone: # is a file number sign (PRINT#1), & starts
         *          an octal constant, @ is ignored.
         */
        if (sfx == '$') {
            t.kind = T_IDENT;
            t.len = n;
            t.suffix = sfx;
            ++pos_;
            return;
        }
        if (sfx == '%' || sfx == '!') {
            report(pos_, D_INVALID_CHAR);
            ++pos_;
        } else if (sfx == '@') {
            ++pos_;
        }
    }

    t.kind = T_KEYWORD;
    t.keyword = kw;
    t.len = n;

    if (kw == KW_REM) {
        t.kind = T_COMMENT;
        t.text = buf_ + pos_;
        t.len = len_ - pos_;
        pos_ = len_;
    }
}

/*
 * Except in a line number, BC 7.1 ignores blanks inside a decimal number:
 * "1 2 3" is 123, "1.5 2" is 1.52 and "1 E 2" is 100. The characters of the
 * number are copied together in place, over the blanks, so the token text
 * holds the number without them.
 */
int Lexer::skipNumBlanks(int p, bool merge) const
{
    if (merge)
        while (p < len_ && isBlank(buf_[p]))
            ++p;
    return p;
}

void Lexer::scanNumber(Token &t)
{
    bool merge = !t.bol;
    int start = pos_;
    int w = pos_;
    unsigned long v = 0;
    bool big = false;
    bool isFloat = false;
    bool dExponent = false;
    int sig = 0;
    int p;

    for (;;) {
        p = (w == start) ? pos_ : skipNumBlanks(pos_, merge);
        if (p >= len_ || !isDigit(buf_[p]))
            break;
        int d = buf_[p] - '0';
        if (sig || d)
            ++sig;
        if (!big) {
            if (v > (0x7FFFFFFFUL - d) / 10)
                big = true;
            else
                v = v * 10 + d;
        }
        buf_[w++] = buf_[p];
        pos_ = p + 1;
    }
    p = (w == start) ? pos_ : skipNumBlanks(pos_, merge);
    if (p < len_ && buf_[p] == '.') {
        isFloat = true;
        buf_[w++] = '.';
        pos_ = p + 1;
        for (;;) {
            p = skipNumBlanks(pos_, merge);
            if (p >= len_ || !isDigit(buf_[p]))
                break;
            if (sig || buf_[p] != '0')
                ++sig;
            buf_[w++] = buf_[p];
            pos_ = p + 1;
        }
    }
    p = skipNumBlanks(pos_, merge);
    if (p < len_) {
        char e = buf_[p];
        if (e == 'E' || e == 'e' || e == 'D' || e == 'd') {
            /* The exponent letter counts only if digits follow: "1E" is 1 E. */
            int q = skipNumBlanks(p + 1, merge);
            char sign = 0;
            if (q < len_ && (buf_[q] == '+' || buf_[q] == '-')) {
                sign = buf_[q];
                q = skipNumBlanks(q + 1, merge);
            }
            if (q < len_ && isDigit(buf_[q])) {
                isFloat = true;
                dExponent = (e == 'D' || e == 'd');
                buf_[w++] = e;
                if (sign)
                    buf_[w++] = sign;
                pos_ = q;
                for (;;) {
                    p = skipNumBlanks(pos_, merge);
                    if (p >= len_ || !isDigit(buf_[p]))
                        break;
                    buf_[w++] = buf_[p];
                    pos_ = p + 1;
                }
            }
        }
    }

    t.kind = T_NUMBER;
    t.text = buf_ + start;
    t.len = w - start;

    char sfx = pos_ < len_ ? buf_[pos_] : '\0';
    if (isNumSuffix(sfx)) {
        t.suffix = sfx;
        ++pos_;
    }

    switch (t.suffix) {
    case '%':
        t.ntype = NT_INTEGER;
        if (isFloat || big || v > 32767UL)
            report(pos_ - 1, D_ILLEGAL_TYPE_CHAR_NUM);
        else
            t.ival = (long)v;
        return;
    case '&':
        t.ntype = NT_LONG;
        if (isFloat || big)
            report(pos_ - 1, D_ILLEGAL_TYPE_CHAR_NUM);
        else
            t.ival = (long)v;
        return;
    case '!':
        t.ntype = NT_SINGLE;
        return;
    case '#':
        t.ntype = NT_DOUBLE;
        return;
    case '@':
        t.ntype = NT_CURRENCY;
        return;
    }

    if (!isFloat && !big) {
        t.ntype = v <= 32767UL ? NT_INTEGER : NT_LONG;
        t.ival = (long)v;
    } else if (dExponent || sig > 7) {
        t.ntype = NT_DOUBLE;
    } else {
        t.ntype = NT_SINGLE;
    }
}

void Lexer::scanRadix(Token &t)
{
    int start = pos_;
    unsigned base = 8;
    ++pos_;                                 /* '&' */
    char r = buf_[pos_];
    if (r == 'H' || r == 'h') {
        base = 16;
        ++pos_;
    } else if (r == 'O' || r == 'o') {
        ++pos_;
    }

    unsigned long v = 0;
    bool overflow = false;
    int digits = 0;
    while (pos_ < len_) {
        int d = digitValue(buf_[pos_]);
        if (d >= (int)base)
            break;
        if (v > (0xFFFFFFFFUL - d) / base)
            overflow = true;
        else
            v = v * base + d;
        ++digits;
        ++pos_;
    }

    t.kind = T_NUMBER;
    t.text = buf_ + start;
    t.len = pos_ - start;
    t.ntype = NT_INTEGER;

    char sfx = pos_ < len_ ? buf_[pos_] : '\0';
    if (isNumSuffix(sfx)) {
        t.suffix = sfx;
        ++pos_;
    }

    if (digits == 0 || overflow) {
        report(start, D_OVERFLOW_NUM);
        return;
    }
    switch (t.suffix) {
    case '&':
        t.ntype = NT_LONG;
        t.ival = wrap32(v);
        return;
    case '%':
        if (v > 0xFFFFUL)
            report(pos_ - 1, D_ILLEGAL_TYPE_CHAR_NUM);
        else
            t.ival = wrap16(v);
        return;
    case 0:
        if (v <= 0xFFFFUL) {
            t.ival = wrap16(v);
        } else {
            t.ntype = NT_LONG;
            t.ival = wrap32(v);
        }
        return;
    default:
        report(pos_ - 1, D_ILLEGAL_TYPE_CHAR_NUM);
        return;
    }
}

bool Lexer::scanSymbol(Token &t)
{
    char c = buf_[pos_];
    char n = pos_ + 1 < len_ ? buf_[pos_ + 1] : '\0';
    int size = 1;

    switch (c) {
    case '+': t.kind = T_PLUS; break;
    case '-': t.kind = T_MINUS; break;
    case '*': t.kind = T_STAR; break;
    case '/': t.kind = T_SLASH; break;
    case '\\': t.kind = T_BACKSLASH; break;
    case '^': t.kind = T_CARET; break;
    case '(': t.kind = T_LPAREN; break;
    case ')': t.kind = T_RPAREN; break;
    case ',': t.kind = T_COMMA; break;
    case ';': t.kind = T_SEMICOLON; break;
    case ':': t.kind = T_COLON; break;
    case '#': t.kind = T_HASH; break;
    case '.': t.kind = T_DOT; break;
    /* BC also accepts the reversed forms =< => >< */
    case '<':
        if (n == '=') { t.kind = T_LE; size = 2; }
        else if (n == '>') { t.kind = T_NE; size = 2; }
        else t.kind = T_LT;
        break;
    case '>':
        if (n == '=') { t.kind = T_GE; size = 2; }
        else if (n == '<') { t.kind = T_NE; size = 2; }
        else t.kind = T_GT;
        break;
    case '=':
        if (n == '<') { t.kind = T_LE; size = 2; }
        else if (n == '>') { t.kind = T_GE; size = 2; }
        else t.kind = T_EQ;
        break;
    default:
        return false;
    }
    t.text = buf_ + pos_;
    t.len = size;
    pos_ += size;
    return true;
}

const char *Lexer::kindName(TokKind k)
{
    static const char *const names[] = {
        "EOF", "EOL", "IDENT", "KEYWORD", "NUMBER", "STRING", "COMMENT",
        "+", "-", "*", "/", "\\", "^", "=", "<>", "<", "<=", ">", ">=",
        "(", ")", ",", ";", ":", "#", "."
    };
    return (k >= 0 && k <= T_DOT) ? names[k] : "?";
}

} // namespace b16
