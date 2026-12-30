/*
 * Semantic analysis tests: classes and TRY (not in BC).
 */
#include <string.h>

#include "test.h"

const char *analyze(const char *src);       /* t_sema.cpp */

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

#define CLASS_B "MUSTINHERIT CLASS B\nPRIVATE P AS LONG\nPROTECTED Q AS LONG\n" \
                "OVERRIDABLE SUB M (X)\nEND SUB\nSUB N\nEND SUB\n" \
                "MUSTOVERRIDE FUNCTION O\nEND CLASS\n"
#define CLASS_D "CLASS D: INHERITS B\nOVERRIDES FUNCTION O\nO = Q\n" \
                "END FUNCTION\nSUB K\nM 1\nMYBASE.M 2\nN\nEND SUB\n" \
                "END CLASS\nDIM V AS B, W AS D\n"

TEST(sema_inherits)
{
    CHECK_STR(analyze(CLASS_B CLASS_D "V = NEW D: V = W: W = V: V.M 1\n"
                      "PRINT TYPEOF V IS D; V IS W; V.O + W.O"), "");
    CHECK_STR(analyze(CLASS_B CLASS_D "V = NEW B"), "Class is MUSTINHERIT");
    CHECK_STR(analyze(CLASS_B CLASS_D "PRINT W.Q"), "Member is PROTECTED");
    CHECK_STR(analyze(CLASS_B CLASS_D "PRINT W.P"), "Member is PRIVATE");
    CHECK_STR(analyze(CLASS_B "CLASS E\nEND CLASS\n" CLASS_D
                      "DIM X AS E\nX = V"), "Type mismatch");
    CHECK_STR(analyze(CLASS_B "CLASS E\nINHERITS B\nEND CLASS"),
              "MUSTOVERRIDE member not defined");
    CHECK_STR(analyze("CLASS E\nMUSTOVERRIDE SUB S\nEND CLASS"),
              "MUSTINHERIT missing");
#define CLASS_E CLASS_B "MUSTINHERIT CLASS E\nINHERITS B\n"
    CHECK_STR(analyze(CLASS_E "SUB M (X)\nEND SUB\nEND CLASS"),
              "OVERRIDES missing");
    CHECK_STR(analyze(CLASS_E "SUB N\nEND SUB\nEND CLASS"),
              "Duplicate definition");
    CHECK_STR(analyze(CLASS_E "OVERRIDES SUB N\nEND SUB\nEND CLASS"),
              "No OVERRIDABLE member to override");
    CHECK_STR(analyze(CLASS_E "OVERRIDES SUB M\nEND SUB\nEND CLASS"),
              "Argument-count mismatch");
    CHECK_STR(analyze(CLASS_E "PUBLIC Q AS LONG\nEND CLASS"),
              "Duplicate definition");
    /* a PRIVATE member of the base is not in the way */
    CHECK_STR(analyze(CLASS_E "PUBLIC P AS STRING\nEND CLASS"), "");
    CHECK_STR(analyze(CLASS_E "SUB S\nPRINT MYBASE.O\nEND SUB\nEND CLASS"),
              "Member is MUSTOVERRIDE");
    CHECK_STR(analyze(CLASS_E "SUB S\nMYBASE.FINALIZE\nEND SUB\nEND CLASS"),
              "FINALIZE of the base class is called automatically");
    CHECK_STR(analyze("CLASS E\nDIM X AS LONG\nINHERITS E\nEND CLASS"),
              "TYPE not defined");
    CHECK_STR(analyze(CLASS_B "MUSTINHERIT CLASS E\nDIM X AS LONG\n"
                      "INHERITS B\nEND CLASS"),
              "INHERITS must come first in CLASS");
}

TEST(sema_base_new)
{
#define CLASS_N "CLASS B\nSUB NEW (X)\nEND SUB\nEND CLASS\n" \
                "CLASS D\nINHERITS B\n"
    CHECK_STR(analyze(CLASS_N "SUB NEW\nMYBASE.NEW 1\nEND SUB\nEND CLASS\n"
                      "DIM V AS NEW D"), "");
    CHECK_STR(analyze(CLASS_N "SUB NEW\n10 MYBASE.NEW 1\nEND SUB\nEND CLASS"),
              "");
    CHECK_STR(analyze(CLASS_N "SUB NEW\nEND SUB\nEND CLASS"),
              "MYBASE.NEW must be the first statement of SUB NEW");
    CHECK_STR(analyze(CLASS_N "SUB S\nMYBASE.NEW 1\nEND SUB\nEND CLASS"),
              "MYBASE.NEW must be the first statement of SUB NEW");
    /* without SUB NEW: that of the base */
    CHECK_STR(analyze(CLASS_N "END CLASS\nDIM V AS NEW D(1)"), "");
    CHECK_STR(analyze("CLASS B\nEND CLASS\nCLASS D\nINHERITS B\nSUB NEW\n"
                      "MYBASE.NEW\nEND SUB\nEND CLASS"), "");
    /* the words are not reserved */
    CHECK_STR(analyze("CLASS B\nPUBLIC overrides AS LONG, protected AS LONG\n"
                      "END CLASS\ninherits = 1: overrides = 2: mybase = 3\n"
                      "typeof = 4: mustinherit = 6: DIM typeof(2)\n"
                      "PRINT inherits; mybase; typeof; typeof(1)"), "");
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
