#!/usr/bin/env bash
# Build/install isolation contract checks for nexigen-probe.
# @scenario tools/nexigen-probe#Disabled build omits the probe
# @scenario tools/nexigen-probe#Enabled Linux build works without COM
# @scenario tools/nexigen-probe#Non-Linux configuration is rejected
# @scenario tools/nexigen-probe#Install contains only the executable
set -euo pipefail

PROBE_BIN="$1"
SOURCE_ROOT="$2"

test -x "${PROBE_BIN}"
"${PROBE_BIN}" --help >/dev/null

# Default OFF option and Linux-only / tools-required guards in ProbeOptions.cmake.
grep -q 'include(ProbeOptions)' "${SOURCE_ROOT}/CMakeLists.txt"
grep -q 'option(NEXIGEN_BUILD_PROBE "Build nexigen-probe L2 host probe" OFF)' \
    "${SOURCE_ROOT}/cmake/ProbeOptions.cmake"
grep -q 'NEXIGEN_BUILD_PROBE AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux"' \
    "${SOURCE_ROOT}/cmake/ProbeOptions.cmake"
grep -q 'NEXIGEN_BUILD_PROBE AND NOT NEXIGEN_BUILD_TOOLS' \
    "${SOURCE_ROOT}/cmake/ProbeOptions.cmake"
grep -q 'if(NEXIGEN_BUILD_PROBE OR NEXIGEN_BUILD_BRIDGE)' \
    "${SOURCE_ROOT}/CMakeLists.txt"
grep -q 'if(NEXIGEN_BUILD_PROBE)' "${SOURCE_ROOT}/tools/CMakeLists.txt"

# Tool CMake installs only the executable and links no COM/Rust target.
TOOL_CMAKE="${SOURCE_ROOT}/tools/nexigen-probe/CMakeLists.txt"
grep -q 'install(TARGETS nexigen-probe RUNTIME DESTINATION' "${TOOL_CMAKE}"
if grep -q 'FILE_SET\|nexigen_install_headers\|INCLUDES DESTINATION' "${TOOL_CMAKE}"; then
    echo "probe CMake must not install headers" >&2
    exit 1
fi
if grep -q 'nexigen_com\|iceoryx\|cargo' "${TOOL_CMAKE}"; then
    echo "probe CMake must stay COM/Rust-free" >&2
    exit 1
fi

# Shared protocol library is never installed and has no privileged syscalls.
PROTOCOL_CMAKE="${SOURCE_ROOT}/tools/probe-protocol/CMakeLists.txt"
if grep -q 'install(' "${PROTOCOL_CMAKE}"; then
    echo "probe-protocol must not install anything" >&2
    exit 1
fi
if grep -R -q 'perf_event_open\|bpf(\|mount(\|prctl' \
    "${SOURCE_ROOT}/tools/probe-protocol/include" \
    "${SOURCE_ROOT}/tools/probe-protocol/src"; then
    echo "probe-protocol must not contain privileged syscalls" >&2
    exit 1
fi
echo "build_contract_test: ok"
