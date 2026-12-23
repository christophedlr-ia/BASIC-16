' Floating point and currency: result types, operators, conversions,
' built-in functions, constants, SELECT CASE conversions
Y@ = 1: A! = 1 / 3: L& = 1: D# = 1 / 3: I% = 1
PRINT Y@ + A!
PRINT A! + L&
PRINT A! + I%
PRINT Y@ + D#
PRINT Y@ + L&
PRINT Y@ * A!
PRINT Y@ / 3
PRINT Y@ / I%
PRINT A! / I%
PRINT L& / I%
PRINT I% / I%
PRINT Y@ - A! * 2
PRINT A! ^ 2
PRINT D# ^ 2
PRINT I% ^ 2
PRINT Y@ ^ 2
PRINT L& ^ 2
PRINT -Y@
PRINT A! \ 1
PRINT 5.5 MOD 2
PRINT SQR(2), SQR(2#), SQR(I%), SQR(Y@)
PRINT SIN(1), SIN(1#), ABS(-Y@), INT(-2.5), FIX(-2.5), INT(-2.5#)
PRINT CINT(2.5), CINT(3.5), CINT(-2.5), CLNG(1.5), CLNG(2.5#)
PRINT 1E+20, 1D+300, 1.5E-10, 123456789#, 12345678!, 100000@ / 3
PRINT STR$(1.5); STR$(-2.25#); STR$(2@ / 3); VAL("1.25D3")
PRINT EXP(1), LOG(10), ATN(1) * 4, TAN(1), COS(0)
PRINT 2.5! = 2.5#, 0.1! = 0.1#, A! < D#
PRINT "--"
Y@ = 1 / 3: I% = 2: L& = 2: A! = 1 / 3: D# = 1# / 3
PRINT "+"; Y@ + I%; Y@ + L&; Y@ + A!; Y@ + D#; I% + Y@; A! + Y@; D# + Y@
PRINT "-"; Y@ - I%; Y@ - L&; Y@ - A!; Y@ - D#; I% - Y@; A! - Y@; D# - Y@
PRINT "*"; Y@ * I%; Y@ * L&; Y@ * A!; Y@ * D#; I% * Y@; A! * Y@; D# * Y@
PRINT "/"; Y@ / I%; I% / Y@; L& / I%
PRINT "^"; Y@ ^ I%; A! ^ I%; I% ^ A!; L& ^ A!
PRINT "SL"; A! + L&; A! * L&; L& - A!
PRINT "DL"; D# + L&; D# + A!; D# * A!
PRINT "F"; ABS(Y@); SGN(Y@); INT(Y@ + 1); FIX(-Y@); -Y@
PRINT "C"; CSNG(D#); CDBL(A!); CCUR(D#); CINT(Y@ * 6); CLNG(Y@ * 6)
PRINT "Q"; Y@ \ 1; Y@ MOD 1; (Y@ = A!); (A! = D#); (Y@ > A!)
I% = 2: D# = 1# / 3
SELECT CASE I%
CASE 2.4: PRINT "a"
CASE ELSE: PRINT "b"
END SELECT
SELECT CASE I%
CASE 1.5 TO 1.9: PRINT "c"
CASE IS < 2.1: PRINT "d"
END SELECT
X! = 2.5
SELECT CASE X!
CASE 2: PRINT "e"
CASE 2.5: PRINT "f"
END SELECT
PRINT CSNG(D#) * 3 = 1, CSNG(D#) = 1! / 3, CDBL(CSNG(D#))
IF I% = 2.4 THEN PRINT "g" ELSE PRINT "h"
I% = 2: X! = 2.4: L& = 65538: Y@ = 2.00001
SELECT CASE I%
CASE X!: PRINT "a"
CASE ELSE: PRINT "b"
END SELECT
SELECT CASE I%
CASE L&: PRINT "c"
CASE ELSE: PRINT "d"
END SELECT
SELECT CASE Y@
CASE 2.00001: PRINT "e"
CASE ELSE: PRINT "f"
END SELECT
Z! = 2.4
SELECT CASE Z! + 0
CASE 2.4#: PRINT "g"
CASE ELSE: PRINT "h"
END SELECT
D# = 1 / 3
PRINT D#
PRINT 0.1! = 0.1#
PRINT 0.1!; 0.1#; CDBL(0.1!)
X# = .1
PRINT X#
