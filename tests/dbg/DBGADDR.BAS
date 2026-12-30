' Prints where its variables are: dbgcheck.sh compares with the debugging
' information. "=" lines: DGROUP offsets; "+" lines: distance to K in the frame.
DEFINT A-Z
DECLARE SUB Other ()
DECLARE SUB Frame (S$, BYVAL K, R!)
COMMON Shr, Lng&
COMMON /Blk/ InBlk, Fixed AS STRING * 7
DIM SHARED Glob#
DIM Arr(2 TO 5, 3) AS LONG
One = 1: S$ = "s"
PRINT "=ONE"; VARPTR(One)
PRINT "=S"; VARPTR(S$)
PRINT "=SHR"; VARPTR(Shr)
PRINT "=LNG"; VARPTR(Lng&)
PRINT "=INBLK"; VARPTR(InBlk)
PRINT "=FIXED"; VARPTR(Fixed)
PRINT "=GLOB"; VARPTR(Glob#)
PRINT "=ARR"; VARPTR(Arr(2, 0))
Frame S$, 5, 1!
Other
END

SUB Frame (S$, BYVAL K, R!)
    STATIC Kept
    DIM Loc1 AS LONG, Loc2 AS STRING, Loc3 AS STRING * 3
    Kept = 1: Loc1 = 2: Loc2 = "x": Loc3 = "y"
    PRINT "=KEPT"; VARPTR(Kept)
    PRINT "+LOC1 "; VARPTR(Loc1) - VARPTR(K)
    PRINT "+LOC2 "; VARPTR(Loc2) - VARPTR(K)
    PRINT "+LOC3 "; VARPTR(Loc3) - VARPTR(K)
END SUB
