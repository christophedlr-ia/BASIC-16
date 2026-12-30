' QBX's user interface library (UITBENR): the text screen
DEFINT A-Z
'$INCLUDE: 'GENERAL.BI'
'$INCLUDE: 'MOUSE.BI'
'$INCLUDE: 'MENU.BI'
'$INCLUDE: 'WINDOW.BI'
COMMON SHARED /uitools/ GloMenu AS MenuMiscType
COMMON SHARED /uitools/ GloTitle() AS MenuTitleType
COMMON SHARED /uitools/ GloItem() AS MenuItemType
COMMON SHARED /uitools/ GloWindow() AS windowType
COMMON SHARED /uitools/ GloButton() AS buttonType
COMMON SHARED /uitools/ GloEdit() AS EditFieldType
COMMON SHARED /uitools/ GloStorage AS WindowStorageType
COMMON SHARED /uitools/ GloWindowStack() AS INTEGER
COMMON SHARED /uitools/ GloBuffer$()
DIM GloTitle(MAXMENU) AS MenuTitleType, GloItem(MAXMENU, MAXITEM) AS MenuItemType
DIM GloWindow(MAXWINDOW) AS windowType, GloButton(MAXBUTTON) AS buttonType
DIM GloEdit(MAXEDITFIELD) AS EditFieldType, GloWindowStack(MAXWINDOW) AS INTEGER
DIM GloBuffer$(MAXWINDOW + 1, 2)
OPEN "RES" FOR OUTPUT AS #9
SCREEN 0: WIDTH 80: CLS
MenuInit
WindowInit
MenuSet 1, 0, 1, "File", 1
MenuSet 1, 1, 1, "Open", 1
MenuSet 2, 0, 1, "Edit", 1
MenuPreProcess
MenuShow
WindowOpen 1, 5, 10, 15, 50, 0, 7, 0, 7, 15, -1, -1, 0, 0, 1, "Win one"
WindowPrint 1, "Hello window"
ButtonOpen 1, 2, "OK", 5, 5, 0, 0, 1
WindowOpen 2, 8, 30, 18, 70, 0, 7, 0, 7, 15, -1, -1, 0, 0, 2, "Second"
EditFieldOpen 1, "text", 2, 2, 0, 7, 10, 20
GOSUB dump
WindowClose 2
GOSUB dump
END
dump:
FOR y = 1 TO 25: l$ = "": s& = 0
 FOR x = 1 TO 80: l$ = l$ + CHR$(SCREEN(y, x)): s& = s& + SCREEN(y, x, 1) * x: NEXT
 IF LEN(RTRIM$(l$)) THEN PRINT #9, RTRIM$(l$); s&
NEXT
RETURN
