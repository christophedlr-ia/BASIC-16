' An array of fixed-length strings as a parameter
DEFINT A-Z
TYPE r
 n AS INTEGER
END TYPE
DECLARE SUB s (a() AS STRING * 3, n)
DECLARE SUB t (a() AS STRING)
DIM c(1 TO 4) AS STRING * 3, d$(2)
c(2) = "abc": s c(), 2: PRINT c(3): d$(1) = "q": t d$()
SUB s (a() AS STRING * 3, n)
 PRINT a(n); LEN(a(n)); UBOUND(a): a(n + 1) = "zz"
END SUB
SUB t (a() AS STRING)
 PRINT a(1)
END SUB
