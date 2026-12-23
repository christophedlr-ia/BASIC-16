/*
 * BASIC-16 - compiler diagnostics.
 *
 * Message texts are those of Microsoft BC 7.1, so that users of QBX find
 * the messages they know.
 */
#ifndef B16_DIAG_H
#define B16_DIAG_H

namespace b16 {

enum DiagCode {
    /* Lexer */
    D_INVALID_CHAR,
    D_ILLEGAL_TYPE_CHAR_NUM,
    D_OVERFLOW_NUM,
    D_LINE_TOO_LONG,
    D_COUNT
};

enum DiagLevel { DL_WARNING, DL_SEVERE };

struct DiagRecord {
    int line;
    int col;
    DiagCode code;
};

class Diag {
public:
    enum { KEEP = 16 };

    Diag();

    /* Source name printed in messages (may be 0). */
    void setFile(const char *name) { file_ = name; }
    /* When false, messages are only counted and recorded (unit tests). */
    void setEcho(bool echo) { echo_ = echo; }

    void report(int line, int col, DiagCode code);

    int severeCount() const { return severe_; }
    int warningCount() const { return warnings_; }

    /* The first KEEP diagnostics, for tests. */
    int recordCount() const { return kept_; }
    const DiagRecord &record(int i) const { return records_[i]; }

    static const char *text(DiagCode code);
    static DiagLevel level(DiagCode code);

private:
    const char *file_;
    bool echo_;
    int severe_;
    int warnings_;
    int kept_;
    DiagRecord records_[KEEP];
};

} // namespace b16

#endif
