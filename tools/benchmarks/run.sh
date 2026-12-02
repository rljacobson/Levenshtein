#!/usr/bin/env bash
# Rebuilds the figures in doc/Benchmarks.md from scratch.
#
#     tools/benchmarks/run.sh            # build, measure, draw and stamp the page
#     tools/benchmarks/run.sh measure    # build and measure only (writes the CSVs and the provenance block)
#     tools/benchmarks/run.sh plot       # draw the figures and stamp the page from the CSVs already there
#
# Needs cmake, a C++17 compiler, the MySQL or MariaDB development headers (mysql_config), network
# access to fetch GoogleTest when configuring, and for the plot step Python 3 with matplotlib.
#
# Environment:
#     CPUSET   CPUs to pin the benchmark to with taskset, for example 2-3. Unset: not pinned.
#     REPS     repetitions of every point (default 5). The figures show the median.
#     SEED     first random seed (default 1). Repetition r uses SEED + r for every point.
#     BUILD_DIR  build directory (default tools/benchmarks/.work/build, which git ignores)
#     PYTHON   Python interpreter for the plot step (default python3)
#     COMMIT   commit to record in the provenance block if git cannot tell (for example in a container)
#
# Writes into doc/assets: one bench_*.csv per figure (every repetition, raw), bench_*.png, and
# bench_provenance.md, which the plot step copies into doc/Benchmarks.md between the
# "benchmark-provenance" marker comments.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
HERE=$ROOT/tools/benchmarks
ASSETS=$ROOT/doc/assets
BUILD_DIR=${BUILD_DIR:-$HERE/.work/build}
REPS=${REPS:-5}
SEED=${SEED:-1}
PYTHON=${PYTHON:-python3}
WORDS=$ROOT/tests/taxanames
PHASE=${1:-all}

PIN=()
if [[ -n "${CPUSET:-}" ]]; then
    PIN=(taskset -c "$CPUSET")
fi

HEADER="rep,algorithm,words,word_length,max_distance,max_edits,max_edits_lower_bound,subject_words,total_words,seed,function_calls,seconds"

# bench CSV ARGS... : runs one point and appends its lines, prefixed with the repetition, to CSV.
bench() {
    local csv=$1; shift
    "${PIN[@]}" "$BUILD_DIR/tests/benchmark" --csv --seed $((SEED + rep)) --max-edits-lower-bound -1 "$@" \
        2>>"$HERE/.work/benchmark.log" | sed "s/^/$rep,/" >>"$csv"
}

measure() {
    mkdir -p "$HERE/.work"
    : >"$HERE/.work/benchmark.log"
    # GoogleTest 1.12.1 declares a minimum CMake version that CMake 4 no longer accepts by default.
    cmake -S "$ROOT" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 >/dev/null
    cmake --build "$BUILD_DIR" --config Release --target benchmark --parallel

    local start=$SECONDS
    local synth_algos=bounded_edit_dist,min_edit_dist,postgres,noop
    local real_algos=bounded_edit_dist,min_edit_dist,postgres,noop
    local f
    for f in synthetic_cutoff6_edits2 synthetic_cutoff8_edits2 synthetic_cutoff16_edits2 \
             synthetic_cutoff16_edits10 taxanames_cutoff_edits_plus10 taxanames_cutoff_edits_minus6 \
             taxanames_cutoff_equals_edits; do
        echo "$HEADER" >"$ASSETS/bench_$f.csv"
    done

    # Repetitions are the outer loop, so a slow spell on the machine touches every point a little
    # rather than one point a lot.
    local len e c
    for ((rep = 0; rep < REPS; rep++)); do
        echo "Repetition $((rep + 1)) of $REPS ($((SECONDS - start)) s so far)"
        # Synthetic data: generated words of one length, a fixed cutoff and a fixed number of edits.
        for ((len = 10; len <= 100; len += 10)); do
            bench "$ASSETS/bench_synthetic_cutoff6_edits2.csv" --generated --word-length $len \
                --max-distance 6 --max-edits 2 --algorithms edit_dist,$synth_algos
        done
        for ((len = 10; len <= 250; len += 10)); do
            bench "$ASSETS/bench_synthetic_cutoff8_edits2.csv" --generated --word-length $len \
                --max-distance 8 --max-edits 2 --algorithms $synth_algos
        done
        for ((len = 20; len <= 250; len += 10)); do
            bench "$ASSETS/bench_synthetic_cutoff16_edits2.csv" --generated --word-length $len \
                --max-distance 16 --max-edits 2 --algorithms $synth_algos
            bench "$ASSETS/bench_synthetic_cutoff16_edits10.csv" --generated --word-length $len \
                --max-distance 16 --max-edits 10 --algorithms $synth_algos
        done
        # Real data: names from tests/taxanames, varying the cutoff.
        for ((e = 1; e <= 6; e++)); do
            bench "$ASSETS/bench_taxanames_cutoff_edits_plus10.csv" --words-file "$WORDS" \
                --max-distance $((e + 10)) --max-edits $e --algorithms $real_algos
        done
        for ((c = 2; c <= 10; c++)); do
            bench "$ASSETS/bench_taxanames_cutoff_edits_minus6.csv" --words-file "$WORDS" \
                --max-distance $c --max-edits $((c + 6)) --algorithms $real_algos
        done
        for ((c = 2; c <= 16; c++)); do
            bench "$ASSETS/bench_taxanames_cutoff_equals_edits.csv" --words-file "$WORDS" \
                --max-distance $c --max-edits $c --algorithms $real_algos
        done
    done
    local elapsed=$((SECONDS - start))
    # The word file is given by its path inside the repository, not where this machine keeps it.
    sed -i "s#,$WORDS,#,tests/taxanames,#" "$ASSETS"/bench_*.csv

    provenance "$elapsed" >"$ASSETS/bench_provenance.md"
    echo "Measured in $elapsed s."
}

# The block shown under "How these were measured" in doc/Benchmarks.md.
provenance() {
    local elapsed=$1
    local commit compiler flags cpu os mysql words
    commit=$(git -C "$ROOT" rev-parse HEAD 2>/dev/null || echo "${COMMIT:-unknown}")
    if git -C "$ROOT" rev-parse HEAD >/dev/null 2>&1 &&
        ! git -C "$ROOT" diff --quiet HEAD -- src tests tools CMakeLists.txt 2>/dev/null; then
        commit="$commit, with uncommitted changes"
    fi
    local cxx
    cxx=$(sed -n 's/^CMAKE_CXX_COMPILER:[A-Z]*=//p' "$BUILD_DIR/CMakeCache.txt")
    compiler=$("$cxx" --version | head -n 1)
    # The flags benchmark.cpp was actually compiled with, without the include paths.
    flags=$(python3 - "$BUILD_DIR/compile_commands.json" <<'PY'
import json, shlex, sys
for entry in json.load(open(sys.argv[1])):
    if entry["file"].endswith("tests/benchmark.cpp"):
        words = shlex.split(entry["command"])[1:]
        skip = {"-o", "-c"}
        keep, i = [], 0
        while i < len(words):
            w = words[i]
            if w in skip:
                i += 2
                continue
            if not w.startswith(("-I", "-DWORDS_PATH", "-DHAVE_DLOPEN")):
                keep.append(w)
            i += 1
        print(" ".join(keep))
PY
)
    cpu=$(sed -n 's/^model name[[:space:]]*: //p' /proc/cpuinfo | head -n 1)
    [[ -n "$cpu" ]] || cpu=$(uname -m)
    os="$( (. /etc/os-release && echo "$PRETTY_NAME") 2>/dev/null || uname -s), kernel $(uname -r)"
    [[ -f /.dockerenv ]] && os="$os, in a Docker container"
    mysql=$(mysql_config --version 2>/dev/null || echo unknown)
    words=$(wc -l <"$WORDS" | tr -d ' ')
    cat <<EOF
- Commit: \`$commit\`
- Date: $(date -u +%Y-%m-%d)
- Compiler: $compiler
- Build: \`CMAKE_BUILD_TYPE=Release\`, \`benchmark\` target compiled with \`$flags\`
- MySQL headers: $mysql
- CPU: $cpu, pinned to CPUs ${CPUSET:-(not pinned)}
- OS: $os
- Real-world words: \`tests/taxanames\`, $words names; 2,000 sampled at random for each repetition
- Each point: 2,000 subject strings × 2,000 edited strings = 4,000,000 calls per algorithm
- Repetitions: $REPS per point, each with its own random seed ($SEED to $((SEED + REPS - 1))); the figures show the median
- Time to measure everything: $((elapsed / 60)) min $((elapsed % 60)) s
EOF
}

plot() {
    "$PYTHON" "$HERE/plot_benchmarks.py" "$ASSETS" "$ROOT/doc/Benchmarks.md"
}

case "$PHASE" in
    all) measure; plot ;;
    measure) measure ;;
    plot) plot ;;
    *) echo "Usage: $0 [all|measure|plot]" >&2; exit 2 ;;
esac
