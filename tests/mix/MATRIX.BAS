'$INCLUDE: 'MATB.BI'
DIM a(1 TO 2, 1 TO 2) AS DOUBLE, b(1 TO 2) AS DOUBLE
a(1, 1) = 2: a(1, 2) = 1: a(2, 1) = 1: a(2, 2) = 3
b(1) = 3: b(2) = 5
e% = MatSEqnD%(a(), b())
PRINT e%; b(1); b(2)
DIM p(1 TO 3, 1 TO 3) AS CURRENCY, q(1 TO 3, 1 TO 3) AS CURRENCY, r(1 TO 3, 1 TO 3) AS CURRENCY
FOR i% = 1 TO 3: FOR j% = 1 TO 3
  p(i%, j%) = i% * 2 + j% * j%: q(i%, j%) = i% - j%
NEXT: NEXT
e% = MatMultC%(p(), q(), r())
PRINT e%; r(1, 1); r(2, 3); r(3, 2)
e% = MatDetC%(p(), det@): PRINT e%; det@
e% = MatInvD%(a()): PRINT e%; a(1, 1); a(2, 2)
