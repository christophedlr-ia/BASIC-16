' DATA, READ, RESTORE
DEFINT A-Z
DECLARE SUB ReadIn ()
TYPE Rec
  N AS INTEGER
  V AS LONG
END TYPE
DIM R(2) AS Rec, W$(3)
READ A, B$, C&
PRINT A; B$; C&
READ D, E$, F&: PRINT D; "["; E$; "]"; F&
FOR I = 1 TO 3: READ W$(I): NEXT
PRINT W$(1); "|"; W$(2); "|"; W$(3)
RESTORE 100
READ A: PRINT A
RESTORE Again
READ R(1).N, R(1).V: PRINT R(1).N; R(1).V
RESTORE
READ A, B$: PRINT A; B$
ReadIn
' $DYNAMIC
DIM Q&(3)
RESTORE 300: READ Q&(2), Q&(3): PRINT Q&(2) + Q&(3)
END

100 DATA 1, "two", 3
DATA 4, hello world , -5
DATA "a, b", "", unquoted:  PRINT "never"
Again:
DATA 7, 700000
300 DATA 11, 22

SUB ReadIn
  READ X, Y: PRINT "in sub"; X; Y
END SUB
