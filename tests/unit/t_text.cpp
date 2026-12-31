/* IDE16: the text of a file, undo; the words of a line (src/ide) */
#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "../../src/ide/marks.h"
#include "../../src/ide/syntax.h"
#include "../../src/ide/text.h"

using namespace b16;

static Pos at(int l, int c)
{
    Pos p;
    p.set(l, c);
    return p;
}

static bool loadText(Text &t, const char *s)
{
    FILE *f = tmpfile();
    fwrite(s, 1, strlen(s), f);
    rewind(f);
    bool ok = t.load(f, strlen(s));
    fclose(f);
    return ok;
}

/* The file that would be written */
static const char *file(Text &t)
{
    static char buf[4096];
    FILE *f = tmpfile();
    t.write(f);
    rewind(f);
    buf[fread(buf, 1, sizeof buf - 1, f)] = '\0';
    fclose(f);
    return buf;
}

TEST(text_line_ends)
{
    Text t;
    Pos e;
    CHECK(loadText(t, "one\r\ntwo\nthree\r\r\n\x1A"));
    CHECK_INT(t.count(), 4);
    CHECK_INT(t.length(2), 6);
    CHECK_STR(file(t), "one\r\ntwo\nthree\r\r\n\x1A");
    /* a new line ends as the first one, the others stay */
    CHECK(t.replace(at(1, 1), at(1, 1), "\n", 1, e));
    CHECK_STR(file(t), "one\r\nt\r\nwo\nthree\r\r\n\x1A");
    CHECK(e == at(2, 0));
    CHECK(t.replace(at(0, 1), at(3, 2), "", 0, e));
    CHECK_STR(file(t), "oree\r\r\n\x1A");
    Pos a, b;
    CHECK(t.undo(a, b) && t.undo(a, b));
    CHECK_STR(file(t), "one\r\ntwo\nthree\r\r\n\x1A");
    CHECK(!t.modified() && !t.canUndo());
    CHECK(t.redo(a, b) && t.redo(a, b));
    CHECK_STR(file(t), "oree\r\r\n\x1A");
    CHECK(loadText(t, ""));
    CHECK_INT(t.count(), 1);
    CHECK(t.replace(at(0, 0), at(0, 0), "a\r\nb", 4, e));
    CHECK_INT(t.count(), 2);
    CHECK_INT(t.length(0), 1);
}

TEST(text_typing)
{
    Text t;
    Pos p = at(0, 0), a, b;
    int i;
    for (i = 0; i < 5; ++i)
        CHECK(t.type(p, p, "x", 1, p));
    CHECK(t.type(p, p, "\n", 1, p));
    for (i = 0; i < 3; ++i)
        CHECK(t.type(p, p, "y", 1, p));
    /* Backspace is another step, also over several keys */
    for (i = 0; i < 2; ++i)
        CHECK(t.type(at(1, p.col - 1), p, "", 0, p));
    CHECK_INT(t.length(1), 1);
    CHECK(t.undo(a, b) && t.length(1) == 3);
    CHECK(t.undo(a, b) && t.length(1) == 0);
    CHECK(t.undo(a, b) && t.count() == 1);
    CHECK(t.undo(a, b) && t.length(0) == 0 && !t.canUndo());
    while (t.canRedo())
        CHECK(t.redo(a, b));
    CHECK_INT(t.length(1), 1);
    /* Del: what follows; the cursor went elsewhere in between */
    CHECK(loadText(t, "abcdef"));
    p = at(0, 1);
    CHECK(t.type(p, at(0, 2), "", 0, p) && t.type(p, at(0, 2), "", 0, p));
    t.apart();
    CHECK(t.type(p, at(0, 2), "", 0, p));
    CHECK(t.undo(a, b) && t.length(0) == 4);
    CHECK(t.undo(a, b));
    CHECK_STR(file(t), "abcdef");
    /* typing over what is there */
    for (i = 0; i < 3; ++i)
        CHECK(t.type(at(0, i), at(0, i + 1), "z", 1, p));
    CHECK(t.type(p, p, "z", 1, p) && t.length(0) == 7);
    CHECK(t.undo(a, b));
    CHECK_STR(file(t), "abcdef");
    /* saved in the middle: it is modified again after an undo */
    CHECK(t.type(at(0, 0), at(0, 0), "1", 1, p));
    t.saved();
    CHECK(t.type(p, p, "2", 1, p));
    CHECK(t.modified());
    CHECK(t.undo(a, b) && !t.modified());
    CHECK(t.undo(a, b) && t.modified());
    CHECK(t.type(at(0, 0), at(0, 0), "3", 1, p) && t.modified());
    CHECK(t.undo(a, b) && t.modified());
}

/* Any changes, all undone, all made again; the memory full at any moment */
TEST(text_any)
{
    static char was[4096], now[4096];
    static const char *const parts[] = { "", "a", "bc\nd", "\n", "e\r\n\n",
                                         "long line " };
    Text t;
    Pos e, a, b;
    int i, k;
    srand(7);
    CHECK(loadText(t, "first\r\nsecond\nthird\r\n\nlast"));
    strcpy(was, file(t));
    for (i = 0; i < 400; ++i) {
        a = at(rand() % t.count(), 0);
        a.col = rand() % (t.length(a.line) + 1);
        b = a;
        if (rand() & 1) {
            b.line += rand() % (t.count() - a.line);
            b.col = rand() % (t.length(b.line) + 1);
            if (b < a)
                b = a;
        }
        const char *s = parts[rand() % 6];
        if (rand() % 3 == 0) {
            strcpy(now, file(t));
            textMemory = rand() % 300;
            bool ok = t.replace(a, b, s, strlen(s), e);
            textMemory = -1;
            if (!ok)
                CHECK_STR(file(t), now);
        } else if (rand() & 1) {
            CHECK(t.type(a, b, s, strlen(s), e));
        } else {
            CHECK(t.replace(a, b, s, strlen(s), e));
        }
        if (rand() % 10 == 0)
            for (k = rand() % 5; k-- && t.canUndo();)
                CHECK(t.undo(a, b));
    }
    strcpy(now, file(t));
    while (t.canUndo())
        CHECK(t.undo(a, b));
    CHECK_STR(file(t), was);
    while (t.canRedo())
        CHECK(t.redo(a, b));
    CHECK_STR(file(t), now);
}

static const char *kinds(const char *line)
{
    static char buf[200];
    int n = strlen(line), i = 0, state = 0;
    buf[n] = '\0';
    while (i < n) {
        TokenKind k;
        int l = nextToken(line, line + i, n - i, k, state);
        CHECK(l > 0 && i + l <= n);
        memset(buf + i, ".KTSNC"[k], l);
        i += l;
    }
    return buf;
}

TEST(syntax_words)
{
    CHECK_STR(kinds("PRINT \"a'b\"; x ' c"), "KKKKK.SSSSS....CCC");
    CHECK_STR(kinds("a$ = LEFT$(b$, 2)"), ".....KKKKK.....N.");
    CHECK_STR(kinds("DIM x AS STRING * 5"), "KKK...KK.TTTTTT...N");
    CHECK_STR(kinds("x = &HFF& + 1.5E+3# + .5"), "....NNNNN...NNNNNNN...NN");
    CHECK_STR(kinds("DATA it's, \"x:y\": PRINT"), "KKKK.......SSSSS..KKKKK");
    CHECK_STR(kinds("REM x"), "CCCCC");
    CHECK_STR(kinds("remark = 1"), ".........N");
    CHECK_STR(kinds("a: REM print"), "...CCCCCCCCC");
    CHECK_STR(kinds("PUBLIC New AS LONG"), "KKKKKK.KKK.KK.TTTT");
    CHECK_STR(kinds("class = p.print"), "...............");
    CHECK_STR(kinds("\"open"), "SSSSS");
    CHECK_STR(kinds("x1 = STRING$(3, 65)"), ".....KKKKKKK.N..NN.");
    CHECK_STR(kinds("\xE9t\xE9 = 1"), "......N");
}

/* Keeps the changes, as the IDE does while a program is stopped */
class Watching : public LineWatcher {
public:
    LineLog log;
    virtual void moved(const LineMove &m) { log.add(m); }
};

static bool sameLine(const Text &a, int i, const Text &b, int j)
{
    return a.length(i) == b.length(j) &&
           memcmp(a.line(i), b.line(j), a.length(i)) == 0;
}

TEST(marks_move)
{
    LineMove m;
    m.a = m.b = 3;                      /* Enter at the start of line 3 */
    m.added = 1;
    m.head = m.tail = true;
    CHECK_INT(lineAfter(m, 2), 2);
    CHECK_INT(lineAfter(m, 3), 4);
    CHECK_INT(lineAfter(m, 5), 6);
    CHECK_INT(lineBefore(m, 3), -1);
    CHECK_INT(lineBefore(m, 4), 3);
    m.tail = false;                     /* in the middle of it */
    m.head = false;
    CHECK_INT(lineAfter(m, 3), 3);
    CHECK_INT(lineBefore(m, 4), -1);
    m.b = 5;                            /* lines 3 to 5 become one */
    m.added = 0;
    CHECK_INT(lineAfter(m, 3), 3);
    CHECK_INT(lineAfter(m, 4), -1);
    CHECK_INT(lineAfter(m, 6), 4);
}

/* Whole lines added and removed anywhere, undone: every line that is left
   is found, in both directions, and no new line is taken for an old one */
TEST(marks_any)
{
    static char buf[4096];
    Text old, now;
    Watching w;
    int i, n = 0, count = 0;
    for (i = 0; i < 60; ++i)
        n += sprintf(buf + n, "line %d\n", i);
    CHECK(loadText(old, buf));
    CHECK(loadText(now, buf));
    now.watcher = &w;
    srand(7);
    for (int step = 0; step < 300; ++step) {
        int l = rand() % now.count(), k = rand() % 4;
        Pos from, end;
        if (k == 0) {
            sprintf(buf, "new %d\n", ++count);
            CHECK(now.replace(at(l, 0), at(l, 0), buf, strlen(buf), end));
        } else if (k == 1 && now.count() > 20) {
            CHECK(now.replace(at(l, 0), now.fit(at(l + rand() % 3, 0)), "",
                              0, end));
        } else if (k == 2) {
            now.undo(from, end);
        } else {
            now.redo(from, end);
        }
        if (step % 10)
            continue;
        for (i = 0; i + 1 < now.count(); ++i) {
            int was = w.log.then(i);
            if (now.length(i) > 3 && memcmp(now.line(i), "new", 3) == 0) {
                CHECK_INT(was, -1);
            } else if (was >= 0) {
                CHECK(sameLine(now, i, old, was));
                CHECK_INT(w.log.now(was), i);
            }
        }
    }
    now.watcher = 0;
}
