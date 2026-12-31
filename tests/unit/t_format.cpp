/* IDE16: lines put in order and checked, list of procedures (src/ide) */
#include "test.h"

#include <string.h>

#include "../../src/ide/format.h"
#include "../../src/ide/outline.h"

using namespace b16;

static void fill(Text &t, const char *s)
{
    Pos a, end;
    a.set(0, 0);
    t.replace(a, t.end(), s, strlen(s), end);
}

/* The line in order; as it is if there is nothing to do */
static const char *tidy(const char *s, int line = 0)
{
    static char out[LINE_ROOM];
    static char same[LINE_ROOM];
    Text t;
    int n;
    fill(t, s);
    if (formatLine(t, line, out, n)) {
        out[n] = '\0';
        return out;
    }
    n = t.length(line);
    memcpy(same, t.line(line), n);
    same[n] = '\0';
    return same;
}

static const char *check(const char *s, int line = 0)
{
    Text t;
    int at, col;
    fill(t, s);
    const char *e = checkLine(t, line, at, col);
    return e ? e : "";
}

TEST(format_line)
{
    CHECK_STR(tidy("if a=1then?\"x\";b:goto 10"),
              "IF a = 1 THEN PRINT \"x\"; b: GOTO 10");
    CHECK_STR(tidy("for i=-1to 9step-2"), "FOR i = -1 TO 9 STEP -2");
    CHECK_STR(tidy("x=a-1:y=-a"), "x = a - 1: y = -a");
    /* blanks are never taken away */
    CHECK_STR(tidy("  Row    as integer  'the  row"),
              "  Row    AS INTEGER  'the  row");
    /* DATA, remarks and strings are not touched */
    CHECK_STR(tidy("data if,a=b"), "DATA if,a=b");
    CHECK_STR(tidy("rem if a=b"), "REM if a=b");
    CHECK_STR(tidy("print\"a=b\""), "PRINT \"a=b\"");
    /* nor what the compiler would not read */
    CHECK_STR(tidy("a$ = \"x"), "a$ = \"x");
    /* again: nothing */
    CHECK_STR(tidy("IF a = 1 THEN PRINT \"x\"; b: GOTO 10"),
              "IF a = 1 THEN PRINT \"x\"; b: GOTO 10");
}

TEST(format_joined)
{
    CHECK_STR(tidy("x=1 _\n+2", 1), "+ 2");
    /* the _ of DATA is a value, as BC has it: the next line is another */
    CHECK_STR(tidy("data a, _\nif b=1then end", 1), "IF b = 1 THEN END");
}

TEST(check_line)
{
    CHECK_STR(check("PRINT (1"), "Right parenthesis missing");
    CHECK_STR(check("IF a = 1"), "THEN missing");
    CHECK_STR(check("DO WHLE x"), "Syntax error");
    CHECK_STR(check("x = 1 + _\n", 0), check("x = 1 +"));
    /* what depends on the other lines is not an error */
    CHECK_STR(check("NEXT"), "");
    CHECK_STR(check("END IF"), "");
    CHECK_STR(check("ELSEIF a THEN"), "");
    CHECK_STR(check("Show 1, 2"), "");
    CHECK_STR(check("  Row AS INTEGER"), "");
    CHECK_STR(check("PRIVATE Legs%"), "");
    CHECK_STR(check("END GET"), "");
    CHECK_STR(check("CATCH e AS Failure WHEN e.Code = 2"), "");
    CHECK_STR(check("p = NEW Pet(\"Rex\")"), "");
}

TEST(outline)
{
    Text t;
    Outline o;
    char buf[80];
    fill(t, "DIM SHARED a%, b(3)\n"
            "CLASS Pet\n"
            "  PUBLIC Nick AS STRING\n"
            "  SUB Grow\n"
            "  END SUB\n"
            "END CLASS\n"
            "DECLARE SUB Other\n"
            "function Twice&(n%)static\n"
            "END FUNCTION\n");
    o.scan(t);
    CHECK_INT(o.count(), 6);
    o.item(0, buf, sizeof buf);
    CHECK_STR(buf, "a%");
    o.item(4, buf, sizeof buf);
    CHECK_STR(buf, "  Grow SUB");
    CHECK_INT(o.of(4), 4);
    CHECK_INT(o.classOf(3), 2);
    CHECK_INT(o.classOf(7), -1);
    CHECK_INT(o.find("twice"), 5);
    CHECK_INT(o.find("grow"), -1);
}
