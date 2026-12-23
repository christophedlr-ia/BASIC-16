#!/bin/sh
# Checks the OMF writer and reader against real tools:
#   1. omftool gen writes a two-module DOS program (HELLO.OBJ, B16PUT.OBJ);
#   2. Open Watcom dmpobj must read them without complaint;
#   3. they are linked with wlink and, if ref/QBX is there, with the QBX
#      LINK.EXE (in DOSBox); both programs must print the expected text;
#   4. omftool dump (OmfReader) must read the objects made by wlink's
#      friends: the Open Watcom compiler output, and a BC 7.1 object when
#      ref/QBX is available.
#
#   tests/omf/omfcheck.sh [build/host]
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
host=$(cd "${1:-$root/build/host}" && pwd)
WATCOM=${WATCOM:-/opt/owatcom}
export WATCOM
PATH=$WATCOM/binl64:$PATH
qbx=$root/ref/QBX
expected='Hello from BASIC-16 OMF!'

work=$(mktemp -d "${TMPDIR:-/tmp}/b16omf.XXXXXX")
trap 'rm -rf "$work"' EXIT
fails=0
pass() { echo "ok   $1"; }
fail() { echo "FAIL $1"; fails=$((fails + 1)); }

"$host/omftool" gen "$work"
for f in HELLO B16PUT; do
    if dmpobj "$work/$f.OBJ" > "$work/$f.dmp" 2>&1 &&
       ! grep -qi 'error\|invalid\|bad' "$work/$f.dmp"; then
        pass "dmpobj $f.OBJ"
    else
        fail "dmpobj $f.OBJ"; cat "$work/$f.dmp"
    fi
    if "$host/omftool" dump "$work/$f.OBJ" > "$work/$f.rd"; then
        pass "OmfReader $f.OBJ"
    else
        fail "OmfReader $f.OBJ"; cat "$work/$f.rd"
    fi
done

if wlink option quiet system dos name "$work/HELLOW.EXE" \
        file "$work/HELLO.OBJ","$work/B16PUT.OBJ" > "$work/wlink.log" 2>&1; then
    pass "wlink"
else
    fail "wlink"; cat "$work/wlink.log"
fi

# LINK16 (host build) on the same objects.
if [ -x "$host/link16" ] &&
   (cd "$work" && "$host/link16" -NOLOGO "HELLO+B16PUT,HELLOL.EXE,NUL,;" > link16.log 2>&1); then
    pass "link16"
else
    fail "link16"; cat "$work/link16.log" 2>/dev/null || true
fi

# OmfReader on Open Watcom output (a real compiler's object).
printf 'int f(int x) { return x * 2; }\nint g;\n' > "$work/wc.c"
if (cd "$work" && wcc -zq -ml -fo=WC.OBJ wc.c) &&
   "$host/omftool" dump "$work/WC.OBJ" > "$work/wc.rd"; then
    pass "OmfReader on Open Watcom object"
else
    fail "OmfReader on Open Watcom object"
fi

{
    printf '@ECHO OFF\r\n'
    printf 'HELLOW > OUTW.TXT\r\n'
    printf 'HELLOL > OUTL.TXT\r\n'
    if [ -d "$qbx/BINB" ]; then
        printf 'SET PATH=D:\\BINB\r\n'
        printf 'LINK /NOLOGO HELLO+B16PUT,HELLOQ.EXE,NUL,; > LINK.LOG\r\n'
        printf 'HELLOQ > OUTQ.TXT\r\n'
        printf 'ECHO X%%=1 > BCT.BAS\r\n'
        printf 'BC /O BCT.BAS; > BC.LOG\r\n'
    fi
    printf 'EXIT\r\n'
} > "$work/RUN.BAT"
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 120 \
    dosbox -conf "$root/tests/dos/dosbox.conf" \
    -c "mount c \"$work\"" ${qbx:+-c "mount d \"$qbx\""} -c "c:" -c "RUN.BAT" \
    > "$work/dosbox.log" 2>&1 || true

check_out() {
    if [ -f "$work/$2" ] && [ "$(tr -d '\r' < "$work/$2")" = "$expected" ]; then
        pass "$1"
    else
        fail "$1"
        [ -f "$work/$2" ] && tr -d '\r' < "$work/$2"
        [ -f "$work/LINK.LOG" ] && tr -d '\r' < "$work/LINK.LOG"
    fi
}
check_out "run (wlink)" OUTW.TXT
check_out "run (LINK16)" OUTL.TXT
if [ -d "$qbx/BINB" ]; then
    check_out "run (QBX LINK)" OUTQ.TXT
    if [ -f "$work/BCT.OBJ" ] && "$host/omftool" dump "$work/BCT.OBJ" > "$work/bct.rd"; then
        pass "OmfReader on BC 7.1 object"
    else
        fail "OmfReader on BC 7.1 object"
    fi
else
    echo "skip QBX LINK and BC objects (ref/QBX not found)"
fi

[ $fails = 0 ] && echo "OMF checks: all passed" || echo "OMF checks: $fails failed"
[ $fails = 0 ]
