DECLARE CLASS Pile
  PRIVATE v() AS STRING, n AS INTEGER
  SUB NEW
  SUB Push (s AS STRING)
  FUNCTION Pop () AS STRING
  READONLY PROPERTY Size AS INTEGER
    GET
  END PROPERTY
  SUB FINALIZE
END CLASS
DECLARE FUNCTION Mk () AS Pile
' A class of another module (VBMOD.B16)
DIM s AS NEW Pile, t AS Pile
s.Push "a": s.Push "b"
PRINT s.Size; s.Pop; s.Pop; s.Size
t = Mk
PRINT t.Pop
t = NOTHING
PRINT "end"
