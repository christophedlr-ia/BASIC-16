#!/bin/sh
# Quick Library check: libraries written by LINK16 /QU, loaded by the real
# QBX.EXE, which runs a program that calls them.
#
#   tests/qlb/qlbcheck.sh [-r] [HOSTDIR [DOSDIR]]
#
# tests/qlb/NAME.BAS is run with QBX /L NAME.QLB /RUN and writes its
# results to the file RES, which must equal NAME.out. The library is made
# of NAME.QBL (BASIC, compiled by BC16 with far strings, as QBX needs),
# NAME.C (wcc, medium model) and the QBX libraries named in NAME.objs, all
# their modules. The host LINK16 must write the same .QLB as LINK16.EXE.
# -r records NAME.out with the real BC and LINK. B16_ONLY="NAME ..."
# restricts the programs; B16_KEEP=1 keeps the files.
set -eu

record=0
[ "${1:-}" = -r ] && { record=1; shift; }
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
host=$(cd "${1:-$root/build/host}" && pwd)
dos=$(cd "${2:-$root/build/dos}" && pwd)
qbx=$root/ref/QBX
WATCOM=${WATCOM:-/opt/owatcom}
export WATCOM
PATH=$WATCOM/binl64:$PATH
[ -f "$qbx/BIN/QBX.EXE" ] || { echo "QBX not found in $qbx" >&2; exit 2; }

work=$(mktemp -d "${TMPDIR:-/tmp}/b16qlb.XXXXXX")
[ "${B16_KEEP:-0}" = 1 ] && echo "work directory: $work" || \
    trap 'rm -rf "$work"' EXIT

names=
for src in "$here"/*.BAS; do
    n=$(basename "$src" .BAS)
    if [ -n "${B16_ONLY:-}" ]; then
        case " $B16_ONLY " in *" $n "*) ;; *) continue ;; esac
    fi
    names="$names $n"
done

# one program, in its own directory and DOSBox: QBX waits for a key when
# something fails
build() {
    n=$1
    dir=$work/$n
    mkdir "$dir" "$dir/HOST"
    sed 's/\r*$/\r/' "$here/$n.BAS" > "$dir/$n.BAS"
    objs=
    bc=
    if [ -f "$here/$n.QBL" ]; then
        sed 's/\r*$/\r/' "$here/$n.QBL" > "$dir/L$n.BAS"
        objs=L$n
        if [ $record = 1 ]; then
            bc="BC /O /FS L$n; > BC.LOG"
        else
            (cd "$dir" && "$host/bc16" -O -FS "L$n.BAS" > BC.LOG 2>&1) || return 0
        fi
    fi
    if [ -f "$here/$n.C" ]; then
        wcc -zq -w4 -we -bt=dos -mm -0 -os -s -zl -fo="$dir/X$n.OBJ" \
            "$here/$n.C" > "$dir/BC.LOG" || return 0
        objs="$objs${objs:++}X$n"
    fi
    if [ -f "$here/$n.objs" ]; then
        for l in $(cat "$here/$n.objs"); do
            cp "$qbx/LIB/$l" "$dir/"
            objs="$objs${objs:++}$l"
        done
    fi
    echo "$objs" > "$dir/objs"
    link='E:\LINK16 /BATCH'
    [ $record = 1 ] && link='LINK /BATCH'
    {
        printf '@ECHO OFF\r\nSET PATH=D:\\BIN;D:\\BINB\r\nSET LIB=D:\\LIB\r\n'
        printf '%s\r\n' "$bc"
        printf '%s /NOLOGO /QU %s,%s.QLB,NUL,QBXQLB; > LINK.LOG\r\n' \
            "$link" "$objs" "$n"
        printf 'IF ERRORLEVEL 1 GOTO END\r\n'
        printf 'QBX /L %s.QLB /RUN %s.BAS\r\n:END\r\nEXIT\r\n' "$n" "$n"
    } > "$dir/RUN.BAT"
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 25 \
        dosbox -conf "$root/tests/dos/dosbox.conf" \
        -c "mount c \"$dir\"" -c "mount d \"$qbx\"" -c "mount e \"$dos\"" \
        -c "c:" -c "RUN.BAT" > "$dir/dosbox.log" 2>&1 || true
}

for n in $names; do build "$n" & done
wait

pass=0
fail=0
for n in $names; do
    dir=$work/$n
    if [ ! -f "$dir/RES" ]; then
        echo "FAIL $n: not compiled, linked or run by QBX"
        for f in BC.LOG LINK.LOG; do
            [ -f "$dir/$f" ] && tr -d '\r' < "$dir/$f"
        done
        fail=1
    elif [ $record = 1 ]; then
        tr -d '\r' < "$dir/RES" > "$here/$n.out"
        echo "recorded $n"
    elif ! tr -d '\r' < "$dir/RES" | cmp -s - "$here/$n.out"; then
        echo "FAIL $n: output differs from QBX's library"
        tr -d '\r' < "$dir/RES" | diff -a "$here/$n.out" - || true
        fail=1
    elif ! (cd "$dir" && LIB="$qbx/LIB" "$host/link16" -NOLOGO -BATCH -QU \
            "$(cat objs),HOST/$n.QLB,NUL,QBXQLB;" > HOST/LINK.LOG 2>&1 &&
            cmp -s "$n.QLB" "HOST/$n.QLB"); then
        echo "FAIL $n: the host LINK16 wrote another library"
        cat "$dir/HOST/LINK.LOG"
        fail=1
    else
        pass=$((pass + 1))
    fi
done
[ $record = 1 ] || echo "Quick Libraries: $pass passed"
exit $fail
