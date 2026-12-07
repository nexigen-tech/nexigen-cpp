#!/usr/bin/env bash
# Compare exported symbols of two revisions with abidiff (change quality-9-5, D11).
#
# Usage:
#   scripts/run-abi-check.sh <base-ref> <candidate-ref> [work-dir] [output]
#
# Both revisions are built with BUILD_SHARED_LIBS=ON; every shared library
# present in both trees is compared. A removed or changed symbol is recorded in
# the output report and makes the script exit non-zero.
set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BASE_REF="${1:?usage: run-abi-check.sh <base-ref> <candidate-ref> [work-dir] [output]}"
NEW_REF="${2:?usage: run-abi-check.sh <base-ref> <candidate-ref> [work-dir] [output]}"
WORK="${3:-$ROOT/build-abi}"
OUTPUT="${4:-$ROOT/quality/abi-report.txt}"

command -v abidiff >/dev/null 2>&1 || {
    echo "abi: abidiff not found (install abigail-tools)" >&2
    exit 2
}

mkdir -p "$WORK" "$(dirname "$OUTPUT")"
cd "$ROOT" || exit 1

base_dir="$WORK/base"
new_dir="$WORK/candidate"
rm -rf "$base_dir" "$new_dir"
git worktree add --detach "$base_dir" "$BASE_REF" >/dev/null
git worktree add --detach "$new_dir" "$NEW_REF" >/dev/null
trap 'git worktree remove --force "$base_dir" >/dev/null 2>&1; git worktree remove --force "$new_dir" >/dev/null 2>&1' EXIT

for tree in "$base_dir" "$new_dir"; do
    cmake -S "$tree" -B "$tree/build" -G Ninja \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo \
        -DBUILD_SHARED_LIBS=ON \
        -DNEXIGEN_BUILD_TESTS=OFF \
        -DNEXIGEN_BUILD_TOOLS=OFF \
        -DNEXIGEN_BUILD_EXAMPLES=OFF \
        -DNEXIGEN_ENABLE_COM=OFF >"$tree/configure.log" 2>&1 || {
        echo "abi: configure failed for $tree" >&2
        exit 1
    }
    cmake --build "$tree/build" --parallel 2 >"$tree/build.log" 2>&1 || {
        echo "abi: build failed for $tree" >&2
        exit 1
    }
done

: > "$OUTPUT"
failed=0
while IFS= read -r old_lib; do
    name="$(basename "$old_lib")"
    new_lib="$(find "$new_dir/build" -name "$name" -type f | head -1)"
    if [ -z "$new_lib" ]; then
        echo "removed library: $name" >> "$OUTPUT"
        failed=1
        continue
    fi
    if ! abidiff --no-added-syms "$old_lib" "$new_lib" >> "$OUTPUT" 2>&1; then
        echo "ABI break: $name" >> "$OUTPUT"
        failed=1
    fi
done < <(find "$base_dir/build" -name 'libnexigen_*.so' -type f | sort)

if [ "$failed" -eq 0 ]; then
    echo "no ABI changes" >> "$OUTPUT"
fi
echo "abi: report written to $OUTPUT"
exit "$failed"
