/*
 * BASIC-16 - data types.
 */
#include "types.h"

namespace b16 {

TypeBase suffixType(char suffix)
{
    switch (suffix) {
    case '%': return TB_INTEGER;
    case '&': return TB_LONG;
    case '!': return TB_SINGLE;
    case '#': return TB_DOUBLE;
    case '@': return TB_CURRENCY;
    case '$': return TB_STRING;
    default:  return TB_NONE;
    }
}

const char *typeName(int base)
{
    static const char *const names[] = {
        "NONE", "INTEGER", "LONG", "SINGLE", "DOUBLE", "CURRENCY",
        "STRING", "FIXSTR", "RECORD", "ANY", "OBJECT"
    };
    return (base >= 0 && base <= TB_OBJECT) ? names[base] : "?";
}

TypeBase arithType(int a, int b)
{
    if (a == b)
        return (TypeBase)a;
    if (a == TB_DOUBLE || b == TB_DOUBLE)
        return TB_DOUBLE;
    if (a == TB_CURRENCY || b == TB_CURRENCY) {
        int o = a == TB_CURRENCY ? b : a;
        return isIntegral(o) ? TB_CURRENCY : TB_DOUBLE;
    }
    if (a == TB_SINGLE || b == TB_SINGLE) {
        int o = a == TB_SINGLE ? b : a;
        return o == TB_INTEGER ? TB_SINGLE : TB_DOUBLE;
    }
    return TB_LONG;
}

double toSingle(double d)
{
    volatile float f = (float)d;
    return (double)f;
}

TypeBase addType(int a, int b)
{
    if (a == TB_CURRENCY || b == TB_CURRENCY)
        return TB_CURRENCY;
    return arithType(a, b);
}

TypeBase floatType(int a, int b)
{
    bool sa = a == TB_INTEGER || a == TB_SINGLE;
    bool sb = b == TB_INTEGER || b == TB_SINGLE;
    return (sa && sb) ? TB_SINGLE : TB_DOUBLE;
}

TypeBase integralType(int a, int b)
{
    return (a == TB_INTEGER && b == TB_INTEGER) ? TB_INTEGER : TB_LONG;
}

} // namespace b16
