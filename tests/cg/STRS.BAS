' Strings
A$ = "Hello": B$ = "World"
C$ = A$ + ", " + B$ + "!"
PRINT C$; LEN(C$); LEN(A$ + B$)
PRINT LEFT$(C$, 5); "|"; RIGHT$(C$, 6); "|"; MID$(C$, 8); "|"; MID$(C$, 8, 3)
PRINT ASC(A$); CHR$(65); CHR$(97) + CHR$(98)
PRINT INSTR(C$, "o"); INSTR(6, C$, "o"); INSTR(C$, "z")
PRINT UCASE$(A$); LCASE$(B$)
PRINT "["; LTRIM$("  x  "); "]["; RTRIM$("  x  "); "]"
PRINT "["; SPACE$(3); "]"; STRING$(4, "*"); STRING$(3, 66)
PRINT STR$(42); STR$(-42); STR$(70000)
IF A$ < B$ THEN PRINT "LT" ELSE PRINT "GE"
IF A$ = "Hello" THEN PRINT "EQ"
IF A$ <> B$ AND LEN(B$) = 5 THEN PRINT "AND"
PRINT A$ > B$; A$ <= B$; "abc" < "abd"
D$ = A$: A$ = B$: B$ = D$
PRINT A$; " "; B$; " "; D$
E$ = ""
PRINT LEN(E$); "["; E$; "]"
FOR I% = 1 TO 3: E$ = E$ + CHR$(48 + I%): NEXT
PRINT E$
