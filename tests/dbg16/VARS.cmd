print i%
run
print i
print i%
print i&
print s!
print D#
print c@
print s$
print t$
print E$
print pi#
print title$
print half!
print f5
print p
print p.x
print r.b.label
print r
print boxes
print boxes(1).b
print grid
print grid(3, 2)
print grid(i%, 0)
print grid(p.x, -1)
print grid(1)
print names$()
print names$(1)
print big&
print a.dot
print nothere
print p.z
print p(1)
print total
# changing them
set i% = -5
set i& = &H10
set s! = 1e-10
set d# = pi#
set c@ = 99.99995
set s$ = "changed"
set var t$ = s$
set f5 = "abcdefgh"
set names$(2) = f5
set names$(1) = title$
set p.x = i&
set p.label = "z"
set r.a = p
set boxes(0) = boxes(1)
set grid(2, 0) = 0.25
set total = 12.5
set i% = 40000
set i% = s$
set s$ = 5
set pi# = 3
set names$ = "x"
set i% = 1 + 1
set i%
info locals
# results
break fact
continue
backtrace
continue
continue
print n
print fact&
up
print n
up
print n
print s$
info locals
up
down
down
finish
delete
finish
tbreak twice
continue
print twice#
print v#
tbreak join
return 10.5
print a$
print b$
set b$ = "B"
backtrace
finish
tbreak 63
continue
backtrace
info locals
print w
print l$()
print l$(1)
print total
print ::total
print s!
print ::s!
print i
print q.y
set q.y = 7
set here.x = 8
set k = 4
set z$ = "new"
set ::s$ = "outer"
info variables
up
print p.y
finish
tbreak fnadd
continue
return 5
finish
# the result of a recursion, from its first call
run
tbreak fact
continue
finish
kill
