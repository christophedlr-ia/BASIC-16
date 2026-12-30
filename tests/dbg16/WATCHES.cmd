watch total
display i
break 8 if i = 18 or i > 19
break 9 if nosuch > 1
condition 2 i = 3
break 9 if log$ = "E" and total > 50
info breakpoints
run
info breakpoints
display total + 1
display log$
continue
ignore 1 5
condition 1
continue
continue
undisplay 1 9
delete 1 2 3
info display
# stops when a value changes
watch log$
watch total > 200
watch i if i = 20
info breakpoints
continue
continue
continue
undisplay
break work
continue
# locals: up to the return of their procedure
watch count
watch n + len(text$)
disable 8
continue
continue
enable 8
continue
next
delete 4 5 6 8
continue
disable
delete
tbreak deep&
continue
step 2
watch x
next
continue
continue
backtrace
delete
# all kinds
break 19
continue
watch many(i - 1)
watch late$(1)
watch deep&(2)
watch many()
watch 5 +
watch late$(1) = "late" if len(late$(1)) = 4
watch limit
display late$
next
next
condition 99 x
condition
condition 13 1
ignore 1
ignore 77 1
watch
info breakpoints
run
continue
delete
kill
display total
display
info display
