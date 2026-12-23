' Module compiled by BC16 (SUBs only), linked after XMODB.QBP (the main
' module, compiled by BC): see XMODA.BAS
DEFINT A-Z
COMMON SHARED A, B$, C() AS LONG
COMMON SHARED /Blk/ X&
SUB Work (S() AS INTEGER, D() AS LONG, T() AS STRING, E AS INTEGER)
  PRINT "work sees"; A; B$; X&; C(2); UBOUND(C)
  PRINT S(3, 2); D(-1); T(2); LBOUND(S, 1); UBOUND(S, 2); LBOUND(D)
  A = A * 2: B$ = B$ + "+work": X& = -X&: C(1) = 42
  S(2, 1) = 21: D(3) = 300000: T(1) = "one": E = 99
  REDIM D(7) AS LONG
END SUB
FUNCTION Twice& (BYVAL N AS LONG, S AS STRING)
  S = S + "!"
  Twice& = N * 2
END FUNCTION
