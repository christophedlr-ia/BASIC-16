' Arrays: static, dynamic, strings, records, parameters
DEFINT A-Z
DECLARE SUB Fill (A() AS INTEGER, V)
DECLARE SUB Bump (X)
DECLARE SUB Tag (S$)
DECLARE FUNCTION Total& (L() AS LONG)
DECLARE SUB Locals (N)
TYPE Pt
  X AS INTEGER
  Y AS LONG
END TYPE
DIM A(10), M(1 TO 3, -1 TO 2) AS LONG, S$(5), P(3) AS Pt
FOR I = 0 TO 10: A(I) = I * I: NEXT
PRINT A(3); A(10); A(2 + 3)
FOR I = 1 TO 3: FOR J = -1 TO 2: M(I, J) = I * 100 + J: NEXT J, I
PRINT M(1, -1); M(3, 2); M(2, 0)
S$(1) = "one": S$(2) = S$(1) + "two"
PRINT S$(2); LEN(S$(2)); S$(0) = ""
P(2).X = 7: P(2).Y = 70000: I = 2
P(I + 1).X = P(I).X * 2
PRINT P(2).X; P(2).Y; P(3).X
PRINT LBOUND(M); UBOUND(M); LBOUND(M, 2); UBOUND(M, 2); UBOUND(A)
SWAP A(1), A(2): SWAP S$(1), S$(2)
PRINT A(1); A(2); S$(1); " "; S$(2)
Bump A(4): PRINT A(4)
Fill A(), 5: PRINT A(0); A(10)
' $DYNAMIC
DIM D(N + 4), L&(2 TO 3), T$(2)
FOR I = 0 TO 4: D(I) = I + 1: NEXT
L&(2) = 100000: L&(3) = 23
PRINT UBOUND(D); D(4); Total&(L&())
Bump D(1): PRINT D(1)
T$(1) = "dyn": Tag T$(1): PRINT T$(1)
REDIM PRESERVE D(6)
PRINT D(4); D(6); UBOUND(D)
REDIM D(2)
PRINT D(1); UBOUND(D)
ERASE D, A
PRINT A(3)
DIM D(3): Fill D(), 9: PRINT D(3)
Locals 3: Locals 2
END

SUB Bump (X)
  X = X + 1000
END SUB

SUB Fill (A() AS INTEGER, V)
  FOR I = LBOUND(A) TO UBOUND(A): A(I) = V: NEXT
  PRINT "filled"; UBOUND(A) - LBOUND(A) + 1
END SUB

SUB Locals (N)
  DIM W(N), K$(1)
  W(N) = N * 11: K$(1) = STRING$(N, "*")
  PRINT W(N); K$(1); UBOUND(W)
END SUB

SUB Tag (S$)
  S$ = S$ + "!"
END SUB

FUNCTION Total& (L() AS LONG)
  T& = 0
  FOR I = LBOUND(L&) TO UBOUND(L&): T& = T& + L&(I): NEXT
  Total& = T&
END FUNCTION
