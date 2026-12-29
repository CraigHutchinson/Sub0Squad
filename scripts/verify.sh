#!/usr/bin/env bash
# verify.sh [--build-dir DIR] [--published] quick|full : build and test this checkout, and remember what passed, so the same content is not tested twice.
#
#   - The sibling checkouts beside this one (../Sub0Canvas and the other sub0 libraries) are what gets compiled. A build directory left to fetch them keeps
#     whatever it fetched the first time, and then proves nothing about them.
#   - A pass is recorded under the source trees that were tested (this one and each sibling), only when all are clean; `full` also satisfies `quick`.
#   - --published (the push gate): every sibling must be clean and pushed, since nobody else can build against what is only here.
set -euo pipefail

root="$(git -C "$(dirname "$0")/.." rev-parse --show-toplevel)"
builddir="out/build/default"
published=0
tier=""
while [ $# -gt 0 ]; do
    case "$1" in
        --build-dir) builddir="$2"; shift 2 ;;
        --published) published=1; shift ;;
        quick|full) tier="$1"; shift ;;
        *) echo "verify: usage: verify.sh [--build-dir DIR] [--published] quick|full" >&2; exit 2 ;;
    esac
done
[ -n "$tier" ] || { echo "verify: name the tier: quick or full" >&2; exit 2; }
cd "$root"

# The main checkout's parent holds the siblings, also for a linked worktree.
common="$(cd "$(git rev-parse --git-common-dir)" && pwd)"
beside="$(dirname "$(dirname "$common")")"
options=()
clean=1
[ -z "$(git status --porcelain -- CMakeLists.txt CMakePresets.json cmake include src tests registry scripts validation web)" ] || clean=0
key="$(git rev-parse 'HEAD^{tree}')"
for name in Sub0Canvas Sub0Perf Sub0Pipeline Sub0Platform Sub0Pub; do
    dir="$beside/$name"
    [ -e "$dir/.git" ] || continue
    options+=("-DCPM_${name}_SOURCE=$dir")
    key="$key $name=$(git -C "$dir" rev-parse 'HEAD^{tree}')"
    # Changed content only: a checkout on a drive that reports every file executable, or with CRLF line ends, differs from HEAD in nothing that compiles.
    dirty="$(git -C "$dir" -c core.filemode=false diff HEAD --ignore-cr-at-eol --numstat | awk '$1 != 0 || $2 != 0')"
    [ -z "$dirty" ] || clean=0
    if [ "$published" -eq 1 ]; then
        if [ -n "$dirty" ] || [ -n "$(git -C "$dir" log --oneline '@{upstream}..HEAD' 2>/dev/null)" ]; then
            echo "verify: $name has work that is not committed and pushed; push it first: nobody else can build against it" >&2
            exit 1
        fi
    fi
done

record="$common/sub0-verified"
if [ "$clean" -eq 1 ] && [ -f "$record" ]; then
    if grep -qxF "full $key" "$record" || { [ "$tier" = quick ] && grep -qxF "quick $key" "$record"; }; then
        echo "verify: this exact content already passed the $tier tier; nothing to do"
        exit 0
    fi
fi

# Builds and tests share the machine with other sessions' builds and tests; only timing has it alone (Sub0Perf's `lease run`). A wait names the holder and
# ends in status 75, "retry: held by ...". Outside step(), so that is seen while it happens.
lease="$beside/Sub0Perf/tools/perf/bench_check.py"
if [ -z "${SUB0PERF_LEASE:-}" ] && [ -f "$lease" ] && grep -q 'lease run' "$lease"; then
    again=(--build-dir "$builddir")
    [ "$published" -eq 0 ] || again+=(--published)
    exec python3 "$lease" lease run --what "verify $tier ($root)" -- bash "$root/scripts/verify.sh" "${again[@]}" "$tier"
fi

log="$(mktemp)"
testroot=""
trap 'rm -f "$log"' EXIT
step() {   # step NAME COMMAND...: quiet on success, the tail of its output on failure
    local name="$1"; shift
    echo "verify: $name..."
    if ! "$@" >"$log" 2>&1; then
        tail -n 60 "$log"
        if [ -n "$testroot" ]; then echo "verify: retained test artefacts in $testroot" >&2; fi
        echo "verify: $name FAILED" >&2
        exit 1
    fi
}

configured=1
if [ ! -f "$builddir/CMakeCache.txt" ] || [ ! -f "$builddir/build.ninja" ]; then configured=0; fi
for option in "${options[@]}"; do   # a directory configured to fetch a sibling is configured again, to compile the one beside this checkout
    entry="${option#-D}"
    [ "$configured" -eq 0 ] || grep -q "^${entry%%=*}:[A-Z]*=${entry#*=}\$" "$builddir/CMakeCache.txt" || configured=0
done
if [ "$configured" -eq 0 ]; then
    step "configuring $builddir" cmake --preset default -B "$builddir" -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ "${options[@]}"
fi
step "building" cmake --build "$builddir"
# Preflight enumerates sibling homes. Give this verification a fresh fixture root so past runs do not make the scan progressively slower.
# A failed verification retains its fixtures for diagnosis; clean up only this run's own root on success.
if [ -z "${SUB0SQUAD_TEST_TMP:-}" ]; then
    mkdir -p "$builddir/test-tmp"
    testroot="$(mktemp -d "$builddir/test-tmp/verify.XXXXXX")"
    export SUB0SQUAD_TEST_TMP="$(cd "$testroot" && pwd)"
fi
# Tests read the state of this checkout without saving what git learns (`--no-optional-locks`): over an index never refreshed, each reads every file again.
git update-index -q --refresh || true   # non-zero where a file has changed
if [ "$tier" = quick ]; then
    step "testing (quick tier)" ctest --preset quick --test-dir "$builddir" -j2   # test_e2e failed one run in three at -j8
else
    step "testing (every test)" ctest --preset full --test-dir "$builddir" -j2
fi
tail -n 3 "$log"
if [ -n "$testroot" ]; then rm -rf -- "$testroot"; fi
if [ "$clean" -eq 1 ]; then echo "$tier $key" >>"$record"; fi
echo "verify: passed ($tier)"
