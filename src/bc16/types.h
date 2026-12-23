/*
 * BASIC-16 - data types and constant values.
 */
#ifndef B16_TYPES_H
#define B16_TYPES_H

namespace b16 {

enum TypeBase {
    TB_NONE,        /* no value (SUB), or error */
    TB_INTEGER,     /* 16-bit signed */
    TB_LONG,        /* 32-bit signed */
    TB_SINGLE,      /* IEEE 32-bit */
    TB_DOUBLE,      /* IEEE 64-bit */
    TB_CURRENCY,    /* 64-bit signed, scaled by 10000 */
    TB_STRING,      /* variable-length string */
    TB_FIXSTR,      /* STRING * n: arg = n */
    TB_RECORD,      /* user-defined TYPE: arg = record number */
    TB_ANY          /* AS ANY parameter */
};

struct TypeRef {
    unsigned char base;
    unsigned short arg;
};

inline TypeRef makeType(int b, unsigned arg = 0)
{
    TypeRef t;
    t.base = (unsigned char)b;
    t.arg = (unsigned short)arg;
    return t;
}

inline bool isNumeric(int b)
{
    return b >= TB_INTEGER && b <= TB_CURRENCY;
}

inline bool isStringType(int b)
{
    return b == TB_STRING || b == TB_FIXSTR;
}

inline bool isIntegral(int b)
{
    return b == TB_INTEGER || b == TB_LONG;
}

inline bool sameType(TypeRef a, TypeRef b)
{
    return a.base == b.base && a.arg == b.arg;
}

/* Type of a type suffix (% & ! # @ $), or TB_NONE. */
TypeBase suffixType(char suffix);

/* Name of a type ("INTEGER"...), for dumps. */
const char *typeName(int base);

/*
 * Result types of the arithmetic operators, as BC 7.1 computes them
 * (checked with the real compiler, see tests/unit/t_sema.cpp):
 *   + - *     the wider type; LONG with SINGLE gives DOUBLE, CURRENCY
 *             with SINGLE or DOUBLE gives DOUBLE
 *   / ^       SINGLE if both are INTEGER or SINGLE, else DOUBLE
 *   \ MOD AND OR XOR EQV IMP NOT
 *             INTEGER if both are INTEGER, else LONG
 */
TypeBase arithType(int a, int b);
TypeBase floatType(int a, int b);
TypeBase integralType(int a, int b);

/*
 * Value of a constant expression. INTEGER, LONG and CURRENCY (scaled by
 * 10000) are kept in i, SINGLE and DOUBLE in d, strings in s/slen (not
 * owned).
 */
struct Value {
    TypeBase type;
    long long i;
    double d;
    const char *s;
    int slen;
};

} // namespace b16

#endif
