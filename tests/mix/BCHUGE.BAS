' Compiled by the real BC with /AH: huge arrays (B$HARY)
DEFINT A-Z
REM $DYNAMIC
TYPE r3
 a AS INTEGER
 b AS STRING * 1
END TYPE
ON ERROR GOTO h
DIM a(10) AS INTEGER
k = 11
PRINT "t1": a(k) = 5
k = -1
PRINT "t2": a(k) = 5
DIM m(3, 4) AS INTEGER
k = 4
PRINT "t3": m(k, 1) = 1
k = 5
PRINT "t4": m(1, k) = 1
ERASE a
k = 1
PRINT "t5": a(k) = 1
PRINT "t6": REDIM l(0 TO 29999) AS LONG
FOR i = 0 TO 29999 STEP 100: l(i) = i * 3&: NEXT
s& = 0: FOR i = 0 TO 29999: s& = s& + l(i): NEXT
PRINT s&; LBOUND(l); UBOUND(l); l(29900)
PRINT "t7": REDIM q(0 TO 24999) AS r3
FOR i = 0 TO 24999: q(i).a = i: q(i).b = CHR$(65 + i MOD 26): NEXT
PRINT q(24999).a; q(24999).b; q(21845).a; q(21845).b; q(21846).a
PRINT "t8": REDIM z(0 TO 29999, 0 TO 1) AS LONG
z(29999, 1) = 77: z(0, 1) = 5: PRINT z(29999, 1); z(0, 1); z(29999, 0)
PRINT "t9": SWAP z(29999, 1), z(0, 1): PRINT z(29999, 1); z(0, 1)
ERASE l, q, z
PRINT "t10": REDIM b(0 TO 29999) AS DOUBLE
b(29999) = 1.5: PRINT b(29999): ERASE b
PRINT "t11": REDIM l(0 TO 9999) AS LONG: l(9999) = 9
REDIM PRESERVE l(0 TO 29999) AS LONG: PRINT l(9999); l(29999)
PRINT "t12": REDIM g(0 TO 25000) AS STRING * 6
PRINT LEN(g(25000))
END
h: PRINT "err"; ERR: RESUME NEXT
