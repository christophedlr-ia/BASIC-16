'$INCLUDE: 'CHILD.BI'
DEFINT A-Z
CLASS Parent
  PRIVATE first AS Child, n
  SUB Add (c AS Child)
    c.Link ME, first
    first = c: n = n + 1
  END SUB
  FUNCTION Count
    Count = n
  END FUNCTION
  FUNCTION Head AS Child
    Head = first
  END FUNCTION
END CLASS
