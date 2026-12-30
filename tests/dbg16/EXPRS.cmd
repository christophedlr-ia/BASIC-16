break 33
run
print I + 1
print I * 2 - 3
print I \ 2
print I MOD 4
print -I MOD 4
print I / 2
print I / 3
print L * 3
print L / 7
print S / 3
print S * 3
print S + D
print D / 3
print D * S
print C / 3
print C * 2
print C * C
print C + S
print C * D
print 1 / 3 * 3
print 1 / 3 * 3 = 1
print S = .1
print S = .1#
print D = 1# / 3
print 1@ / 3 = 1! / 3
print 2 ^ 10
print 2 ^ -2
print -2 ^ 2
print 2 ^ 3 ^ 2
print 2 ^ .5
print S ^ 2
print D ^ 3
print I ^ -1
print 1.5 ^ 2.5
print NOT I
print NOT I = 7
print 1 + NOT 0
print I AND 3
print I OR 8
print I XOR L
print I EQV 3
print I IMP 3
print L AND &HFFFF&
print &HFFFF
print &HFFFF&
print &O17
print I > 3 AND L < 5
print I = 7 OR 1 / S > 2
print T = "text"
print T < "texu"
print T + "!" = "text!"
print T <> ""
print LEN(T)
print LEN(L)
print LEN(P)
print LEN(F)
print LEN(T + F)
print ASC(T)
print VAL("12.5E1")
print VAL("&HFF")
print VAL(" 1 2x")
print VAL("-3")
print INSTR(T, "x")
print INSTR(3, T, "t")
print INSTR(T, "zz")
print INSTR(T, "")
print INSTR(9, T, "")
print INSTR("", "")
print ABS(-I)
print ABS(-D)
print ABS(C)
print SGN(C)
print SGN(-S)
print SGN(0)
print INT(-2.5)
print FIX(-2.5)
print INT(C)
print FIX(C)
print INT(D * 10)
print CINT(2.5)
print CINT(3.5)
print CLNG(-7.5)
print CSNG(D)
print CDBL(S)
print CCUR(D)
print CCUR(2.00005#)
print SQR(2)
print SQR(D)
print SQR(16)
print SIN(1)
print COS(D)
print TAN(S)
print ATN(1) * 4
print ATN(1#) * 4
print EXP(1)
print EXP(1#)
print LOG(10)
print LOG(2#)
print G(1)
print G(I - 6)
print G(G(1) - 9)
print Q(1, 2)
print Q(I MOD 2, 3 - 1)
print LBOUND(Q)
print UBOUND(Q, 2)
print LBOUND(Q, 1) + UBOUND(Q)
print P.X + P.Y
print P.Y / 3
print B(1).X * 2
print 123456789 * 2#
print 1E10 + 1
print .1 + .2
print .1# + .2#
print 1E-7
print 16777217
print 32768
print 1.23456789
print 100000 * 100000#
print D - S
print 1 / 7#
print (I + 2) * (L - 4)
print ((1))
print I - - 1
print I = I = -1
print 5 \ 2 * 2
print 7 MOD 4 * 2
print 2 * 7 \ 4
print 10 - 3 - 2
print C - .0001
print C > 12.3
print C = 12.34
print C / S
print L \ C
print 9.5 \ 2
print D * 0
print FnAdd(1, 2)
print FnAdd(I, I) * 2
print FnHalf(5)
print FnCur(1.5)
print FnLong(I)
print Fact(5)
print Fact(3) + Fact(4)
print Fact(Fact(3))
print Third(1)
print Third(2) * 3
print Money(2.5)
print Sum(P, Q(), 1)
print Sum(B(1), Q(), I)
print Lenn("abc")
print Lenn(T + F)
print Lenn(U)
print ERR
print 1E30 * 1E10#
print 1.5@ * 1.5
print 7@ / 2
print CCUR(1.23456)
print SGN(D) / 3
print LEFT$(T, 2)
print LEFT$(T, 20)
print RIGHT$(T, 2)
print MID$(T, 2)
print MID$(T, 2, 2)
print MID$(T, 9)
print UCASE$(T)
print LCASE$("ABC" + T)
print LTRIM$("  a ")
print RTRIM$("  a ")
print STR$(I)
print STR$(-I)
print STR$(D)
print STR$(S)
print STR$(C)
print HEX$(255)
print HEX$(-1)
print HEX$(L)
print HEX$(-100000)
print OCT$(8)
print CHR$(65) + CHR$(66)
print STRING$(3, "ab")
print STRING$(2, 65)
print SPACE$(3) + "|"
print N(1)
print N(0) + N(1)
print FnStr$(T)
print FnStr$(FnStr$("q"))
print P.Z
print KK
print T + F
print LEN(U)
print T + Join$("a", T + "") + T
print Join$(Join$("a", "b"), T + N(1))
print MID$(Join$(T + "", U), 3, 4)
# what is refused
print L * L
print I / 0
print I \ 0
print 0 ^ -1
print 32767 + 1
print &HFFFFFFFFF
print T + 1
print -T
print T AND 1
print P + 1
print P = P
print Q() + 1
print LEFT$(T)
print LEFT$(T, -1)
print CHR$(256)
print ASC("")
print SQR(-1)
print LOG(0)
print (-2) ^ .5
print G(0)
print G(I + 4)
print G(1, 2)
print Fact(1, 2)
print Fact("x")
print Fact(70000)
print Fact
print Lenn(5)
print Sum(P, G(), 1)
print Sum(I, Q(), 1)
print STRING$(2000, 65)
print (1
print 1 +
print 1 2
print nothing
print nosuch + 1
print fact(
print "open
print ((((((((((((((((((((((((((((((1))))))))))))))))))))))))))))))
print G(G(G(G(G(1)))))
print abs(sin(abs(sin(abs(sin(abs(sin(abs(sin(abs(sin(abs(sin(abs(sin(abs(sin(i))))))))))))))))))
print P
print Q()
print q(i \ 7, 2)
print VARPTR(I) = VARPTR(P) - VARPTR(P) + VARPTR(I)
print LEN(3)
tbreak 226
continue
# what can be set
set i = i * 2 + 1
set d = 1 / 3
set t = t + "-" + LEFT$(f, 2)
set f = "abcdef"
set q(1 + 1, 2) = i ^ 2
set p.y = p.x * 10 + fact(4)
set n(2) = join$(n(0), n(1))
print n
set i = "x"
set i = 1E10
set p = b(1)
print p
delete
continue
