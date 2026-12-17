#!/bin/sh
# Run the five libFuzzer targets from a Clang FREEBIRTH_FUZZ build.
# Usage: tests/fuzz/run.sh [build-dir] [seconds] [work-dir]
# FB_FUZZ_WORK can set the default work directory instead of the third argument.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/../.." && pwd)
build=${1:-build-fuzz}
seconds=${2:-120}
work=${3:-${FB_FUZZ_WORK:-$build/fuzz-work}}

case "$build" in
    /*) ;;
    *) build="$(pwd)/$build" ;;
esac
[ -x "$build/fuzz_project" ] || {
    echo "No fuzz targets in $build. Configure with -DFREEBIRTH_FUZZ=ON." >&2
    exit 2
}
mkdir -p "$work"
work=$(CDPATH= cd -- "$work" && pwd)

export ASAN_OPTIONS=halt_on_error=1:abort_on_error=1:detect_leaks=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1

for name in project kit wav midi routing; do
    max_len=65536
    extra=
    dict=
    case "$name" in
        project)
            max_len=131072
            extra="$root/tests/fixtures/projects"
            dict="$root/tests/fuzz/dictionaries/project.dict"
            ;;
        kit)
            dict="$root/tests/fuzz/dictionaries/kit.dict"
            ;;
        wav)
            max_len=131072
            extra="$root/tests/fixtures/projects/FreeBirth Samples"
            ;;
        midi)
            max_len=131072
            ;;
        routing)
            max_len=32768
            dict="$root/tests/fuzz/dictionaries/routing.dict"
            ;;
    esac
    mkdir -p "$work/corpus/$name" "$work/artifacts/$name"
    for seed in "$root/tests/fuzz/corpus/$name"/*; do
        [ -f "$seed" ] || continue
        file=$(basename -- "$seed")
        [ -e "$work/corpus/$name/$file" ] || cp "$seed" "$work/corpus/$name/$file"
    done
    echo "== fuzz_$name (${seconds}s)"
    set -- -max_total_time="$seconds" -timeout=10 -rss_limit_mb=2048 \
        -max_len="$max_len" -print_final_stats=1 \
        -artifact_prefix="$work/artifacts/$name/"
    [ -z "$dict" ] || set -- "$@" "-dict=$dict"
    set -- "$@" "$work/corpus/$name"
    [ -z "$extra" ] || set -- "$@" "$extra"
    (cd "$work/artifacts/$name" && exec "$build/fuzz_$name" "$@")
done
