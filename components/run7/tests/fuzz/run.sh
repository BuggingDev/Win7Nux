#!/bin/sh
# Builds the fuzz targets and runs each for a while, from the source folder:
#   tests/fuzz/run.sh [seconds per target] [targets...]
# A crashing input lands in build-fuzz/crash-fuzz-<target>; run it again with
#   build-fuzz/fuzz-<target> --run build-fuzz/crash-fuzz-<target>
set -e
here=$(cd "$(dirname "$0")" && pwd)
seconds=${1:-60}
[ $# -gt 0 ] && shift
targets=${*:-plugin icons desktop markdown gemini calc entry danger web mcp}

cmake -S "$here/../.." -B build-fuzz -DRUN7_FUZZ=ON -DCMAKE_BUILD_TYPE=Debug >/dev/null
cmake --build build-fuzz -j"$(nproc)" >/dev/null

# The full stacks need the slow unwinder: the system's libraries have no frame pointers
export ASAN_OPTIONS=detect_leaks=1:fast_unwind_on_malloc=0:max_allocation_size_mb=512:handle_abort=1
# UBSan has its own runtime: aborting hands its errors to ASan, which saves the input
export UBSAN_OPTIONS=print_stacktrace=1:abort_on_error=1
export LSAN_OPTIONS=suppressions=$here/lsan.supp:print_suppressions=0
export G_DEBUG=fatal-criticals
sh "$here/seeds.sh" build-fuzz
cd build-fuzz
# Each run goes on from the inputs the last one kept
for target in $targets; do
    mkdir -p corpus-"$target"
    ./fuzz-"$target" "$seconds" corpus-"$target"
done
