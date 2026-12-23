' ISAM: OPEN FOR ISAM, indexes, moves, seeks, updates, transactions
' (runs with the PROISAMD TSR loaded, see tests/cg/cgcheck.sh)
DECLARE SUB AddP (id%, nm$, age%, pay@, score#)
DECLARE SUB Show (p AS ANY)
TYPE Addr
  city AS STRING * 8
  zip AS LONG
END TYPE
TYPE Person
  id AS INTEGER
  nm AS STRING * 10
  age AS INTEGER
  pay AS CURRENCY
  score AS DOUBLE
  ad AS Addr
END TYPE
TYPE Note
  txt AS STRING * 12
  n AS LONG
END TYPE
DIM SHARED p AS Person
DIM q AS Person, ps(3) AS Person, nt AS Note
ON ERROR GOTO Trap
db$ = "PEOPLE.MDB"
OPEN db$ FOR ISAM Person "People" AS #1
CREATEINDEX 1, "IdIx", 1, "id"
CREATEINDEX #1, "NmAge", 0, "nm", "age"
CREATEINDEX 1, "PayIx", 0, "pay"
CREATEINDEX 1, "ScIx", 0, "score"
AddP 3, "Carol", 41, 1200.5, 2.5
AddP 1, "Alice", 30, 900, 1.25
AddP 4, "Dave", 30, 1500.25, 4
AddP 2, "Bob", 25, 800.75, 3.5
ps(2).id = 5: ps(2).nm = "Eve": ps(2).age = 35: ps(2).pay = 2000
ps(2).score = 5: ps(2).ad.city = "Lyon": ps(2).ad.zip = 69000
INSERT 1, ps(2)
PRINT "records"; LOF(1); "index "; GETINDEX$(1); "."
SETINDEX 1, "IdIx"
PRINT "index "; GETINDEX$(1)
MOVEFIRST 1
DO WHILE NOT EOF(1)
  RETRIEVE 1, p: Show p
  MOVENEXT 1
LOOP
MOVELAST 1: RETRIEVE 1, q: PRINT "last"; q.id
MOVEPREVIOUS 1: RETRIEVE #1, q: PRINT "prev"; q.id
MOVEFIRST 1: MOVEPREVIOUS 1: PRINT "bof"; BOF(1); EOF(1)
SEEKEQ 1, 3: IF NOT EOF(1) THEN RETRIEVE 1, q: PRINT "seek 3 "; q.nm
SEEKGE 1, 10: PRINT "seek ge 10"; EOF(1)
k% = 2: SEEKGT 1, k%: RETRIEVE 1, q: PRINT "seek gt 2"; q.id
SETINDEX 1, "NmAge"
SEEKEQ 1, "Bob", 25: RETRIEVE 1, q: PRINT "Bob"; q.id; q.age
k$ = "Carol": SEEKGE 1, k$, 0: RETRIEVE 1, q: PRINT "ge Carol"; q.id
SEEKGT 1, "Carol" + "", 41: RETRIEVE 1, q: PRINT "gt Carol"; q.id
SETINDEX 1, "PayIx": SEEKGE 1, 1000@: RETRIEVE 1, q: PRINT "pay"; q.pay
SETINDEX 1, "ScIx": s! = 3.5: SEEKEQ 1, s!: RETRIEVE 1, q: PRINT "score"; q.id
SEEKEQ 1, 4#: RETRIEVE 1, q: PRINT "score 4"; q.nm
' update and delete
SETINDEX 1, "IdIx": SEEKEQ 1, 4: RETRIEVE 1, q
q.age = q.age + 1: q.ad.city = "Paris": UPDATE 1, q
SEEKEQ 1, 4: RETRIEVE 1, p: Show p
SEEKEQ 1, 1: DELETE 1
PRINT "after delete"; LOF(1)
' a duplicate in the unique index
q.id = 2: INSERT 1, q
' no current record
SEEKEQ 1, 99: RETRIEVE 1, q
' transactions
BEGINTRANS
sp% = SAVEPOINT
q.id = 7: INSERT 1, q
PRINT "in transaction"; LOF(1)
ROLLBACK sp%
PRINT "rolled back"; LOF(1)
q.id = 8: INSERT 1, q
COMMITTRANS
PRINT "committed"; LOF(1)
BEGINTRANS
q.id = 9: INSERT 1, q
ROLLBACK ALL
PRINT "rollback all"; LOF(1)
BEGINTRANS
q.id = 10: INSERT 1, q
ROLLBACK
PRINT "rollback"; LOF(1)
CHECKPOINT
PRINT "textcomp"; TEXTCOMP("abc", "ABD"); TEXTCOMP("b", "A"); TEXTCOMP("x", "X")
PRINT "fileattr"; FILEATTR(1, 1)
' a second table in the same database
OPEN db$ FOR ISAM Note "Notes" AS 2
nt.txt = "hello": nt.n = 70000: INSERT 2, nt
nt.txt = "world": nt.n = 5: INSERT 2, nt
CREATEINDEX 2, "NIx", 0, "n"
SETINDEX 2, "NIx": SEEKGE 2, 6&: RETRIEVE 2, nt: PRINT nt.txt; nt.n
DELETEINDEX 1, "NmAge"
SETINDEX 1, "NmAge"
SETINDEX 1
PRINT "no index "; GETINDEX$(1); "."
CLOSE
DELETETABLE db$, "Notes"
OPEN db$ FOR ISAM Note "Notes" AS 3
PRINT "new notes"; LOF(3)
CLOSE 3
KILL db$
PRINT "done"
END

Trap:
PRINT "error"; ERR
RESUME NEXT

SUB AddP (id%, nm$, age%, pay@, score#)
  p.id = id%: p.nm = nm$: p.age = age%: p.pay = pay@: p.score = score#
  p.ad.city = "City" + STR$(id%): p.ad.zip = 1000& * id%
  INSERT 1, p
END SUB

SUB Show (r AS Person)
  PRINT r.id; r.nm; r.age; r.pay; r.score; r.ad.city; r.ad.zip
END SUB
