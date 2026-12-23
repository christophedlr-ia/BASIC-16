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
    /* Parser */
    D_SYNTAX,
    D_STMT_UNRECOGNIZABLE,
    D_EQUAL_MISSING,
    D_RPAREN_MISSING,
    D_THEN_MISSING,
    D_TO_MISSING,
    D_AS_MISSING,
    D_LABEL_MISSING,
    D_FOR_VAR_ILLEGAL,
    D_VAR_REQUIRED,
    D_IDENT_EXPECTED,
    D_SUB_NAME_ILLEGAL,
    D_FN_NAME_ILLEGAL,
    D_DEFTYPE_ILLEGAL,
    D_NEXT_WITHOUT_FOR,
    D_FOR_WITHOUT_NEXT,
    D_LOOP_WITHOUT_DO,
    D_DO_WITHOUT_LOOP,
    D_WEND_WITHOUT_WHILE,
    D_WHILE_WITHOUT_WEND,
    D_ELSE_WITHOUT_IF,
    D_ELSEIF_WITHOUT_IF,
    D_ENDIF_WITHOUT_IF,
    D_IF_WITHOUT_ENDIF,
    D_CASE_WITHOUT_SELECT,
    D_ENDSELECT_WITHOUT_SELECT,
    D_SELECT_WITHOUT_END,
    D_STMTS_BEFORE_CASE,
    D_EXIT_FOR_OUTSIDE,
    D_EXIT_DO_OUTSIDE,
    D_ILLEGAL_OUTSIDE_PROC,
    D_SUBPROGRAM_ERROR,
    D_NESTED_FUNCTION,
    D_SUB_WITHOUT_END,
    D_ENDSUB_WITHOUT_SUB,
    D_DEF_WITHOUT_END,
    D_ENDDEF_WITHOUT_DEF,
    D_TYPE_EOF,
    D_TYPE_NESTED,
    D_TYPE_SKIPPING,
    D_OUT_OF_MEMORY,
    D_NOT_SUPPORTED,
    D_INCLUDE_ACCESS,
    D_INCLUDE_NESTING,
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
    const char *file() const { return file_; }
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
