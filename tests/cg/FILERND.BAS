' width 255, tabs, print on random, LOC
ON ERROR GOTO H
OPEN "A" FOR OUTPUT AS #1
FOR i = 1 TO 20: PRINT #1, i, : NEXT: PRINT #1,
PRINT #1, STRING$(250, "x"); "abcdefghij"; "k"
PRINT #1, STRING$(250, "x"); TAB(255); "k"; TAB(300); "z"
PRINT #1, STRING$(300, "y"); "abc", "d"
PRINT LOF(1); LOC(1)
WIDTH #1, 255
PRINT #1, STRING$(250, "x"); "abcdefghij"; "k"
WIDTH #1, 0
CLOSE
OPEN "A" FOR INPUT AS #1: PRINT LOC(1); SEEK(1): a$ = INPUT$(1, 1): PRINT LOC(1); SEEK(1): a$ = INPUT$(127, 1): PRINT LOC(1); SEEK(1): a$ = INPUT$(1, 1): PRINT LOC(1); SEEK(1): SEEK #1, 1
DO: LINE INPUT #1, a$: PRINT LEN(a$); "<"; RIGHT$(a$, 20); ">": LOOP UNTIL EOF(1)
SEEK #1, 5000: PRINT EOF(1); SEEK(1); LOC(1)
CLOSE
OPEN "R" FOR RANDOM AS #1 LEN = 20
FIELD #1, 20 AS f$
PRINT "["; f$; "]"; ASC(f$); LEN(f$)
PRINT #1, "ab", 5: PRINT LOC(1): PUT #1: PRINT LOC(1); LOF(1)
WRITE #1, "q", 7: PUT #1, 3: PRINT LOF(1)
GET #1, 1: PRINT f$; : GET #1, 3: PRINT f$; "|": INPUT #1, a$, n: PRINT a$; n
GET #1, 1: LINE INPUT #1, a$: PRINT "["; a$; "]"
GET #1, 2: PRINT ASC(f$)
GET #1, 9: PRINT ASC(f$); EOF(1)
v$ = "hello": PUT #1, 5, v$: w$ = "?": GET #1, 5, w$: PRINT w$; LOF(1)
v$ = STRING$(19, "a"): PUT #1, 6, v$
f$ = "assigned": PRINT f$; LEN(f$): GET #1, 5: PRINT f$
FIELD #1, 10 AS g$, 10 AS h$: PRINT "["; g$; "]": CLOSE : PRINT "["; g$; "]"; LEN(g$)
END
H: PRINT " err"; ERR; : RESUME NEXT
