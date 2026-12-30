break 44
run
print a
print a.nick
print a.friend
print a.friend.nick
print a.friend.friend
print a.friend.friend.nick
print a.age
print a.tags$
print a.tags$(1)
print a.legs
print c
print kennel
print kennel(1).age
print m
print m(2, 3)
set m(1, 0) = 11
set a.nick = "Max"
set a.age = 4
set c = a
set c = nothing
set d.friend = nothing
set a = kennel(1)
set a = d
break animal.finalize
break dog.noise
continue
backtrace
info locals
print me
print nick
print age
print noise$
set me = nothing
set noise$ = "arf"
set legs% = 3
finish
break fntwo%
continue
print x%
print y%
print m(2, 3)
info locals
return 77
break pick
continue
print pick
return b
print e.nick
set kennel(1) = nothing
set e = d
print a
catch
continue
print a.nick
set a.nick = "x"
catch off
continue
print q%
set q% = 2
backtrace
continue
