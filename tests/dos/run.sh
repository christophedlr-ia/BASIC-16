#!/bin/sh
# Runs the DOS builds inside DOSBox (headless) and checks their results.
#
#   tests/dos/run.sh BUILD_DIR [CASE...]
#
# 1. UNITTEST.EXE (and UNITTES2.EXE, 16-bit build): must print "... 0 failed" and exit with 0.
# 2. Each tests/dos/cases/NAME.cmd (NAME: 8.3 compatible) holds one DOS
#    command line; *.bas, *.bi
#    and *.lnk files there are copied as input files. Its stdout must match NAME.out, and NAME.rc (if present)
#    holds the expected exit code (0-9; 9 means "9 or more").
#
# DOSBox does not return the program's exit code, so a generated batch file
# writes each code to a file with IF ERRORLEVEL.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
build=$(cd "$1" && pwd)
shift

work=$(mktemp -d "${TMPDIR:-/tmp}/b16dos.XXXXXX")
[ -n "${B16_KEEP:-}" ] || trap 'rm -rf "$work"' EXIT
cp "$build"/*.EXE "$work"/
# Input files used by the cases (8.3 names, copied upper-case).
for f in "$here"/cases/*.bas "$here"/cases/*.bi "$here"/cases/*.lnk; do
    [ -f "$f" ] || continue
    cp "$f" "$work/$(basename "$f" | tr a-z A-Z)"
done

units=$(cd "$build" && ls UNITTES?.EXE | sed 's/\.EXE$//')
if [ $# -gt 0 ]; then
    cases=$*
else
    cases=$(cd "$here/cases" && ls *.cmd 2>/dev/null | sed 's/\.cmd$//')
    # (not those of a tool that this build does not have: DBG16, IDE16)
    [ -f "$build/DBG16.EXE" ] || cases=$(echo "$cases" | grep -v '^dbg')
    [ -f "$build/IDE16.EXE" ] || cases=$(echo "$cases" | grep -v '^ide')
    [ -f "$build/MAKE16.EXE" ] || cases=$(echo "$cases" | grep -v '^mk')
fi

n=0
emit_rc() { # emit_rc NAME: batch lines saving ERRORLEVEL to NAME.RC
    # A redirection on an IF line truncates the file even when the
    # condition is false, so each code gets its own label. Labels are
    # significant up to 8 characters only: use the case number.
    n=$((n + 1))
    for k in 9 8 7 6 5 4 3 2 1; do
        printf 'IF ERRORLEVEL %s GOTO R%s_%s\r\n' "$k" "$n" "$k"
    done
    printf 'GOTO R%s_0\r\n' "$n"
    for k in 0 1 2 3 4 5 6 7 8 9; do
        printf ':R%s_%s\r\n' "$n" "$k"
        printf 'ECHO %s >%s.RC\r\n' "$k" "$1"
        printf 'GOTO E%s\r\n' "$n"
    done
    printf ':E%s\r\n' "$n"
}

{
    printf '@ECHO OFF\r\n'
    for u in $units; do
        printf '%s.EXE > %s.OUT\r\n' "$u" "$u"
        emit_rc "$u"
    done
    for c in $cases; do
        printf '%s > %s.OUT\r\n' "$(tr -d '\r\n' < "$here/cases/$c.cmd")" "$c"
        emit_rc "$c"
    done
    printf 'EXIT\r\n'
} > "$work/RUN.BAT"

SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 120 \
    dosbox -conf "$here/dosbox.conf" -c "mount c \"$work\"" -c "c:" -c "RUN.BAT" \
    > "$work/dosbox.log" 2>&1 || {
    echo "DOSBox failed or timed out; log:" >&2
    cat "$work/dosbox.log" >&2
    exit 1
}

# DOS file names are upper case.
up() { echo "$1" | tr a-z A-Z; }

pass=0
fail=0

check_rc() { # check_rc NAME EXPECTED
    got=$(tr -d '\r\n ' < "$work/$(up "$1").RC" 2>/dev/null || echo missing)
    if [ "$got" != "$2" ]; then
        echo "FAIL $1: exit code $got, expected $2"
        return 1
    fi
}

for u in $units; do
    if check_rc $u 0 && tail -n 1 "$work/$u.OUT" | grep -q ' 0 failed'; then
        pass=$((pass + 1))
    else
        echo "FAIL $u:"
        tr -d '\r' < "$work/$u.OUT" 2>/dev/null || true
        fail=$((fail + 1))
    fi
done

for c in $cases; do
    ok=1
    if [ -f "$here/cases/$c.rc" ]; then
        check_rc "$c" "$(tr -d '\r\n ' < "$here/cases/$c.rc")" || ok=0
    fi
    if ! tr -d '\r' < "$work/$(up "$c").OUT" | diff -u "$here/cases/$c.out" - > "$work/diff"; then
        echo "FAIL $c: output differs"
        cat "$work/diff"
        ok=0
    fi
    if [ $ok = 1 ]; then pass=$((pass + 1)); else fail=$((fail + 1)); fi
done

echo "DOS tests: $pass passed, $fail failed"
[ $fail = 0 ]
