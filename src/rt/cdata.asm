; BASIC-16 runtime: symbols that C modules and INTRPT (QBX.LIB) refer to.

DGROUP GROUP _DATA
_DATA SEGMENT WORD PUBLIC 'DATA'
PUBLIC b$SaveBP                     ; set by CALL INTERRUPT during the call
b$SaveBP DW 0
_DATA ENDS

PUBLIC __acrtused                   ; MS C: "the C start-up is linked"
__acrtused EQU 9876h
END
