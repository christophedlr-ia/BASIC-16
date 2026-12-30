' variables: objects, fields in methods, arrays with /R, a procedure's result
CLASS Animal
    PROTECTED Legs%, Tags$(1)
    PUBLIC Nick AS STRING
    PUBLIC Friend AS Animal
    OVERRIDABLE FUNCTION Noise$ ()
        Noise$ = "..."
    END FUNCTION
    SUB FINALIZE
        PRINT "bye "; Nick
    END SUB
END CLASS
CLASS Dog
    INHERITS Animal
    PRIVATE Age AS LONG
    SUB NEW (N$, A&)
        Nick = N$
        Age = A&
        Legs% = 4
        Tags$(1) = "collar"
    END SUB
    READONLY PROPERTY Years AS LONG
        GET
            Years = Age
        END GET
    END PROPERTY
    OVERRIDES FUNCTION Noise$ ()
        Noise$ = "woof"
        PRINT "noise of "; Nick
    END FUNCTION
END CLASS
CLASS Cat
    PUBLIC Lives%
END CLASS
DECLARE FUNCTION Pick (A AS Dog, B AS Dog) AS Dog
DIM D AS NEW Dog("Rex", 3), E AS NEW Dog("Fido", 5), A AS Animal, C AS Cat
DIM Kennel(2) AS Dog, M(1 TO 2, 3) AS INTEGER
SET A = D: SET C = NEW Cat: SET D.Friend = E: SET Kennel(1) = E
M(1, 0) = 10: M(2, 3) = 23
DEF FnTwo% (X%)
    Y% = X% + 1
    FnTwo% = Y% * 2
END DEF
PRINT A.Noise$; D.Years
PRINT FnTwo%(4)
SET E = Pick(D, E)
PRINT E.Nick
PRINT M(1, 0); M(2, 3); C IS NOTHING; A IS NOTHING
TRY
    ERROR 5
CATCH
    PRINT "caught"; ERR
END TRY
Q% = 0
PRINT 1 \ Q%
END
FUNCTION Pick (A AS Dog, B AS Dog) AS Dog
    SET Pick = A
END FUNCTION
