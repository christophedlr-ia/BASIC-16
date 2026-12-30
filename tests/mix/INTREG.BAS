'$INCLUDE: 'QBX.BI'
DIM r AS RegType, o AS RegType, x AS RegTypeX, y AS RegTypeX
r.ax = &H3000
CALL Interrupt(&H21, r, o)
PRINT o.ax AND 255
x.ax = &H3000
CALL InterruptX(&H21, x, y)
PRINT y.ax AND 255
