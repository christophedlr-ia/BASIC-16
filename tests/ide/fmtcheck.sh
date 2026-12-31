#!/bin/sh
# The editor changes no meaning: every program of tests/cg (and QBX's
# samples, if they are here) goes through its formatter line by line, as it
# is and after its capitals and blanks were taken away; BC16 must write the
# same object each time. No line of these programs, which are right, may be
# shown as an error.
#
#   tests/ide/fmtcheck.sh [HOSTDIR]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
host=$(cd "${1:-$root/build/host}" && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/b16fmt.XXXXXX")
[ "${B16_KEEP:-0}" = 1 ] && echo "work directory: $work" || \
    trap 'rm -rf "$work"' EXIT
mkdir "$work/0" "$work/1" "$work/2" "$work/3"
pass=0 fail=0 changed=0

one() { # one FILE [SWITCHES]: False: it cannot be compared
    f=$1 n=$(basename "$1") o=${1##*/}
    shift
    o=${o%.*}.OBJ
    "$host/fmttool" check "$f" > "$work/errors" ||
        { echo "FAIL $n: errors shown"; head -5 "$work/errors"; return 1; }
    cp "$f" "$work/0/$n"
    "$host/fmttool" format "$f" "$work/1/$n" &&
        "$host/fmttool" squeeze "$f" "$work/2/$n" &&
        "$host/fmttool" format "$work/2/$n" "$work/3/$n" ||
        { echo "FAIL $n: not formatted"; return 1; }
    cmp -s "$work/2/$n" "$work/3/$n" || changed=$((changed + 1))
    for d in 0 1 2 3; do
        (cd "$work/$d" && rm -f ./*.OBJ &&
            INCLUDE="$dir" "$host/bc16" "$@" "$n,$o;" > "$n.txt" 2>&1) || :
        if [ ! -f "$work/$d/$o" ]; then
            [ $d = 0 ] && return 0      # (not a program alone)
            echo "FAIL $n: refused ($d)"; head -5 "$work/$d/$n.txt"; return 1
        fi
        cmp -s "$work/0/$o" "$work/$d/$o" ||
            { echo "FAIL $n: another object ($d)"; return 1; }
    done
    compared=$((compared + 1))
}

compared=0
for f in "$root"/tests/cg/*.BAS "$root"/tests/cg/*.B16; do
    [ -f "$f" ] || continue
    opt=
    [ ! -f "${f%.*}.opt" ] || opt=$(sed "s/-ZI//" "${f%.*}.opt")   # (the columns move)
    dir=$root/tests/cg
    cp "$dir"/*.BI "$dir"/*.INC "$work/0" 2> /dev/null || :
    if one "$f" $opt; then pass=$((pass + 1)); else fail=1; fi
done
for f in "$root"/ref/QBX/SRC/*.BAS "$root"/ref/QBX/SRC/*.BI; do
    [ -f "$f" ] || continue
    dir=$root/ref/QBX/SRC
    if one "$f" -X -V; then pass=$((pass + 1)); else fail=1; fi
done
echo "editor's lines: $pass passed ($compared objects, $changed files put in order)"
exit $fail
