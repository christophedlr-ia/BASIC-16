#!/bin/sh
# Runtime check: each program named in tests/rt/LIST (tests/cg/NAME.BAS)
# is compiled with BC16 (host build), linked with the QBX LINK and the
# BASIC-16 runtime (build/rt/B16RT.LIB, /NOD: not QBX's runtime) and run
# in DOSBox; its output must equal tests/cg/NAME.out, recorded from the
# real BC 7.1 and its runtime. NAME.in, NAME.opt, NAME.QBM and NAME.QBP are
# used as by tests/cg/cgcheck.sh (a BC module is compiled by the real BC
# and linked with the BASIC-16 runtime too). NAME.B16: a second module,
# compiled by BC16 with the same switches.
#
# With B16_LINK16=1 the programs are linked by LINK16.EXE (DOSDIR) instead
# of the QBX LINK, and the host LINK16 must write identical executables.
#
#   tests/rt/rtcheck.sh [HOSTDIR [RTLIB [DOSDIR]]]
set -eu
. "$(dirname "$0")/../shards.sh"

root=$(cd "$(dirname "$0")/../.." && pwd)
host=$(cd "${1:-$root/build/host}" && pwd)
rtlib=${2:-$root/build/rt/B16RT.LIB}
dos=$(cd "${3:-$root/build/dos}" && pwd)
qbx=$root/ref/QBX
[ -d "$qbx/BINB" ] || { echo "QBX not found in $qbx" >&2; exit 2; }
[ -f "$rtlib" ] || { echo "runtime not found: $rtlib" >&2; exit 2; }

work=$(mktemp -d "${TMPDIR:-/tmp}/b16rtc.XXXXXX")
[ "${B16_KEEP:-0}" = 1 ] && echo "work directory: $work" || \
    trap 'rm -rf "$work"' EXIT
cp "$rtlib" "$work/B16RT.LIB"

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
for name in $(sed 's/#.*//' "$root/tests/rt/LIST"); do
    shard_skip "$name" && continue
    src=$root/tests/cg/$name.BAS
    [ -f "$src" ] || { echo "FAIL $name: no $src"; fail=1; continue; }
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
    elif [ -f "${src%.*}.B16" ]; then
        cp "${src%.*}.B16" "$work/$name.B16"
        nb16=$((${nb16:-0} + 1))            # linked later: its own object
        if ! (cd "$work" && "$host/bc16" $opts "$name.B16,B16MOD$nb16.OBJ;" > "$name.BC" 2>&1); then
            echo "FAIL $name: BC16 errors in $name.B16"
            tr -d '\r' < "$work/$name.BC"
            fail=1
            continue
        fi
        objs="$name+B16MOD$nb16"
    fi
    eval "objs_$name=\$objs"
    if ! (cd "$work" && "$host/bc16" $opts "$name.BAS" > "$name.BC" 2>&1); then
        echo "FAIL $name: BC16 errors"
        tr -d '\r' < "$work/$name.BC"
        fail=1
        continue
    fi
    {
        [ -n "$qbc" ] && printf '%s\r\n' "$qbc"
        printf '%s /NOLOGO /NOD %s,%s,NUL,B16RT; > %s.LNK\r\n' "$linker" "$objs" "$name" "$name"
        printf 'IF ERRORLEVEL 1 GOTO N%s\r\n' "$name"
        if [ -f "${src%.*}.con" ]; then
            # on the console: the program writes the file RES
            printf '%s%s\r\nREN RES %s.OUT\r\n' "$name" "$redir" "$name"
        else
            printf '%s%s > %s.OUT\r\n' "$name" "$redir" "$name"
        fi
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
    [ -f "$work/$name.OBJ" ] || continue
    if [ ! -f "$work/$name.OUT" ]; then
        echo "FAIL $name: not linked or not run"
        [ -f "$work/$name.BCQ" ] && tr -d '\r' < "$work/$name.BCQ"
        [ -f "$work/$name.LNK" ] && tr -d '\r' < "$work/$name.LNK"
        fail=1
    elif ! tr -d '\r' < "$work/$name.OUT" | cmp -s - "$root/tests/cg/$name.out"; then
        echo "FAIL $name: output differs from BC 7.1"
        tr -d '\r' < "$work/$name.OUT" | diff "$root/tests/cg/$name.out" - || true
        fail=1
    elif [ "$link16" = 1 ] &&
         ! (cd "$work" && "$host/link16" -NOLOGO -NOD "$(objsof $name),HOST/$name.EXE,NUL,B16RT;" > HOST/$name.LNK 2>&1 &&
            cmp -s "$name.EXE" "HOST/$name.EXE"); then
        echo "FAIL $name: the host LINK16 wrote a different executable"
        cat "$work/HOST/$name.LNK"
        fail=1
    else
        pass=$((pass + 1))
    fi
done
echo "runtime: $pass passed"
exit $fail
