print n
run
print n
# methods and properties
print s.area&
print s.area& + 1
print s.size
set s.size = 6
print q.size * 2
set s.size = -1
print s.both$("+") + "."
print s.title + "/"
print s.nothing1
print e.area&
print typeof s is square
print typeof s is shape
print typeof e is shape
print s is q
print e is nothing
print q.twin is nothing
# records and objects as results
print move(p, 3)
print move(p, 3).y + 1
print move(move(p, 1), n)
print make("abcd")
print make("abcd").size
print make("abcd").area&
print same(q)
print same(make("tmp")).title
print older(s)
print older(make("xyz"))
set q.twin = make("twin")
print q.twin.title
set q.twin = nothing
set s = p
set q = s
# SUB: variables are passed by reference, expressions are copied
call bump n, l&, a$, far1#(2)
print n
print far1#
print a$
call bump(n + 1, 3, "x" + a$, 1)
print n
call swap2 e, p, p, t$()
print e
print p
print t$
print sums(m&(), 1)
print sums(m&(), 2)
set e = nothing
call bump n
call nosuch
call bump n, 1, 2, 3
call s.area&
call older(s)
print bump(1, 2, "", 3)
# errors stay in the procedure
print bad$(3, "s")
print n
print tried$(2)
print local1$(2)
print forever
print err
break bad$ if n = 0
print bad$(2, "")
delete
continue
