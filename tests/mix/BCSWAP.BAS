' Compiled by the real BC with /AH /D: elements, SWAP, parameters
DEFINT A-Z
DECLARE SUB p (a() AS INTEGER, d() AS DOUBLE, s() AS STRING)
TYPE rr
 x AS INTEGER
 y AS DOUBLE
END TYPE
REM $DYNAMIC
DIM a(10) AS INTEGER, d(3, 4) AS DOUBLE, s(5) AS STRING, r(4) AS rr
i = 2
a(i) = 7
b = a(i + 1)
d(i, 1) = 2.5
s(i) = "abc"
t$ = s(1) + s(i)
r(i).y = 3
SWAP a(1), a(i)
SWAP s(1), s(i)
SWAP d(1, 1), d(i, 1)
SWAP r(1), r(2)
s(i) = s(1)
CALL p(a(), d(), s())
PRINT a(1); a(2); d(1, 1); d(2, 1); s(1); s(2); r(1).y; r(2).y
SUB p (a() AS INTEGER, d() AS DOUBLE, s() AS STRING)
 a(3) = a(1)
 d(1, 2) = d(2, 1)
 s(3) = s(2)
 SWAP a(1), a(2)
END SUB
