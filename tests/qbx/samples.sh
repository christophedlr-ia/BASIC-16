#!/bin/sh
# Regression check: every QBX sample source (ref/QBX/SRC, valid BC 7.1 code)
# must go through BC16 without errors, except statements that BASIC-16
# does not support yet. Prints the offending lines; exits with 1 if any.
#
#   tests/qbx/samples.sh [BC16 binary]
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
bc16=$(cd "$(dirname "${1:-$root/build/host/bc16}")" && pwd)/$(basename "${1:-bc16}")
src=$root/ref/QBX/SRC
[ -d "$src" ] || { echo "QBX samples not found in $src" >&2; exit 2; }

cd "$src"
bad=0
unsupported=0
for f in *.BAS *.BI; do
    out=$(INCLUDE=. "$bc16" "$f" 2>&1 | grep ' : error : ' || true)
    [ -n "$out" ] || continue
    n=$(printf '%s\n' "$out" | grep -c 'not supported yet' || true)
    unsupported=$((unsupported + n))
    printf '%s\n' "$out" | grep -v 'not supported yet' | while IFS= read -r l; do
        ln=$(echo "$l" | sed 's/^[^(]*(\([0-9]*\),.*/\1/')
        file=$(echo "$l" | sed 's/(.*//')
        echo "$l"
        echo "    $(sed -n "${ln}p" "$file" | tr -d '\r' | sed 's/^[ \t]*//')"
    done
    m=$(printf '%s\n' "$out" | grep -vc 'not supported yet' || true)
    bad=$((bad + m))
done
echo "QBX samples: $bad unexpected error(s), $unsupported unsupported statement(s)"
[ $bad = 0 ]
