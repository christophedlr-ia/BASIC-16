#!/bin/sh
# Debugging information (BC16 /ZI, LINK16 /CO).
#
#   1. every tests/cg program: /ZI and /CO change nothing in the loaded
#      part of the .EXE, and the procedures and classes are at the
#      addresses of their publics (host tools only)
#   2. tests/dbg/NAME.BAS: the information, without addresses, must equal
#      NAME.dbg; the DOS tools must write the same .EXE as the host ones;
#      a program that prints "=VAR offset" and "+LOCAL distance to K" lines
#      (VARPTR) must agree with the information
#
#   tests/dbg/dbgcheck.sh [-r] [HOSTDIR [RTLIB [DOSDIR]]]
#   -r writes the NAME.dbg files (to be checked by hand)
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
record=0
[ "${1:-}" = -r ] && { record=1; shift; }
host=$(cd "${1:-$root/build/host}" && pwd)
rtlib=${2:-$root/build/rt/B16RT.LIB}
dos=$(cd "${3:-$root/build/dos}" && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/b16dbg.XXXXXX")
[ "${B16_KEEP:-0}" = 1 ] && echo "work directory: $work" || \
    trap 'rm -rf "$work"' EXIT
cp "$rtlib" "$work/B16RT.LIB"
cd "$work"
fail=0
bad() { echo "FAIL $1: $2"; fail=1; }

# compile NAME [switches]: NAME.OBJ, and NAME2.OBJ from NAME.B16
compile() {
    name=$1; shift
    "$host/bc16" "$@" "$name.BAS;" > "$name.BC" 2>&1 || return 1
    [ ! -f "$name.B16" ] || \
        "$host/bc16" "$@" "$name.B16,${name}2.OBJ;" > "$name.BC" 2>&1
}
objects() { [ -f "$1.B16" ] && echo "$1+${1}2" || echo "$1"; }

# procedures and classes against the publics
publics() {
    "$host/omftool" dbg "$1" -a | awk '
        /^PUBLIC/ { pub[$3] = $2; next }
        /^PROC/ && $3 != "DEF" { want[$4] = $2; next }
        /^CLASSAT/ { at[m "," $3] = $2; next }
        /^MODULE/ { m++; next }
        /^CLASS / { cls[m "," $2] = $3 "@"; next }
        /^\?\?/ { print "unknown record"; bad = 1 }
        END { for (p in want) if (pub[p] != want[p]) {
                  print p, want[p], "public at", pub[p]; bad = 1 }
              for (c in at) if (pub[cls[c]] != at[c]) {
                  print cls[c], at[c], "public at", pub[cls[c]]; bad = 1 }
              exit bad }'
}

pass=0
for src in "$root"/tests/cg/*.BAS; do
    n=$(basename "$src" .BAS)
    # with a module compiled by BC, or /FS: not for our runtime alone
    [ ! -f "${src%.*}.QBM" ] && [ ! -f "${src%.*}.QBP" ] || continue
    opts=
    [ -f "${src%.*}.opt" ] && opts=$(tr -d '\r\n' < "${src%.*}.opt" | sed 's/-ZI//')
    case " $opts " in *" -FS "*) continue ;; esac
    cp "$src" .
    [ ! -f "${src%.*}.B16" ] || cp "${src%.*}.B16" .
    compile "$n" $opts || { bad "$n" "BC16 errors"; continue; }
    "$host/link16" -NOLOGO -NOD -BATCH "$(objects "$n"),A.EXE,NUL,B16RT;" > L 2>&1 ||
        { bad "$n" "not linked"; cat L; continue; }
    compile "$n" $opts -ZI || { bad "$n" "BC16 /ZI errors"; continue; }
    "$host/link16" -NOLOGO -NOD -BATCH "$(objects "$n"),B.EXE,NUL,B16RT;" > L 2>&1 &&
    "$host/link16" -NOLOGO -NOD -BATCH -CO "$(objects "$n"),C.EXE,NUL,B16RT;" > L 2>&1 ||
        { bad "$n" "not linked with /ZI"; cat L; continue; }
    if ! cmp -s A.EXE B.EXE; then
        bad "$n" "/ZI changes the program"
    elif ! cmp -s -n "$(stat -c %s A.EXE)" A.EXE C.EXE; then
        bad "$n" "/CO changes the program"
    elif ! publics C.EXE; then
        bad "$n" "wrong addresses"
    else
        pass=$((pass + 1))
    fi
    rm -f "$n".* A.EXE B.EXE C.EXE
done

cp "$root"/tests/dbg/*.B* .
mkdir HOST
{
    printf '@ECHO OFF\r\n'
    for src in "$root"/tests/dbg/*.BAS; do
        n=$(basename "$src" .BAS)
        printf 'E:\\BC16 /ZI %s.BAS; > %s.BC\r\n' "$n" "$n"
        [ ! -f "$n.B16" ] || printf 'E:\\BC16 /ZI %s.B16,%s2.OBJ; >> %s.BC\r\n' "$n" "$n" "$n"
        printf 'E:\\LINK16 /NOLOGO /NOD /BATCH /CO %s,%s,NUL,B16RT; > %s.LNK\r\n' \
            "$(objects "$n")" "$n" "$n"
        printf '%s > %s.OUT\r\n' "$n" "$n"
    done
    printf 'EXIT\r\n'
} > RUN.BAT
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 300 \
    dosbox -conf "$root/tests/dos/dosbox.conf" -c "mount c \"$work\"" \
    -c "mount e \"$dos\"" -c "c:" -c "RUN.BAT" > dosbox.log 2>&1 || true
for src in "$root"/tests/dbg/*.BAS; do
    n=$(basename "$src" .BAS)
    [ -f "$n.EXE" ] || { bad "$n" "no executable from the DOS tools"; cat "$n.BC" "$n.LNK"; continue; }
    [ -f "$n.OUT" ] || { bad "$n" "not run"; continue; }
    mv "$n.EXE" "HOST/$n.DOS"
    compile "$n" -ZI &&
        "$host/link16" -NOLOGO -NOD -BATCH -CO "$(objects "$n"),,NUL,B16RT;" > L 2>&1 ||
        { bad "$n" "not built by the host tools"; cat "$n.BC" L; continue; }
    cmp -s "$n.EXE" "HOST/$n.DOS" ||
        { bad "$n" "the DOS tools wrote a different executable"; continue; }
    publics "$n.EXE" || { bad "$n" "wrong addresses"; continue; }
    "$host/omftool" dbg "$n.EXE" > "$n.DBG"
    [ $record = 0 ] || cp "$n.DBG" "$root/tests/dbg/$n.dbg"
    diff "$root/tests/dbg/$n.dbg" "$n.DBG" ||
        { bad "$n" "different information"; continue; }
    if grep -q '^=' "$n.OUT"; then
        "$host/omftool" dbg "$n.EXE" -a > A
        # values as VARPTR prints them: signed 16-bit numbers
        tr -d '\r' < "$n.OUT" | awk '
            function hex(s,  i, v) { v = 0; for (i = 1; i <= length(s); i++)
                v = v * 16 + index("0123456789ABCDEF", substr(s, i, 1)) - 1
                return v }
            NR == FNR { if ($1 == "DGROUP") dg = substr($2, 1, 4)
                else if (($1 == "VAR" || $1 == "ARRAY") && $2 ~ /^[0-9A-F]+:/) {
                    i = 3; if ($3 ~ /^\(/) { while ($i !~ /\)$/) i++; i++ }
                    split($2, a, ":"); at[$i] = a[2]; seg[$i] = a[1] }
                else if ($1 == "VAR" && $2 ~ /^\[bp/) {
                    o = $2; gsub(/[\[\]bp]/, "", o); bp[$3] = o + 0 }
                next }
            /^=/ { v = $2 < 0 ? $2 + 65536 : $2; k = substr($1, 2)
                if (!(k in at) || hex(at[k]) != v || seg[k] != dg) {
                    print k, "is at", v, "not at", seg[k] ":" at[k]; bad = 1 }
                n++ }
            /^\+/ { k = substr($1, 2)
                if (!(k in bp) || bp[k] - bp["K"] != $2) {
                    print k, "is", $2, "from K, not", bp[k] - bp["K"]; bad = 1 }
                n++ }
            END { if (n < 10) { print n, "addresses only"; bad = 1 } exit bad }' A - ||
            { bad "$n" "wrong addresses of variables"; continue; }
    fi
    pass=$((pass + 1))
done
echo "debugging information: $pass passed"
exit $fail
