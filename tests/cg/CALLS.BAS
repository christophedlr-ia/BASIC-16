' Calls inside expressions, arguments copied to temporaries
DEFINT A-Z
DECLARE FUNCTION Fib (N)
DECLARE FUNCTION F& (N)
DECLARE FUNCTION T$ (S$)
DECLARE SUB P (A, B AS LONG, C$)
PRINT Fib(5) + Fib(6) * 2; Fib(7) - Fib(Fib(4)); F&(3) + F&(4) * F&(2)
PRINT T$("a") + T$("b") + T$(T$("c")); LEN(T$("abc")); ASC(T$("Z"))
IF Fib(5) > Fib(4) AND F&(3) <> F&(4) THEN PRINT "ok"
X = 2: Y& = 3: Z$ = "z"
P X + 1, Y& * 2, Z$ + "!"
P (X), (Y&), (Z$)
CALL P(X, Y&, Z$): PRINT X; Y&; Z$
P 1.4, 70000, MID$("hello", 2, 3)
FOR I = 1 TO Fib(4): PRINT I;: NEXT: PRINT
SELECT CASE T$("q")
CASE "qq": PRINT "sel"
END SELECT
END
FUNCTION Fib (N)
  IF N < 2 THEN Fib = N ELSE Fib = Fib(N - 1) + Fib(N - 2)
END FUNCTION
FUNCTION F& (N)
  F& = N * 100000
END FUNCTION
FUNCTION T$ (S$)
  T$ = S$ + S$
END FUNCTION
SUB P (A, B AS LONG, C$)
  PRINT A; B; C$
  A = A * 10: B = -B: C$ = C$ + "#"
END SUB
