'$INCLUDE: 'PARENT.BI'
'$INCLUDE: 'CHILD.BI'
DIM p AS Parent, c AS Child
p = NEW Parent
p.Add NEW Child("one")
p.Add NEW Child("two")
c = p.Head
WHILE NOT c IS NOTHING
  c.Show
  c = c.NextOne
WEND
PRINT p.Count
