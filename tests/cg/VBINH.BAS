' Inheritance: virtual methods, MYBASE, PROTECTED, MUSTINHERIT, TYPEOF
DEFINT A-Z
MUSTINHERIT CLASS Animal
  PROTECTED Nam AS STRING
  PRIVATE legs, secret AS LONG
  PUBLIC Tags(1 TO 3) AS STRING
  SUB NEW (n AS STRING, l)
    Nam = n: legs = l: secret = 70000
    Tags(1) = "animal"
    PRINT "new "; Kind$; " "; n
  END SUB
  OVERRIDABLE FUNCTION Kind$
    Kind$ = "animal"
  END FUNCTION
  MUSTOVERRIDE FUNCTION Noise AS STRING
  MUSTOVERRIDE READONLY PROPERTY Weight AS DOUBLE
  OVERRIDABLE SUB Speak (times)
    FOR i = 1 TO times: PRINT Nam; " says "; Noise; "; "; : NEXT i
    PRINT
  END SUB
  FUNCTION Describe$
    Describe$ = Nam + STR$(legs) + STR$(Weight) + STR$(secret)
  END FUNCTION
  OVERRIDABLE PROPERTY Age AS INTEGER
    GET
      Age = legs * 2
    END GET
    SET
      legs = VALUE
    END SET
  END PROPERTY
  SUB FINALIZE: PRINT "~animal "; Nam: END SUB
END CLASS
CLASS Dog
  INHERITS Animal
  PUBLIC Owner AS STRING, Friend AS Animal
  PRIVATE secret AS STRING
  SUB NEW (n AS STRING)
    MYBASE.NEW n, 4
    secret = "bone": Tags(2) = "dog"
  END SUB
  OVERRIDES FUNCTION Kind$: Kind$ = "dog/" + MYBASE.Kind$: END FUNCTION
  OVERRIDES FUNCTION Noise AS STRING
    Noise = "woof"
  END FUNCTION
  OVERRIDES READONLY PROPERTY Weight AS DOUBLE
    GET
      Weight = 12.5
    END GET
  END PROPERTY
  SUB Fetch (what AS STRING)
    PRINT Nam; " fetches "; what; " "; secret
    Speak 1
    ME.Speak 2
    MYBASE.Speak 1
  END SUB
  SUB FINALIZE: PRINT "~dog "; : END SUB
END CLASS
CLASS Puppy
  INHERITS Dog
  SUB NEW: MYBASE.NEW("pup"): END SUB
  OVERRIDES FUNCTION Noise AS STRING: Noise = "yip": END FUNCTION
  OVERRIDES SUB Speak (times)
    PRINT "tiny: ";
    MYBASE.Speak times + 1
  END SUB
  OVERRIDES PROPERTY Age AS INTEGER
    GET
      Age = 1
    END GET
    SET
      PRINT "never"; VALUE
      MYBASE.Age = 3
    END SET
  END PROPERTY
END CLASS
CLASS Cat: INHERITS Animal
  OVERRIDES FUNCTION Noise AS STRING: Noise = "meow": END FUNCTION
  OVERRIDES READONLY PROPERTY Weight AS DOUBLE
    GET: Weight = 4: END GET
  END PROPERTY
END CLASS
DECLARE SUB Show (a AS Animal)
DECLARE SUB ShowV (BYVAL a AS Animal)
DECLARE FUNCTION Make (n) AS Animal
DIM d AS Dog, a AS Animal, z(3) AS Animal, p AS Puppy, c AS Cat
d = NEW Dog("rex")
d.Fetch "stick"
a = d
PRINT a IS d; a.Describe$; " "; a.Kind$; a.Age; a.Tags(1); a.Tags(2)
a.Age = 6: PRINT a.Age; a.Weight
Show d: ShowV d: Show a
p = NEW Puppy
p.Age = 9: PRINT p.Age; p.Describe$; p.Owner; LEN(p.Owner)
Show p
c = NEW Cat("tom", 4)
z(0) = d: z(1) = p: z(2) = c
FOR i = 0 TO 3
  PRINT TYPEOF z(i) IS Dog; TYPEOF z(i) IS Puppy; TYPEOF z(i) IS Animal;
  IF TYPEOF z(i) IS Cat THEN PRINT "cat";
  IF NOT z(i) IS NOTHING THEN z(i).Speak 1 ELSE PRINT
NEXT i
d = z(1): PRINT d IS p; d.Noise
TRY
  p = z(0)
CATCH
  PRINT "not a puppy"; ERR; p IS d
END TRY
TRY
  d = Make(3)
CATCH
  PRINT "not a dog"; ERR
END TRY
d = Make(1): PRINT d.Kind$; TYPEOF Make(2) IS Puppy
p.Friend = NEW Cat("x", 3): PRINT p.Friend.Noise
SWAP z(0), z(2): PRINT z(0).Noise; z(2).Noise
TRY
  THROW NEW Puppy
CATCH k AS Cat
  PRINT "cat?"
CATCH g AS Dog
  PRINT "caught "; g.Noise
END TRY
ERASE z: a = NOTHING: c = NOTHING: d = NOTHING: g = NOTHING: p = NOTHING
PRINT "end"
END
SUB Show (a AS Animal)
  PRINT "show "; a.Noise; a.Weight; " ";
  a.Speak 1
  a = NOTHING
END SUB
SUB ShowV (BYVAL a AS Animal)
  DIM d AS Dog
  d = a: PRINT "v "; d.Noise
END SUB
FUNCTION Make (n) AS Animal
  SELECT CASE n
  CASE 1: Make = NEW Dog("made")
  CASE 2: Make = NEW Puppy
  CASE ELSE: Make = NEW Cat("bad", n)
  END SELECT
END FUNCTION
