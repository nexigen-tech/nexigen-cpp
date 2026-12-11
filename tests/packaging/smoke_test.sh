#!/usr/bin/env bash
# Install nexigen into a scratch prefix and build the standalone consumer
# against the installed CMake package (no in-tree targets, no add_subdirectory).
set -euo pipefail

BUILD_DIR="${1:?usage: smoke_test.sh <build-dir> [prefix]}"
PREFIX="${2:-}"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

if [[ -z "$PREFIX" ]]; then
    TEST_TMP="${NEXIGEN_TEST_TMPDIR:-/tmp/opencode}"
    mkdir -p "$TEST_TMP"
    PREFIX="$(mktemp -d "$TEST_TMP/nexigen_install_XXXXXX")"
    CLEANUP=1
else
    CLEANUP=0
fi

cleanup() {
    if [[ "$CLEANUP" == "1" ]]; then
        rm -rf "$PREFIX"
    fi
}
trap cleanup EXIT

cmake --install "$BUILD_DIR" --prefix "$PREFIX"
EXTRA_CMAKE_ARGS=()
PREFIX_PATH="$PREFIX"
if [[ -n "${NEXIGEN_EXTRA_PREFIX:-}" ]]; then
    PREFIX_PATH="$PREFIX;${NEXIGEN_EXTRA_PREFIX}"
fi
NLOHMANN_CONFIG="$BUILD_DIR/_deps/nlohmann_json-build/nlohmann_jsonConfig.cmake"
if [[ -f "$NLOHMANN_CONFIG" ]]; then
    EXTRA_CMAKE_ARGS+=("-Dnlohmann_json_DIR=$BUILD_DIR/_deps/nlohmann_json-build")
fi
cmake -S "$SCRIPT_DIR/consumer" -B "$PREFIX/consumer-build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$PREFIX_PATH" \
    "${EXTRA_CMAKE_ARGS[@]}"
cmake --build "$PREFIX/consumer-build"
"$PREFIX/consumer-build/nexigen_consumer"
"$PREFIX/consumer-build/nexigen_builtin_policy_consumer"
"$PREFIX/consumer-build/nexigen_custom_policy_consumer"
