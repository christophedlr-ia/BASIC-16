' the same expressions, computed by the program and by the debugger
TYPE Spot
    X AS INTEGER
    Y AS LONG
    Z AS STRING * 4
END TYPE
CONST KK = "const"
DEFINT I
DEFLNG L
DEFDBL D
DEFCUR C
DEFSTR F, N, T, U
DECLARE FUNCTION Fact& (K AS INTEGER)
DECLARE FUNCTION Third (V AS SINGLE) AS SINGLE
DECLARE FUNCTION Money@ (V#)
DECLARE FUNCTION Sum# (P AS Spot, A() AS SINGLE, BYVAL K AS INTEGER)
DECLARE FUNCTION Join$ (A$, B$)
DECLARE FUNCTION Lenn% (A$)
DIM F AS STRING * 3, P AS Spot, B(2) AS Spot, G(1 TO 10) AS INTEGER
REM $DYNAMIC
DIM Q(3, 1 TO 2) AS SINGLE, N(2) AS STRING
DEF FnAdd% (A%, B%) = A% + B%
DEF FnHalf! (A!) = A! / 2
DEF FnLong& (A&) = A& * 100000
DEF FnStr$ (A$) = "<" + A$ + ">"
DEF FnCur@ (A@)
    FnCur@ = A@ * 3
END DEF
I = 7: L = 100000: S = .1: D = 1 / 3#: C = 12.34: T = "text": F = "fix"
U = SPACE$(300)
P.X = 3: P.Y = 70000: P.Z = "zed": B(1) = P: B(1).X = 21
G(1) = 10: G(10) = 1: Q(1, 2) = 2.5: N(1) = "one": N(0) = "zero"
DebugHere = 1
PRINT I + 1
PRINT I * 2 - 3
PRINT I \ 2
PRINT I MOD 4
PRINT -I MOD 4
PRINT I / 2
PRINT I / 3
PRINT L * 3
PRINT L / 7
PRINT S / 3
PRINT S * 3
PRINT S + D
PRINT D / 3
PRINT D * S
PRINT C / 3
PRINT C * 2
PRINT C * C
PRINT C + S
PRINT C * D
PRINT 1 / 3 * 3
PRINT 1 / 3 * 3 = 1
PRINT S = .1
PRINT S = .1#
PRINT D = 1# / 3
PRINT 1@ / 3 = 1! / 3
PRINT 2 ^ 10
PRINT 2 ^ -2
PRINT -2 ^ 2
PRINT 2 ^ 3 ^ 2
PRINT 2 ^ .5
PRINT S ^ 2
PRINT D ^ 3
PRINT I ^ -1
PRINT 1.5 ^ 2.5
PRINT NOT I
PRINT NOT I = 7
PRINT 1 + NOT 0
PRINT I AND 3
PRINT I OR 8
PRINT I XOR L
PRINT I EQV 3
PRINT I IMP 3
PRINT L AND &HFFFF&
PRINT &HFFFF
PRINT &HFFFF&
PRINT &O17
PRINT I > 3 AND L < 5
PRINT I = 7 OR 1 / S > 2
PRINT T = "text"
PRINT T < "texu"
PRINT T + "!" = "text!"
PRINT T <> ""
PRINT LEN(T)
PRINT LEN(L)
PRINT LEN(P)
PRINT LEN(F)
PRINT LEN(T + F)
PRINT ASC(T)
PRINT VAL("12.5E1")
PRINT VAL("&HFF")
PRINT VAL(" 1 2x")
PRINT VAL("-3")
PRINT INSTR(T, "x")
PRINT INSTR(3, T, "t")
PRINT INSTR(T, "zz")
PRINT INSTR(T, "")
PRINT INSTR(9, T, "")
PRINT INSTR("", "")
PRINT ABS(-I)
PRINT ABS(-D)
PRINT ABS(C)
PRINT SGN(C)
PRINT SGN(-S)
PRINT SGN(0)
PRINT INT(-2.5)
PRINT FIX(-2.5)
PRINT INT(C)
PRINT FIX(C)
PRINT INT(D * 10)
PRINT CINT(2.5)
PRINT CINT(3.5)
PRINT CLNG(-7.5)
PRINT CSNG(D)
PRINT CDBL(S)
PRINT CCUR(D)
PRINT CCUR(2.00005#)
PRINT SQR(2)
PRINT SQR(D)
PRINT SQR(16)
PRINT SIN(1)
PRINT COS(D)
PRINT TAN(S)
PRINT ATN(1) * 4
PRINT ATN(1#) * 4
PRINT EXP(1)
PRINT EXP(1#)
PRINT LOG(10)
PRINT LOG(2#)
PRINT G(1)
PRINT G(I - 6)
PRINT G(G(1) - 9)
PRINT Q(1, 2)
PRINT Q(I MOD 2, 3 - 1)
PRINT LBOUND(Q)
PRINT UBOUND(Q, 2)
PRINT LBOUND(Q, 1) + UBOUND(Q)
PRINT P.X + P.Y
PRINT P.Y / 3
PRINT B(1).X * 2
PRINT 123456789 * 2#
PRINT 1E10 + 1
PRINT .1 + .2
PRINT .1# + .2#
PRINT 1E-7
PRINT 16777217
PRINT 32768
PRINT 1.23456789
PRINT 100000 * 100000#
PRINT D - S
PRINT 1 / 7#
PRINT (I + 2) * (L - 4)
PRINT ((1))
PRINT I - - 1
PRINT I = I = -1
PRINT 5 \ 2 * 2
PRINT 7 MOD 4 * 2
PRINT 2 * 7 \ 4
PRINT 10 - 3 - 2
PRINT C - .0001
PRINT C > 12.3
PRINT C = 12.34
PRINT C / S
PRINT L \ C
PRINT 9.5 \ 2
PRINT D * 0
PRINT FnAdd(1, 2)
PRINT FnAdd(I, I) * 2
PRINT FnHalf(5)
PRINT FnCur(1.5)
PRINT FnLong(I)
PRINT Fact(5)
PRINT Fact(3) + Fact(4)
PRINT Fact(Fact(3))
PRINT Third(1)
PRINT Third(2) * 3
PRINT Money(2.5)
PRINT Sum(P, Q(), 1)
PRINT Sum(B(1), Q(), I)
PRINT Lenn("abc")
PRINT Lenn(T + F)
PRINT Lenn(U)
PRINT ERR
PRINT 1E30 * 1E10#
PRINT 1.5@ * 1.5
PRINT 7@ / 2
PRINT CCUR(1.23456)
PRINT SGN(D) / 3
PRINT "["; LEFT$(T, 2); "]"
PRINT "["; LEFT$(T, 20); "]"
PRINT "["; RIGHT$(T, 2); "]"
PRINT "["; MID$(T, 2); "]"
PRINT "["; MID$(T, 2, 2); "]"
PRINT "["; MID$(T, 9); "]"
PRINT "["; UCASE$(T); "]"
PRINT "["; LCASE$("ABC" + T); "]"
PRINT "["; LTRIM$("  a "); "]"
PRINT "["; RTRIM$("  a "); "]"
PRINT "["; STR$(I); "]"
PRINT "["; STR$(-I); "]"
PRINT "["; STR$(D); "]"
PRINT "["; STR$(S); "]"
PRINT "["; STR$(C); "]"
PRINT "["; HEX$(255); "]"
PRINT "["; HEX$(-1); "]"
PRINT "["; HEX$(L); "]"
PRINT "["; HEX$(-100000); "]"
PRINT "["; OCT$(8); "]"
PRINT "["; CHR$(65) + CHR$(66); "]"
PRINT "["; STRING$(3, "ab"); "]"
PRINT "["; STRING$(2, 65); "]"
PRINT "["; SPACE$(3) + "|"; "]"
PRINT "["; N(1); "]"
PRINT "["; N(0) + N(1); "]"
PRINT "["; FnStr$(T); "]"
PRINT "["; FnStr$(FnStr$("q")); "]"
PRINT "["; P.Z; "]"
PRINT "["; KK; "]"
PRINT "["; T + F; "]"
PRINT LEN(U)
PRINT "["; T + Join$("a", T + "") + T; "]"
PRINT "["; Join$(Join$("a", "b"), T + N(1)); "]"
PRINT "["; MID$(Join$(T + "", U), 3, 4); "]"
DebugHere = 2
PRINT I; D; T; F; Q(2, 2); P.Y; N(2)
END
FUNCTION Fact& (K AS INTEGER)
    IF K <= 1 THEN Fact& = 1 ELSE Fact& = K * Fact&(K - 1)
END FUNCTION
FUNCTION Third (V AS SINGLE) AS SINGLE
    Third = V / 3
END FUNCTION
FUNCTION Money@ (V#)
    Money@ = V# * 1.1
END FUNCTION
FUNCTION Sum# (P AS Spot, A() AS SINGLE, BYVAL K AS INTEGER)
    Sum# = P.X + A(1, 2) + K
END FUNCTION
FUNCTION Join$ (A$, B$)
    A$ = A$ + "+"
    Join$ = A$ + B$
END FUNCTION
FUNCTION Lenn% (A$)
    Lenn% = LEN(A$)
END FUNCTION
