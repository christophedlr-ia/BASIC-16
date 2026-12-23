' Floating point: recursion, STATIC, INPUT, RND, COMMON, deep expressions
DEFINT I-N
DECLARE FUNCTION Fact# (N)
DECLARE FUNCTION Acc! (X!)
DECLARE FUNCTION Mean! (A() AS SINGLE)
COMMON SHARED G!, H#, GC@
PRINT Fact#(10); Fact#(20)
PRINT Acc!(1.5); Acc!(2.25); Acc!(-1)
DIM V!(1 TO 4)
FOR I = 1 TO 4: V!(I) = I * 1.5: NEXT
PRINT Mean!(V!())
G! = 1.25: H# = 1# / 7: GC@ = 7.77: PRINT G!; H#; GC@
' deep expression: needs 7 FPU registers
A! = 2: B! = 3
X# = A! * (B! + A! * (B! - A! * (B! + A! * (B! - A! * (B! + 1)))))
PRINT X#
PRINT ((((A! + 1) * 2 + 3) * 4 + 5) * 6 + 7) / (B! * B! - A! / B!)
RANDOMIZE 42
R1! = RND: R2! = RND: R3! = RND(0): R4! = RND(-1)
PRINT R1! >= 0 AND R1! < 1; R2! <> R1!; R3! = R2!; R4!
RANDOMIZE 42: PRINT RND = R1!
INPUT "Values"; A!, D#, C@
PRINT A!; D#; C@
INPUT ; E!: PRINT " ["; E!; "]"
ON 2.4 GOTO 10, 20
10 PRINT "ten"
20 PRINT "twenty"
LOCATE , 5.6: PRINT "col"
PRINT -2 ^ 2; 2 ^ -1; 10 ^ 20; 2.5 ^ 2.5
PRINT 1D+300; -1.5D-300
PRINT 123456.7!, 1234567.8!, 12345678.9#, .000012345!
PRINT 100000@ * 100000@; -922337203685477.5807@
END

FUNCTION Fact# (N)
  IF N <= 1 THEN Fact# = 1: EXIT FUNCTION
  F# = N
  Fact# = F# * Fact#(N - 1)
END FUNCTION

FUNCTION Acc! (X!) STATIC
  T! = T! + X!
  Acc! = T!
END FUNCTION

FUNCTION Mean! (A() AS SINGLE)
  S# = 0
  FOR I = LBOUND(A) TO UBOUND(A): S# = S# + A(I): NEXT
  Mean! = S# / (UBOUND(A) - LBOUND(A) + 1)
END FUNCTION
