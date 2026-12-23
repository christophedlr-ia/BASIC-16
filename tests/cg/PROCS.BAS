' SUB and FUNCTION
DEFINT A-Z
DECLARE SUB Inc (N)
DECLARE SUB Show (Label AS STRING, V AS LONG)
DECLARE SUB Counter ()
DECLARE SUB Fill (S$, BYVAL Count)
DECLARE FUNCTION Fact& (N)
DECLARE FUNCTION Twice$ (S$)
DECLARE FUNCTION Sum (BYVAL A, BYVAL B)
DECLARE FUNCTION Fib (N)
DECLARE SUB Move (P AS ANY)
DECLARE FUNCTION Classify$ (N)
TYPE Pt
  X AS INTEGER
  Y AS INTEGER
END TYPE
DIM SHARED Total AS LONG
A = 5
Inc A: Inc A
PRINT "A ="; A
Inc (A)
PRINT "A ="; A; "(passed by value)"
Show "Fact 10", Fact&(10)
Show "Total", Total
PRINT Twice$("ab"); " "; Twice$(Twice$("x") + "y")
PRINT Sum(3, 4); Sum(A, -A); Fib(15)
Counter: Counter: CALL Counter
B$ = "start"
Fill B$, 3
PRINT B$
DIM P AS Pt
P.X = 1: P.Y = 2
Move P: Move P
PRINT P.X; P.Y
FOR I = -1 TO 3: PRINT Classify$(I); " ";: NEXT: PRINT
PRINT "Total ="; Total
END

SUB Counter STATIC
  C = C + 1
  N$ = N$ + "*"
  PRINT "Counter"; C; N$
END SUB

FUNCTION Classify$ (N)
  SELECT CASE N
  CASE IS < 0: Classify$ = "neg"
  CASE 0: Classify$ = "zero"
  CASE ELSE
    IF N > 2 THEN Classify$ = "big": EXIT FUNCTION
    Classify$ = "small"
  END SELECT
END FUNCTION

FUNCTION Fact& (N)
  IF N <= 1 THEN Fact& = 1: EXIT FUNCTION
  Fact& = N * Fact&(N - 1)
  Total = Total + N
END FUNCTION

FUNCTION Fib (N)
  IF N < 2 THEN Fib = N ELSE Fib = Fib(N - 1) + Fib(N - 2)
END FUNCTION

SUB Fill (S$, BYVAL Count)
  DIM L AS STRING
  FOR K = 1 TO Count
    L = L + "<" + LTRIM$(STR$(K)) + ">"
  NEXT
  S$ = S$ + L
  Count = 0
END SUB

SUB Inc (N)
  N = N + 1
  IF N > 100 THEN EXIT SUB
  Total = Total + 1
END SUB

SUB Move (P AS Pt)
  P.X = P.X + 10
  P.Y = P.Y * 2
END SUB

SUB Show (Label AS STRING, V AS LONG)
  PRINT Label; ":"; V
END SUB

FUNCTION Sum (BYVAL A, BYVAL B)
  Sum = A + B
END FUNCTION

FUNCTION Twice$ (S$)
  DIM R AS STRING
  R = S$ + S$
  Twice$ = R
END FUNCTION
