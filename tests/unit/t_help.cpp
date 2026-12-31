/* IDE16: the pages of the help, the word at the cursor (src/ide/help) */
#include "test.h"

#include <string.h>

#include "../../src/ide/help.h"

using namespace b16;

static const char pages[] =
    "= LINE INPUT, LINE INPUT #\r\n# Lines\r\n\r\nSee {GET #}.\r\n\r\n"
    "= GET #, GET, PUT\n# Files\n\n= not a page\n\n"
    "= GET graphics\n# Pictures\n\n| PRINT 1\n>  1\n\n"
    "= LEFT$, $INCLUDE\n# Strings\n\n"
    "= Files\n# A page, not a word\nlast\n";

static bool load(Help &h, const char *s)
{
    FILE *f = tmpfile();
    fwrite(s, 1, strlen(s), f);
    rewind(f);
    bool ok = h.load(f);
    fclose(f);
    return ok;
}

/* The title of the page for column col of a line */
static const char *at(const Help &h, const char *line, int col)
{
    char word[48];
    int p = h.find(line, strlen(line), col, word, sizeof word);
    return p < 0 ? "" : h.page(p).title;
}

TEST(help_pages)
{
    Help h;
    CHECK(load(h, pages));
    CHECK_INT(h.pages(), 5);
    CHECK_INT(h.count(), 9);
    CHECK_STR(h.name(0), "$INCLUDE");
    CHECK_STR(h.name(h.nearest("get")), "GET");
    CHECK_STR(h.name(h.nearest("zzz")), "PUT");
    CHECK_INT(h.page(0).count, 2);
    CHECK_INT(h.page(1).count, 2);
    CHECK_STR(h.line(h.page(4).first), "last");
    CHECK_INT(h.find("files", 5), 4);
    CHECK_INT(h.find("files", 5, true), -1);
    Help none;
    CHECK(!load(none, "nothing\n"));
}

TEST(help_word)
{
    Help h;
    load(h, pages);
    CHECK_STR(at(h, "line input #1, a$", 0), "Lines");
    CHECK_STR(at(h, "x=1:LINE  INPUT #1, a$", 12), "Lines");
    CHECK_STR(at(h, "GET #1, , a", 3), "Files");
    CHECK_STR(at(h, "GET (1, 2)-(3, 4), b", 1), "Pictures");
    CHECK_STR(at(h, "a$ = left$(b$, 1)", 10), "Strings");
    CHECK_STR(at(h, "a$ = LEFT(b$, 1)", 6), "Strings");
    CHECK_STR(at(h, "'$INCLUDE: 'X.BI'", 4), "Strings");
    /* a variable with the name of a page */
    CHECK_STR(at(h, "files = 1", 2), "");
    CHECK_STR(at(h, "", 0), "");
    CHECK_STR(at(h, "$", 1), "");
}

TEST(help_links)
{
    char buf[80];
    LinkSpan l[LINE_LINKS];
    int n;
    plainLine("{A}, {BC}   text", buf, sizeof buf, l, &n);
    CHECK_STR(buf, "A, BC       text");
    CHECK_INT(n, 2);
    CHECK_INT(l[1].col, 3);
    CHECK_INT(l[1].len, 2);
    CHECK_INT(plainLine("| a {b}", buf, sizeof buf), 7);
}
