' The words of classes are not reserved
DECLARE SUB Property (n)
class = 1: new = 2: me = 3: set = 4: nothing = 5: public = 6: private = 7
DIM readonly AS INTEGER, finalize(3) AS STRING
TYPE Class
  New AS INTEGER
  Me AS INTEGER
END TYPE
DIM set.x AS INTEGER, c AS Class
set.x = 8: c.New = 9: c.Me = 10
set = set + new
PRINT class; new; me; set; nothing; public; private; set.x; c.New; c.Me
Property 3
END
SUB Property (n)
  me = n: PRINT me; nothing
END SUB
