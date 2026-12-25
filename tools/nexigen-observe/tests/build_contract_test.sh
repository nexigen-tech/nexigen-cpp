#!/usr/bin/env bash
set -euo pipefail
binary="$1"
source_root="$2"
build_dir="${3:-}"
# @scenario tools/nexigen-observe#Tool-local targets build without library headers
# @scenario tools/nexigen-observe#Observer is independent of nexigen-hub
test -x "$binary"
if [ -n "$build_dir" ] && [ -f "$build_dir/CMakeCache.txt" ]; then
    grep -q 'NEXIGEN_BUILD_OBSERVE:BOOL=ON' "$build_dir/CMakeCache.txt"
    if [ -f "$build_dir/build.ninja" ]; then
        targets="$(ninja -C "$build_dir" -t targets all)"
        if ! grep -q 'tools/nexigen-observe/nexigen-observe:' <<<"$targets"; then
            echo 'observe binary target missing' >&2
            exit 1
        fi
    fi
fi
if [ -d "$source_root/include/nexigen/observe" ]; then
    echo 'observe header leaked into installed include tree' >&2
    exit 1
fi
if ! grep -q 'nexigen-observe' "$source_root/tools/CMakeLists.txt"; then
    echo 'tools/CMakeLists.txt does not register nexigen-observe' >&2
    exit 1
fi
