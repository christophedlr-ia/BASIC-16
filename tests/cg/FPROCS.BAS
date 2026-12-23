' Floating point and currency: procedures, DEF FN, loops, arrays
DEFINT I-N
DECLARE FUNCTION Half! (X!)
DECLARE FUNCTION Twice# (BYVAL D#)
DECLARE FUNCTION Pay@ (H AS INTEGER, R@)
DECLARE FUNCTION Hyp# (A#, B#)
DECLARE SUB Scale (X!, BYVAL F!, BYVAL C@)
DECLARE SUB Fill (A() AS SINGLE, BYVAL V!)
DEF FNArea! (R!) = 3.14159 * R! * R!
DEF FNC@ (X@) = X@ * 3
DEF FNMax# (A#, B#)
  IF A# > B# THEN FNMax# = A# ELSE FNMax# = B#
END DEF
PRINT Half!(5); Twice#(1.25); Pay@(40, 12.5); Hyp#(3, 4)
PRINT FNArea!(2); FNC@(1.25); FNMax#(2.5, -1)
' calls inside expressions
A! = 1 + Half!(3) * 2 + Half!(Half!(8))
PRINT A!; 2 * Twice#(A!) - FNArea!(1); FNMax#(Half!(9), 4.4) + 1
X! = 2: Scale X!, 1.5, 2.25@: PRINT X!
' FOR loops
FOR S! = 0 TO 1 STEP .25: PRINT S!;: NEXT: PRINT
FOR D# = 1 TO 0 STEP -.5: PRINT D#;: NEXT: PRINT
ST! = -.75: FOR S! = 2 TO 0 STEP ST!: PRINT S!;: NEXT: PRINT
FOR C@ = 1 TO 2 STEP .3: PRINT C@;: NEXT: PRINT
FOR I = 1 TO 2.6: PRINT I;: NEXT: PRINT
' SELECT CASE
FOR S! = .5 TO 3.5
  SELECT CASE S!
  CASE IS < 1: PRINT "small";
  CASE 1.5 TO 2.5: PRINT "mid";
  CASE ELSE: PRINT "big";
  END SELECT
NEXT: PRINT
' conditions
Y! = 0
DO WHILE Y! < 1: Y! = Y! + .3: LOOP: PRINT Y!
IF Y! THEN PRINT "nonzero"
IF NOT (Y! > 2) AND Y! >= 1.2 THEN PRINT "ok"
' arrays
DIM T!(5), U#(1 TO 3), V@(2)
' $DYNAMIC
DIM W!(5), Z#(2, 2)
FOR I = 0 TO 5: T!(I) = I / 4: W!(I) = T!(I) * 2: NEXT
U#(2) = 1 / 3#: Z#(1, 2) = U#(2) * 3: V@(1) = 1.23456
PRINT T!(3); W!(5); U#(2); Z#(1, 2); V@(1)
Fill W!(), 7.5: PRINT W!(0); W!(5)
Scale W!(2), 2, 1: Scale T!(1), 4, 0: PRINT W!(2); T!(1)
SWAP T!(1), W!(3): SWAP U#(2), Z#(1, 2): PRINT T!(1); W!(3); U#(2)
P! = 1: Q! = 2: SWAP P!, Q!: PRINT P!; Q!
' READ
READ R1!, R2#, R3@, T!(4)
PRINT R1!; R2#; R3@; T!(4)
DATA 1.5, 2.25D-3, 99.99, -1E3
' integers from floats
I = 2.5: J = 3.5: L& = 1E6 / 3: K = -1.5
PRINT I; J; L&; K; CINT(7.5); 7 \ 2.6; 7.9 MOD 3
PRINT STR$(1 / 3); STR$(1@ / 3); LEN(STR$(1.5#))
END

FUNCTION Half! (X!)
  Half! = X! / 2
END FUNCTION

FUNCTION Twice# (BYVAL D#)
  Twice# = D# * 2
END FUNCTION

FUNCTION Pay@ (H AS INTEGER, R@)
  T@ = H * R@
  IF H > 35 THEN T@ = T@ + (H - 35) * R@ / 2
  Pay@ = T@
END FUNCTION

FUNCTION Hyp# (A#, B#)
  Hyp# = SQR(A# * A# + B# * B#)
END FUNCTION

SUB Scale (X!, BYVAL F!, BYVAL C@)
  X! = X! * F! + C@
END SUB

SUB Fill (A() AS SINGLE, BYVAL V!)
  FOR I = LBOUND(A) TO UBOUND(A): A(I) = V!: NEXT
END SUB
