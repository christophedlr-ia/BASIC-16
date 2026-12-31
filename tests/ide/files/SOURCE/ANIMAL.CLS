CLASS Animal
    PUBLIC Nick AS STRING
    PRIVATE Legs%, Notes$()

    SUB NEW (N$)
        Nick = N$
    END SUB

    PROPERTY Size AS INTEGER
        GET
            Size = Legs%
        END GET
    END PROPERTY
END CLASS
