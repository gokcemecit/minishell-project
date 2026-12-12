#!/usr/bin/env bash
set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

RUNS=10
CSV_OUT=""

while [ "$#" -gt 0 ]; do
    case "$1" in
        --runs)
            if [ "$#" -lt 2 ]; then
                echo "Usage: $0 [--runs N] [--csv file.csv]" >&2
                exit 2
            fi
            RUNS="$2"
            shift 2
            ;;
        --csv)
            if [ "$#" -lt 2 ]; then
                echo "Usage: $0 [--runs N] [--csv file.csv]" >&2
                exit 2
            fi
            CSV_OUT="$2"
            shift 2
            ;;
        *)
            echo "Usage: $0 [--runs N] [--csv file.csv]" >&2
            exit 2
            ;;
    esac
done

TEST_DIR="$(mktemp -d)" || exit 1
trap 'chmod -R u+rwx "$TEST_DIR" 2>/dev/null || true; rm -rf "$TEST_DIR"' EXIT

passed=0
failed=0

pass() {
    echo "PASS: $1"
    passed=$((passed + 1))
}

fail() {
    echo "FAIL: $1"
    if [ "$#" -gt 1 ]; then
        echo "      $2"
    fi
    failed=$((failed + 1))
}

# Build C benchmark harness using CLOCK_MONOTONIC around mydu() directly
# (avoids shell fork/exec overhead and gives sub-millisecond precision).
cat > "$TEST_DIR/bench_driver.c" << 'EOF'
#define _POSIX_C_SOURCE 200809L

#include "dir_manager.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int cmp_double(const void *a, const void *b)
{
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

static double elapsed_ms(const struct timespec *start,
                         const struct timespec *end)
{
    double sec = (double)(end->tv_sec - start->tv_sec);
    double nsec = (double)(end->tv_nsec - start->tv_nsec);
    return sec * 1000.0 + nsec / 1e6;
}

static int run_mydu_silent(int argc, char **argv)
{
    int saved_stdout;
    int saved_stderr;
    int devnull;
    int rc;

    fflush(stdout);
    fflush(stderr);
    saved_stdout = dup(STDOUT_FILENO);
    saved_stderr = dup(STDERR_FILENO);
    if (saved_stdout < 0 || saved_stderr < 0) {
        if (saved_stdout >= 0) {
            close(saved_stdout);
        }
        if (saved_stderr >= 0) {
            close(saved_stderr);
        }
        return 1;
    }
    devnull = open("/dev/null", O_WRONLY);
    if (devnull < 0) {
        close(saved_stdout);
        close(saved_stderr);
        return 1;
    }
    dup2(devnull, STDOUT_FILENO);
    dup2(devnull, STDERR_FILENO);
    close(devnull);

    rc = mydu(argc, argv);

    fflush(stdout);
    fflush(stderr);
    dup2(saved_stdout, STDOUT_FILENO);
    dup2(saved_stderr, STDERR_FILENO);
    close(saved_stdout);
    close(saved_stderr);
    return rc;
}

int main(int argc, char **argv)
{
    int runs;
    int no_track;
    int allow_err;
    char *target;
    char *du_argv[4];
    int du_argc;
    double *samples;
    double sum = 0.0;
    double median;
    int i;
    int rc;

    if (argc >= 2 && strcmp(argv[1], "--check") == 0) {
        return mydu(argc - 1, argv + 1);
    }

    if (argc != 5) {
        fprintf(stderr, "usage: bench_driver <runs> <0|1 no_track> <0|1 allow_err> <dir>\n");
        return 2;
    }

    runs = atoi(argv[1]);
    no_track = atoi(argv[2]);
    allow_err = atoi(argv[3]);
    target = argv[4];

    if (runs <= 0) {
        fprintf(stderr, "runs must be positive\n");
        return 2;
    }

    du_argv[0] = "mydu";
    if (no_track) {
        du_argv[1] = "-n";
        du_argv[2] = target;
        du_argv[3] = NULL;
        du_argc = 3;
    } else {
        du_argv[1] = target;
        du_argv[2] = NULL;
        du_argc = 2;
    }

    /* Warm-up run */
    rc = run_mydu_silent(du_argc, du_argv);
    if (rc != 0 && !allow_err) {
        return 1;
    }

    samples = malloc((size_t)runs * sizeof(*samples));
    if (samples == NULL) {
        fprintf(stderr, "out of memory\n");
        return 1;
    }

    for (i = 0; i < runs; i++) {
        struct timespec t0;
        struct timespec t1;

        clock_gettime(CLOCK_MONOTONIC, &t0);
        rc = run_mydu_silent(du_argc, du_argv);
        if (rc != 0 && !allow_err) {
            free(samples);
            return 1;
        }
        clock_gettime(CLOCK_MONOTONIC, &t1);

        samples[i] = elapsed_ms(&t0, &t1);
        sum += samples[i];
    }

    qsort(samples, (size_t)runs, sizeof(*samples), cmp_double);
    if (runs % 2 == 1) {
        median = samples[runs / 2];
    } else {
        median = (samples[runs / 2 - 1] + samples[runs / 2]) / 2.0;
    }

    printf("%.3f %.3f\n", median, sum / (double)runs);
    free(samples);
    return 0;
}
EOF

BENCH="$TEST_DIR/bench_driver"
if gcc -O2 -Wall -Wextra -Wpedantic -Werror -I"$ROOT_DIR/include" \
    "$TEST_DIR/bench_driver.c" "$ROOT_DIR/src/dir_manager.c" -o "$BENCH"; then
    pass "Compile traversal benchmark with -O2 -Wall -Wextra -Wpedantic -Werror"
else
    fail "Compile traversal benchmark with -O2 -Wall -Wextra -Wpedantic -Werror"
    exit 1
fi

# Build a directory chain of depth D containing exactly total_files regular
# files (each 100 bytes), distributed evenly across all D levels.
build_tree() {
    local base_dir="$1"
    local depth="$2"
    local total_files="$3"
    local payload="0123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789"
    local cur="$base_dir"
    local per_level=$((total_files / depth))
    local remainder=$((total_files % depth))
    local level
    local count
    local f

    mkdir -p "$cur"
    for level in $(seq 1 "$depth"); do
        cur="$cur/l$level"
        mkdir "$cur"
        count="$per_level"
        if [ "$level" -le "$remainder" ]; then
            count=$((count + 1))
        fi
        for f in $(seq 1 "$count"); do
            printf '%s' "$payload" > "$cur/f_${f}.dat"
        done
    done
}

if [ -n "$CSV_OUT" ]; then
    echo "experiment,depth,files,dirs,errors,expected_bytes,mydu_median_ms,mydu_mean_ms,mydu_n_median_ms,mydu_n_mean_ms" > "$CSV_OUT"
fi

run_case() {
    local exp="$1"
    local depth="$2"
    local total_files="$3"
    local locked_dirs="${4:-0}"
    local tree_dir="$TEST_DIR/${exp}_d${depth}_f${total_files}_e${locked_dirs}"
    local expected_bytes=$((total_files * 100))
    local total_dirs=$((depth + 1 + locked_dirs))
    local allow_err=0
    local actual_bytes
    local err_count
    local stats_on
    local stats_off
    local med_on mean_on med_off mean_off
    local k

    build_tree "$tree_dir" "$depth" "$total_files"

    if [ "$locked_dirs" -gt 0 ]; then
        allow_err=1
        for k in $(seq 1 "$locked_dirs"); do
            mkdir -p "$tree_dir/locked_$k"
            printf 'secret' > "$tree_dir/locked_$k/s.dat"
            chmod 000 "$tree_dir/locked_$k"
        done
    fi

    actual_bytes=$("$BENCH" --check "$tree_dir" 2>"$TEST_DIR/check.err" | awk '{print $1}')
    err_count=$(wc -l < "$TEST_DIR/check.err" | tr -d ' ')
    if [ "$actual_bytes" = "$expected_bytes" ] && [ "$err_count" = "$locked_dirs" ]; then
        pass "$exp depth=$depth files=$total_files dirs=$total_dirs errors=$err_count exact bytes ($expected_bytes)"
    else
        fail "$exp depth=$depth files=$total_files dirs=$total_dirs" \
            "expected_bytes=$expected_bytes actual_bytes=$actual_bytes expected_err=$locked_dirs actual_err=$err_count"
    fi

    stats_on=$("$BENCH" "$RUNS" 0 "$allow_err" "$tree_dir")
    stats_off=$("$BENCH" "$RUNS" 1 "$allow_err" "$tree_dir")
    read -r med_on mean_on <<< "$stats_on"
    read -r med_off mean_off <<< "$stats_off"

    printf '%-6s %-6s %-6s %-6s %-7s %-12s %-12s %-12s %-12s\n' \
        "$exp" "$depth" "$total_files" "$total_dirs" "$err_count" \
        "$med_on" "$mean_on" "$med_off" "$mean_off"

    if [ -n "$CSV_OUT" ]; then
        echo "$exp,$depth,$total_files,$total_dirs,$err_count,$expected_bytes,$med_on,$mean_on,$med_off,$mean_off" >> "$CSV_OUT"
    fi

    if [ "$locked_dirs" -gt 0 ]; then
        chmod -R u+rwx "$tree_dir" 2>/dev/null || true
    fi
    rm -rf "$tree_dir"
}

echo ""
echo "===== Experiment E2: mydu Traversal Time (runs=$RUNS, CLOCK_MONOTONIC) ====="
printf '%-6s %-6s %-6s %-6s %-7s %-12s %-12s %-12s %-12s\n' \
    "Exp" "Depth" "Files" "Dirs" "Errors" "mydu med(ms)" "mydu avg(ms)" "mydu-n med" "mydu-n avg"

echo "--- E2a: Varying Depth (fixed 200 files) ---"
for d in 1 5 10 25 50 100 200; do
    run_case "E2a" "$d" 200 0
done

echo "--- E2b: Varying File Count (fixed depth 10) ---"
for n in 100 500 1000 2500; do
    run_case "E2b" 10 "$n" 0
done

echo "--- E2c: Error Handling (depth 10, 200 files, 3 unreadable dirs) ---"
run_case "E2c" 10 200 3

echo ""
echo "===== Benchmark Test Results ====="
echo "Passed: $passed"
echo "Failed: $failed"

if [ "$failed" -gt 0 ]; then
    exit 1
fi

exit 0
