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
