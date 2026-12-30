' /FS: far strings
DEFINT A-Z
DECLARE SUB P (a$, b$)
DECLARE FUNCTION F$ (a$)
TYPE r
 s AS STRING * 6
END TYPE
DIM a$(3), q AS r, u AS STRING * 4
CONST k$ = "const"
x$ = "hello": a$(1) = x$ + k$: i = 2: a$(i) = a$(1) + "!"
PRINT LEN(x$); LEN(a$(2)); LEN(k$); LEN(""); LEN(q.s); LEN(u)
PRINT x$; a$(1); a$(2); MID$(a$(2), 3, 4); UCASE$(x$) + LEFT$(k$, 2)
q.s = a$(1): u = x$: PRINT q.s; u; "|"
P x$, a$(i): PRINT x$; a$(2)
PRINT F$("abc" + x$)
IF x$ > "a" AND x$ <> "" THEN PRINT "ok"
SELECT CASE x$
CASE "zz", "hello?": PRINT "sel"
END SELECT
SWAP a$(1), a$(2): PRINT a$(1)
MID$(x$, 1, 2) = "JJ": PRINT x$
DATA one, "two, 2"
READ a$(3), x$: PRINT a$(3); x$; INSTR(x$, "2")
PRINT USING "##.# &"; 2.5; x$
OPEN "T.TXT" FOR OUTPUT AS #1: PRINT #1, "line one": CLOSE
OPEN "T.TXT" FOR INPUT AS #1: LINE INPUT #1, l$: CLOSE : PRINT l$; LEN(l$): KILL "T.TXT"
DEF SEG = SSEG(l$): PRINT CHR$(PEEK(SADD(l$)));
DEF SEG = SSEG(x$): PRINT CHR$(PEEK(SADD(x$)))
y$ = SPACE$(30000): z$ = SPACE$(30000): PRINT LEN(y$) + LEN(z$) \ 1000&
ERASE a$: PRINT LEN(a$(1)); x$ + ""; STR$(5); VAL("12")
END
SUB P (a$, b$)
  a$ = a$ + "?": b$ = "<" + b$ + ">"
  DIM z$(2): z$(1) = b$: PRINT LEN(z$(1)); LEN(a$)
END SUB
FUNCTION F$ (a$)
  F$ = "[" + a$ + "]"
END FUNCTION
