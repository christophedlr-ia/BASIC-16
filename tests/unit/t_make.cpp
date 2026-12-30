/* MAKE16: projects, dependencies (src/make16) */
#include "test.h"

#include <stdio.h>
#include <string.h>

#include "../../src/make16/project.h"
#include "../../src/make16/scan.h"

using namespace b16;

static void put(const char *name, const char *text)
{
    FILE *f = fopen(name, "wb");
    fputs(text, f);
    fclose(f);
}

TEST(make_project)
{
    Project p;
    char exe[40];
    put("B16UT.PRJ", "# x\r\n\r\n exe=shop\r\ncompile = /AH /E\r\n"
        "debug = on\r\nruntime = QBX\r\nfile = MAIN.BAS /X  /D\r\n"
        "file=A.CLS\r\nFILE = B.LIB\r\n");
    CHECK(p.load("B16UT.PRJ"));
    CHECK_INT(p.count(), 3);
    CHECK_STR(p.at(0).switches, "/X  /D");
    CHECK_STR(p.compile, "/AH /E");
    CHECK(p.qbx && p.debug);
    CHECK_INT(p.at(1).kind(), FK_CLASS);
    CHECK_INT(p.find("b.lib"), 2);
    CHECK(p.exeName("B16UT.PRJ", exe, sizeof exe));
    CHECK_STR(exe, "shop.EXE");
    p.toFront(2);
    p.remove(1);
    CHECK(p.add("N.BI") && p.save("B16UT.PRJ") && p.load("B16UT.PRJ"));
    CHECK_INT(p.count(), 3);
    CHECK_STR(p.at(0).name, "B.LIB");
    CHECK_STR(p.at(1).name, "A.CLS");
    CHECK_INT(p.at(2).kind(), FK_OTHER);
    put("B16UT.PRJ", "exe = A\nruntime = c\n");
    CHECK(!p.load("B16UT.PRJ"));
    CHECK_STR(p.error(), "B16UT.PRJ(2) : not understood: runtime = c");
    remove("B16UT.PRJ");
    put("B16UT.MAK", "MAIN\r\nMOD.BAS\r\n");
    CHECK(p.load("B16UT.MAK"));
    CHECK_STR(p.at(0).name, "MAIN.BAS");
    CHECK_INT(p.count(), 2);
    remove("B16UT.MAK");
}

static const char *line(const char *text)
{
    static char r[80];
    char inc[60];
    Scan s;
    memset(&s, 0, sizeof s);
    scanLine(text, s, inc, sizeof inc);
    sprintf(r, "%s%s%s%s", s.needsE ? "E" : "", s.needsX ? "X" : "",
            s.needsV ? "V" : "", inc);
    return r;
}

TEST(make_scan)
{
    CHECK_STR(line("'$INCLUDE: 'QBX.BI'"), "QBX.BI");
    CHECK_STR(line("REM $include:'a.bi'"), "a.bi");
    CHECK_STR(line("PRINT \"'$INCLUDE: 'X'\""), "");
    CHECK_STR(line("' see $INCLUDE: 'X'"), "");
    CHECK_STR(line("x = 1 '$DYNAMIC $INCLUDE: 'Y.BI'"), "Y.BI");
    CHECK_STR(line("10 ON ERROR GOTO 5"), "E");
    CHECK_STR(line("on local error resume next"), "EX");
    CHECK_STR(line("IF a THEN RESUME ELSE x"), "X");
    CHECK_STR(line("RESUME: b"), "X");
    CHECK_STR(line("RESUME again"), "E");
    CHECK_STR(line("PRINT \"RESUME\" ' ON ERROR"), "");
    CHECK_STR(line("ON TIMER(1) GOSUB t"), "V");
    CHECK_STR(line("ON k GOSUB a, b: KEY ON"), "");
}
