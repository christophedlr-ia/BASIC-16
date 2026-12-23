' SEG parameters in a SUB definition (ignored by BC: near) and CALLS
' (every argument by far address); a SEG parameter is only
' read right when it is the last one, and when the variable is in DGROUP
TYPE R
  i AS INTEGER
  s AS STRING * 4
END TYPE
DECLARE SUB Z (SEG b%)
DIM rr AS R
x% = 1: y% = 2
Z y%
PRINT y%
CALLS U(x%)
PRINT x%
CALLS U(x% + 1)
PRINT x%
CALLS V(rr)
PRINT rr.i; rr.s
DIM e%(3)
e%(2) = 50
CALLS U(e%(2))
Z e%(2)
PRINT e%(2)
SUB U (SEG p%)
  PRINT "U"; p%
  p% = p% + 10
END SUB
SUB V (SEG t AS R)
  t.i = 5: t.s = "abcd"
END SUB
SUB Z (SEG b%)
  PRINT "Z"; b%
  b% = b% * 2
END SUB
