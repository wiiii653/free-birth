#!/bin/sh
# Run the five libFuzzer targets from a Clang NATTERJACK_FUZZ build.
# Usage: tests/fuzz/run.sh [build-dir] [seconds] [work-dir]
# FB_FUZZ_WORK can set the default work directory instead of the third argument.
# Project schemas 1-9 run in parallel, one isolated process per schema, each for
# the selected number of seconds; the remaining four targets run sequentially.
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$script_dir/../.." && pwd)
build=${1:-build-fuzz}
seconds=${2:-120}
work=${3:-${FB_FUZZ_WORK:-$build/fuzz-work}}

# Keep these limits in sync with NATTERJACK_FUZZ_MAX_LEN_* in CMakeLists.txt.
project_max=524288
kit_max=65536
wav_max=131072
midi_max=131072
routing_max=32768

case "$build" in
    /*) ;;
    *) build="$(pwd)/$build" ;;
esac
[ -x "$build/fuzz_project" ] || {
    echo "No fuzz targets in $build. Configure with -DNATTERJACK_FUZZ=ON." >&2
    exit 2
}
mkdir -p "$work"
work=$(CDPATH= cd -- "$work" && pwd)
mkdir -p "$work/logs" "$work/artifacts" "$work/seeds"

check_seed() {
    seed=$1
    limit=$2
    target=$3
    size=$(wc -c < "$seed")
    if [ "$size" -gt "$limit" ]; then
        echo "Committed fuzz seed $seed is $size bytes, larger than -max_len=$limit for $target; libFuzzer would truncate it." >&2
        exit 2
    fi
}

check_glob() {
    limit=$1
    target=$2
    shift 2
    for seed in "$@"; do
        [ -f "$seed" ] || continue
        check_seed "$seed" "$limit" "$target"
    done
}

# Refuse to start if any committed seed would be truncated.
check_glob "$project_max" project "$root"/tests/fuzz/corpus/project/* \
    "$root"/tests/fixtures/projects/*.fbproj
check_glob "$kit_max" kit "$root"/tests/fuzz/corpus/kit/*
check_glob "$wav_max" wav "$root"/tests/fuzz/corpus/wav/* \
    "$root"/tests/fixtures/projects/"FreeBirth Samples"/*.wav
check_glob "$midi_max" midi "$root"/tests/fuzz/corpus/midi/*
check_glob "$routing_max" routing "$root"/tests/fuzz/corpus/routing/*

export ASAN_OPTIONS=halt_on_error=1:abort_on_error=1:detect_leaks=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1

print_summary() {
    log=$1
    grep -E '^Done |stat::average_exec_per_sec|stat::number_of_executed_units|stat::new_units_added|stat::peak_rss_mb|^FB_FUZZ_STATS|^FB_FUZZ_KIT_STATS' "$log" || true
}

copy_seeds() {
    source_dir=$1
    target_dir=$2
    mkdir -p "$target_dir"
    for seed in "$source_dir"/*; do
        [ -f "$seed" ] || continue
        file=$(basename -- "$seed")
        [ -e "$target_dir/$file" ] || cp "$seed" "$target_dir/$file"
    done
}

project_schema() {
    for number in 1 2 3 4 5 6 7 8 9; do
        if grep -Eq "\"schemaVersion\"[[:space:]]*:[[:space:]]*$number[,}]" "$1"; then
            echo "$number"
            return
        fi
    done
    echo 8
}

fixtures_for_schema() {
    case "$1" in
        1) echo schema1.fbproj ;;
        2) echo schema2.fbproj ;;
        3) echo schema3.fbproj ;;
        4) echo schema4.fbproj ;;
        5) echo schema5.fbproj ;;
        6) echo schema6.fbproj ;;
        7) echo "schema7.fbproj schema7-rc1.fbproj" ;;
        8) echo schema8.fbproj ;;
        9) echo "schema9.fbproj schema9-chip.fbproj" ;;
    esac
}

targets=${FB_FUZZ_TARGETS:-project kit wav midi routing}

# Project: nine parallel schema-isolated runs, so every schema is loaded and
# mutated and inputs can be attributed to their original fixture schema.
case " $targets " in
*" project "*)
echo "== fuzz_project (schemas 1-9 in parallel, ${seconds}s each)"
project_pids=
for schema in 1 2 3 4 5 6 7 8 9; do
    corpus_dir="$work/corpus/project-$schema"
    seed_dir="$work/seeds/project-$schema"
    artifact_dir="$work/artifacts/fuzz_project-schema$schema"
    log="$work/logs/project-$schema.log"
    mkdir -p "$corpus_dir" "$artifact_dir"
    rm -rf "$seed_dir"
    mkdir -p "$seed_dir"
    for fixture in $(fixtures_for_schema "$schema"); do
        ln -s "$root/tests/fixtures/projects/$fixture" "$seed_dir/$fixture"
    done
    for seed in "$root"/tests/fuzz/corpus/project/*; do
        [ -f "$seed" ] || continue
        [ "$(project_schema "$seed")" = "$schema" ] || continue
        file=$(basename -- "$seed")
        [ -e "$corpus_dir/$file" ] || cp "$seed" "$corpus_dir/$file"
    done
    set -- -max_total_time="$seconds" -timeout=10 -rss_limit_mb=2048 \
        -max_len="$project_max" -print_final_stats=1 -keep_seed=1 \
        -artifact_prefix="$artifact_dir/" \
        "-dict=$root/tests/fuzz/dictionaries/project.dict"
    set -- "$@" "$corpus_dir" "$seed_dir"
    [ -z "${FB_FUZZ_SEED:-}" ] || set -- "$@" "-seed=$((FB_FUZZ_SEED + schema))"
    (
        cd "$artifact_dir" || exit 1
        FB_FUZZ_SCHEMA="$schema" "$build/fuzz_project" "$@" > "$log" 2>&1
        echo $? > "$work/logs/project-$schema.exit"
    ) &
    project_pids="$project_pids $!"
done
for pid in $project_pids; do
    wait "$pid" || true
done
project_status=0
for schema in 1 2 3 4 5 6 7 8 9; do
    log="$work/logs/project-$schema.log"
    exit_file="$work/logs/project-$schema.exit"
    code=$(cat "$exit_file" 2>/dev/null || echo 1)
    if [ "$code" -ne 0 ]; then
        echo "fuzz_project schema $schema failed with exit $code; last log lines:" >&2
        tail -n 80 "$log" >&2 || true
        project_status=1
    else
        echo "-- project schema $schema"
        print_summary "$log"
    fi
done
[ "$project_status" -eq 0 ] || exit 1
;;
esac

# Other formats run in sequence, each for the requested number of seconds.
for name in kit wav midi routing; do
    case " $targets " in
    *" $name "*) ;;
    *) continue ;;
    esac
    max_len=$kit_max
    extra=
    case "$name" in
        kit) max_len=$kit_max ;;
        wav) max_len=$wav_max; extra="$root/tests/fixtures/projects/FreeBirth Samples" ;;
        midi) max_len=$midi_max ;;
        routing) max_len=$routing_max ;;
    esac
    dict="$root/tests/fuzz/dictionaries/$name.dict"
    corpus_dir="$work/corpus/$name"
    artifact_dir="$work/artifacts/fuzz_$name"
    log="$work/logs/$name.log"
    copy_seeds "$root/tests/fuzz/corpus/$name" "$corpus_dir"
    mkdir -p "$artifact_dir"
    echo "== fuzz_$name (${seconds}s)"
    set -- -max_total_time="$seconds" -timeout=10 -rss_limit_mb=2048 \
        -max_len="$max_len" -print_final_stats=1 \
        -artifact_prefix="$artifact_dir/"
    [ ! -f "$dict" ] || set -- "$@" "-dict=$dict"
    set -- "$@" "$corpus_dir"
    [ -z "$extra" ] || set -- "$@" "$extra"
    [ -z "${FB_FUZZ_SEED:-}" ] || set -- "$@" "-seed=$FB_FUZZ_SEED"
    status=0
    (
        cd "$artifact_dir" || exit 1
        exec "$build/fuzz_$name" "$@"
    ) > "$log" 2>&1 || status=$?
    if [ "$status" -ne 0 ]; then
        echo "fuzz_$name failed with exit $status; last log lines:" >&2
        tail -n 80 "$log" >&2 || true
        exit "$status"
    fi
    print_summary "$log"
done
