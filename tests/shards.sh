# Sourced by cgcheck.sh and rtcheck.sh: runs the script's programs in
# B16_JOBS (2) parts at the same time, each with its own DOSBox. Each part
# is the script itself with B16_SHARD=k/n; shard_skip NAME tells whether a
# program belongs to another part, or is not in B16_ONLY ("NAME NAME...").
shard_i=0
if [ -z "${B16_SHARD:-}" ]; then
    shard_n=${B16_JOBS:-2}
    shard_tmp=$(mktemp -d "${TMPDIR:-/tmp}/b16shard.XXXXXX")
    k=0
    while [ $k -lt "$shard_n" ]; do
        ( rc=0
          B16_SHARD=$k/$shard_n "$0" "$@" > "$shard_tmp/$k" 2>&1 || rc=$?
          echo $rc > "$shard_tmp/$k.rc" ) &
        k=$((k + 1))
    done
    wait
    # the reports, with the "... N passed" lines added up
    cat "$shard_tmp"/[0-9] | awk '/: [0-9]+ passed$/ {
        n += $(NF - 1); t = $0; sub(/: [0-9]+ passed$/, "", t); next }
        { print } END { print t ": " n " passed" }'
    rc=0
    for k in "$shard_tmp"/*.rc; do [ "$(cat "$k")" = 0 ] || rc=1; done
    rm -rf "$shard_tmp"
    exit $rc
fi
shard_skip() {
    if [ -n "${B16_ONLY:-}" ]; then
        case " $B16_ONLY " in *" $1 "*) ;; *) return 0 ;; esac
    fi
    shard_i=$((shard_i + 1))
    [ $((shard_i % ${B16_SHARD#*/})) != "${B16_SHARD%/*}" ]
}
