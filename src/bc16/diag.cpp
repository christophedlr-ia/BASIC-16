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
    { DL_SEVERE, "Left parenthesis missing" },
    { DL_SEVERE, "Minus sign missing" },
    { DL_SEVERE, "THEN missing" },
    { DL_SEVERE, "TO missing" },
    { DL_SEVERE, "AS missing" },
    { DL_SEVERE, "Comma missing" },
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
    { DL_SEVERE, "Type mismatch" },
    { DL_WARNING, "Array not dimensioned" },
    { DL_SEVERE, "Array already dimensioned" },
    { DL_SEVERE, "Array not defined" },
    { DL_SEVERE, "Wrong number of dimensions" },
    { DL_SEVERE, "Duplicate definition" },
    { DL_SEVERE, "Duplicate label" },
    { DL_SEVERE, "Label not defined" },
    { DL_SEVERE, "Argument-count mismatch" },
    { DL_SEVERE, "Parameter type mismatch" },
    { DL_SEVERE, "Function not defined" },
    { DL_SEVERE, "Function already defined" },
    { DL_SEVERE, "TYPE not defined" },
    { DL_SEVERE, "Element not defined" },
    { DL_SEVERE, "Typed variable not allowed in expression" },
    { DL_SEVERE, "Math overflow" },
    { DL_SEVERE, "Division by zero" },
    { DL_SEVERE, "Integer between 1 and 32767 required" },
    { DL_SEVERE, "Asterisk missing" },
    { DL_SEVERE, "Simple or array variable expected" },
    { DL_SEVERE, "Only simple variables allowed" },
    { DL_SEVERE, "String variable required" },
    { DL_SEVERE, "String expression required" },
    { DL_SEVERE, "Record/String assignment required" },
    { DL_SEVERE, "Variable-length string required" },
    { DL_SEVERE, "AS clause required" },
    { DL_SEVERE, "AS clause required on first declaration" },
    { DL_SEVERE, "Illegal outside of SUB or FUNCTION" },
    { DL_SEVERE, "ON ERROR without /E on command line" },
    { DL_SEVERE, "RESUME without /X on command line" },
    { DL_SEVERE, "ON event without /V or /W on command line" },
    { DL_SEVERE, "EVENT ON without /v or /w on command line" },
    { DL_WARNING, "Statement Ignored" },
    { DL_SEVERE, "Record variable required" },
    { DL_SEVERE, "Type not valid for ISAM open" },
    { DL_SEVERE, "Feature unavailable" },
    { DL_SEVERE, "Too many dimensions" },
    { DL_SEVERE, "Array too big" },
    { DL_SEVERE, "Fixed-length string illegal" },
    { DL_SEVERE, "CLASS without END CLASS" },
    { DL_SEVERE, "PROPERTY without END PROPERTY" },
    { DL_SEVERE, "CLASS statement improperly nested" },
    { DL_SEVERE, "Member is PRIVATE" },
    { DL_SEVERE, "Object required" },
    { DL_SEVERE, "PROPERTY cannot be assigned" },
    { DL_SEVERE, "PROPERTY cannot be read" },
    { DL_SEVERE, "Member is PROTECTED" },
    { DL_SEVERE, "INHERITS must come first in CLASS" },
    { DL_SEVERE, "No OVERRIDABLE member to override" },
    { DL_SEVERE, "OVERRIDES missing" },
    { DL_SEVERE, "Class is MUSTINHERIT" },
    { DL_SEVERE, "MUSTOVERRIDE member not defined" },
    { DL_SEVERE, "MUSTINHERIT missing" },
    { DL_SEVERE, "Member is MUSTOVERRIDE" },
    { DL_SEVERE, "MYBASE.NEW must be the first statement of SUB NEW" },
    { DL_SEVERE, "FINALIZE of the base class is called automatically" },
    { DL_SEVERE, "TRY without END TRY" },
    { DL_SEVERE, "TRY without CATCH or FINALLY" },
    { DL_SEVERE, "CATCH or FINALLY after FINALLY" },
    { DL_SEVERE, "EXIT TRY not within TRY" },
    { DL_SEVERE, "Statement illegal in TRY or FINALLY" },
    { DL_SEVERE, "Illegal jump into or out of TRY" },
    { DL_SEVERE, "GOSUB in TRY without /E on command line" },
    { DL_SEVERE, "THROW without argument outside CATCH" },
    { DL_SEVERE, "Not supported yet by the BASIC-16 code generator" },
    { DL_SEVERE, "Program too large" },
    { DL_SEVERE, "Cannot write object file" },
};

Diag::Diag() : file_(0), echo_(true), mute_(false), severe_(0), warnings_(0), kept_(0)
{
}

void Diag::report(int line, int col, DiagCode code, const char *detail)
{
    if (mute_)
        return;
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
        printf("%s(%d,%d) : %s : %s%s%s\n", file_ ? file_ : "", line, col,
               level(code) == DL_SEVERE ? "error" : "warning", text(code),
               detail ? ": " : "", detail ? detail : "");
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
