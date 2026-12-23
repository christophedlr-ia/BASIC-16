' Main module compiled by BC16, linked with XMODA.QBM compiled by BC:
' calls, COMMON (blank and named), static and dynamic arrays
DEFINT A-Z
DECLARE SUB Work (S() AS INTEGER, D() AS LONG, T() AS STRING, E AS INTEGER)
DECLARE FUNCTION Twice& (BYVAL N AS LONG, S AS STRING)
COMMON SHARED A, B$, C() AS LONG
COMMON SHARED /Blk/ X&
DIM S(2 TO 4, 1 TO 2), T$(1 TO 2)
' $DYNAMIC
DIM D(-1 TO 3) AS LONG, C(2) AS LONG
A = 5: B$ = "from main": X& = 77777: C(2) = 1234567
S(3, 2) = 32: D(-1) = -100000: T$(2) = "tee"
Work S(), D(), T$(), S(4, 1)
PRINT "main sees"; A; B$; X&; C(1)
PRINT S(4, 1); S(2, 1); D(3); T$(1); UBOUND(D)
PRINT Twice&(21, B$); B$
END
