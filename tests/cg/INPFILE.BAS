' INPUT # parsing
DIM i AS INTEGER, l AS LONG, s AS SINGLE, d AS DOUBLE, c AS CURRENCY, f AS STRING * 4
ON ERROR GOTO H
OPEN "A.TXT" FOR OUTPUT AS #1
PRINT #1, "  abc def  ,  "; CHR$(34); "q,x "; CHR$(34); "  zz, last"
PRINT #1, "12 13,14   15"
PRINT #1, "  1.5E2xyz"
PRINT #1, ""
PRINT #1, "a"; CHR$(34); "b"; CHR$(34); ",c"
PRINT #1, "40000"
PRINT #1, "&HFF 7"
PRINT #1, ",,5"
PRINT #1, CHR$(34); "multi"
PRINT #1, "line"; CHR$(34); ",end"
PRINT #1, "abcdefgh"
PRINT #1, "3%,4&,5!,6#,7@"
PRINT #1, "x y,1 2"
PRINT #1, "tail";
CLOSE
OPEN "A.TXT" FOR INPUT AS #1
INPUT #1, a$, b$: PRINT "["; a$; "]["; b$; "]"
INPUT #1, a$: PRINT "["; a$; "]"
INPUT #1, a$: PRINT "["; a$; "]"
INPUT #1, i, l, s, d: PRINT i; l; s; d
INPUT #1, d: PRINT d
LINE INPUT #1, a$: PRINT "<"; a$; ">"
INPUT #1, a$: PRINT "["; a$; "]"
INPUT #1, a$: PRINT "["; a$; "]"
INPUT #1, a$: PRINT "["; a$; "]"
INPUT #1, i: PRINT i
INPUT #1, i: PRINT i
INPUT #1, i: PRINT i
INPUT #1, i, l, s: PRINT i; l; s
INPUT #1, a$: PRINT "["; a$; "]"
INPUT #1, a$: PRINT "["; a$; "]"
INPUT #1, f: PRINT "["; f; "]"
INPUT #1, i, l, s, d, c: PRINT i; l; s; d; c
INPUT #1, a$, a, b: PRINT "["; a$; "]"; a; b
PRINT EOF(1); LOC(1); SEEK(1)
INPUT #1, a$: PRINT "["; a$; "]"; EOF(1)
INPUT #1, a$: PRINT "["; a$; "]"
CLOSE
KILL "A.TXT"
END
H: PRINT "err"; ERR; : RESUME NEXT
