#!/bin/sh
# Code generation check: every tests/cg/NAME.BAS is compiled with BC16,
# linked with the QBX LINK and runtime library and run in DOSBox; its
# output must be NAME.out (recorded from the real BC 7.1 with
# tests/qbx/qbxrun.sh). The objects written by the DOS build (BC16.EXE,
# run in DOSBox) must be identical to those of the host build, and
# dmpobj must read them.
#
# Optional companions of NAME.BAS: NAME.in (standard input of the
# program), NAME.opt (BC16 switches written with "-", e.g. -X; give the
# same ones, with "/", to
# tests/qbx/qbxrun.sh when recording NAME.out), NAME.QBM (a module compiled by the real BC and linked after
# NAME), NAME.QBP (a main module compiled by the real BC and linked before
# NAME). The last two check that BC16 and BC objects work together (calls,
# COMMON, arrays); their NAME.out comes from the same program built with
# BC alone. A program that opens a file FOR ISAM runs with the PROISAMD
# TSR loaded, removed after it.
#
# NAME.rt: the program needs our runtime (classes): it is not linked here,
# only its objects are compared; tests/rt/rtcheck.sh runs it.
#
# With B16_LINK16=1 the programs are linked by LINK16.EXE (DOSDIR, with
# the QBX runtime) instead of the QBX LINK, and the host LINK16 must write
# identical executables.
#
#   tests/cg/cgcheck.sh [HOSTDIR [DOSDIR]]
set -eu
. "$(dirname "$0")/../shards.sh"

root=$(cd "$(dirname "$0")/../.." && pwd)
host=$(cd "${1:-$root/build/host}" && pwd)
dos=$(cd "${2:-$root/build/dos}" && pwd)
qbx=$root/ref/QBX
dmpobj=${WATCOM:-/opt/owatcom}/binl64/dmpobj
[ -d "$qbx/BINB" ] || { echo "QBX not found in $qbx" >&2; exit 2; }

work=$(mktemp -d "${TMPDIR:-/tmp}/b16cgc.XXXXXX")
[ "${B16_KEEP:-0}" = 1 ] && echo "work directory: $work" || \
    trap 'rm -rf "$work"' EXIT
mkdir "$work/DOS"

# B16_LINK16=1: link with LINK16.EXE (DOS build) instead of the QBX LINK;
# the host build of LINK16 must then write the same executables.
linker=LINK
link16=${B16_LINK16:-0}
if [ "$link16" = 1 ]; then
    linker='E:\LINK16 /BATCH'
    mkdir -p "$work/HOST"
fi
objsof() { eval "echo \$objs_$1"; }

fail=0
names=
{
    printf '@ECHO OFF\r\n'
    printf 'SET PATH=D:\\BINB;D:\\BIN\r\n'
    printf 'SET LIB=D:\\LIB\r\n'
} > "$work/RUN.BAT"
for src in "$root"/tests/cg/*.BAS; do
    name=$(basename "$src" .BAS)
    shard_skip "$name" && continue
    names="$names $name"
    cp "$src" "$work/$name.BAS"
    redir=
    if [ -f "${src%.*}.in" ]; then
        sed 's/\r*$/\r/' "${src%.*}.in" > "$work/$name.IN"
        redir=" < $name.IN"
    fi
    opts=
    [ -f "${src%.*}.opt" ] && opts=$(tr -d '\r\n' < "${src%.*}.opt")
    objs=$name
    qbc=
    if [ -f "${src%.*}.QBM" ]; then
        sed 's/\r*$/\r/' "${src%.*}.QBM" > "$work/$name.QBM"
        qbc="BC /O $name.QBM,QBMOD.OBJ; > $name.BCQ"
        objs="$name+QBMOD"
    elif [ -f "${src%.*}.QBP" ]; then
        sed 's/\r*$/\r/' "${src%.*}.QBP" > "$work/$name.QBP"
        qbc="BC /O $name.QBP,QBMAIN.OBJ; > $name.BCQ"
        objs="QBMAIN+$name"
    fi
    eval "objs_$name=\$objs"
    if ! (cd "$work" && "$host/bc16" $opts "$name.BAS" > "$name.BC" 2>&1); then
        echo "FAIL $name: BC16 errors"
        tr -d '\r' < "$work/$name.BC"
        fail=1
        continue
    fi
    # (hex dump lines of the data, which may hold such words, are skipped)
    if ! "$dmpobj" "$work/$name.OBJ" > "$work/$name.DMP" 2>&1 ||
       grep -v '^ *[0-9a-f]\{8\} ' "$work/$name.DMP" |
           grep -qi "error\|invalid\|bad "; then
        echo "FAIL $name: dmpobj"
        fail=1
    fi
    {
        printf 'E:\\BC16 %s %s.BAS,DOS\\%s.OBJ; > %s.BCD\r\n' "$opts" "$name" "$name" "$name"
        [ -f "${src%.*}.rt" ] && continue
        [ -n "$qbc" ] && printf '%s\r\n' "$qbc"
        printf '%s /NOLOGO %s,%s,NUL,; > %s.LNK\r\n' "$linker" "$objs" "$name" "$name"
        printf 'IF ERRORLEVEL 1 GOTO N%s\r\n' "$name"
        isam=0
        grep -qi 'FOR *ISAM' "$src" && isam=1
        [ $isam = 1 ] && printf 'PROISAMD > NUL\r\n'
        if [ -f "${src%.*}.con" ]; then
            # on the console: the program writes the file RES
            printf '%s%s\r\nREN RES %s.OUT\r\n' "$name" "$redir" "$name"
        else
            printf '%s%s > %s.OUT\r\n' "$name" "$redir" "$name"
        fi
        [ $isam = 1 ] && printf 'PROISAMD /D > NUL\r\n'
        printf ':N%s\r\n' "$name"
    } >> "$work/RUN.BAT"
done
printf 'EXIT\r\n' >> "$work/RUN.BAT"

SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 600 \
    dosbox -conf "$root/tests/dos/dosbox.conf" \
    -c "mount c \"$work\"" -c "mount d \"$qbx\"" -c "mount e \"$dos\"" \
    -c "c:" -c "RUN.BAT" > "$work/dosbox.log" 2>&1 || true

pass=0
for name in $names; do
    [ -f "$work/$name.OBJ" ] || { echo "FAIL $name: no object"; fail=1; continue; }
    ok=1
    run=1
    [ -f "$root/tests/cg/$name.rt" ] && run=0
    if [ $run = 0 ]; then
        :
    elif [ ! -f "$work/$name.OUT" ]; then
        echo "FAIL $name: not linked or not run"
        [ -f "$work/$name.BCQ" ] && tr -d '\r' < "$work/$name.BCQ"
        [ -f "$work/$name.LNK" ] && tr -d '\r' < "$work/$name.LNK"
        ok=0
    elif ! tr -d '\r' < "$work/$name.OUT" | cmp -s - "$root/tests/cg/$name.out"; then
        echo "FAIL $name: output differs from BC 7.1"
        tr -d '\r' < "$work/$name.OUT" | diff "$root/tests/cg/$name.out" - || true
        ok=0
    fi
    if ! cmp -s "$work/$name.OBJ" "$work/DOS/$name.OBJ"; then
        echo "FAIL $name: BC16.EXE (DOS) wrote a different object"
        [ -f "$work/$name.BCD" ] && tr -d '\r' < "$work/$name.BCD"
        ok=0
    fi
    if [ $ok = 1 ] && [ $run = 1 ] && [ "$link16" = 1 ] &&
       ! (cd "$work" && LIB="$qbx/LIB" "$host/link16" -NOLOGO "$(objsof $name),HOST/$name.EXE,NUL,;" > HOST/$name.LNK 2>&1 &&
          cmp -s "$name.EXE" "HOST/$name.EXE"); then
        echo "FAIL $name: the host LINK16 wrote a different executable"
        cat "$work/HOST/$name.LNK"
        ok=0
    fi
    if [ $ok = 1 ]; then pass=$((pass + 1)); else fail=1; fi
done
echo "code generation: $pass passed"
exit $fail
