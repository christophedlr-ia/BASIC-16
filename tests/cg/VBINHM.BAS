' Classes that inherit one of another module (VBINHM.B16)
DECLARE MUSTINHERIT CLASS Shape
  PRIVATE id AS INTEGER, pts() AS SINGLE
  PROTECTED Label AS STRING, n AS INTEGER
  SUB NEW
  MUSTOVERRIDE FUNCTION Area AS DOUBLE
  OVERRIDABLE FUNCTION Text AS STRING
  PROTECTED SUB AddPoint (x AS SINGLE)
  FUNCTION Total AS SINGLE
  PRIVATE SUB Hidden
  SUB FINALIZE
END CLASS
DECLARE CLASS Square
  INHERITS Shape
  PROTECTED Side AS DOUBLE
  SUB NEW (s AS DOUBLE)
  OVERRIDES FUNCTION Area AS DOUBLE
  OVERRIDABLE PROPERTY Size AS DOUBLE
    GET
    SET
  END PROPERTY
END CLASS
DECLARE FUNCTION Biggest (a AS Shape, b AS Shape) AS Shape
DECLARE SUB Hidden (x AS INTEGER)
CLASS Disc
  INHERITS Shape
  PRIVATE r AS DOUBLE, hist() AS INTEGER
  ' no call of MYBASE.NEW: it is made before the first statement
  SUB NEW (radius AS DOUBLE)
    DIM i AS INTEGER
    r = radius
    REDIM hist(1 TO 3)
    FOR i = 1 TO 3: hist(i) = i * i: AddPoint (i): NEXT i
    Label = Label + "+circle"
    Hidden n
  END SUB
  OVERRIDES FUNCTION Area AS DOUBLE
    Area = 3 * r * r + hist(3) - 9
  END FUNCTION
END CLASS
' no SUB NEW: that of the base is used
CLASS Tile
  INHERITS Square
  PUBLIC Colour AS STRING * 5
  OVERRIDES FUNCTION Text AS STRING
    Text = "tile " + Colour + MYBASE.Text
  END FUNCTION
  OVERRIDES PROPERTY Size AS DOUBLE
    GET
      Size = Side * 100
    END GET
    SET (v AS DOUBLE)
      MYBASE.Size = v / 100
    END SET
  END PROPERTY
END CLASS
DIM c AS Disc, q AS Square, t AS Tile, s AS Shape, i AS INTEGER
c = NEW Disc(2)
q = NEW Square(3)
t = NEW Tile(5)
t.Colour = "red"
PRINT c.Text; c.Total; q.Text; q.Total
PRINT t.Text
s = Biggest(c, q): PRINT s IS c; s.Area
s = Biggest(t, q): PRINT s IS t; s.Area; s.Text
q = t: q.Size = 700: PRINT q.Size; t.Area
FOR i = 1 TO 200
  s = NEW Tile((i))
NEXT i
s = NEW Disc(1)
PRINT s.Text
END

SUB Hidden (x AS INTEGER)
  PRINT "module SUB"; x
END SUB
