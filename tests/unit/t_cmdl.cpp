#include "test.h"
#include "../../src/common/cmdline.h"
#include "../../src/common/path.h"
#include "../../src/common/platform.h"

using namespace b16;

static CmdLine c;           /* too big for the DOS stack */

TEST(cmdline_empty)
{
    CHECK_INT(c.parseString(""), CMD_OK);
    CHECK_INT(c.fieldCount(), 0);
    CHECK_INT(c.switchCount(), 0);
    CHECK(!c.terminated());
}

TEST(cmdline_bc_fields)
{
    CHECK_INT(c.parseString("PROG.BAS,OUT.OBJ,LIST.LST;"), CMD_OK);
    CHECK_INT(c.fieldCount(), 3);
    CHECK_STR(c.first(0), "PROG.BAS");
    CHECK_STR(c.first(1), "OUT.OBJ");
    CHECK_STR(c.first(2), "LIST.LST");
    CHECK(c.terminated());
}

TEST(cmdline_empty_field)
{
    CHECK_INT(c.parseString("PROG,,LIST"), CMD_OK);
    CHECK_INT(c.fieldCount(), 3);
    CHECK(c.first(1) == 0);
    CHECK_STR(c.first(2), "LIST");
    CHECK(c.first(5) == 0);
}

TEST(cmdline_link_items)
{
    CHECK_INT(c.parseString("A+B C , PROG.EXE,,QBX.LIB+MY"), CMD_OK);
    CHECK_INT(c.fieldCount(), 4);
    CHECK_INT(c.field(0).count, 3);
    CHECK_STR(c.field(0).items[0], "A");
    CHECK_STR(c.field(0).items[1], "B");
    CHECK_STR(c.field(0).items[2], "C");
    CHECK_INT(c.field(3).count, 2);
    CHECK_STR(c.field(3).items[1], "MY");
}

TEST(cmdline_switches)
{
    CHECK_INT(c.parseString("-ST:4096 PROG -noe;IGNORED"), CMD_OK);
    CHECK_INT(c.switchCount(), 2);
    CHECK_STR(c.switchAt(0).name, "ST");
    CHECK_STR(c.switchAt(0).value, "4096");
    CHECK(c.findSwitch("NOE") != 0);
    CHECK(c.findSwitch("NOE")->value == 0);
    CHECK(c.findSwitch("MAP") == 0);
    CHECK_INT(c.fieldCount(), 1);
    CHECK_INT(c.field(0).count, 1);
    CHECK(c.terminated());
}

TEST(cmdline_dos_slash_switches)
{
    CHECK_INT(c.parseString("/O/E PROG"), CMD_OK);
#ifdef B16_HOST_DOS
    CHECK_INT(c.switchCount(), 2);
    CHECK_STR(c.switchAt(1).name, "E");
    CHECK_STR(c.first(0), "PROG");
    CHECK_INT(c.parseString("PROG/O,X"), CMD_OK);
    CHECK_STR(c.first(0), "PROG");
    CHECK_STR(c.switchAt(0).name, "O");
    CHECK_STR(c.first(1), "X");
#else
    /* On Unix, "/O/E" is an absolute path. */
    CHECK_INT(c.switchCount(), 0);
    CHECK_STR(c.first(0), "/O/E");
#endif
}

TEST(cmdline_empty_switch)
{
    CHECK_INT(c.parseString("- PROG"), CMD_ERR_EMPTY_SWITCH);
}

TEST(cmdline_argv_join)
{
    const char *argv[] = { "PROG.BAS,", "OUT.OBJ", ";" };
    CHECK_INT(c.parse(3, argv), CMD_OK);
    CHECK_INT(c.fieldCount(), 2);
    CHECK_STR(c.first(1), "OUT.OBJ");
    CHECK(c.terminated());
}

TEST(cmdline_too_long)
{
    static char big[CMD_BUF_SIZE + 10];
    for (int i = 0; i < CMD_BUF_SIZE + 9; ++i)
        big[i] = 'A';
    big[CMD_BUF_SIZE + 9] = '\0';
    CHECK_INT(c.parseString(big), CMD_ERR_TOO_LONG);
}

TEST(cmdline_append)
{
    CHECK_INT(c.parseString("A+B +"), CMD_OK);
    CHECK_INT(c.lastSeparator(), '+');
    CHECK_INT(c.append("C"), CMD_OK);
    CHECK_INT(c.lastSeparator(), 0);
    CHECK_INT(c.nextField(), CMD_OK);
    CHECK_INT(c.append("X,"), CMD_OK);
    CHECK_INT(c.lastSeparator(), ',');
    CHECK_INT(c.fieldCount(), 3);
    CHECK_INT(c.field(0).count, 3);
    CHECK_STR(c.field(0).items[2], "C");
    CHECK_STR(c.first(1), "X");
    CHECK(!c.field(1).byComma);
    CHECK(c.field(2).byComma);
}

TEST(path_ext)
{
    char out[32];
    CHECK(replaceExt("PROG.BAS", ".OBJ", out, sizeof out));
    CHECK_STR(out, "PROG.OBJ");
    CHECK(replaceExt("C:\\DIR.X\\PROG", ".OBJ", out, sizeof out));
    CHECK_STR(out, "C:\\DIR.X\\PROG.OBJ");
    CHECK(defaultExt("PROG", ".BAS", out, sizeof out));
    CHECK_STR(out, "PROG.BAS");
    CHECK(defaultExt("PROG.TXT", ".BAS", out, sizeof out));
    CHECK_STR(out, "PROG.TXT");
    CHECK(!replaceExt("VERYLONGNAME", ".OBJ", out, 8));
}

TEST(platform_stricmp)
{
    CHECK_INT(stricmp_a("Print", "PRINT"), 0);
    CHECK(stricmp_a("A", "B") < 0);
    CHECK(stricmp_a("ab", "a") > 0);
}
