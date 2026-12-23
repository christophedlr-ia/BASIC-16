#include <stdio.h>

#include "diag.h"

namespace b16 {

struct DiagInfo {
    DiagLevel level;
    const char *text;
};

static const DiagInfo infos[D_COUNT] = {
    { DL_SEVERE, "Invalid character" },
    { DL_SEVERE, "Illegal type character in numeric constant" },
    { DL_SEVERE, "Overflow in numeric constant" },
    { DL_SEVERE, "Line too long" },
    { DL_SEVERE, "Syntax error" },
    { DL_SEVERE, "Statement unrecognizable" },
    { DL_SEVERE, "Equal sign missing" },
    { DL_SEVERE, "Right parenthesis missing" },
    { DL_SEVERE, "THEN missing" },
    { DL_SEVERE, "TO missing" },
    { DL_SEVERE, "AS missing" },
    { DL_SEVERE, "Line number or label missing" },
    { DL_SEVERE, "FOR index variable illegal" },
    { DL_SEVERE, "Variable required" },
    { DL_SEVERE, "Identifier expected" },
    { DL_SEVERE, "Name of subprogram illegal" },
    { DL_SEVERE, "Function name illegal" },
    { DL_SEVERE, "DEFxxx character specification illegal" },
    { DL_SEVERE, "NEXT without FOR" },
    { DL_SEVERE, "FOR without NEXT" },
    { DL_SEVERE, "LOOP without DO" },
    { DL_SEVERE, "DO without LOOP" },
    { DL_SEVERE, "WEND without WHILE" },
    { DL_SEVERE, "WHILE without WEND" },
    { DL_SEVERE, "ELSE without IF" },
    { DL_SEVERE, "ELSEIF without IF" },
    { DL_SEVERE, "END IF without block IF" },
    { DL_SEVERE, "Block IF without END IF" },
    { DL_SEVERE, "CASE without SELECT" },
    { DL_SEVERE, "END SELECT without SELECT" },
    { DL_SEVERE, "SELECT without END SELECT" },
    { DL_SEVERE, "Statements/labels illegal between SELECT CASE and CASE" },
    { DL_SEVERE, "EXIT FOR not within FOR...NEXT" },
    { DL_SEVERE, "EXIT DO not within DO...LOOP" },
    { DL_SEVERE, "Illegal outside of SUB, FUNCTION or DEF FN" },
    { DL_SEVERE, "Subprogram error" },
    { DL_SEVERE, "Nested function definition" },
    { DL_SEVERE, "SUB/FUNCTION without END SUB/FUNCTION" },
    { DL_SEVERE, "END SUB/FUNCTION without SUB/FUNCTION" },
    { DL_SEVERE, "DEF without END DEF" },
    { DL_SEVERE, "END DEF without DEF" },
    { DL_SEVERE, "End of file unexpected in TYPE declaration" },
    { DL_SEVERE, "TYPE statement improperly nested" },
    { DL_SEVERE, "Skipping forward to END TYPE statement" },
    { DL_SEVERE, "Out of memory" },
    { DL_SEVERE, "Statement not supported yet by BASIC-16" },
    { DL_SEVERE, "$INCLUDE-file access error" },
    { DL_SEVERE, "Too many nested $INCLUDE files" },
};

Diag::Diag() : file_(0), echo_(true), severe_(0), warnings_(0), kept_(0)
{
}

void Diag::report(int line, int col, DiagCode code)
{
    if (level(code) == DL_SEVERE)
        ++severe_;
    else
        ++warnings_;
    if (kept_ < KEEP) {
        records_[kept_].line = line;
        records_[kept_].col = col;
        records_[kept_].code = code;
        ++kept_;
    }
    if (echo_)
        printf("%s(%d,%d) : %s : %s\n", file_ ? file_ : "", line, col,
               level(code) == DL_SEVERE ? "error" : "warning", text(code));
}

const char *Diag::text(DiagCode code)
{
    return (code >= 0 && code < D_COUNT) ? infos[code].text : "";
}

DiagLevel Diag::level(DiagCode code)
{
    return (code >= 0 && code < D_COUNT) ? infos[code].level : DL_SEVERE;
}

} // namespace b16
