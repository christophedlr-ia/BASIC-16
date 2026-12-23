' INPUT and LINE INPUT (standard input from INPUTS.in)
DEFINT A-Z
DIM A(3), S$(2)
' $DYNAMIC
DIM D&(2)
INPUT A
INPUT "Name"; N$, L&
PRINT A; N$; L&
INPUT "no question", B
INPUT ; "no new line"; C: PRINT " <"; C; ">"
INPUT A(2), S$(1), D&(1)
PRINT A(2); S$(1); D&(1)
LINE INPUT "line: "; T$
PRINT "["; T$; "]"
LINE INPUT S$(2): PRINT "["; S$(2); "]"
LINE INPUT ; T$: PRINT "<"; T$; ">"
PRINT B; C
