#!/bin/sh
# Sessions of the debugger: each NAME.BAS is compiled (BC16 /ZI), linked
# (LINK16 /CO) and run under DBG16.EXE in DOSBox with the commands of
# NAME.cmd; what the debugger and the program write must equal NAME.ses.
#
#   tests/dbg16/ses.sh [-r] [HOSTDIR [RTLIB [DOSDIR]]]
#
# NAME.opt: switches of BC16; NAME.ASM: a module in assembly; NAME2.BAS:
# another program; NAME.qbx: linked with QBX's runtime; NAME.nozi: without
# debugging information; NAME.swp: switches of DBG16, and the program runs on
# the console, not in the file. -r writes the NAME.ses files (to be checked by
# hand). B16_ONLY="NAME ..." runs only these.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
record=0
[ "${1:-}" = -r ] && { record=1; shift; }
host=$(cd "${1:-$root/build/host}" && pwd)
rtlib=${2:-$root/build/rt/B16RT.LIB}
rtlib=$(cd "$(dirname "$rtlib")" && pwd)/$(basename "$rtlib")
dos=$(cd "${3:-$root/build/dos}" && pwd)
WATCOM=${WATCOM:-/opt/owatcom}
PATH=$WATCOM/binl64:$PATH
export WATCOM PATH
work=$(mktemp -d "${TMPDIR:-/tmp}/b16ses.XXXXXX")
[ "${B16_KEEP:-0}" = 1 ] && echo "work directory: $work" || \
    trap 'rm -rf "$work"' EXIT

build() { # build NAME: in its own directory
    cp "$here/$1".B* "$rtlib" .
    [ ! -f "$here/$1.ASM" ] || cp "$here/$1.ASM" .
    zi=-ZI
    [ ! -f "$here/$1.nozi" ] || zi=
    opt=
    [ ! -f "$here/$1.opt" ] || opt=$(cat "$here/$1.opt")
    lib=B16RT nod=-NOD
    if [ -f "$here/$1.qbx" ]; then
        lib='' nod=
        LIB=$root/ref/QBX/LIB
        export LIB
    fi
    objs=$1
    if [ -f "$1.ASM" ]; then
        wasm -q -0 -fo="$1A.OBJ" "$1.ASM"
        objs=$1+$1A
    fi
    "$host/bc16" $opt $zi "$1.BAS;" &&
        "$host/link16" -NOLOGO -BATCH $nod -CO "$objs,,NUL,$lib;" || return 1
    if [ -f "$here/${1}2.BAS" ]; then
        cp "$here/${1}2.BAS" .
        "$host/bc16" "${1}2.BAS;" &&
            "$host/link16" -NOLOGO -BATCH -NOD "${1}2,,NUL,B16RT;" || return 1
    fi
}

session() { # session NAME: one DOSBox
    sed 's/$/\r/' "$here/$1.cmd" > "$1.CMD"
    if [ -f "$here/$1.swp" ]; then
        printf '@ECHO OFF\r\nE:\\DBG16 /NOLOGO /BATCH %s /OUT:%s.OUT /X:%s.CMD %s one\r\nEXIT\r\n' \
            "$(cat "$here/$1.swp")" "$1" "$1" "$1" > RUN.BAT
    else
        printf '@ECHO OFF\r\nE:\\DBG16 /NOLOGO /BATCH /X:%s.CMD %s one > %s.OUT\r\nEXIT\r\n' \
            "$1" "$1" "$1" > RUN.BAT
    fi
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 40 \
        dosbox -conf "$root/tests/dos/dosbox.conf" -c "mount c \"$PWD\"" \
        -c "mount e \"$dos\"" -c "c:" -c "RUN.BAT" > dosbox.log 2>&1 ||
        echo "(DOSBox stopped)" >> "$1.OUT"
}

names=
for src in "$here"/*.cmd; do
    n=$(basename "$src" .cmd)
    if [ -n "${B16_ONLY:-}" ]; then
        case " $B16_ONLY " in *" $n "*) ;; *) continue ;; esac
    fi
    names="$names $n"
done

# three at a time
i=0
for n in $names; do
    mkdir "$work/$n"
    (
        cd "$work/$n"
        build "$n" > BUILD 2>&1 && session "$n"
    ) &
    i=$((i + 1))
    [ $((i % 3)) != 0 ] || wait
done
wait

pass=0 fail=0
for n in $names; do
    d=$work/$n
    if [ ! -f "$d/$n.OUT" ]; then
        echo "FAIL $n: not built or not run"
        cat "$d/BUILD"
        fail=1
        continue
    fi
    # (addresses depend on the sizes of the runtime and of the debugger)
    tr -d '\r' < "$d/$n.OUT" |
        sed 's/[0-9A-F]\{4\}:[0-9A-F]\{4\}/XXXX:XXXX/' > "$d/$n.SES"
    [ $record = 0 ] || cp "$d/$n.SES" "$here/$n.ses"
    if diff "$here/$n.ses" "$d/$n.SES"; then
        pass=$((pass + 1))
    else
        echo "FAIL $n: another session"
        fail=1
    fi
done
echo "debugger sessions: $pass passed"
exit $fail
