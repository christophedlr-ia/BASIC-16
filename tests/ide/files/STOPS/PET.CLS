CLASS Pet
    PUBLIC Nick AS STRING
    PRIVATE Age%

    SUB Grow (Years%)
        Age% = Age% + Years%
    END SUB

    FUNCTION Old% ()
        Old% = Age% > 5
    END FUNCTION
END CLASS
