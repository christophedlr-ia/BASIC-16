/*
 * Parser tests. Behaviors and messages were checked against the real
 * BC 7.1 (tests/qbx/qbxrun.sh); see the wiki page "Syntax".
 */
#include <string.h>

#include "test.h"
#include "../../src/bc16/parser.h"

using namespace b16;

enum { OUT_SIZE = 1024 };

static char out[OUT_SIZE];
static Diag pdiag;

/* Parses src; returns the dump of each line, lines joined by " | ". */
static const char *parse(const char *src)
{
    char line[512];
    out[0] = '\0';
    pdiag = Diag();
    pdiag.setEcho(false);
    StringSource s(src);
    Lexer lx(s, pdiag);
    Parser p(lx, pdiag);
    Stmt *st;
    bool first = true;
    while (p.parseLine(&st)) {
        if (!st)
            continue;
        dumpStmts(st, line, sizeof line);
        if (!first)
            strncat(out, " | ", OUT_SIZE - strlen(out) - 1);
        strncat(out, line, OUT_SIZE - strlen(out) - 1);
        first = false;
    }
    return out;
}

/* Parses src and returns the first diagnostic code (or -1). */
static int firstError(const char *src)
{
    parse(src);
    return pdiag.recordCount() ? pdiag.record(0).code : -1;
}

static int errorCount(const char *src)
{
    parse(src);
    return pdiag.severeCount();
}

/* ---------------------------------------------------------------- */

TEST(parse_assignment)
{
    CHECK_STR(parse("A$ = \"HELLO\"\nLET X% = 1"),
              "(let A$ \"HELLO\") | (let X% 1)");
    CHECK_INT(pdiag.severeCount(), 0);
    CHECK_STR(parse("V.X = 3: Q(1).X = 9"),
              "(let V.X 3) (let (. (idx Q 1) X) 9)");
}

TEST(parse_precedence)
{
    /* BC: 2^3^2 = 64, -2^2 = -4, 2^-1 = .5, 2*-3 = -6 */
    CHECK_STR(parse("X = 2 ^ 3 ^ 2: X = -2 ^ 2: X = 2 ^ -1: X = 2 * -3"),
              "(let X (^ (^ 2 3) 2)) (let X (neg (^ 2 2))) "
              "(let X (^ 2 (neg 1))) (let X (* 2 (neg 3)))");
    /* BC: 7 MOD 3 * 2 = 1, 7 \ 2 * 2 = 1, 10 - 2 - 3 = 5, 2 + 3 MOD 2 = 3 */
    CHECK_STR(parse("X = 7 MOD 3 * 2: X = 7 \\ 2 * 2: X = 10 - 2 - 3: X = 2 + 3 MOD 2"),
              "(let X (MOD 7 (* 3 2))) (let X (\\ 7 (* 2 2))) "
              "(let X (- (- 10 2) 3)) (let X (+ 2 (MOD 3 2)))");
    CHECK_STR(parse("X = A OR B AND C XOR D EQV E IMP F"),
              "(let X (IMP (EQV (XOR (OR A (AND B C)) D) E) F))");
    CHECK_STR(parse("X = 1 < 2 < 3"), "(let X (< (< 1 2) 3))");
}

TEST(parse_not)
{
    /* BC: NOT 1 = 2 is -1 (NOT (1 = 2)); 1 + NOT 0 is 0 */
    CHECK_STR(parse("X = NOT 1 = 2: X = 1 + NOT 0"),
              "(let X (NOT (= 1 2))) (let X (+ 1 (NOT 0)))");
    CHECK_STR(parse("X = A AND NOT B"), "(let X (AND A (NOT B)))");
}

TEST(parse_primaries)
{
    CHECK_STR(parse("X = (1 + 2) * A(1, J) + LEFT$(S$, 2) + INKEY$ + LEN(\"AB\")"),
              "(let X (+ (+ (+ (* (paren (+ 1 2)) (idx A 1 J)) (LEFT$ S$ 2)) (INKEY$)) (LEN \"AB\")))");
    CHECK_STR(parse("X = 1.5 + 70000 + 1D3 + &HFFFF"),
              "(let X (+ (+ (+ 1.5! 70000&) 1D3#) -1))");
    CHECK_STR(parse("X = INPUT$(1, #2)"), "(let X (INPUT$ 1 #2))");
}

TEST(parse_print)
{
    CHECK_STR(parse("PRINT 1, 2; 3;"), "(print 1 , 2 ; 3 ;)");
    CHECK_STR(parse("PRINT"), "(print)");
    /* BC accepts juxtaposed items: PRINT "A" "B" prints AB */
    CHECK_STR(parse("PRINT \"A\" \"B\"; SPC(2); TAB(10)"),
              "(print \"A\" \"B\" ; (SPC 2) ; (TAB 10))");
    CHECK_STR(parse("PRINT #1, X: PRINT USING \"##.#\"; 3.1; 2"),
              "(print #1 X) (print (using \"##.#\") 3.1! ; 2)");
    CHECK_STR(parse("LPRINT 1"), "(lprint 1)");
    CHECK_STR(parse("PRINT#1, \"OK\""), "(print #1 \"OK\")");
}

TEST(parse_input)
{
    CHECK_STR(parse("INPUT ; \"P\"; A, B$"), "(input ; (prompt \"P\" ;) A B$)");
    CHECK_STR(parse("INPUT \"P\", A"), "(input (prompt \"P\" ,) A)");
    CHECK_STR(parse("INPUT #1, N, S$"), "(input #1 N S$)");
    CHECK_STR(parse("LINE INPUT \"Name\"; N$: LINE INPUT #1, A$"),
              "(line-input (prompt \"Name\" ;) N$) (line-input #1 A$)");
}

TEST(parse_data_read)
{
    /* BC: DATA hello world, 1: PRINT "after" -> items "hello world", "1" */
    CHECK_STR(parse("DATA hello world, 1: PRINT \"after\""),
              "(data \"hello world\" \"1\") (print \"after\")");
    /* BC: DATA "a,b", "c" , d e -> a,b | c | d e */
    CHECK_STR(parse("DATA \"a,b\", \"c\" , d e"), "(data \"a,b\" \"c\" \"d e\")");
    CHECK_STR(parse("READ A$, B(1): RESTORE: RESTORE 100"),
              "(read A$ (idx B 1)) (restore) (restore 100)");
}

TEST(parse_labels)
{
    CHECK_STR(parse("10 PRINT 1\nLBL: PRINT 2\n20: PRINT 3\nHERE:"),
              "label:10 (print 1) | label:LBL (print 2) | label:20 (print 3) | label:HERE");
    /* "PRINT: PRINT" is two statements, not a label */
    CHECK_STR(parse("PRINT: PRINT"), "(print) (print)");
    CHECK_STR(parse("GOTO 10: GOSUB HERE: RETURN: RETURN 20"),
              "(goto 10) (gosub HERE) (return) (return 20)");
    CHECK_STR(parse("ON X GOTO 10, 20: ON X + 1 GOSUB A, B"),
              "(on X goto 10 20) (on (+ X 1) gosub A B)");
    CHECK_INT(firstError("GOTO"), D_LABEL_MISSING);
    CHECK_INT(firstError("IF 1 THEN GOTO"), D_LABEL_MISSING);
}

TEST(parse_on_error)
{
    CHECK_STR(parse("ON ERROR GOTO 10: ON ERROR GOTO 0: ON LOCAL ERROR GOTO H"),
              "(on-error 10) (on-error 0) (on-local-error H)");
    /* ON ERROR RESUME NEXT is accepted by BC 7.1 (with /X) */
    CHECK_STR(parse("ON ERROR RESUME NEXT: ON LOCAL ERROR RESUME NEXT"),
              "(on-error resume-next) (on-local-error resume-next)");
    CHECK_STR(parse("RESUME: RESUME 0: RESUME NEXT: RESUME 20: RESUME L"),
              "(resume) (resume) (resume next) (resume 20) (resume L)");
    CHECK_STR(parse("ERROR 5"), "(ERROR 5)");
    CHECK_INT(firstError("ON ERROR GOTO"), D_LABEL_MISSING);
    CHECK_INT(firstError("ON ERROR RESUME"), D_SYNTAX);
    CHECK_INT(firstError("ON LOCAL GOTO 10"), D_SYNTAX);
}

TEST(parse_files)
{
    CHECK_STR(parse("OPEN \"A\" FOR OUTPUT AS #1: OPEN F$ AS 2 LEN = 6"),
              "(open \"A\" (for output) (as #1)) "
              "(open F$ (for random) (as 2) (len 6))");
    /* the mode word is coded as B$OPEN takes it */
    CHECK_STR(parse("OPEN \"C\" FOR BINARY ACCESS READ WRITE LOCK READ WRITE AS #2"),
              "(open \"C\" (for binary) (access read-write) lock-read-write (as #2))");
    CHECK_STR(parse("OPEN \"D\" FOR APPEND ACCESS WRITE SHARED AS 3"),
              "(open \"D\" (for append) (access write) shared (as 3))");
    CHECK_STR(parse("OPEN \"O\", #5, \"F\": OPEN M$, 6, F$, 20"),
              "(open \"F\" (mode \"O\") (as #5)) (open F$ (mode M$) (as 6) (len 20))");
    CHECK_STR(parse("GET #1: PUT 1, 2: GET #1, , R: PUT #1, N + 1, A(2)"),
              "(get #1) (put 1 2) (get #1 _ R) (put #1 (+ N 1) (idx A 2))");
    CHECK_STR(parse("LOCK #1: LOCK 1, 2: LOCK #1, TO 3: UNLOCK #1, 1 TO 2"),
              "(lock #1) (lock 1 2) (lock #1 _ to 3) (unlock #1 1 to 2)");
    CHECK_STR(parse("NAME A$ AS \"B\""), "(name A$ as \"B\")");
    CHECK_STR(parse("WIDTH LPRINT 132: WIDTH , 25: WIDTH #1, 40"),
              "(WIDTH-LPRINT 132) (WIDTH _ 25) (WIDTH #1 40)");
    CHECK_STR(parse("WRITE: WRITE #1, A; B, C$"), "(write) (write #1 A ; B , C$)");
    CHECK_STR(parse("CLOSE: CLOSE #1, 2: X$ = INPUT$(3, #2)"),
              "(CLOSE) (CLOSE #1 2) (let X$ (INPUT$ 3 #2))");
    /* errors as BC 7.1 reports them */
    CHECK_INT(firstError("OPEN \"A\" FOR FOO AS #1"), D_SYNTAX);
    CHECK_INT(firstError("OPEN \"A\" FOR INPUT"), D_AS_MISSING);
    CHECK_INT(firstError("OPEN \"A\" FOR INPUT AS 1, 2"), D_SYNTAX);
    CHECK_INT(firstError("OPEN \"A\" LOCK READ ACCESS READ AS 1"), D_AS_MISSING);
    CHECK_INT(firstError("OPEN \"A\" FOR INPUT LOCK SHARED AS 1"), D_SYNTAX);
    CHECK_INT(firstError("OPEN \"O\", 1"), D_COMMA_MISSING);
    CHECK_INT(firstError("GET #1, , 5"), D_VAR_REQUIRED);
    CHECK_INT(firstError("LOCK"), D_SYNTAX);
    CHECK_INT(firstError("NAME \"A\" \"B\""), D_AS_MISSING);
    CHECK_INT(firstError("WRITE 1,"), D_SYNTAX);
    CHECK_INT(firstError("WRITE #1, 3;"), D_SYNTAX);
    CHECK_INT(firstError("PRINT EOF(#1)"), D_SYNTAX);
}

TEST(parse_strings_stmts)
{
    CHECK_STR(parse("MID$(A$, 2) = \"X\": MID$(B(1), I, 2) = C$"),
              "(mid$ A$ 2 = \"X\") (mid$ (idx B 1) I 2 = C$)");
    CHECK_STR(parse("LSET A$ = B$: RSET R.S = \"X\""),
              "(lset A$ = B$) (rset R.S = \"X\")");
    CHECK_STR(parse("FIELD #1, 5 AS A$, N AS B$(2)"),
              "(field #1 (5 as A$) (N as (idx B$ 2)))");
    CHECK_STR(parse("PRINT USING \"##\"; 1, 2;: PRINT #1, USING F$; X"),
              "(print (using \"##\") 1 , 2 ;) (print #1 (using F$) X)");
    CHECK_STR(parse("RUN 10: RUN: RUN F$"), "(RUN) (RUN) (RUN F$)");
    CHECK_STR(parse("X& = STACK: STACK 2000"), "(let X& (STACK)) (STACK 2000)");
    /* errors as BC 7.1 reports them */
    CHECK_INT(firstError("MID$(A$) = \"a\""), D_COMMA_MISSING);
    CHECK_INT(firstError("MID$(\"abc\", 1) = \"a\""), D_VAR_REQUIRED);
    CHECK_INT(firstError("RSET A$"), D_EQUAL_MISSING);
    CHECK_INT(firstError("FIELD #1, 5 B$"), D_AS_MISSING);
    CHECK_INT(firstError("FIELD #1"), D_COMMA_MISSING);
    CHECK_INT(firstError("PRINT USING \"x\";"), D_SYNTAX);
    CHECK_INT(firstError("PRINT USING \"x\"; ; 5"), D_SYNTAX);
    CHECK_INT(firstError("PRINT USING \"x\"; 1; , 2"), D_SYNTAX);
}

TEST(parse_graphics)
{
    CHECK_STR(parse("PSET (1, 2): PRESET STEP(X, Y), 3"),
              "(PSET (pt 1 2)) (PRESET (step X Y) 3)");
    CHECK_STR(parse("LINE (1, 2)-STEP(3, 4), , BF: LINE -(5, 6), 1, , &HFF"),
              "(LINE op2 (pt 1 2) -(step 3 4) _) (LINE -(pt 5 6) 1 _ 255)");
    CHECK_STR(parse("CIRCLE (1, 2), 3, , , 1.5, .5"),
              "(CIRCLE (pt 1 2) 3 _ _ 1.5! .5!)");
    CHECK_STR(parse("PAINT (1, 2), T$, 3, B$"), "(PAINT (pt 1 2) T$ 3 B$)");
    CHECK_STR(parse("VIEW: VIEW SCREEN (1, 2)-(3, 4), , 5: VIEW PRINT 2 TO 9"),
              "(VIEW) (VIEW op1 (pt 1 2) -(pt 3 4) _ 5) (VIEW print 2 9)");
    CHECK_STR(parse("WINDOW (0, 0)-(1, 1): PALETTE: PALETTE 1, 2: PALETTE USING A(0)"),
              "(WINDOW (pt 0 0) -(pt 1 1)) (PALETTE) (PALETTE 1 2) (PALETTE using (idx A 0))");
    CHECK_STR(parse("GET (0, 0)-(9, 9), A: PUT (1, 1), A(2), PSET: PUT (1, 1), A"),
              "(GET op4 (pt 0 0) -(pt 9 9) A) (PUT op3 (pt 1 1) (idx A 2)) (PUT op4 (pt 1 1) A)");
    /* errors as BC 7.1 reports them */
    CHECK_INT(firstError("PSET 1, 2"), D_LPAREN_MISSING);
    CHECK_INT(firstError("PSET (1)"), D_COMMA_MISSING);
    CHECK_INT(firstError("PSET (1, 2"), D_RPAREN_MISSING);
    CHECK_INT(firstError("PSET (1, 2),"), D_SYNTAX);
    CHECK_INT(firstError("LINE (1, 2)"), D_MINUS_MISSING);
    CHECK_INT(firstError("LINE (1, 2)-(3, 4), 1, C"), D_SYNTAX);
    CHECK_INT(firstError("LINE (1, 2)-(3, 4), 1, B, 5, 6"), D_SYNTAX);
    CHECK_INT(firstError("CIRCLE (1, 2)"), D_COMMA_MISSING);
    CHECK_INT(firstError("CIRCLE (1, 2), 5, , , , , 7"), D_SYNTAX);
    CHECK_INT(firstError("VIEW SCREEN"), D_LPAREN_MISSING);
    CHECK_INT(firstError("WINDOW (1, 2)-(3, 4), 5"), D_SYNTAX);
    CHECK_INT(firstError("VIEW PRINT 1"), D_SYNTAX);
    CHECK_INT(firstError("PALETTE 1"), D_COMMA_MISSING);
    CHECK_INT(firstError("GET (1, 1), A"), D_MINUS_MISSING);
    CHECK_INT(firstError("PUT (1, 1), A, FOO"), D_SYNTAX);
    CHECK_INT(firstError("PUT (1, 1)-(2, 2), A"), D_COMMA_MISSING);
}

TEST(parse_events)
{
    CHECK_STR(parse("ON KEY(1) GOSUB 10: ON TIMER(5) GOSUB T: ON PEN GOSUB 0"),
              "(on KEY 1 gosub 10) (on TIMER 5 gosub T) (on PEN gosub 0)");
    CHECK_STR(parse("KEY(2) STOP: TIMER ON: PLAY OFF: STRIG(0) ON: STRIG ON"),
              "(KEY 2 STOP) (TIMER ON) (PLAY OFF) (STRIG 0 ON) (STRIG ON)");
    CHECK_STR(parse("KEY ON: KEY LIST: KEY 1, \"A\": EVENT OFF: UEVENT ON"),
              "(KEY ON) (KEY LIST) (KEY 1 \"A\") (EVENT OFF) (UEVENT ON)");
    CHECK_STR(parse("PLAY \"C\": COM(1) OFF"), "(PLAY \"C\") (COM 1 OFF)");
    CHECK_INT(firstError("ON TIMER GOSUB 10"), D_LPAREN_MISSING);
    CHECK_INT(firstError("ON KEY(1) GOTO 10"), D_SYNTAX);
    CHECK_INT(firstError("TIMER"), D_SYNTAX);
    CHECK_INT(firstError("EVENT STOP"), D_SYNTAX);
    /* OS/2 only: BC 7.1 for DOS says Feature unavailable */
    CHECK_INT(firstError("ON SIGNAL(1) GOSUB 10"), D_FEATURE_UNAVAILABLE);
    CHECK_INT(firstError("SIGNAL(1) ON"), D_FEATURE_UNAVAILABLE);
}

TEST(parse_isam)
{
    CHECK_STR(parse("OPEN D$ FOR ISAM Rec \"T\" AS #1"),
              "(open D$ (for isam Rec \"T\") (as #1))");
    CHECK_STR(parse("INSERT #1, R: UPDATE 1, A(2): RETRIEVE 1, R.S"),
              "(INSERT #1 R) (UPDATE 1 (idx A 2)) (RETRIEVE 1 R.S)");
    CHECK_STR(parse("SEEKEQ 1, \"a\", 2: MOVEFIRST #1: DELETE 1"),
              "(SEEKEQ 1 \"a\" 2) (MOVEFIRST #1) (DELETE 1)");
    CHECK_STR(parse("CREATEINDEX 1, \"i\", 0, \"a\", \"b\": SETINDEX 1"),
              "(CREATEINDEX 1 \"i\" 0 \"a\" \"b\") (SETINDEX 1)");
    CHECK_STR(parse("BEGINTRANS: ROLLBACK: ROLLBACK all: ROLLBACK 2"),
              "(BEGINTRANS) (ROLLBACK) (ROLLBACK all) (ROLLBACK 2)");
    CHECK_STR(parse("DELETETABLE \"d\", \"t\": CHECKPOINT: COMMITTRANS"),
              "(DELETETABLE \"d\" \"t\") (CHECKPOINT) (COMMITTRANS)");
    /* the BC 7.1 messages */
    CHECK_INT(firstError("OPEN \"A\" FOR ISAM R AS 1"), D_SYNTAX);
    CHECK_INT(firstError("OPEN \"A\" FOR ISAM R \"t\""), D_AS_MISSING);
    CHECK_INT(firstError("OPEN \"A\" FOR ISAM R \"t\" AS 1 LEN = 2"), D_SYNTAX);
    CHECK_INT(firstError("INSERT 1"), D_COMMA_MISSING);
    CHECK_INT(firstError("INSERT 1, x, x"), D_SYNTAX);
    CHECK_INT(firstError("SEEKEQ 1, 1 TO 2"), D_SYNTAX);
    CHECK_INT(firstError("CREATEINDEX 1, \"i\", 1"), D_COMMA_MISSING);
    CHECK_INT(firstError("SETINDEX"), D_SYNTAX);
    CHECK_INT(firstError("MOVEFIRST 1, 2"), D_SYNTAX);
    CHECK_INT(firstError("DELETETABLE \"a\""), D_COMMA_MISSING);
    CHECK_INT(firstError("ROLLBACK ALL 1"), D_SYNTAX);
    CHECK_INT(firstError("BEGINTRANS 1"), D_SYNTAX);
    /* no parentheses after a function without arguments */
    CHECK_INT(firstError("N = SAVEPOINT(1)"), D_SYNTAX);
    CHECK_INT(firstError("N = FREEFILE()"), D_SYNTAX);
}

TEST(parse_single_line_if)
{
    CHECK_STR(parse("IF 0 THEN PRINT 1 ELSE PRINT 2: PRINT 3"),
              "(if 0 (then (print 1)) (else (print 2) (print 3)))");
    /* The ELSE belongs to the inner IF (BC prints 2). */
    CHECK_STR(parse("IF 1 THEN IF 0 THEN PRINT 1 ELSE PRINT 2"),
              "(if 1 (then (if 0 (then (print 1)) (else (print 2)))))");
    CHECK_STR(parse("IF 1 THEN 20 ELSE 30"),
              "(if 1 (then (goto 20)) (else (goto 30)))");
    CHECK_STR(parse("IF 1 GOTO 10"), "(if 1 (then (goto 10)))");
    CHECK_STR(parse("IF 1 THEN ELSE PRINT 2"), "(if 1 (then) (else (print 2)))");
    CHECK_INT(firstError("IF 1 PRINT 2"), D_THEN_MISSING);
    CHECK_INT(firstError("IF 0 THEN PRINT 1 ELSEIF 1 THEN PRINT 2"), D_SYNTAX);
}

TEST(parse_block_if)
{
    CHECK_STR(parse("IF A THEN\nX = 1\nELSEIF B THEN\nELSE\nEND IF"),
              "(if-block A) | (let X 1) | (elseif B) | (else) | (end-if)");
    CHECK_INT(pdiag.severeCount(), 0);
    CHECK_STR(parse("IF A THEN ' comment\nENDIF"), "(if-block A) | (end-if)");
    CHECK_INT(pdiag.severeCount(), 0);
    CHECK_INT(firstError("END IF"), D_ENDIF_WITHOUT_IF);
    CHECK_INT(firstError("ELSE"), D_ELSE_WITHOUT_IF);
    CHECK_INT(firstError("ELSEIF 1 THEN"), D_ELSEIF_WITHOUT_IF);
    CHECK_INT(firstError("IF 1 THEN\nPRINT 1"), D_IF_WITHOUT_ENDIF);
    CHECK_INT(firstError("IF 1 THEN\nELSE\nELSEIF 1 THEN\nEND IF"), D_ELSEIF_WITHOUT_IF);
}

TEST(parse_loops)
{
    CHECK_STR(parse("FOR I = 1 TO 10 STEP 2\nNEXT I"),
              "(for I 1 10 (step 2)) | (next I)");
    CHECK_STR(parse("FOR I = 1 TO 2: FOR J = 1 TO 2\nNEXT J, I"),
              "(for I 1 2) (for J 1 2) | (next J I)");
    CHECK_STR(parse("FOR I% = 1 TO 2: NEXT"), "(for I% 1 2) (next)");
    CHECK_STR(parse("DO WHILE X < 3\nLOOP\nDO\nLOOP UNTIL X"),
              "(do (while (< X 3))) | (loop) | (do) | (loop (until X))");
    CHECK_STR(parse("WHILE X\nWEND"), "(while X) | (wend)");
    CHECK_INT(pdiag.severeCount(), 0);
}

TEST(parse_loop_errors)
{
    CHECK_INT(firstError("NEXT"), D_NEXT_WITHOUT_FOR);
    CHECK_INT(firstError("FOR I = 1 TO 2"), D_FOR_WITHOUT_NEXT);
    /* BC: NEXT J after FOR I gives NEXT without FOR, then FOR without NEXT */
    CHECK_INT(firstError("FOR I = 1 TO 2\nNEXT J"), D_NEXT_WITHOUT_FOR);
    CHECK_INT(pdiag.severeCount(), 2);
    CHECK_INT(pdiag.record(1).code, D_FOR_WITHOUT_NEXT);
    CHECK_INT(firstError("FOR I = 1 2"), D_TO_MISSING);
    CHECK_INT(firstError("FOR 1 = 1 TO 2"), D_FOR_VAR_ILLEGAL);
    CHECK_INT(firstError("WEND"), D_WEND_WITHOUT_WHILE);
    CHECK_INT(firstError("WHILE 1"), D_WHILE_WITHOUT_WEND);
    CHECK_INT(firstError("LOOP"), D_LOOP_WITHOUT_DO);
    CHECK_INT(firstError("DO"), D_DO_WITHOUT_LOOP);
    /* BC: "LOOP WHILE" alone gives Syntax error and DO without LOOP */
    CHECK_INT(firstError("DO\nLOOP WHILE"), D_SYNTAX);
    CHECK_INT(firstError("EXIT FOR"), D_EXIT_FOR_OUTSIDE);
    CHECK_INT(firstError("EXIT DO"), D_EXIT_DO_OUTSIDE);
    CHECK_STR(parse("FOR I = 1 TO 2: IF I THEN EXIT FOR\nNEXT"),
              "(for I 1 2) (if I (then (exit FOR))) | (next)");
    CHECK_INT(pdiag.severeCount(), 0);
}

TEST(parse_select)
{
    CHECK_STR(parse("SELECT CASE 5\nCASE IS < 3, 4 TO 6: PRINT \"M\"\nCASE ELSE\nEND SELECT"),
              "(select 5) | (case (is < 3) (to 4 6)) (print \"M\") | (case-else) | (end-select)");
    CHECK_INT(pdiag.severeCount(), 0);
    CHECK_INT(firstError("SELECT 1"), D_SYNTAX);
    CHECK_INT(firstError("SELECT CASE 1\nCASE 1"), D_SELECT_WITHOUT_END);
    CHECK_INT(firstError("END SELECT"), D_ENDSELECT_WITHOUT_SELECT);
    CHECK_INT(firstError("CASE 1"), D_CASE_WITHOUT_SELECT);
    CHECK_INT(firstError("SELECT CASE 1\nPRINT 1\nCASE 1\nEND SELECT"),
              D_STMTS_BEFORE_CASE);
    /* BC: CASE < 3 without IS is a syntax error */
    CHECK_INT(firstError("SELECT CASE 2\nCASE < 3\nEND SELECT"), D_SYNTAX);
}

TEST(parse_dim_const_deftype)
{
    CHECK_STR(parse("DIM A(10), B(1 TO 5, 3) AS INTEGER, S AS STRING * 5, C AS CURRENCY"),
              "(dim (decl A (dims 10)) (decl B (dims (to 1 5) 3) as INTEGER) "
              "(decl S as STRING * 5) (decl C as CURRENCY))");
    CHECK_STR(parse("DIM SHARED A(1 TO 3) AS LONG, B$: REDIM PRESERVE X(N)"),
              "(dim shared (decl A (dims (to 1 3)) as LONG) (decl B$)) "
              "(redim preserve (decl X (dims N)))");
    CHECK_STR(parse("CONST A = 1, B$ = \"Z\", C = A + 1"),
              "(const (= A 1) (= B$ \"Z\") (= C (+ A 1)))");
    CHECK_STR(parse("DEFINT A-C, X: DEFSTR S"), "(DEFINT A-C X) (DEFSTR S)");
    CHECK_INT(firstError("DEFINT 1"), D_DEFTYPE_ILLEGAL);
    CHECK_INT(firstError("CONST X 5"), D_EQUAL_MISSING);
    CHECK_INT(firstError("CONST X"), D_EQUAL_MISSING);
    CHECK_INT(firstError("DIM X INTEGER"), D_SYNTAX);
    CHECK_INT(firstError("DIM A("), D_SYNTAX);
    CHECK_STR(parse("OPTION BASE 1"), "(OPTION 1)");
}

TEST(parse_type_block)
{
    CHECK_STR(parse("TYPE R\nX AS INTEGER\nN AS STRING * 4\nEND TYPE"),
              "(type R) | (elem (decl X as INTEGER)) | (elem (decl N as STRING * 4)) | (end-type)");
    CHECK_INT(pdiag.severeCount(), 0);
    CHECK_INT(firstError("TYPE T\nX AS INTEGER"), D_TYPE_EOF);
    /* BC: PRINT 1 inside TYPE gives AS missing, then Skipping forward... */
    CHECK_INT(firstError("TYPE T\nPRINT 1\nY AS INTEGER\nEND TYPE\nX = 1"), D_AS_MISSING);
    CHECK_INT(pdiag.severeCount(), 2);
    CHECK_INT(pdiag.record(1).code, D_TYPE_SKIPPING);
    CHECK_INT(firstError("END TYPE"), D_SYNTAX);
    /* BC: TYPE Point (POINT is reserved) -> Identifier expected, skipping */
    CHECK_INT(errorCount("TYPE Point\nX AS INTEGER\nEND TYPE\nX = 1"), 2);
    CHECK_INT(pdiag.record(0).code, D_IDENT_EXPECTED);
    CHECK_INT(pdiag.record(1).code, D_TYPE_SKIPPING);
    /* Element names may be reserved words (BC accepts V.PRINT). */
    CHECK_STR(parse("TYPE T\nPRINT AS INTEGER\nEND TYPE"),
              "(type T) | (elem (decl PRINT as INTEGER)) | (end-type)");
    CHECK_INT(firstError("SUB S\nTYPE T\nX AS INTEGER\nEND TYPE\nEND SUB"), D_TYPE_NESTED);
    CHECK_INT(pdiag.severeCount(), 2);
}

TEST(parse_procedures)
{
    CHECK_STR(parse("DECLARE FUNCTION F% (A AS INTEGER)\nFUNCTION F% (A AS INTEGER) STATIC\nF% = A + 1\nEND FUNCTION"),
              "(declare function F% (params (decl A as INTEGER))) | "
              "(function F% (decl A as INTEGER) static) | (let F% (+ A 1)) | (end-function)");
    CHECK_INT(pdiag.severeCount(), 0);
    CHECK_STR(parse("DECLARE SUB S CDECL ALIAS \"_s\" (BYVAL X AS LONG, SEG Y, Z AS ANY, A())"),
              "(declare sub S cdecl (alias \"_s\") (params (decl byval X as LONG) "
              "(decl seg Y) (decl Z as ANY) (decl A())))");
    CHECK_STR(parse("DECLARE SUB T"), "(declare sub T)");
    /* VB: the type of the result */
    CHECK_STR(parse("DECLARE FUNCTION F (X) AS R"),
              "(declare function F (params (decl X)) as R)");
    CHECK_STR(parse("FUNCTION F AS LONG STATIC\nEND FUNCTION"),
              "(function F as LONG static) | (end-function)");
    /* QBX.BI: inarray(1) = one-dimensional array parameter; "_" continues */
    CHECK_STR(parse("DECLARE SUB I86 (n AS INTEGER,_\n   inarray(1) AS INTEGER)"),
              "(declare sub I86 (params (decl n as INTEGER) (decl inarray(1) as INTEGER)))");
    CHECK_STR(parse("DEF SEG = 0: DEF SEG: STACK 4000"),
              "(DEF-SEG 0) (DEF-SEG) (STACK 4000)");
    CHECK_STR(parse("SUB S\nSHARED A, B() AS INTEGER\nSTATIC C\nEXIT SUB\nEND SUB"),
              "(sub S) | (shared (decl A) (decl B() as INTEGER)) | (static (decl C)) | "
              "(exit SUB) | (end-sub)");
    CHECK_INT(pdiag.severeCount(), 0);
}

TEST(parse_procedure_errors)
{
    CHECK_INT(firstError("SUB S"), D_SUB_WITHOUT_END);
    CHECK_INT(firstError("END SUB"), D_ENDSUB_WITHOUT_SUB);
    CHECK_INT(firstError("SUB 1"), D_SUB_NAME_ILLEGAL);
    CHECK_INT(firstError("SUB A\nSUB B\nEND SUB\nEND SUB"), D_NESTED_FUNCTION);
    CHECK_INT(firstError("EXIT SUB"), D_ILLEGAL_OUTSIDE_PROC);
    CHECK_INT(firstError("EXIT FUNCTION"), D_ILLEGAL_OUTSIDE_PROC);
    CHECK_INT(firstError("EXIT DEF"), D_ILLEGAL_OUTSIDE_PROC);
    CHECK_INT(firstError("SHARED X"), D_SUBPROGRAM_ERROR);
    CHECK_INT(firstError("STATIC X"), D_SUBPROGRAM_ERROR);
    /* A block left open inside a SUB is reported at END SUB. */
    CHECK_INT(firstError("SUB S\nFOR I = 1 TO 2\nEND SUB"), D_FOR_WITHOUT_NEXT);
    CHECK_INT(pdiag.severeCount(), 1);
}

TEST(parse_def_fn)
{
    CHECK_STR(parse("DEF FNA (X) = X * 2"), "(def FNA (decl X) = (* X 2))");
    CHECK_STR(parse("DEF FNQ (X)\nEXIT DEF\nFNQ = 1\nEND DEF"),
              "(def FNQ (decl X)) | (exit DEF) | (let FNQ 1) | (end-def)");
    CHECK_INT(pdiag.severeCount(), 0);
    CHECK_INT(firstError("DEF FNX"), D_DEF_WITHOUT_END);
    CHECK_INT(firstError("END DEF"), D_ENDDEF_WITHOUT_DEF);
    CHECK_INT(firstError("DEF = 1"), D_FN_NAME_ILLEGAL);
}

TEST(parse_calls)
{
    /* Without DECLARE, "FOO 5" is an assignment missing its '=' (BC). */
    CHECK_INT(firstError("FOO 5"), D_EQUAL_MISSING);
    CHECK_STR(parse("DECLARE SUB FOO (A)\nFOO 5\nFOO (1), 2\nFOO"),
              "(declare sub FOO (params (decl A))) | (call FOO 5) | "
              "(call FOO (paren 1) 2) | (call FOO)");
    /* A SUB defined earlier may also be called without CALL. */
    CHECK_STR(parse("SUB S (A)\nEND SUB\nS 1"),
              "(sub S (decl A)) | (end-sub) | (call S 1)");
    CHECK_STR(parse("CALL FOO(5, A()): CALL BAR"), "(call FOO 5 (idx A)) (call BAR)");
}

TEST(parse_end_and_generic)
{
    CHECK_STR(parse("END: END 5: STOP: SYSTEM"), "(end) (end 5) (STOP) (SYSTEM)");
    CHECK_STR(parse("ERR = 5: DATE$ = D$"), "(let (ERR) 5) (let (DATE$) D$)");
    /* ELSE in a block IF may be followed by a statement (BC prints 2). */
    CHECK_STR(parse("IF 0 THEN\nELSE PRINT 2\nEND IF"),
              "(if-block 0) | (else) (print 2) | (end-if)");
    CHECK_STR(parse("COLOR , 0: LOCATE , 1: CLS: COLOR 1,"),
              "(COLOR _ 0) (LOCATE _ 1) (CLS) (COLOR 1 _)");
    CHECK_STR(parse("CLOSE #1, #2: WRITE #1, 1, \"a\": SWAP A, B"),
              "(CLOSE #1 #2) (write #1 1 , \"a\") (SWAP A B)");
}

TEST(parse_meta_and_comments)
{
    CHECK_STR(parse("' $INCLUDE: 'qbx.bi'\nREM $DYNAMIC\nX = 1 ' $STATIC\n' plain"),
              "(meta $INCLUDE \"qbx.bi\") | (meta $DYNAMIC) | (let X 1) (meta $STATIC)");
    CHECK_INT(pdiag.severeCount(), 0);
}

TEST(parse_statement_errors)
{
    CHECK_INT(firstError("ABS"), D_STMT_UNRECOGNIZABLE);
    CHECK_INT(firstError("-1 PRINT 1"), D_STMT_UNRECOGNIZABLE);
    CHECK_INT(firstError("PRINT (1 + 2"), D_RPAREN_MISSING);
    CHECK_INT(firstError("PRINT 1 +"), D_SYNTAX);
    CHECK_INT(firstError("X 5"), D_EQUAL_MISSING);
    CHECK_STR(parse("CALLS X(A, 1): CALLS Y"), "(calls X A 1) (calls Y)");
    CHECK_INT(firstError("CALLS X()"), D_SYNTAX);
    CHECK_INT(firstError("CALLS X(1, A())"), D_SYNTAX);
    /* too many arguments: at the comma before the extra one (BC) */
    CHECK_INT(firstError("CLS 1, 2"), D_SYNTAX);
    CHECK_INT(pdiag.record(0).col, 6);
    CHECK_INT(firstError("BEEP 1"), D_SYNTAX);
    /* COLOR, LOCATE, SCREEN: at the comma after an empty argument, else
       at the token after the comma */
    CHECK_INT(firstError("COLOR 1, 2, 3, 4"), D_SYNTAX);
    CHECK_INT(pdiag.record(0).col, 16);
    CHECK_INT(firstError("COLOR 1, , , 4"), D_SYNTAX);
    CHECK_INT(pdiag.record(0).col, 12);
    CHECK_INT(firstError("COLOR 1, 2, 3,"), D_SYNTAX);
    CHECK_INT(firstError("SCREEN 1, 2, 3, 4, 5"), D_SYNTAX);
    CHECK_STR(parse("LOCATE , , , , 1: COLOR , 2"),
              "(LOCATE _ _ _ _ 1) (COLOR _ 2)");
    /* BC: "PRINT% = 1" gives Invalid character, then Syntax error */
    CHECK_INT(errorCount("PRINT% = 1"), 2);
    CHECK_INT(pdiag.record(1).code, D_SYNTAX);
    /* One error per line; parsing goes on with the next line. */
    CHECK_INT(errorCount("PRINT (1 + \nX 5\nPRINT 1"), 2);
}

/* $INCLUDE: files come from a handler; here, strings. */
class TestIncludes : public IncludeHandler {
public:
    Source *open(const char *name)
    {
        if (strcmp(name, "subs.bi") == 0)
            return new StringSource("DECLARE SUB S (A)\n' $INCLUDE: 'deep.bi'\n");
        if (strcmp(name, "deep.bi") == 0)
            return new StringSource("CONST K = 1\n");
        return 0;
    }
};

static const char *parseWithIncludes(const char *src)
{
    char line[256];
    out[0] = '\0';
    pdiag = Diag();
    pdiag.setEcho(false);
    StringSource s(src);
    Lexer lx(s, pdiag);
    Parser p(lx, pdiag);
    TestIncludes inc;
    p.setIncludeHandler(&inc);
    Stmt *st;
    while (p.parseLine(&st)) {
        if (!st)
            continue;
        dumpStmts(st, line, sizeof line);
        if (out[0])
            strncat(out, " | ", OUT_SIZE - strlen(out) - 1);
        strncat(out, line, OUT_SIZE - strlen(out) - 1);
    }
    return out;
}

TEST(parse_include)
{
    /* The SUB declared in the included file can be called without CALL. */
    CHECK_STR(parseWithIncludes("REM $INCLUDE: 'subs.bi'\nS 1"),
              "(meta $INCLUDE \"subs.bi\") | (declare sub S (params (decl A))) | "
              "(meta $INCLUDE \"deep.bi\") | (const (= K 1)) | (call S 1)");
    CHECK_INT(pdiag.severeCount(), 0);
    parseWithIncludes("' $INCLUDE: 'none.bi'\nX = 1");
    CHECK_INT(pdiag.severeCount(), 1);
    CHECK_INT(pdiag.record(0).code, D_INCLUDE_ACCESS);
}
