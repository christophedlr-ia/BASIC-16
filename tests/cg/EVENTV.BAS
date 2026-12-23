' Event trapping with /V: ON UEVENT (raised by SetUEvent), UEVENT
' ON/STOP/OFF, EVENT OFF/ON, ON TIMER, KEY n, s$ and KEY LIST
DECLARE SUB SetUEvent ()
DECLARE SUB Raise ()
COMMON SHARED n%
ON UEVENT GOSUB Handler
UEVENT ON
PRINT "raise"
CALL SetUEvent
PRINT "after"; n%
UEVENT STOP
CALL SetUEvent
PRINT "stopped"; n%
UEVENT ON
PRINT "on again"; n%
UEVENT OFF
CALL SetUEvent
PRINT "off"; n%
UEVENT ON
EVENT OFF
CALL SetUEvent
PRINT "event off"; n%
x = 1
EVENT ON
PRINT "event on"; n%
CALL Raise
PRINT "in sub"; n%
FOR i = 1 TO 3
    IF i = 2 THEN CALL SetUEvent ELSE PRINT "i"; i; n%
NEXT
ON UEVENT GOSUB 0
CALL SetUEvent
PRINT "gosub 0"; n%
t% = 0
ON TIMER(1) GOSUB Tick
TIMER ON
s! = TIMER: DO: LOOP UNTIL t% >= 2 OR TIMER - s! > 8
TIMER OFF
PRINT "ticks"; t%
KEY 1, "abc"
KEY LIST
END

Handler:
    n% = n% + 1
    PRINT "handler"; n%
    RETURN
Tick:
    t% = t% + 1
    RETURN

SUB Raise
    CALL SetUEvent
    PRINT "sub"; n%
END SUB
