#!/bin/sh
# Mixed-language check: BASIC programs linked with C and assembly modules,
# with the add-on libraries of QBX and with objects of the real BC.
#
#   tests/mix/mixcheck.sh [-r] [HOSTDIR [RTLIB [DOSDIR]]]
#
# Each tests/mix/NAME.BAS, with NAME.ASM (wasm), NAME.C (wcc, medium
# model) or NAME.CPP (wpp, compiled twice, with PART=1 then 2) if present, and the QBX libraries named in NAME.use, must print
# NAME.out in these builds, all linked by LINK16.EXE under DOS:
#   qbxrt  BC16's object and the QBX runtime
#   ourrt  BC16's object and B16RT.LIB
#   bcobj  (NAME.bc: BC switches) the real BC's object and B16RT.LIB
# NAME.opt: BC16 switches written with "-" (given to BC with "/" for -r);
# with -FS (far strings) only qbxrt is done.
# With NAME.con the program runs on the console and writes its results to
# the file RES.
# With NAME.bc only bcobj is done. The host LINK16 must write the same
# executables. -r records NAME.out with the real BC, LINK and runtime;
# with NAME.CPP it is written by hand: the QBX LINK refuses the COMDATs.
# B16_ONLY="NAME ..." restricts the programs; B16_KEEP=1 keeps the files.
set -eu

record=0
[ "${1:-}" = -r ] && { record=1; shift; }
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
host=$(cd "${1:-$root/build/host}" && pwd)
rtlib=${2:-$root/build/rt/B16RT.LIB}
dos=$(cd "${3:-$root/build/dos}" && pwd)
qbx=$root/ref/QBX
WATCOM=${WATCOM:-/opt/owatcom}
export WATCOM
PATH=$WATCOM/binl64:$PATH
[ -d "$qbx/BINB" ] || { echo "QBX not found in $qbx" >&2; exit 2; }

work=$(mktemp -d "${TMPDIR:-/tmp}/b16mix.XXXXXX")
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

# build KIND: the programs of one build, in their own DOSBox; those of the
# graphics and window libraries (NAME.con) are slower: in another one
build() {
    kind=$1
    slow=$2
    dir=$work/$kind$slow
    mkdir "$dir" "$dir/HOST"
    cp "$rtlib" "$dir/B16RT.LIB"
    cp "$qbx"/SRC/*.BI "$qbx/SRC/TMSRE.FON" "$dir/"
    {
        printf '@ECHO OFF\r\nSET PATH=D:\\BINB;D:\\BIN\r\n'
        printf 'SET LIB=D:\\LIB\r\n'
    } > "$dir/RUN.BAT"
    for n in $names; do
        if [ -f "$here/$n.con" ]; then [ $slow = 1 ]; else [ $slow = 0 ]; fi || continue
        case $kind in
        qbxrt|ourrt) [ -f "$here/$n.bc" ] && continue ;;
        bcobj) [ -f "$here/$n.bc" ] || continue ;;
        esac
        sw=
        [ -f "$here/$n.opt" ] && sw=$(tr -d '\r\n' < "$here/$n.opt")
        [ $kind = ourrt ] && case $sw in *-FS*) continue ;; esac
        sed 's/\r*$/\r/' "$here/$n.BAS" > "$dir/$n.BAS"
        objs=$n
        if [ -f "$here/$n.ASM" ]; then
            wasm -q -0 -fo="$dir/X$n.OBJ" "$here/$n.ASM" || exit 1
            objs="$n+X$n"
        elif [ -f "$here/$n.C" ]; then
            wcc -zq -w4 -we -bt=dos -mm -0 -os -s -zl -fo="$dir/X$n.OBJ" \
                "$here/$n.C" || exit 1
            objs="$n+X$n"
        elif [ -f "$here/$n.CPP" ]; then
            [ $kind = oracle ] && continue
            for part in 1 2; do
                wpp -zq -w4 -we -bt=dos -mm -0 -os -s -zl -dPART=$part \
                    -fo="$dir/X$part$n.OBJ" "$here/$n.CPP" || exit 1
            done
            objs="$n+X1$n+X2$n"
        fi
        libs=
        [ -f "$here/$n.use" ] && libs=$(tr -d '\r\n' < "$here/$n.use")
        bcsw="/O $(echo "$sw" | tr - /)"
        [ -f "$here/$n.bc" ] && bcsw=$(tr -d '\r\n' < "$here/$n.bc")
        link='E:\LINK16 /BATCH'
        opt=
        case $kind in
        oracle) link=LINK ;;
        ourrt|bcobj) opt=' /NOD'; libs="${libs:+$libs+}B16RT" ;;
        esac
        case $kind in
        oracle|bcobj)
            printf 'BC %s %s; > %s.BC\r\n' "$bcsw" "$n" "$n" ;;
        *)  (cd "$dir" && "$host/bc16" $sw "$n.BAS" > "$n.BC" 2>&1) || continue ;;
        esac >> "$dir/RUN.BAT"
        echo "$objs" > "$dir/$n.objs"
        echo "$libs" > "$dir/$n.libs"
        {
            printf '%s /NOLOGO%s %s,%s,NUL,%s; > %s.LNK\r\n' \
                "$link" "$opt" "$objs" "$n" "$libs" "$n"
            printf 'IF ERRORLEVEL 1 GOTO N%s\r\n' "$n"
            if [ -f "$here/$n.con" ]; then
                printf '%s\r\nREN RES %s.OUT\r\n' "$n" "$n"
            else
                printf '%s > %s.OUT\r\n' "$n" "$n"
            fi
            printf ':N%s\r\n' "$n"
        } >> "$dir/RUN.BAT"
    done
    printf 'EXIT\r\n' >> "$dir/RUN.BAT"
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 120 \
        dosbox -conf "$root/tests/dos/dosbox.conf" \
        -c "mount c \"$dir\"" -c "mount d \"$qbx\"" -c "mount e \"$dos\"" \
        -c "c:" -c "RUN.BAT" > "$dir/dosbox.log" 2>&1 || true
}

if [ $record = 1 ]; then
    build oracle 0 & build oracle 1 &
    wait
    for n in $names; do
        s=0; [ -f "$here/$n.con" ] && s=1
        [ -f "$here/$n.CPP" ] && continue
        if [ -f "$work/oracle$s/$n.OUT" ]; then
            tr -d '\r' < "$work/oracle$s/$n.OUT" > "$here/$n.out"
            echo "recorded $n"
        else
            echo "FAIL $n"
            cat "$work/oracle$s/$n.BC" "$work/oracle$s/$n.LNK" | tr -d '\r'
        fi
    done
    exit 0
fi

for kind in qbxrt ourrt; do build $kind 0 & build $kind 1 & done
build bcobj 0 &
wait

pass=0
fail=0
for kind in qbxrt ourrt bcobj; do
  for dir in "$work/$kind"[01]; do
    [ -d "$dir" ] || continue
    for n in $names; do
        [ -f "$dir/$n.BAS" ] || continue
        nod=
        [ $kind = qbxrt ] || nod=-NOD
        if [ ! -f "$dir/$n.OUT" ]; then
            echo "FAIL $n ($kind): not compiled, linked or run"
            for f in BC LNK; do
                [ -f "$dir/$n.$f" ] && tr -d '\r' < "$dir/$n.$f"
            done
            fail=1
        elif ! tr -d '\r' < "$dir/$n.OUT" | cmp -s - "$here/$n.out"; then
            echo "FAIL $n ($kind): output differs from QBX"
            tr -d '\r' < "$dir/$n.OUT" | diff -a "$here/$n.out" - || true
            fail=1
        elif ! (cd "$dir" && LIB="$qbx/LIB" "$host/link16" -NOLOGO $nod \
                "$(cat $n.objs),HOST/$n.EXE,NUL,$(cat $n.libs);" \
                > "HOST/$n.LNK" 2>&1 && cmp -s "$n.EXE" "HOST/$n.EXE"); then
            echo "FAIL $n ($kind): the host LINK16 wrote another executable"
            cat "$dir/HOST/$n.LNK"
            fail=1
        else
            pass=$((pass + 1))
        fi
    done
  done
done
echo "mixed-language programs: $pass passed"
exit $fail
