/*
 * Lexer tests. Expected behaviors were checked against the real BC 7.1
 * (tests/qbx/qbxrun.sh), see the wiki page "Lexical Rules".
 */
#include <stdio.h>
#include <string.h>

#include "test.h"
#include "../../src/bc16/lexer.h"

using namespace b16;

enum { DUMP_SIZE = 512 };

static char dump[DUMP_SIZE];
static Diag diag;

static void add(const char *s)
{
    int n = (int)strlen(dump);
    if (n && n + 1 < DUMP_SIZE) {
        dump[n++] = ' ';
        dump[n] = '\0';
    }
    strncat(dump, s, DUMP_SIZE - n - 1);
}

static void addText(const char *prefix, const char *text, int len, char sfx)
{
    char tmp[300];
    int n = (int)strlen(prefix);
    memcpy(tmp, prefix, n);
    if (len > 250)
        len = 250;
    memcpy(tmp + n, text, len);
    n += len;
    if (sfx)
        tmp[n++] = sfx;
    tmp[n] = '\0';
    add(tmp);
}

/*
 * Lexes src and returns a compact dump of its tokens:
 *   ID:NAME$  KW:PRINT  STR:abc  REM:text  I:5 L:70000 S:1.5 D:1D3 C:1@
 *   symbols as written, EOL, EOF.
 */
static const char *lex(const char *src)
{
    static const char ntypes[] = { 'I', 'L', 'S', 'D', 'C' };
    char tmp[64];

    dump[0] = '\0';
    diag = Diag();
    diag.setEcho(false);
    StringSource s(src);
    Lexer lx(s, diag);
    for (int guard = 0; guard < 200; ++guard) {
        const Token &t = lx.next();
        switch (t.kind) {
        case T_EOF:
            add("EOF");
            return dump;
        case T_EOL:
            add("EOL");
            break;
        case T_IDENT:
            addText("ID:", t.text, t.len, t.suffix);
            break;
        case T_KEYWORD:
            addText("KW:", keywordText(t.keyword), (int)strlen(keywordText(t.keyword)), 0);
            break;
        case T_STRING:
            addText("STR:", t.text, t.len, 0);
            break;
        case T_COMMENT:
            addText("REM:", t.text, t.len, 0);
            break;
        case T_NUMBER:
            if (t.ntype == NT_INTEGER || t.ntype == NT_LONG) {
                sprintf(tmp, "%c:%ld", ntypes[t.ntype], t.ival);
                add(tmp);
            } else {
                tmp[0] = ntypes[t.ntype];
                tmp[1] = ':';
                tmp[2] = '\0';
                addText(tmp, t.text, t.len, 0);
            }
            break;
        default:
            add(Lexer::kindName(t.kind));
            break;
        }
    }
    add("...");
    return dump;
}

TEST(lex_basic_statement)
{
    CHECK_STR(lex("PRINT A$; 1 + 2\n"),
              "KW:PRINT ID:A$ ; I:1 + I:2 EOL EOF");
    CHECK_INT(diag.severeCount(), 0);
}

TEST(lex_keywords_case_and_dollar)
{
    CHECK_STR(lex("a$ = \"x\": Print UCase$(a$)"),
              "ID:a$ = STR:x : KW:PRINT KW:UCASE$ ( ID:a$ ) EOL EOF");
    /* LEFT, MID, DATE are not reserved: only LEFT$, MID$, DATE$ are. */
    CHECK_STR(lex("LEFT = MID$(DATE)"), "ID:LEFT = KW:MID$ ( ID:DATE ) EOL EOF");
    CHECK_STR(lex("ENDIF"), "KW:ENDIF EOL EOF");
    /* CURRENCY is not a reserved word in BC 7.1. */
    CHECK_STR(lex("CURRENCY"), "ID:CURRENCY EOL EOF");
}

TEST(lex_keyword_with_suffix)
{
    /* BC: a reserved word + '$' is an ordinary name (PRINT$, TYPE$, InP$). */
    CHECK_STR(lex("PRINT$ = TYPE$ + InP$ + LEFT$(A$, 1)"),
              "ID:PRINT$ = ID:TYPE$ + ID:InP$ + KW:LEFT$ ( ID:A$ , I:1 ) EOL EOF");
    CHECK_INT(diag.severeCount(), 0);
    /* '!' too is an invalid character after a reserved word. */
    CHECK_STR(lex("ABS!"), "KW:ABS EOL EOF");
    CHECK_INT(diag.record(0).code, D_INVALID_CHAR);
    /* A lone '&' is an octal constant without digits: Overflow (BC). */
    CHECK_STR(lex("ABS& = 1"), "KW:ABS I:0 = I:1 EOL EOF");
    CHECK_INT(diag.record(0).code, D_OVERFLOW_NUM);
    /* BC: "PRINT% = 1" -> Invalid character at the '%'. */
    CHECK_STR(lex("PRINT% = 1"), "KW:PRINT = I:1 EOL EOF");
    CHECK_INT(diag.severeCount(), 1);
    CHECK_INT(diag.record(0).code, D_INVALID_CHAR);
    CHECK_INT(diag.record(0).col, 6);
    /* '#' after a keyword is a file number sign. */
    CHECK_STR(lex("PRINT#1, X"), "KW:PRINT # I:1 , ID:X EOL EOF");
    CHECK_INT(diag.severeCount(), 0);
}

TEST(lex_identifiers)
{
    CHECK_STR(lex("X.Y = PRINT.X + A1.B2#"),
              "ID:X.Y = ID:PRINT.X + ID:A1.B2# EOL EOF");
    CHECK_STR(lex("REMARK = 2"), "ID:REMARK = I:2 EOL EOF");
    CHECK_STR(lex("FNX%"), "ID:FNX% EOL EOF");
}

TEST(lex_identifier_max_length)
{
    /* 41 characters: BC splits after the 40th. */
    CHECK_STR(lex("ABCDEFGHIJABCDEFGHIJABCDEFGHIJABCDEFGHIJK = 2"),
              "ID:ABCDEFGHIJABCDEFGHIJABCDEFGHIJABCDEFGHIJ ID:K = I:2 EOL EOF");
}

TEST(lex_decimal_types)
{
    /* Separated by ';': blanks alone would join the numbers. */
    CHECK_STR(lex("X 32767; 32768; 2147483647; 2147483648; 0"),
              "ID:X I:32767 ; L:32768 ; L:2147483647 ; D:2147483648 ; I:0 EOL EOF");
    CHECK_STR(lex("X 1%; 1&; 1!; 1#; 1@; 1.5@; 70000&"),
              "ID:X I:1 ; L:1 ; S:1 ; D:1 ; C:1 ; C:1.5 ; L:70000 EOL EOF");
    CHECK_STR(lex("X 1.5; 1E3; 1D3; 12345678; 1.2345678; 1.234567; .5; 5."),
              "ID:X S:1.5 ; S:1E3 ; D:1D3 ; L:12345678 ; D:1.2345678 ; S:1.234567 ; S:.5 ; S:5. EOL EOF");
    CHECK_STR(lex("X 0.000000012345678; 1.0E+3; 1E-3; 2.5D-2"),
              "ID:X D:0.000000012345678 ; S:1.0E+3 ; S:1E-3 ; D:2.5D-2 EOL EOF");
    CHECK_INT(diag.severeCount(), 0);
}

TEST(lex_blanks_in_numbers)
{
    /* Checked with BC: PRINT 1 2 3 -> 123; 1 .5 and 1. 5 -> 1.5; 1 E 2 -> 100 */
    CHECK_STR(lex("PRINT 1 2 3"), "KW:PRINT I:123 EOL EOF");
    CHECK_STR(lex("X 1 .5; 1. 5; 1 E 2; 1E 2; 1 2E1; 1.5 2"),
              "ID:X S:1.5 ; S:1.5 ; S:1E2 ; S:1E2 ; S:12E1 ; S:1.52 EOL EOF");
    /* 12 34! -> 1234; 1 2% -> 12; 32767 1 -> 327671 (LONG); tabs too */
    CHECK_STR(lex("X 12 34!; 1 2%; 32767 1; 1\t2"),
              "ID:X S:1234 ; I:12 ; L:327671 ; I:12 EOL EOF");
    /* Not across an identifier, and not in a line number: 10 20 PRINT */
    CHECK_STR(lex("X 5 X 1"), "ID:X I:5 ID:X I:1 EOL EOF");
    CHECK_STR(lex("10 20 PRINT"), "I:10 I:20 KW:PRINT EOL EOF");
    CHECK_STR(lex("X 1 ELSE 2 TO 3"), "ID:X I:1 KW:ELSE I:2 KW:TO I:3 EOL EOF");
}

TEST(lex_exponent_needs_digits)
{
    /* BC prints "1  0" for PRINT 1E: the number 1, then variable E. */
    CHECK_STR(lex("1E"), "I:1 ID:E EOL EOF");
    CHECK_STR(lex("1E+"), "I:1 ID:E + EOL EOF");
}

TEST(lex_illegal_type_char)
{
    CHECK_STR(lex("100000%"), "I:0 EOL EOF");
    CHECK_INT(diag.severeCount(), 1);
    CHECK_INT(diag.record(0).code, D_ILLEGAL_TYPE_CHAR_NUM);
    lex("1.5%");
    CHECK_INT(diag.record(0).code, D_ILLEGAL_TYPE_CHAR_NUM);
    lex("1.5&");
    CHECK_INT(diag.record(0).code, D_ILLEGAL_TYPE_CHAR_NUM);
}

TEST(lex_radix)
{
    /* BC: PRINT &HFFFF; &HFFFF&; &H10000; &O17; &17 -> -1 65535 65536 15 15 */
    CHECK_STR(lex("&HFFFF &HFFFF& &H10000 &O17 &17 &h7fff"),
              "I:-1 L:65535 L:65536 I:15 I:15 I:32767 EOL EOF");
    /* &HFFFF% -1, &H8000& 32768, &O177777 -1, &O200000 65536 */
    CHECK_STR(lex("&HFFFF% &H8000& &O177777 &O200000"),
              "I:-1 L:32768 I:-1 L:65536 EOL EOF");
    CHECK_STR(lex("&HFFFFFFFF &H80000000"),
              "L:-1 L:-2147483648 EOL EOF");
    CHECK_INT(diag.severeCount(), 0);
}

TEST(lex_radix_errors)
{
    lex("&H100000000");
    CHECK_INT(diag.severeCount(), 1);
    CHECK_INT(diag.record(0).code, D_OVERFLOW_NUM);
    /* BC reports &HG as an overflow too. */
    CHECK_STR(lex("&HG"), "I:0 ID:G EOL EOF");
    CHECK_INT(diag.record(0).code, D_OVERFLOW_NUM);
    lex("&H10000%");
    CHECK_INT(diag.record(0).code, D_ILLEGAL_TYPE_CHAR_NUM);
    lex("& 1");
    CHECK_INT(diag.record(0).code, D_OVERFLOW_NUM);
}

TEST(lex_strings)
{
    CHECK_STR(lex("PRINT \"A_B\"; \"\""), "KW:PRINT STR:A_B ; STR: EOL EOF");
    /* An unterminated string ends at the end of the line. */
    CHECK_STR(lex("PRINT \"ABC\nPRINT 1"),
              "KW:PRINT STR:ABC EOL KW:PRINT I:1 EOL EOF");
}

TEST(lex_operators)
{
    CHECK_STR(lex("+ - * / \\ ^ = <> < <= > >= =< => >< ( ) , ; : # ."),
              "+ - * / \\ ^ = <> < <= > >= <= >= <> ( ) , ; : # . EOL EOF");
    CHECK_STR(lex("A AND NOT B MOD 2"), "ID:A KW:AND KW:NOT ID:B KW:MOD I:2 EOL EOF");
}

TEST(lex_invalid_chars)
{
    CHECK_STR(lex("? \"Q\""), "STR:Q EOL EOF");
    CHECK_INT(diag.severeCount(), 1);
    CHECK_INT(diag.record(0).code, D_INVALID_CHAR);
    CHECK_INT(diag.record(0).col, 1);
    /* Control characters are blanks (BC accepts them). */
    CHECK_STR(lex("X = 1 \001\t"), "ID:X = I:1 EOL EOF");
    CHECK_INT(diag.severeCount(), 0);
}

TEST(lex_comments)
{
    CHECK_STR(lex("A = 1 ' C _\nREM X\nPRINT A: REM Y"),
              "ID:A = I:1 REM: C _ EOL REM: X EOL KW:PRINT ID:A : REM: Y EOL EOF");
    CHECK_STR(lex("REM: PRINT 9"), "REM:: PRINT 9 EOL EOF");
    CHECK_STR(lex("' $INCLUDE: 'qbx.bi'"), "REM: $INCLUDE: 'qbx.bi' EOL EOF");
}

TEST(lex_continuation)
{
    /* BC: "PRINT 1 _ GARBAGE" + " + 2" prints 3. */
    CHECK_STR(lex("PRINT 1 _ GARBAGE\n + 2\nX"),
              "KW:PRINT I:1 + I:2 EOL ID:X EOL EOF");
    /* "A_B = 1": the continuation swallows "B = 1". */
    CHECK_STR(lex("A_B = 1\n"), "ID:A EOL EOF");
    /* Continuation on the last line. */
    CHECK_STR(lex("PRINT _"), "KW:PRINT EOL EOF");
}

TEST(lex_positions)
{
    diag = Diag();
    diag.setEcho(false);
    StringSource s("  PRINT X _\n    , Y\n\nZ");
    Lexer lx(s, diag);
    const Token *t = &lx.next();
    CHECK_INT(t->line, 1);
    CHECK_INT(t->col, 3);
    CHECK(t->bol);
    t = &lx.next();                 /* X */
    CHECK_INT(t->col, 9);
    CHECK(!t->bol);
    t = &lx.next();                 /* , on the continued line */
    CHECK_INT(t->kind, T_COMMA);
    CHECK_INT(t->line, 2);
    CHECK_INT(t->col, 5);
    t = &lx.next();                 /* Y */
    CHECK_INT(t->col, 7);
    CHECK_INT(lx.next().kind, T_EOL);
    t = &lx.next();                 /* empty line 3 */
    CHECK_INT(t->kind, T_EOL);
    CHECK(t->bol);
    t = &lx.next();                 /* Z */
    CHECK_INT(t->line, 4);
    CHECK(t->bol);
}

TEST(lex_line_numbers_and_labels)
{
    CHECK_STR(lex("10 PRINT 1\nLBL: PRINT 2\n20: PRINT 3"),
              "I:10 KW:PRINT I:1 EOL ID:LBL : KW:PRINT I:2 EOL "
              "I:20 : KW:PRINT I:3 EOL EOF");
}

TEST(lex_peek)
{
    diag = Diag();
    diag.setEcho(false);
    StringSource s("LBL: X");
    Lexer lx(s, diag);
    CHECK_INT(lx.next().kind, T_IDENT);
    CHECK_INT(lx.peek().kind, T_COLON);
    CHECK_INT(lx.current().kind, T_IDENT);
    CHECK_INT(lx.next().kind, T_COLON);
    CHECK_INT(lx.next().kind, T_IDENT);
}

TEST(lex_line_too_long)
{
    char src[300];
    memcpy(src, "PRINT \"", 7);
    int n = 7;
    while (n < 253)
        src[n++] = 'A';
    src[n++] = '"';                 /* 254 characters: too long */
    strcpy(src + n, "\nPRINT 1");
    CHECK_STR(lex(src), "EOL KW:PRINT I:1 EOL EOF");
    CHECK_INT(diag.severeCount(), 1);
    CHECK_INT(diag.record(0).code, D_LINE_TOO_LONG);
    src[n - 1] = '\0';              /* 253 characters: accepted */
    lex(src);
    CHECK_INT(diag.severeCount(), 0);
}

TEST(lex_ctrl_z_and_crlf)
{
    CHECK_STR(lex("A\r\nB\rC\032D"), "ID:A EOL ID:B EOL ID:C EOL EOF");
}

TEST(keyword_lookup)
{
    CHECK_INT(findKeyword("print", 5), KW_PRINT);
    CHECK_INT(findKeyword("Left$", 5), KW_LEFT_S);
    CHECK_INT(findKeyword("LEFT", 4), KW_NONE);
    CHECK_INT(findKeyword("ABS", 3), KW_ABS);
    CHECK_INT(findKeyword("XOR", 3), KW_XOR);
    CHECK_INT(findKeyword("", 0), KW_NONE);
    CHECK_STR(keywordText(KW_CHR_S), "CHR$");
    /* Every keyword is found by its own spelling. */
    for (int k = KW_NONE + 1; k < KW_COUNT; ++k) {
        const char *s = keywordText((Keyword)k);
        if (findKeyword(s, (int)strlen(s)) != k)
            CHECK_STR(s, "(not found by findKeyword)");
    }
}
