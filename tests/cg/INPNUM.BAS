ON ERROR GOTO H
OPEN "A.TXT" FOR OUTPUT AS #1
PRINT #1, "40000 1.5 70000 1e10 -40000 2.5 abc 12abc 1e400 1e39 5e-50 1d3 &HFFFFF &O17 &17"
PRINT #1, "3.5x4 "; CHR$(9); "7"; CHR$(9); "8  ,9 10 , 11"
PRINT #1, "- 5,-6"
PRINT #1, "1"; CHR$(10); "2"; CHR$(13); "3"
PRINT #1, "end x"; CHR$(10); "y"; CHR$(13); "z"
CLOSE
OPEN "A.TXT" FOR INPUT AS #1
INPUT #1, i%: PRINT i%
INPUT #1, i%: PRINT i%
INPUT #1, i%: PRINT i%
INPUT #1, l&: PRINT l&
INPUT #1, i%: PRINT i%
INPUT #1, i%: PRINT i%
INPUT #1, i%: PRINT i%
INPUT #1, i%: PRINT i%
INPUT #1, d#: PRINT d#
INPUT #1, s!: PRINT s!
INPUT #1, s!: PRINT s!
INPUT #1, c@: PRINT c@
INPUT #1, l&: PRINT l&
INPUT #1, l&: PRINT l&
INPUT #1, l&: PRINT l&
FOR k = 1 TO 15: INPUT #1, s!: PRINT s!; : NEXT
FOR k = 1 TO 12: a$ = "?": INPUT #1, a$: PRINT "["; a$; "]"; : NEXT
CLOSE
KILL "A.TXT"
PRINT : END
H: PRINT " err"; ERR; : RESUME NEXT
