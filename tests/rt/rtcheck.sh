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
# With B16_DBG16=1 as well, the programs have debugging information and run
# twice under DBG16.EXE: freely, then stopped at each statement ("step");
# both outputs must be the same as without it (but for the segment in the
# message of an error). HUGEARR needs more memory than the debugger leaves:
# it is skipped (tests/dbg16/BIGS.BAS has an array over 64 KB).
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
debug=${B16_DBG16:-0}
info=
co=
if [ "$debug" = 1 ]; then
    info=-ZI
    co=-CO
    linker="$linker /CO"
    mkdir "$work/STEP"          # another DOSBox, with its own C:
    printf '@ECHO OFF\r\n' > "$work/STEP/RUN.BAT"
    printf 'run\r\ncontinue\r\nquit\r\n' > "$work/RUN.DBG"
    # looking at the variables on the way changes nothing
    look='backtrace\r\ninfo locals\r\nup\r\ninfo variables\r\n'
    printf "start\r\n${look}step 9\r\n${look}step 40\r\n${look}step 200\r\n$look" \
        > "$work/STEP/STEP.DBG"
    printf 'step 2000000000\r\ncontinue\r\nquit\r\n' >> "$work/STEP/STEP.DBG"
fi
# run NAME SCRIPT OUT REDIRECTION [con]: the batch lines
runit() {
    cmd=$1
    [ "$debug" = 0 ] ||
        cmd="E:\\DBG16 /NOLOGO /BATCH /X:C:\\$2.DBG /OUT:$1.L${2%??} $1"
    if [ -n "$5" ]; then
        # on the console: the program writes the file RES
        printf '%s%s\r\nREN RES %s\r\n' "$cmd" "$4" "$3"
    else
        printf '%s%s > %s\r\n' "$cmd" "$4" "$3"
    fi
}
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
    if [ "$debug" = 1 ] && [ "$name" = HUGEARR ]; then
        echo "SKIP $name: its arrays need 435 KB, DBG16 leaves about 400"
        continue
    fi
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
    opts="$opts $info"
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
        con=
        [ ! -f "${src%.*}.con" ] || con=1
        [ "$debug" = 0 ] ||
            runit "$name" STEP "$name.OUT" "$redir" "$con" >> "$work/STEP/RUN.BAT"
        runit "$name" RUN "$name.OUT" "$redir" "$con"
        printf ':N%s\r\n' "$name"
    } >> "$work/RUN.BAT"
done
printf 'EXIT\r\n' >> "$work/RUN.BAT"

box() { # box DIRECTORY
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout "${B16_TIME:-600}" \
        dosbox -conf "$root/tests/dos/dosbox.conf" \
        -c "mount c \"$1\"" -c "mount d \"$qbx\"" -c "mount e \"$dos\"" \
        -c "c:" -c "RUN.BAT" > "$1/dosbox.log" 2>&1 || true
}
box "$work"
if [ "$debug" = 1 ]; then
    printf 'EXIT\r\n' >> "$work/STEP/RUN.BAT"
    for name in $names; do
        for f in "$name.EXE" "$name.IN"; do
            [ ! -f "$work/$f" ] || cp "$work/$f" "$work/STEP/"
        done
    done
    box "$work/STEP"
    for f in "$work"/*.OUT "$work"/STEP/*.OUT; do
        sed -i 's/ at address [0-9A-F]*:/ at address 01A4:/' "$f"
    done
fi

pass=0
for name in $names; do
    [ -f "$work/$name.OBJ" ] || { echo "FAIL $name: no object"; fail=1; continue; }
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
         ! (cd "$work" && "$host/link16" -NOLOGO -NOD $co "$(objsof $name),HOST/$name.EXE,NUL,B16RT;" > HOST/$name.LNK 2>&1 &&
            cmp -s "$name.EXE" "HOST/$name.EXE"); then
        echo "FAIL $name: the host LINK16 wrote a different executable"
        cat "$work/HOST/$name.LNK"
        fail=1
    elif [ "$debug" = 1 ] && ! cmp -s "$work/$name.OUT" "$work/STEP/$name.OUT"; then
        echo "FAIL $name: another output when it is stepped through"
        diff -a "$work/$name.OUT" "$work/STEP/$name.OUT" || true
        fail=1
    elif [ "$debug" = 1 ] && ! { grep -q '^\[Program ended with' "$work/$name.LR" &&
                                 grep -q '^\[Program ended with' "$work/STEP/$name.LST"; }; then
        echo "FAIL $name: the debugger did not see its end"
        fail=1
    else
        pass=$((pass + 1))
    fi
done
[ "$debug" = 1 ] && echo "under DBG16: $pass passed" || echo "runtime: $pass passed"
exit $fail
