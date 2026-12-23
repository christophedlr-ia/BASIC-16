' COMMON: blank and named blocks, scalars, strings, arrays
DEFINT A-Z
DECLARE SUB Show ()
DIM S(3)
COMMON SHARED A, B$, C&, S(), D()
COMMON SHARED /Blk/ X, Y$
DIM D(5)
A = 1: B$ = "bee": C& = 123456: X = 9: Y$ = "why"
S(2) = 22: D(5) = 55
Show
PRINT UBOUND(S); UBOUND(D)
END

SUB Show
  PRINT A; B$; C&; X; Y$; S(2); D(5)
END SUB
