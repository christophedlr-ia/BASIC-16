' DEF FN (single-line and block)
DEFINT A-Z
' (BC 7.1 fails with "Internal error" on Q * Q in an integer DEF FN)
DEF FNTri (Q) = Q * (Q + 1) \ 2
DEF FNMax& (A&, B&)
  IF A& > B& THEN FNMax& = A& ELSE FNMax& = B&
END DEF
DEF FNWrap$ (S$, N)
  STATIC I
  T$ = ""
  FOR I = 1 TO N: T$ = T$ + S$: NEXT
  IF N = 0 THEN FNWrap$ = "()": EXIT DEF
  FNWrap$ = "[" + T$ + "]"
END DEF
DEF FNSeven = 7
A = 3
PRINT FNTri(7); FNTri(A + 1); FNSeven; FNTri(FNSeven)
PRINT FNMax&(5, 100000); FNMax&(-1, -2)
PRINT FNWrap$("ab", 3); FNWrap$("-", 0); FNWrap$(FNWrap$("x", 2), 2)
PRINT "T$ = "; T$; " I ="; I
