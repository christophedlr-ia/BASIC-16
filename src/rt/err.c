/*
 * BASIC-16 runtime: start, end and fatal run-time errors.
 */
#include "rt.h"

void __far rt_restore(void);
#pragma aux rt_restore "*" modify [ax dx]

#pragma aux (bcproc) rt_init "*"
void __far rt_init(char *lo, char *hi)
{
    str_init(lo, hi);
}

static void dos_exit(uchar code);
#pragma aux dos_exit = "mov ah,4Ch" "int 21h" parm [al] aborts

void __far rt_exit(int code)
{
    rt_restore();
    dos_exit((uchar)code);
}

static const struct {
    uchar code;
    const char *text;
} messages[] = {
    { E_SYNTAX, "Syntax error" },
    { E_RETURN, "RETURN without GOSUB" },
    { E_DATA, "Out of DATA" },
    { E_FUNC, "Illegal function call" },
    { E_OVERFLOW, "Overflow" },
    { E_MEMORY, "Out of memory" },
    { E_SUBSCRIPT, "Subscript out of range" },
    { E_DUPDEF, "Duplicate definition" },
    { E_DIVZERO, "Division by zero" },
    { E_TYPE, "Type mismatch" },
    { E_STRSPACE, "Out of string space" },
    { E_COMPLEX, "String formula too complex" },
    { 0, 0 }
};

static void out_text(const char *s)
{
    ushort n = 0;
    while (s[n])
        ++n;
    out_bytes(s, n);
}

static void out_hex4(ushort v)
{
    char buf[4];
    int i;
    for (i = 3; i >= 0; --i) {
        buf[i] = "0123456789ABCDEF"[v & 15];
        v >>= 4;
    }
    out_bytes(buf, 4);
}

/*
 * A fatal error, as BC 7.1's runtime prints it: a new line, then
 * "<message> in module <name> at address <segment>:<offset>"; the exit
 * code is 255.
 */
void __far rt_error(int code)
{
    ushort cs, ip;
    const char *text = "Unprintable error";
    const char __far *name;
    int i;

    cs = rt_caller();
    ip = rt_caller_ip();
    for (i = 0; messages[i].text; ++i)
        if (messages[i].code == code) {
            text = messages[i].text;
            break;
        }
    out_newline();
    out_text(text);
    out_text(" in module ");
    name = (const char __far *)MK_FP(cs, 2);
    for (i = 0; i < 8; ++i)
        out_char(name[i]);
    out_text(" at address ");
    out_hex4(cs);
    out_char(':');
    out_hex4(ip);
    out_newline();
    rt_exit(255);
}
