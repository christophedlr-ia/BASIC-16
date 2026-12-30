tbreak 6
run
info locals
set a$ = "1"
set w$(2) = a$
set w$(1) = s
set s = "x"
set d#(1) = -.5
break 11
continue
continue
continue
backtrace
info locals
set t$ = "zero"
up
print t$
delete
finish
finish
return "result"
continue
