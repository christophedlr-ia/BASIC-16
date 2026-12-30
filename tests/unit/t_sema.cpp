/*
 * Semantic analysis tests. Every expected behavior and message was
 * checked against the real BC 7.1 (tests/qbx/qbxrun.sh); see the wiki page
 * "Semantics".
 */
#include <stdio.h>
#include <string.h>

#include "test.h"
#include "../../src/bc16/parser.h"
#include "../../src/bc16/sema.h"

using namespace b16;

enum { MSG_SIZE = 512 };

static char msgs[MSG_SIZE];
static char lastType[16];
static Diag sdiag;
static Sema *ssema;

static void lastLet(const Stmt *s)
{
    for (; s; s = s->next) {
        if (s->kind == S_LET && s->b)
            strcpy(lastType, typeName(s->b->type.base));
        lastLet(s->body);
        lastLet(s->elseBody);
    }
}

/*
 * Parses and analyzes src. Returns the messages, joined by "|"; the type
 * of the right side of the last assignment is left in lastType. The
 * analyzer stays alive (ssema) until the next call, to look at symbols.
 */
/* /E and /X for the next analyze() calls */
static bool optE, optX;

static const char *analyze(const char *src)
{
    msgs[0] = '\0';
    lastType[0] = '\0';
    sdiag = Diag();
    sdiag.setEcho(false);
    delete ssema;
    StringSource s(src);
    /* On the heap: the DOS stack is small. */
    Lexer *lx = new Lexer(s, sdiag);
    Parser *p = new Parser(*lx, sdiag);
    ssema = new Sema(sdiag);
    ssema->setErrorOptions(optE, optX);
    Stmt *st;
    while (p->parseLine(&st)) {
        ssema->analyze(st);
        lastLet(st);
    }
    ssema->finish();
    delete p;
    delete lx;
    for (int i = 0; i < sdiag.recordCount(); ++i) {
        if (i)
            strncat(msgs, "|", MSG_SIZE - strlen(msgs) - 1);
        strncat(msgs, Diag::text(sdiag.record(i).code),
                MSG_SIZE - strlen(msgs) - 1);
    }
    return msgs;
}

/* Type of expression e (assigned to a variable). */
static const char *typeOf(const char *e)
{
    static char src[128];
    strcpy(src, "Z# = ");
    strncat(src, e, sizeof src - 6);
    analyze(src);
    return msgs[0] ? msgs : lastType;
}

static Symbol *constSym(const char *name)
{
    return ssema->global(name, SK_CONST);
}

/* ---------------------------------------------------------------- */

TEST(sema_operator_types)
{
    /* Checked by printing into a DOUBLE: Y& * 1! keeps 16777217 */
    CHECK_STR(typeOf("1 * 1!"), "SINGLE");
    CHECK_STR(typeOf("1& * 1!"), "DOUBLE");
    CHECK_STR(typeOf("1& + 1"), "LONG");
    CHECK_STR(typeOf("1@ * 1!"), "DOUBLE");
    CHECK_STR(typeOf("1@ * 1"), "CURRENCY");
    /* + - and comparisons: CURRENCY wins over SINGLE and DOUBLE too
       (1@ / 3 + 1! / 3 prints .6666; 1@ / 3 = 1! / 3 is true) */
    CHECK_STR(typeOf("1@ + 1!"), "CURRENCY");
    CHECK_STR(typeOf("1# - 1@"), "CURRENCY");
    CHECK_STR(typeOf("1@ * 1#"), "DOUBLE");
    CHECK_STR(typeOf("1.1 + 0#"), "DOUBLE");
    /* 10 / 3 = 3.333333, 10& / 3 = 3.33333333333333 */
    CHECK_STR(typeOf("10 / 3"), "SINGLE");
    CHECK_STR(typeOf("10& / 3"), "DOUBLE");
    CHECK_STR(typeOf("1@ / 3"), "DOUBLE");
    CHECK_STR(typeOf("2 ^ .5"), "SINGLE");
    CHECK_STR(typeOf("1@ ^ 2"), "DOUBLE");
    CHECK_STR(typeOf("2& ^ .5"), "DOUBLE");
    /* 70000.5 \ 2 = 35000: floats go through LONG */
    CHECK_STR(typeOf("7 \\ 2"), "INTEGER");
    CHECK_STR(typeOf("70000.5 \\ 2"), "LONG");
    CHECK_STR(typeOf("7 MOD 2&"), "LONG");
    CHECK_STR(typeOf("7.6 AND 15"), "LONG");
    CHECK_STR(typeOf("NOT 1"), "INTEGER");
    CHECK_STR(typeOf("1 < 2"), "INTEGER");
    CHECK_STR(typeOf("\"a\" < \"b\""), "INTEGER");
    /* SQR(2) = 1.414214, SQR(2&) = 1.4142135623731 */
    CHECK_STR(typeOf("SQR(2)"), "SINGLE");
    CHECK_STR(typeOf("SQR(2&)"), "DOUBLE");
    CHECK_STR(typeOf("SIN(1@)"), "DOUBLE");
    CHECK_STR(typeOf("ABS(1&)"), "LONG");
    CHECK_STR(typeOf("LEN(1)"), "INTEGER");      /* LEN(1) = 2 */
    CHECK_STR(typeOf("VAL(\"1\")"), "DOUBLE");
    CHECK_STR(typeOf("INSTR(2, \"abc\", \"b\")"), "INTEGER");
}

TEST(sema_type_mismatch)
{
    CHECK_STR(analyze("A$ = 1"), "Type mismatch");
    CHECK_STR(analyze("X = \"a\""), "Type mismatch");
    CHECK_STR(analyze("PRINT \"a\" + 1"), "Type mismatch");
    CHECK_STR(analyze("PRINT -\"a\""), "Type mismatch");
    CHECK_STR(analyze("PRINT \"a\" MOD 2"), "Type mismatch");
    CHECK_STR(analyze("PRINT \"a\" < 1"), "Type mismatch");
    CHECK_STR(analyze("IF \"a\" THEN PRINT 1"), "Type mismatch");
    CHECK_STR(analyze("PRINT LEFT$(1, 2)"), "Type mismatch");
    CHECK_STR(analyze("PRINT STR$(\"a\")"), "Type mismatch");
    CHECK_STR(analyze("PRINT LEFT$(\"a\")"), "Argument-count mismatch");
    CHECK_STR(analyze("SELECT CASE X\nCASE \"a\"\nEND SELECT"),
              "Type mismatch");
    CHECK_STR(analyze("PRINT \"a\" + \"b\"; MID$(\"abc\", 2); CHR$(65.4)"), "");
    /* BC 7.1 reports a type error at the token after the expression, a
       wrong number of subscripts at the ')' (after it in DIM / REDIM) */
    CHECK_STR(analyze("X% = 1 + \"a\""), "Type mismatch");
    CHECK_INT(sdiag.record(0).col, 13);
    CHECK_STR(analyze("PRINT LEFT$(\"a\", \"b\")"), "Type mismatch");
    CHECK_INT(sdiag.record(0).col, 21);
    CHECK_STR(analyze("DIM A(3)\nPRINT A(1, 2)"), "Wrong number of dimensions");
    CHECK_INT(sdiag.record(0).col, 13);
    CHECK_STR(analyze("' $DYNAMIC\nDIM B(5, 5)\nREDIM B(2 TO 4)"),
              "Wrong number of dimensions");
    CHECK_INT(sdiag.record(0).col, 16);
}

TEST(sema_variables)
{
    /* A% = 1: A! = 2: A = 3: PRINT A%; A!; A prints 1 3 3 */
    CHECK_STR(analyze("A% = 1: A! = 2: A = 3"), "");
    Symbol *a = ssema->global("A", SK_VAR);
    CHECK(a != 0);
    CHECK(a && SymTable::findNext(a) != 0);
    CHECK(a && SymTable::findNext(a) && !SymTable::findNext(SymTable::findNext(a)));

    /* A scalar and an array of the same name are two variables */
    CHECK_STR(analyze("A = 1: A(1) = 2: PRINT A; A(1)"), "Array not dimensioned");
    CHECK_INT(sdiag.severeCount(), 0);
    CHECK_INT(sdiag.warningCount(), 1);

    CHECK_STR(analyze("DIM X AS INTEGER\nX% = 5"), "");
    CHECK_STR(analyze("DIM X AS INTEGER\nX! = 5"), "Duplicate definition");
    CHECK_STR(analyze("DIM X: DIM X"), "Duplicate definition");
    CHECK_STR(analyze("X = 1\nDIM X AS INTEGER"), "");
    CHECK_STR(analyze("X = 1\nDIM X AS INTEGER\nX = 2.7: PRINT X; X!"),
              "Duplicate definition");
    CHECK_STR(analyze("DIM A% AS INTEGER"), "Syntax error");
    CHECK_STR(analyze("DIM X AS FOO"), "TYPE not defined");
    CHECK_STR(analyze("DIM S AS STRING * 0"),
              "Integer between 1 and 32767 required");
    CHECK_STR(analyze("DIM S AS STRING * 3\nS = \"ABCDE\": S$ = \"x\""), "");
    /* V.X is a plain name when V is not a record variable */
    CHECK_STR(analyze("V.X = 5: PRINT V.X"), "");
}

TEST(sema_deftype)
{
    /* DEFxxx applies from where it is written on, procedures included */
    analyze("DEFINT A-Z\nX = 1");
    CHECK_INT(ssema->defType('X'), TB_INTEGER);
    CHECK_INT(ssema->defType('a'), TB_INTEGER);
    analyze("SUB S\nDEFINT A-Z\nEND SUB\nZ = 1");
    CHECK(ssema->global("Z", SK_VAR) != 0);
    CHECK_INT(ssema->global("Z", SK_VAR)->type.base, TB_INTEGER);
    analyze("Z = 1\nDEFSTR A-Z");
    CHECK_INT(ssema->global("Z", SK_VAR)->type.base, TB_SINGLE);
    analyze("DEFLNG L: DEFDBL D: DEFCUR C\nL = 1: D = 1: C = 1");
    CHECK_INT(ssema->global("L", SK_VAR)->type.base, TB_LONG);
    CHECK_INT(ssema->global("D", SK_VAR)->type.base, TB_DOUBLE);
    CHECK_INT(ssema->global("C", SK_VAR)->type.base, TB_CURRENCY);
}

TEST(sema_arrays)
{
    CHECK_STR(analyze("A(5) = 3"), "Array not dimensioned");
    CHECK_INT(ssema->global("A", SK_ARRAY)->dims, 1);
    CHECK_STR(analyze("A(1) = 1: A(1, 2) = 2"),
              "Array not dimensioned|Wrong number of dimensions");
    CHECK_STR(analyze("DIM A(5)\nDIM A(5)"), "Array already dimensioned");
    CHECK_STR(analyze("A(1) = 1\nDIM A(5)"),
              "Array not dimensioned|Array already dimensioned");
    CHECK_STR(analyze("DIM A(5): REDIM A(10)"), "Array already dimensioned");
    /* A dynamic array can be dimensioned again by DIM (BC 7.1: checked at
       run time, after ERASE), even under $STATIC, with the same number of
       dimensions; a static one cannot. */
    CHECK_STR(analyze("' $DYNAMIC\nDIM A(5)\nDIM A(6)"), "");
    CHECK_STR(analyze("' $DYNAMIC\nDIM A(5)\n' $STATIC\nDIM A(6)"), "");
    CHECK_STR(analyze("N = 3\nDIM A(N)\nDIM A(5, 2)"),
              "Wrong number of dimensions");
    CHECK_STR(analyze("DIM A(5)\n' $DYNAMIC\nDIM A(6)"),
              "Array already dimensioned");
    /* An array parameter too, by DIM or REDIM (with AS if it has one) */
    CHECK_STR(analyze("SUB W (D() AS LONG)\nPRINT D(1)\n"
                      "REDIM D(7) AS LONG\nDIM D(2) AS LONG\nEND SUB"), "");
    CHECK_STR(analyze("SUB W (D() AS LONG)\nREDIM D(7)\nEND SUB"),
              "AS clause required");
    CHECK_STR(analyze("' $DYNAMIC\nDIM A(5) AS LONG\nDIM A(7)"),
              "AS clause required");
    CHECK_STR(analyze("' $DYNAMIC\nDIM A&(5)\nREDIM A(7) AS LONG"),
              "AS clause required on first declaration");
    CHECK_STR(analyze("DIM A(5)\nA(1, 2) = 1"), "Wrong number of dimensions");
    CHECK_STR(analyze("PRINT UBOUND(X)"), "Array not defined");
    /* Dynamic arrays: $DYNAMIC, variable bounds, non-STATIC procedures */
    CHECK_STR(analyze("' $DYNAMIC\nDIM A(5): REDIM A(10)"), "");
    CHECK_STR(analyze("N = 5: DIM A(N): REDIM A(10)"), "");
    CHECK_STR(analyze("SUB S\nDIM L(1 TO 10)\nREDIM L(5)\nEND SUB"), "");
    CHECK_STR(analyze("DIM A(5)\nX = A"), "");
    CHECK_STR(analyze("DIM A(1 TO 5, 2)\nPRINT A(1, 2); UBOUND(A, 2)"), "");
}

TEST(sema_constants)
{
    CHECK_STR(analyze("CONST K = 1\nCONST K = 2"), "Syntax error");
    CHECK_STR(analyze("CONST K = 1\nK = 2"), "Statement unrecognizable");
    CHECK_STR(analyze("CONST K = 1: K% = 2"), "Statement unrecognizable");
    CHECK_STR(analyze("CONST S$ = \"a\" + \"b\""), "Syntax error");
    CHECK_STR(analyze("CONST L = LEN(\"abc\")"), "Syntax error");
    CHECK_STR(analyze("Y = 1\nCONST X = Y"), "Syntax error");
    CHECK_STR(analyze("CONST Z = 1 / 0"), "Division by zero");
    CHECK_STR(analyze("CONST S$ = 5"), "Type mismatch");
    CHECK_STR(analyze("CONST K% = 32767 + 1"), "");

    /* CONST K% = 5.6 is 6; CONST K = 40000 is a LONG */
    analyze("CONST K% = 5.6, L = 40000, J = 1.5, S$ = \"x\"");
    CHECK_INT(constSym("K")->type.base, TB_INTEGER);
    CHECK_INT((long)constSym("K")->value->i, 6);
    CHECK_INT(constSym("L")->type.base, TB_LONG);
    CHECK_INT(constSym("J")->type.base, TB_SINGLE);
    CHECK_INT(constSym("S")->type.base, TB_STRING);
    CHECK_STR(constSym("S")->value->s, "x");

    /* CONST A = 2, C = A \ 2, D = A * 1.5: PRINT C; D prints 1 3 */
    analyze("CONST A = 2, C = A \\ 2, D = A * 1.5, M = NOT 0, H = &HFF AND 15");
    CHECK_INT((long)constSym("C")->value->i, 1);
    CHECK_INT(constSym("D")->type.base, TB_SINGLE);
    CHECK((float)constSym("D")->value->d == 3.0f);
    CHECK_INT((long)constSym("M")->value->i, -1);
    CHECK_INT((long)constSym("H")->value->i, 15);

    /* SINGLE constants are rounded: PRINT CDBL(.1!) = .100000001490116,
       and 1 / 3 folds as a SINGLE */
    analyze("CONST T = .1!, U = 1 / 3, V = 1@ * 2");
    CHECK(constSym("T")->value->d != 0.1);
    CHECK(constSym("T")->value->d == toSingle(0.1));
    CHECK(constSym("U")->value->d == toSingle(1.0 / 3.0));
    CHECK_INT(constSym("V")->type.base, TB_CURRENCY);
    /* no relational operator in a CONST, even in parentheses */
    CHECK_STR(analyze("CONST V = 1 = 1"), "Syntax error");
    CHECK_STR(analyze("CONST V = (1.5 < 2)"), "Syntax error");
    /* (-8) ^ (1 / 3) is not folded: "Illegal function call" at run time */
    CHECK_STR(analyze("CONST W = (-8) ^ (1 / 3)"), "Syntax error");

    /* A CONST in a SUB is local: PRINT K in the module prints 0 */
    analyze("SUB S\nCONST K = 5\nEND SUB\nPRINT K");
    CHECK(constSym("K") == 0);
    CHECK(ssema->global("K", SK_VAR) != 0);
}

TEST(sema_overflow)
{
    CHECK_STR(analyze("X% = 40000"), "Math overflow");
    CHECK_STR(analyze("X% = -32769"), "Math overflow");
    CHECK_STR(analyze("X% = -32768"), "");
    CHECK_STR(analyze("X% = 1.5E10"), "");          /* checked at run time */
    CHECK_STR(analyze("X& = 2147483648"), "");
    CHECK_STR(analyze("X = 1E40"), "Math overflow");
    CHECK_STR(analyze("X# = 1D400"), "Overflow in numeric constant");
    CHECK_STR(analyze("X# = 1E38: C@ = 922337203685477.5807@"), "");
    CHECK_STR(analyze("PRINT 32767 + 1"), "");      /* prints -32768 */
}

TEST(sema_records)
{
    static const char T[] = "TYPE P\nX AS INTEGER\nEND TYPE\n";
    char src[256];

    CHECK_STR(analyze("TYPE T\nS AS STRING\nEND TYPE"),
              "Asterisk missing|Skipping forward to END TYPE statement");
    CHECK_STR(analyze("TYPE Q\nA AS P\nEND TYPE"),
              "TYPE not defined|Skipping forward to END TYPE statement");

    strcpy(src, T);
    strcat(src, "DIM V AS P\nV = 1");
    CHECK_STR(analyze(src), "Type mismatch");
    strcpy(src, T);
    strcat(src, "DIM V AS P\nPRINT V");
    CHECK_STR(analyze(src), "Typed variable not allowed in expression");
    strcpy(src, T);
    strcat(src, "DIM V AS P\nINPUT V");
    CHECK_STR(analyze(src), "Only simple variables allowed");
    strcpy(src, T);
    strcat(src, "DIM A AS P\nA.Y = 1");
    CHECK_STR(analyze(src), "Element not defined");
    strcpy(src, T);
    strcat(src, "DIM A AS P, B AS P\nA.X = 3: B = A: Z = LEN(A)");
    CHECK_STR(analyze(src), "");
    strcpy(src, T);
    strcat(src, "DIM A AS P, B AS P\nIF A = B THEN PRINT 1");
    CHECK_STR(analyze(src), "Typed variable not allowed in expression");
    /* By reference: a record of another TYPE, an element of another type */
    strcpy(src, T);
    strcat(src, "TYPE Q\nX AS INTEGER\nEND TYPE\nDECLARE SUB S (A AS P)\n"
                "DIM B AS Q\nCALL S(B)");
    CHECK_STR(analyze(src), "Parameter type mismatch");
    strcpy(src, T);
    strcat(src, "DECLARE SUB S (A AS LONG)\nDIM V AS P\nCALL S(V.X)");
    CHECK_STR(analyze(src), "Parameter type mismatch");
    CHECK_STR(analyze("DECLARE SUB S (A AS STRING)\nDIM F AS STRING * 5\n"
                      "CALL S(F)"), "");
    /* STRING * n: only for an array parameter (BC 7.1) */
    CHECK_STR(analyze("DECLARE SUB S (A AS STRING * 3)"),
              "Fixed-length string illegal");
    CHECK_STR(analyze("DECLARE SUB S (A() AS STRING * 3)\n"
                      "DIM F(4) AS STRING * 3\nCALL S(F())"), "");
    CHECK_STR(analyze("DECLARE SUB S (A() AS STRING * 4)\n"
                      "DIM F(4) AS STRING * 3\nCALL S(F())"),
              "Parameter type mismatch");
    CHECK_STR(analyze("DIM A(0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,"
                      "0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,"
                      "0,0,0,0,0,0,0,0,0,0,0)"), "Too many dimensions");

    /* LEN(V) = 17 for INTEGER, LONG, STRING * 3, DOUBLE */
    analyze("TYPE R\nA AS INTEGER\nB AS LONG\nC AS STRING * 3\nD AS DOUBLE\n"
            "END TYPE");
    CHECK_INT((long)ssema->global("R", SK_RECORD)->size, 17);
    /* Nested: LEN(V) = 6, V.A.X is an INTEGER */
    CHECK_STR(analyze("TYPE P\nX AS INTEGER\nEND TYPE\nTYPE Q\nA AS P\n"
                      "N AS SINGLE\nEND TYPE\nDIM V AS Q\nV.A.X = 4\n"
                      "Z = V.A.X"), "");
    CHECK_INT((long)ssema->global("Q", SK_RECORD)->size, 6);
    CHECK_STR(lastType, "INTEGER");
    /* Element of an array of records */
    CHECK_STR(analyze("TYPE P\nX AS INTEGER\nEND TYPE\nDIM A(5) AS P\n"
                      "A(1).X = 2: Z = A(1).X"), "");
    CHECK_STR(lastType, "INTEGER");
}

TEST(sema_procedures)
{
    CHECK_STR(analyze("SUB S\nEND SUB\nSUB S\nEND SUB"),
              "Function already defined");
    CHECK_STR(analyze("DECLARE SUB S (A, B)\nSUB S (A)\nEND SUB"),
              "Argument-count mismatch");
    CHECK_STR(analyze("DECLARE SUB S (A AS INTEGER)\nSUB S (A AS LONG)\n"
                      "END SUB"), "Parameter type mismatch");
    CHECK_STR(analyze("DECLARE SUB S (A AS ANY)\nSUB S (A AS LONG)\nEND SUB"),
              "");
    CHECK_STR(analyze("DECLARE FUNCTION F% (A)\nFUNCTION F& (A)\n"
                      "END FUNCTION"), "Duplicate definition");
    CHECK_STR(analyze("DECLARE SUB S (A, B)\nS 1"), "Argument-count mismatch");
    CHECK_STR(analyze("DECLARE SUB S (A AS INTEGER)\nCALL S(\"x\")"),
              "Type mismatch");
    /* A variable passed by reference must have the parameter's type */
    CHECK_STR(analyze("DECLARE SUB S (A AS INTEGER)\nX! = 1: CALL S(X!)"),
              "Parameter type mismatch");
    CHECK_STR(analyze("DECLARE SUB S (A AS INTEGER)\nX! = 1: CALL S(X! + 1)"),
              "");
    CHECK_STR(analyze("DECLARE SUB S (A())\nCALL S(B)"),
              "Parameter type mismatch");
    CHECK_STR(analyze("DECLARE SUB S (A)\nDIM B(5)\nCALL S(B())"),
              "Parameter type mismatch");
    CHECK_STR(analyze("DECLARE SUB S (A())\nDIM B(5)\nCALL S(B())"), "");
    /* An undeclared CALL is external: its arguments are not checked */
    CHECK_STR(analyze("CALL Foo(1)\nCALL S(1, 2)\nSUB S (A)\nEND SUB"), "");
    /* A FUNCTION used before DECLARE or definition is an array */
    CHECK_STR(analyze("PRINT F(2)\nFUNCTION F (X)\nEND FUNCTION"),
              "Array not dimensioned|Name of subprogram illegal");
    CHECK_STR(analyze("FUNCTION F (X)\nF = X * 2\nEND FUNCTION\nPRINT F(2)"),
              "");
    CHECK_STR(analyze("DIM S(5)\nSUB S\nEND SUB"), "Name of subprogram illegal");
    CHECK_STR(analyze("DECLARE SUB S ()\nX = S"), "Syntax error");
    CHECK_STR(analyze("DECLARE FUNCTION F (X)\nPRINT F"),
              "Argument-count mismatch");
    CHECK_STR(analyze("DECLARE FUNCTION F (X)\nF = 1"), "Variable required");
    CHECK_STR(analyze("DECLARE FUNCTION F ()\nDECLARE FUNCTION G ()\n"
                      "FUNCTION G\nF = 1\nEND FUNCTION"), "Variable required");
    /* F(): refused by BC, accepted as in VB when F has no parameters */
    CHECK_STR(analyze("DECLARE FUNCTION F ()\nPRINT F; F()"), "");
    CHECK_STR(analyze("DECLARE FUNCTION F (X)\nPRINT F()"), "Syntax error");
    CHECK_STR(analyze("SUB S\nDIM SHARED X\nEND SUB"),
              "Simple or array variable expected");
}

TEST(sema_scopes)
{
    /* SHARED X sees the module X (prints 5); without it X is local (0) */
    analyze("DECLARE SUB S ()\nX = 5: S\nSUB S\nSHARED X\nX = 6: Y = 1\n"
            "END SUB");
    CHECK_STR(msgs, "");
    CHECK(ssema->global("X", SK_VAR) != 0);
    CHECK(ssema->global("Y", SK_VAR) == 0);
    /* DIM SHARED makes a module variable visible in every procedure */
    analyze("DIM SHARED A(5) AS INTEGER\nSUB S\nA(1) = 2\nEND SUB");
    CHECK_STR(msgs, "");
    analyze("DIM A(5)\nSUB S\nSHARED A()\nPRINT A(2)\nEND SUB");
    CHECK_STR(msgs, "");
    /* Parameters are local; an array parameter takes any dimensions */
    CHECK_STR(analyze("SUB S (A() AS INTEGER, B$)\nA(1, 2) = LEN(B$)\n"
                      "END SUB"), "");
    CHECK(ssema->global("B", SK_VAR) == 0);
}

TEST(sema_def_fn)
{
    CHECK_STR(analyze("PRINT FNA(1)\nDEF FNA (X) = X + 1"),
              "Function not defined");
    CHECK_STR(analyze("DEF FNA (X) = X\nDEF FNA (X) = X + 1"),
              "Function already defined");
    CHECK_STR(analyze("DEF FNA (X) = X + 1\nPRINT FNA(1)"), "");
    CHECK_STR(analyze("DEF FNA (X) = X + 1\nPRINT FNA(1, 2)"),
              "Argument-count mismatch");
    CHECK_STR(analyze("DEF FNS$ (X) = 1"), "Type mismatch");
    CHECK_STR(analyze("DEF FNB (X)\nFNB = X * 2\nEND DEF\nPRINT FNB(2)"), "");
    /* DEFINT A: DEF FNA (X) = 2.7: PRINT FNA(1) prints 3 */
    analyze("DEFINT A\nDEF FNA (X) = 2.7");
    CHECK_INT(ssema->global("FNA", SK_DEFFN)->type.base, TB_INTEGER);
    analyze("DEFINT F\nDEF FNA (X) = 2.7");
    CHECK_INT(ssema->global("FNA", SK_DEFFN)->type.base, TB_SINGLE);
}

TEST(sema_labels)
{
    CHECK_STR(analyze("GOTO 20"), "Label not defined");
    CHECK_STR(analyze("ON 1 GOSUB 10, 30\n10 END"), "Label not defined");
    CHECK_STR(analyze("GOTO 010\n10 PRINT 1"), "");          /* by value */
    CHECK_STR(analyze("10 PRINT 1\n10 PRINT 2"), "Duplicate label");
    CHECK_STR(analyze("GOTO Here\nhere: PRINT 1"), "");
    /* One namespace for the module, but a jump stays in its procedure */
    CHECK_STR(analyze("10 PRINT 1\nSUB S\n10 PRINT 2\nEND SUB"),
              "Duplicate label");
    CHECK_STR(analyze("SUB S\nGOTO 10\nEND SUB\n10 PRINT 1"),
              "Subprogram error|Label not defined");
    CHECK_STR(analyze("SUB S\n10 PRINT 1\nEND SUB\nGOTO 10"),
              "Subprogram error");
    CHECK_STR(analyze("DEF FNA (X)\nGOTO 10\nEND DEF\n10 PRINT 1"),
              "Subprogram error|Label not defined");
    /* DATA lives at module level: RESTORE works from a procedure */
    CHECK_STR(analyze("SUB S\nRESTORE Items\nEND SUB\nItems: DATA 1"), "");
}

/* Observed with BC 7.1 (tests/qbx/qbxrun.sh) */
TEST(sema_on_error)
{
    optE = optX = false;
    CHECK_STR(analyze("ON ERROR GOTO 10\n10 END"),
              "ON ERROR without /E on command line");
    CHECK_STR(analyze("RESUME NEXT\nRESUME\nRESUME 0"),
              "RESUME without /X on command line|"
              "RESUME without /X on command line|"
              "RESUME without /X on command line");
    /* ON ERROR RESUME NEXT only asks for /X; RESUME label for nothing */
    CHECK_STR(analyze("ON ERROR RESUME NEXT"),
              "RESUME without /X on command line");
    CHECK_STR(analyze("RESUME 10\n10 END"), "");
    CHECK_STR(analyze("ERROR 5: PRINT ERR; ERL; ERDEV; ERDEV$"), "");
    CHECK_STR(analyze("ERROR \"a\""), "Type mismatch");
    optE = true;
    CHECK_STR(analyze("ON ERROR GOTO 10\n10 RESUME 10: ON ERROR GOTO 0"),
              "");
    CHECK_STR(analyze("RESUME NEXT"), "RESUME without /X on command line");
    optX = true;
    CHECK_STR(analyze("ON ERROR RESUME NEXT: RESUME: RESUME NEXT"), "");
    /* ON LOCAL ERROR: only in a procedure (DEF FN included), to a label
       of the procedure; ON ERROR GOTO goes to the module level. */
    CHECK_STR(analyze("ON LOCAL ERROR GOTO 0"),
              "Illegal outside of SUB or FUNCTION");
    CHECK_STR(analyze("DEF FNX\nON LOCAL ERROR GOTO 0\nEND DEF"), "");
    CHECK_STR(analyze("SUB S\nON ERROR GOTO 90\nEND SUB\n90 RESUME NEXT"),
              "");
    CHECK_STR(analyze("SUB S\nL: ON ERROR GOTO L\nEND SUB"),
              "Subprogram error");
    CHECK_STR(analyze("M: PRINT\nSUB S\nON LOCAL ERROR GOTO M\nEND SUB"),
              "Subprogram error");
    CHECK_STR(analyze("M: PRINT\nSUB S\nRESUME M\nEND SUB"),
              "Subprogram error");
    CHECK_STR(analyze("SUB S\nON LOCAL ERROR GOTO H\nH: RESUME NEXT\nEND SUB"),
              "");
    optE = optX = false;
}

TEST(sema_files)
{
    CHECK_STR(analyze("OPEN \"A\" FOR INPUT AS #F: OPEN \"R\", 1, \"B\", 20"), "");
    CHECK_STR(analyze("OPEN 1 FOR INPUT AS #1"), "String expression required");
    CHECK_STR(analyze("OPEN \"A\" FOR INPUT AS #\"X\""), "Type mismatch");
    CHECK_STR(analyze("OPEN \"A\" AS 1 LEN = \"X\""), "Type mismatch");
    CHECK_STR(analyze("OPEN 1, 1, \"A\""), "String expression required");
    CHECK_STR(analyze("OPEN \"A\", \"B\", \"C\""), "Type mismatch");
    CHECK_STR(analyze("PUT #1, \"A\""), "Type mismatch");
    CHECK_STR(analyze("CLOSE \"A\""), "Type mismatch");
    CHECK_STR(analyze("KILL 1"), "String expression required");
    CHECK_STR(analyze("NAME 1 AS \"B\""), "String expression required");
    CHECK_STR(analyze("SEEK #1"), "Comma missing");
    CHECK_STR(analyze("SEEK #1, 2: KILL \"A\": FILES: FILES \"*.*\": RESET"), "");
    CHECK_STR(analyze("WIDTH #1, 40: WIDTH \"LPT1:\", 80: WIDTH 80, 25"), "");
    CHECK_STR(analyze("BSAVE \"A\", 0, 10: BLOAD \"A\": IOCTL #1, \"X\""), "");
    CHECK_STR(analyze("PRINT EOF(1); LOF(1); LOC(1); SEEK(1); FREEFILE; "
                      "FILEATTR(1, 2); INPUT$(2, #1); DIR$; CURDIR$(\"C\")"), "");
}

TEST(sema_strings_stmts)
{
    CHECK_STR(analyze("DIM F AS STRING * 4\nMID$(F, 1) = \"a\": LSET F = \"b\""), "");
    CHECK_STR(analyze("DIM N AS INTEGER\nMID$(N, 1) = \"a\""), "String variable required");
    CHECK_STR(analyze("MID$(A$, 1) = 5"), "Type mismatch");
    CHECK_STR(analyze("MID$(A$, \"x\") = \"a\""), "Type mismatch");
    CHECK_STR(analyze("DIM N AS INTEGER\nLSET N = \"a\""),
              "Record/String assignment required");
    CHECK_STR(analyze("LSET A$ = 5"), "String expression required");
    CHECK_STR(analyze("DIM F AS STRING * 6\nFIELD #1, 5 AS F"),
              "Variable-length string required");
    CHECK_STR(analyze("FIELD #1, \"a\" AS B$"), "Type mismatch");
    CHECK_STR(analyze("DIM B$(2)\nFIELD #1, 5 AS A$, 2 AS B$(1)"), "");
    /* SWAP: any two strings, fixed-length of any length or not */
    CHECK_STR(analyze("DIM A AS STRING * 5, B AS STRING * 3\nSWAP A, B: SWAP A, V$"), "");
    CHECK_STR(analyze("DATE$ = \"01-01-2000\": TIME$ = T$: ERR = 5"), "");
    CHECK_STR(analyze("DATE$ = 5"), "Type mismatch");
    CHECK_STR(analyze("TRON: TROFF"), "Statement Ignored|Statement Ignored");
    CHECK_STR(analyze("10 RUN 10"), "");
    CHECK_STR(analyze("RUN 20"), "Label not defined");
}

TEST(sema_graphics)
{
    CHECK_STR(analyze("DIM A(10) AS INTEGER\nGET (1, 1)-(2, 2), A: PUT (1, 1), A(2)\n"
                      "PALETTE USING A(0): PAINT (1, 1), \"x\", 2, \"y\""), "");
    CHECK_STR(analyze("PSET (1, 2), \"a\""), "Type mismatch");
    CHECK_STR(analyze("PSET (\"a\", 2)"), "Type mismatch");
    CHECK_STR(analyze("LINE (1, 2)-(3, 4), 1, B, \"a\""), "Type mismatch");
    CHECK_STR(analyze("CIRCLE (1, 2), \"a\""), "Type mismatch");
    CHECK_STR(analyze("PAINT (1, 2), 1, 2, 3"), "Syntax error");
    CHECK_STR(analyze("PAINT (1, 2), \"a\", \"b\""), "Type mismatch");
    CHECK_STR(analyze("PALETTE USING X"), "Array not defined");
    CHECK_STR(analyze("GET (1, 1)-(2, 2), X"), "Array not defined");
    CHECK_STR(analyze("SOUND 1"), "Comma missing");
    CHECK_STR(analyze("PLAY 1"), "String expression required");
    CHECK_STR(analyze("DRAW 1"), "String expression required");
    CHECK_STR(analyze("SCREEN \"a\""), "Type mismatch");
    CHECK_STR(analyze("PCOPY 1"), "Comma missing");
    CHECK_STR(analyze("SCREEN 9, , 1, 0: X% = POINT(1, 2): Y! = POINT(0) + PMAP(1, 0)"), "");
}

TEST(sema_events)
{
    /* without /V or /W, as BC 7.1 */
    CHECK_STR(analyze("ON KEY(1) GOSUB 10\n10 RETURN"),
              "ON event without /V or /W on command line");
    CHECK_STR(analyze("KEY(1) ON"), "ON event without /V or /W on command line");
    CHECK_STR(analyze("STRIG(0) OFF"), "ON event without /V or /W on command line");
    CHECK_STR(analyze("EVENT ON"), "EVENT ON without /v or /w on command line");
    /* these do not need them */
    CHECK_STR(analyze("TIMER ON: PEN OFF: PLAY STOP: UEVENT ON: STRIG ON: EVENT OFF"), "");
    CHECK_STR(analyze("KEY ON: KEY LIST: KEY 1, \"x\""), "");
    CHECK_STR(analyze("KEY 1, 2"), "String expression required");
}

TEST(sema_isam)
{
    const char *types = "TYPE R\nA AS INTEGER\nEND TYPE\n"
                        "TYPE S\nQ AS R\nZ AS SINGLE\nEND TYPE\n";
    char src[512];
    sprintf(src, "%sDIM X AS R\nOPEN \"a\" FOR ISAM R \"t\" AS 1\n"
            "INSERT 1, X: SEEKGE 1, \"a\", 2, 3.5: N% = SAVEPOINT\n"
            "PRINT BOF(1); GETINDEX$(1); TEXTCOMP(\"a\", \"b\")", types);
    CHECK_STR(analyze(src), "");
    CHECK_STR(lastType, "INTEGER");
    CHECK_STR(analyze("OPEN \"a\" FOR ISAM Q \"t\" AS 1"), "TYPE not defined");
    CHECK_STR(analyze("DIM N AS INTEGER\nOPEN \"a\" FOR ISAM N \"t\" AS 1"),
              "TYPE not defined");
    /* BC 7.1: no SINGLE element, names of 30 characters at most; nested
       TYPEs are not checked */
    sprintf(src, "%sOPEN \"a\" FOR ISAM S \"t\" AS 1", types);
    CHECK_STR(analyze(src), "Type not valid for ISAM open");
    CHECK_STR(analyze("TYPE L\nabcdefghijabcdefghijabcdefghijk AS INTEGER\n"
                      "END TYPE\nOPEN \"a\" FOR ISAM L \"t\" AS 1"),
              "Type not valid for ISAM open");
    CHECK_STR(analyze("TYPE L\nabcdefghijabcdefghijabcdefghij AS INTEGER\n"
                      "END TYPE\nTYPE M\nX AS L\nEND TYPE\n"
                      "OPEN \"a\" FOR ISAM M \"t\" AS 1"), "");
    CHECK_STR(analyze("OPEN 3 FOR ISAM R \"t\" AS 1"),
              "String expression required");
    /* both errors, as BC */
    CHECK_STR(analyze("INSERT \"a\", N"), "Type mismatch|Record variable required");
    sprintf(src, "%sDIM X AS R\nSEEKEQ 1, X", types);
    CHECK_STR(analyze(src), "Typed variable not allowed in expression");
    CHECK_STR(analyze("CREATEINDEX 1, \"i\", 1, 2"), "String expression required");
    CHECK_STR(analyze("N = TEXTCOMP(1, \"a\")"), "Type mismatch");
}

TEST(sema_statements)
{
    CHECK_STR(analyze("FOR S$ = 1 TO 2: NEXT"), "FOR index variable illegal");
    CHECK_STR(analyze("FOR I = 1 TO \"a\": NEXT"), "Type mismatch");
    CHECK_STR(analyze("LINE INPUT X"), "String variable required");
    CHECK_STR(analyze("SWAP A%, B!"), "Type mismatch");
    CHECK_STR(analyze("ERASE Q"), "Array not defined");
    CHECK_STR(analyze("DIM Q(3)\nERASE Q\nSWAP A, B"), "");
    CHECK_STR(analyze("WHILE \"x\": WEND"), "Type mismatch");
    CHECK_STR(analyze("PRINT USING 5; 1"), "String expression required");
    CHECK_STR(analyze("IF 1 THEN X$ = 1 ELSE PRINT"), "Type mismatch");
}

/* VB: FUNCTION ... AS type, records as results, BYVAL strings and records */
#define TYPE_R "TYPE R\nA AS INTEGER\nS AS STRING * 4\nEND TYPE\n"
TEST(sema_vb_functions)
{
    CHECK_STR(analyze("DECLARE FUNCTION F (X) AS LONG\nPRINT F(1) + F&(2)\n"
                      "FUNCTION F (X) AS LONG\nF = X\nEND FUNCTION"), "");
    CHECK_STR(analyze("DECLARE FUNCTION F (X) AS LONG\n"
                      "FUNCTION F (X)\nEND FUNCTION"),
              "Duplicate definition");
    CHECK_STR(analyze("DECLARE FUNCTION F% (X) AS LONG"), "Syntax error");
    CHECK_STR(analyze("DECLARE FUNCTION F AS NOTYPE"), "TYPE not defined");
    CHECK_STR(analyze("DECLARE FUNCTION F AS STRING\nPRINT F + 1"),
              "Type mismatch");
    CHECK_STR(analyze(TYPE_R "DECLARE FUNCTION F (X) AS R\nDIM V AS R\n"
                      "V = F(1)\nPRINT F(1).A; F(2).S\n"
                      "FUNCTION F (X) AS R\nF.A = 1\nF.S = \"a\"\n"
                      "F.A = F.A + 1\nDIM W AS R\nF = W\nEND FUNCTION"), "");
    CHECK_STR(analyze(TYPE_R "DECLARE FUNCTION F AS R\nPRINT F.A; F().A"),
              "");
    CHECK_STR(analyze(TYPE_R "DECLARE FUNCTION F AS R\nPRINT F.B"),
              "Element not defined");
    CHECK_STR(analyze(TYPE_R "DECLARE FUNCTION F (X) AS R\nPRINT F.A"),
              "Argument-count mismatch");
    CHECK_STR(analyze(TYPE_R "DECLARE FUNCTION F (X) AS R\nF(1).A = 2"),
              "Variable required");
    CHECK_STR(analyze(TYPE_R "DECLARE FUNCTION F AS R\nF.A = 2"),
              "Variable required");
    CHECK_STR(analyze(TYPE_R "DECLARE FUNCTION F AS R\nX = F"),
              "Typed variable not allowed in expression");
}

#define CLASS_C "CLASS C\nPUBLIC A AS INTEGER, O AS C\nPRIVATE P AS STRING\n" \
                "SUB M (X AS INTEGER)\nA = X: P = \"m\": Q = 5\nEND SUB\n" \
                "PROPERTY Q AS LONG\nGET\nQ = A\nEND GET\n" \
                "SET\nA = value\nEND SET\nEND PROPERTY\n" \
                "READONLY PROPERTY R AS C\nGET\nR = ME\nEND GET\n" \
                "END PROPERTY\nEND CLASS\nDIM V AS C, W AS NEW C\n"

TEST(sema_classes)
{
    CHECK_STR(analyze(CLASS_C "V = W: SET V = NEW C\nV.A = V.O.R.A + V.Q\n"
                      "V.M 5\nV.M (5) * 2\nCALL V.M(5): V.Q = 3.5\n"
                      "PRINT V IS W; V.R IS NOTHING\nV = NOTHING"), "");
    /* not a label */
    CHECK_STR(analyze(CLASS_C "V.M: X = 1"), "Argument-count mismatch");
    CHECK_STR(analyze(CLASS_C "V.P = \"\""), "Member is PRIVATE");
    CHECK_STR(analyze(CLASS_C "V.Z = 1"), "Element not defined");
    CHECK_STR(analyze(CLASS_C "V.R = W"), "PROPERTY cannot be assigned");
    CHECK_STR(analyze(CLASS_C "V.M"), "Argument-count mismatch");
    CHECK_STR(analyze(CLASS_C "V.A"), "Equal sign missing");
    CHECK_STR(analyze(CLASS_C "SET X = 1"), "Object required");
    CHECK_STR(analyze(CLASS_C "X = V"),
              "Typed variable not allowed in expression");
    CHECK_STR(analyze(CLASS_C "V = 1"), "Type mismatch");
    CHECK_STR(analyze("CLASS C\nPUBLIC A AS LONG\nPUBLIC A AS LONG\n"
                      "END CLASS"), "Duplicate definition");
    /* the errors of a method are reported once */
    CHECK_STR(analyze("CLASS C\nSUB M\nX = \"a\"\nEND SUB\nEND CLASS"),
              "Type mismatch");
}

TEST(sema_class_words)
{
    /* none of the words of classes is reserved */
    CHECK_STR(analyze("class = 1: new = 2: me = 3: set = 4: nothing = 5\n"
                      "public = 6: private = 7: property = 8\n"
                      "PRINT new; me; nothing\nset.x = 1: PRINT me.q"), "");
    CHECK_STR(analyze("DECLARE SUB CLASS (X)\nDECLARE SUB SET (X)\n"
                      "A = 1\nCLASS A\nSET A"), "");
    CHECK_STR(analyze(CLASS_C "me = 1: new = 2: PRINT me + new"), "");
    CHECK_STR(analyze("A.B 5"), "Equal sign missing");
    CHECK_STR(analyze("CLASS C\nEND CLASS\nA.B: GOTO A.B"), "");
}

TEST(sema_try)
{
    CHECK_STR(analyze("TRY\nERROR 5\nCATCH WHEN ERR = 5\nTHROW\nCATCH\n"
                      "GOTO L\nEND TRY\nL: X = 1"), "");
    CHECK_STR(analyze("TRY\nX = 1\nEND TRY"), "TRY without CATCH or FINALLY");
    CHECK_STR(analyze("TRY\nX = 1\nCATCH"), "TRY without END TRY");
    CHECK_STR(analyze("TRY\nFINALLY\nCATCH\nEND TRY"),
              "CATCH or FINALLY after FINALLY");
    CHECK_STR(analyze("TRY\nGOTO L\nFINALLY\nEND TRY\nL: X = 1"),
              "Illegal jump into or out of TRY");
    CHECK_STR(analyze("GOTO L\nTRY\nL: X = 1\nCATCH\nEND TRY"),
              "Illegal jump into or out of TRY");
    CHECK_STR(analyze("TRY\nGOTO L\nCATCH\nL: X = 1\nEND TRY"),
              "Illegal jump into or out of TRY");
    CHECK_STR(analyze("TRY\nL: X = X + 1\nGOTO L\nFINALLY\nEND TRY"), "");
    CHECK_STR(analyze("DO\nTRY\nFINALLY\nEXIT DO\nEND TRY\nLOOP"),
              "Statement illegal in TRY or FINALLY");
    CHECK_STR(analyze("EXIT TRY"), "EXIT TRY not within TRY");
    CHECK_STR(analyze("THROW"), "THROW without argument outside CATCH");
    CHECK_STR(analyze("THROW \"a\""), "Type mismatch");
    CHECK_STR(analyze("CLASS C\nEND CLASS\nTRY\nTHROW NEW C\n"
                      "CATCH E AS C\nPRINT E IS NOTHING\n"
                      "CATCH E AS C WHEN ERR = 1\nEND TRY"), "");
    CHECK_STR(analyze("TRY\nCATCH E AS LONG\nEND TRY"), "Object required");
    /* the words are not reserved */
    CHECK_STR(analyze("try = 1: catch = 2: finally = 3: throw = 4\n"
                      "DIM throw(3): throw(2) = 6: PRINT try; catch; finally; throw(2)\n"
                      "TRY\ncatch = 5\nCATCH\nfinally = 5\nEND TRY"), "");
}
