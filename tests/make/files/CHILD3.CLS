'$INCLUDE: 'PARENT.BI'
'$INCLUDE: 'CHILD.BI'
CLASS Child
  PRIVATE up AS Parent
  PUBLIC NextOne AS Child, Nam AS STRING
  SUB NEW (n$): Nam = n$: END SUB
  SUB Link (p AS Parent, c AS Child)
    up = p: NextOne = c
  END SUB
  SUB Show: PRINT Nam: END SUB
  SUB More: END SUB
END CLASS
