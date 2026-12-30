' Debugging information: classes, TRY; module and local arrays of objects
CLASS Animal
    PROTECTED Legs%, Tags$(3)
    OVERRIDABLE FUNCTION Noise$ ()
        Noise$ = "..."
    END FUNCTION
END CLASS
CLASS Dog
    INHERITS Animal
    PRIVATE Age AS LONG
    SUB NEW (A&)
        Age = A&
        Legs% = 4
    END SUB
    READONLY PROPERTY Years AS LONG
        GET
            Years = Age
        END GET
    END PROPERTY
    OVERRIDES FUNCTION Noise$ ()
        Noise$ = "woof"
    END FUNCTION
END CLASS
DIM D AS NEW Dog(3), A AS Animal, Kennel(2) AS Dog
SET A = D
PRINT A.Noise$; D.Years
TRY
    ERROR 5
CATCH WHEN ERR = 5
    PRINT "caught"
FINALLY
    PRINT "finally"
END TRY
