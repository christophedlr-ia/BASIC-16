/* BC16 /ZB: the declarations of classes (src/bc16/clsdecl.cpp) */
#include "test.h"

#include <string.h>

#include "../../src/bc16/clsdecl.h"

using namespace b16;

static const char *decls(const char *text)
{
    static char buf[1000];
    StringSource s(text);
    ClassDecls *d = new ClassDecls;
    CHECK(d->read(s));
    strcpy(buf, d->text());
    delete d;
    return buf;
}

TEST(decl_members)
{
    CHECK_STR(decls("PRINT 1\n"), "");
    CHECK_STR(decls(
        "'$INCLUDE: 'B.BI'\nmustinherit class A ' a remark: SUB\n"
        "  INHERITS Z\n  PRIVATE v(1 TO 3) AS STRING, n AS B: Q AS LONG\n"
        "  REM SUB x\n"
        "  SUB NEW: n = 1: IF n THEN EXIT SUB\n  END SUB\n"
        "  PROTECTED MUSTOVERRIDE FUNCTION F AS B\n"
        "  READONLY PROPERTY P AS INTEGER\n    GET\n      P = 1\n    END GET\n"
        "    SET (v AS INTEGER)\n PRINT \"END SET: ' \": END SET\n"
        "  END PROPERTY\n  SUB FINALIZE: END SUB\nEND CLASS\nSUB Out\nEND SUB\n"),
        "DECLARE mustinherit class A\n  INHERITS Z\n"
        "  PRIVATE v(1 TO 3) AS STRING, n AS B\n  Q AS LONG\n  SUB NEW\n"
        "  PROTECTED MUSTOVERRIDE FUNCTION F AS B\n"
        "  READONLY PROPERTY P AS INTEGER\n    GET\n    SET\n  END PROPERTY\n"
        "  SUB FINALIZE\nEND CLASS\n");
}

/* The types that DEFINT gives in the module do not hold elsewhere */
TEST(decl_types)
{
    CHECK_STR(decls(
        "DEFINT A-C, X\nDEFSTR S\nCLASS K\n  a, v(1 TO 3), w(2) AS LONG, b$\n  DIM c\n"
        "  SUB M (a, BYVAL b, c$, d, e() , f AS LONG, a() AS LONG, _\n"
        "         s) STATIC\n  END SUB\n"
        "  FUNCTION Xx (q)\n  END FUNCTION\n"
        "  FUNCTION Abc AS LONG\n  END FUNCTION\n"
        "  FUNCTION Abc& () STATIC\n  END FUNCTION\nEND CLASS\n"),
        "DECLARE CLASS K\n  a%, v!(1 TO 3), w(2) AS LONG, b$\n  DIM c%\n"
        "  SUB M (a%, BYVAL b%, c$, d!, e!(), f AS LONG, a() AS LONG, s$)\n"
        "  FUNCTION Xx% (q!)\n  FUNCTION Abc AS LONG\n  FUNCTION Abc& ()\n"
        "END CLASS\n");
}
