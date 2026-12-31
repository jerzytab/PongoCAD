#!/bin/sh
# Usage: sh tests/fuzz/run.sh <folder of the programs> <seconds for each>
# A file that breaks the program is left in the folder "found".
set -eu
programs=$1
seconds=$2
here=$(dirname "$0")
root="$here/../.."
export ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1

mkdir -p found
failed=0
# libdxfrw reserves as much memory as the file asks for, but survives a refusal: hence the high limit of malloc.
fuzz() {
    name=$1
    shift
    new=$(mktemp -d) # the first folder gets the new samples, so the ones in the repository stay as they are
    "$programs/pongocad_fuzz_$name" -max_total_time="$seconds" -timeout=20 -rss_limit_mb=3000 -malloc_limit_mb=40000 -print_final_stats=1 \
        -artifact_prefix="found/$name-" "$new" "$@" || failed=1
}
fuzz drawing "$here/seeds/drawing"
fuzz dxf "$root/tests/io/dxf/data" "$here/seeds/dxf"
fuzz packages "$here/seeds/packages"
fuzz pdf "$here/seeds/pdf"
fuzz geo "$here/seeds/geo"
exit $failed
