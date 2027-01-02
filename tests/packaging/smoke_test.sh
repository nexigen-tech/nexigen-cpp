#!/usr/bin/env bash
# Install nexigen into a scratch prefix and build the standalone consumer
# against the installed CMake package (no in-tree targets, no add_subdirectory).
#
# It also checks the packaged public surface (spec packaging, ADR 0051): the
# definitions-support rows allowed for the COM mode are read from
# cmake/definitions-support.tsv and are the only installed detail/ headers, no
# source file is installed under include/, the installed public header count
# equals the non-detail source count per module, and every installed public
# header compiles as the only project include of its own translation unit.
set -euo pipefail

BUILD_DIR="${1:?usage: smoke_test.sh <build-dir> [prefix]}"
PREFIX="${2:-}"
BUILD_DIR="$(cd "$BUILD_DIR" && pwd)"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SOURCE_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"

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

fail() {
    echo "smoke_test: $*" >&2
    exit 1
}

cmake --install "$BUILD_DIR" --prefix "$PREFIX"

# @scenario packaging#Archives are installed
# Every module archive built under src/ and the two names the scenario calls
# out explicitly must exist in the installed lib directory.
missing_archives=""
while IFS= read -r archive; do
    name="$(basename "$archive")"
    [[ -f "$PREFIX/lib/$name" ]] || missing_archives+=" $name"
done < <(find "$BUILD_DIR/src" -name 'libnexigen_*.a' -type f)
for required in libnexigen_core.a libnexigen_runtime.a; do
    [[ -f "$PREFIX/lib/$required" ]] || missing_archives+=" $required"
done
if [[ -n "$missing_archives" ]]; then
    fail "module archive(s) missing from $PREFIX/lib:$missing_archives"
fi

# Packaging consumers must not need an external iceoryx2 CMake package; the
# installed nexigen package resolves its bundled private backend itself.
EXTRA_CMAKE_ARGS=("-DCMAKE_DISABLE_FIND_PACKAGE_iceoryx2-cxx=ON")
PREFIX_PATH="$PREFIX"
if [[ -n "${NEXIGEN_EXTRA_PREFIX:-}" ]]; then
    PREFIX_PATH="$PREFIX;${NEXIGEN_EXTRA_PREFIX}"
fi
# The vendored nlohmann/json v3.12.0 is configured with JSON_Install=OFF, so the
# build tree has no importable package. Publish it in the prefix the way a
# consumer would see it: copy its headers into <prefix>/include and write a
# scratch config there, so the consumer and the public-header build resolve
# `find_dependency(nlohmann_json 3.12.0 EXACT)` from the installed tree.
NLOHMANN_SRC="$BUILD_DIR/_deps/nlohmann_json-src"
if [[ -d "$NLOHMANN_SRC/include/nlohmann" ]]; then
    mkdir -p "$PREFIX/include"
    cp -R "$NLOHMANN_SRC/include/nlohmann" "$PREFIX/include/"
    NLOHMANN_DIR="$PREFIX/lib/cmake/nlohmann_json"
    mkdir -p "$NLOHMANN_DIR"
    cat > "$NLOHMANN_DIR/nlohmann_jsonConfig.cmake" <<EOF
# Scratch package config for tests/packaging/smoke_test.sh: the vendored
# nlohmann/json v3.12.0 headers, copied into the prefix the FetchContent build
# does not install.
if(NOT TARGET nlohmann_json::nlohmann_json)
    add_library(nlohmann_json::nlohmann_json INTERFACE IMPORTED)
    set_target_properties(nlohmann_json::nlohmann_json PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "$PREFIX/include")
endif()
EOF
    cat > "$NLOHMANN_DIR/nlohmann_jsonConfigVersion.cmake" <<'EOF'
set(PACKAGE_VERSION "3.12.0")
set(PACKAGE_VERSION_COMPATIBLE TRUE)
set(PACKAGE_VERSION_EXACT TRUE)
EOF
fi

# The COM configuration also installs the COM-gated support headers and
# adapters; read it before the install checks.
COM_BUILD=OFF
COM_BACKEND="binary"
if grep -q '^NEXIGEN_ENABLE_COM:BOOL=ON' "$BUILD_DIR/CMakeCache.txt"; then
    COM_BUILD=ON
    COM_BACKEND="$(sed -n 's/^NEXIGEN_COM_BACKEND:STRING=//p' "$BUILD_DIR/CMakeCache.txt" | head -1)"
    COM_BACKEND="${COM_BACKEND:-iceoryx2}"
fi
TOOLS_BUILD=OFF
if grep -q '^NEXIGEN_BUILD_TOOLS:BOOL=ON' "$BUILD_DIR/CMakeCache.txt"; then
    TOOLS_BUILD=ON
fi

# Backend/private-link checks (change com-transport-backend-seam; change
# bundle-iceoryx2-private-config): the default iceoryx2 COM package is
# self-contained from its own install prefix with the two bundled private
# archives and license/notice files, no find_dependency(iceoryx2-cxx), and no
# public iceoryx2 headers, shared libraries or CMake package files. The stub
# package stays free of every iceoryx2 artifact and target. No public interface
# leaks iceoryx2 include paths or compile definitions.
if [[ "$COM_BUILD" == "ON" ]]; then
    NEXIGEN_CONFIG_FILE="$PREFIX/lib/cmake/nexigen/nexigenConfig.cmake"
    [[ -f "$NEXIGEN_CONFIG_FILE" ]] || fail "installed nexigenConfig.cmake is missing"
    NEXIGEN_TARGETS_FILE="$PREFIX/lib/cmake/nexigen/nexigenTargets.cmake"
    [[ -f "$NEXIGEN_TARGETS_FILE" ]] || fail "installed nexigenTargets.cmake is missing"
    if [[ "$COM_BACKEND" == "iceoryx2" ]]; then
        # @scenario com/transport-backend#Iceoryx2 package links without an external iceoryx2 package
        # @scenario packaging#COM consumer needs no iceoryx2 package
        if grep -q 'find_dependency(iceoryx2-cxx)' "$NEXIGEN_CONFIG_FILE"; then
            fail "iceoryx2 COM package still calls find_dependency(iceoryx2-cxx)"
        fi
        grep -q 'nexigen::_com_backend_iceoryx2' "$NEXIGEN_CONFIG_FILE" || \
            fail "iceoryx2 COM package omits the private bundled backend target"
        # @scenario packaging#Bundled archives and notices are installed
        for bundled in \
            "$PREFIX/lib/nexigen/private/libiceoryx2_cxx.a" \
            "$PREFIX/lib/nexigen/private/libiceoryx2_ffi_c.a"; do
            [[ -f "$bundled" ]] || fail "bundled private iceoryx2 archive is missing: $bundled"
        done
        for doc_component in "" "/c" "/cxx"; do
            for doc_file in LICENSE-APACHE LICENSE-MIT NOTICE.md; do
                doc_path="$PREFIX/share/doc/nexigen/third-party/iceoryx2${doc_component}/$doc_file"
                [[ -f "$doc_path" ]] || fail "iceoryx2 license/notice is missing: $doc_path"
            done
        done
        # @scenario packaging#Public iceoryx2 artifacts are not installed
        public_iceoryx2="$(find "$PREFIX" \
            \( -path "$PREFIX/lib/nexigen/private" \
               -o -path "$PREFIX/share/doc/nexigen/third-party/iceoryx2" \) -prune \
            -o \( -name '*iceoryx2*' -o -name '*iox2*' \) -print)"
        if [[ -n "$public_iceoryx2" ]]; then
            printf '%s\n' "$public_iceoryx2" | head -5 >&2
            fail "public iceoryx2 artifacts were installed in the nexigen prefix"
        fi
        if find "$PREFIX/lib" -name 'libiceoryx2_*.so*' -print | grep -q .; then
            fail "public iceoryx2 shared library was installed"
        fi
        if find "$PREFIX" \( -name 'iceoryx2-*Config.cmake' -o -name 'iceoryx2-cmake-modules' \) \
                -print | grep -q .; then
            fail "public iceoryx2 CMake package file was installed"
        fi
    elif [[ "$COM_BACKEND" == "stub" ]]; then
        # @scenario com/transport-backend#Stub package stays iceoryx2-free
        # @scenario packaging#Stub package remains free of iceoryx2 package resolution
        # @scenario packaging#Stub package bundles no iceoryx2 artifacts
        if grep -qE 'iceoryx2-cxx|nexigen::_com_backend_iceoryx2|libiceoryx2_' \
                "$NEXIGEN_CONFIG_FILE"; then
            fail "stub COM package references iceoryx2 dependencies or private backend"
        fi
        if find "$PREFIX" \( -name '*iceoryx2*' -o -name '*iox2*' \) \
                -print | grep -q .; then
            fail "stub COM package installed iceoryx2 artifacts"
        fi
    else
        fail "unexpected NEXIGEN_COM_BACKEND in cache: $COM_BACKEND"
    fi
    if grep -nE 'INTERFACE_(INCLUDE_DIRECTORIES|COMPILE_DEFINITIONS|COMPILE_OPTIONS)[^\n]*(iox2|iceoryx2)' \
            "$NEXIGEN_TARGETS_FILE" >/dev/null; then
        fail "exported target interface leaks iceoryx2 include paths or definitions"
    fi
fi

# @scenario packaging#Tools are installed
if [[ "$TOOLS_BUILD" == "ON" ]]; then
    [[ -x "$PREFIX/bin/nexigen-export" ]] || \
        fail "tool is missing or not executable: $PREFIX/bin/nexigen-export"
    if [[ "$COM_BUILD" == "ON" ]]; then
        for tool in nexigen-exec nexigen-phmd nexigen-sm; do
            [[ -x "$PREFIX/bin/$tool" ]] || \
                fail "tool is missing or not executable: $PREFIX/bin/$tool"
        done
    else
        for tool in nexigen-exec nexigen-recd nexigen-chronod nexigen-sm nexigen-phmd; do
            if [[ -e "$PREFIX/bin/$tool" ]]; then
                fail "COM-only tool was installed in COM-free package: $PREFIX/bin/$tool"
            fi
        done
    fi
else
    for tool in nexigen-export nexigen-exec nexigen-recd nexigen-chronod nexigen-sm nexigen-phmd; do
        if [[ -e "$PREFIX/bin/$tool" ]]; then
            fail "tool was installed although NEXIGEN_BUILD_TOOLS=OFF: $PREFIX/bin/$tool"
        fi
    done
fi
# Scenario: installed package, tools and headers omit the retired hub.
if [[ -e "$PREFIX/bin/nexigen-hub" ]]; then
    fail "retired nexigen-hub binary was installed: $PREFIX/bin/nexigen-hub"
fi

# @scenario packaging#Detail headers are not installed
# Only the definitions-support registry rows allowed for the COM mode are
# installed under detail/ (ADR 0051). The TSV is parsed with Bash/awk only:
# packaging contexts do not assume Python.
DEFINITIONS_SUPPORT_TSV="$SOURCE_DIR/cmake/definitions-support.tsv"
[[ -f "$DEFINITIONS_SUPPORT_TSV" ]] || fail "definitions-support manifest is missing: $DEFINITIONS_SUPPORT_TSV"
declare -A ALLOWED_SUPPORT=()
declare -A FORBIDDEN_SUPPORT=()
support_both=0
support_com_only=0
while IFS=$'\t' read -r header mode owner adr reason extra; do
    [[ -z "${header:-}" ]] && continue
    [[ "$header" == \#* ]] && continue
    [[ -n "${extra:-}" || -z "${owner:-}" || -z "${adr:-}" || -z "${reason:-}" ]] && \
        fail "malformed definitions-support row: $header"
    [[ "$header" =~ ^nexigen/[^/]+/detail/.+\.hpp$ ]] || \
        fail "malformed definitions-support header path: $header"
    case "$mode" in
        both)
            ALLOWED_SUPPORT["$header"]=1
            support_both=$((support_both + 1))
            ;;
        com_only)
            if [[ "$COM_BUILD" == "ON" ]]; then
                ALLOWED_SUPPORT["$header"]=1
            else
                FORBIDDEN_SUPPORT["$header"]=1
            fi
            support_com_only=$((support_com_only + 1))
            ;;
        *)
            fail "unknown definitions-support com_mode '$mode' for $header"
            ;;
    esac
done < "$DEFINITIONS_SUPPORT_TSV"
(( support_both + support_com_only > 0 )) || \
    fail "definitions-support manifest has no rows"

NEXIGEN_INCLUDE="$PREFIX/include/nexigen"
if [[ -e "$NEXIGEN_INCLUDE/hub" ]]; then
    fail "retired hub headers were installed under nexigen/hub"
fi
if [[ -e "$PREFIX/lib/libnexigen_hub.a" ]]; then
    fail "retired hub archive was installed: $PREFIX/lib/libnexigen_hub.a"
fi
if [[ -f "$PREFIX/lib/cmake/nexigen/nexigenTargets.cmake" ]] && \
   grep -q 'nexigen::hub' "$PREFIX/lib/cmake/nexigen/nexigenTargets.cmake"; then
    fail "retired nexigen::hub export target is present"
fi
unexpected_detail=""
while IFS= read -r installed_detail; do
    rel="${installed_detail#"$PREFIX/include/"}"
    if [[ -n "${ALLOWED_SUPPORT[$rel]:-}" ]]; then
        continue
    fi
    if [[ -n "${FORBIDDEN_SUPPORT[$rel]:-}" ]]; then
        fail "COM-only definitions-support header installed in COM-free package: nexigen/$rel"
    fi
    unexpected_detail+="$installed_detail"$'\n'
done < <(find "$NEXIGEN_INCLUDE" -path '*/detail/*' -type f | sort)
if [[ -n "$unexpected_detail" ]]; then
    printf '%s' "$unexpected_detail" | head -5 >&2
    fail "an undocumented detail/ path was installed under $NEXIGEN_INCLUDE"
fi
for header in "${!ALLOWED_SUPPORT[@]}"; do
    [[ -f "$NEXIGEN_INCLUDE/${header#nexigen/}" ]] || \
        fail "definitions-support header is missing: $header"
done
for header in "${!FORBIDDEN_SUPPORT[@]}"; do
    if [[ -f "$NEXIGEN_INCLUDE/${header#nexigen/}" ]]; then
        fail "COM-only definitions-support header installed in COM-free package: $header"
    fi
done
# @scenario packaging#No source file is installed under include
if find "$PREFIX/include" -type f \( -name '*.cpp' -o -name '*.cc' -o -name '*.c' \) | grep -q .; then
    find "$PREFIX/include" -type f \( -name '*.cpp' -o -name '*.cc' -o -name '*.c' \) | head -5 >&2
    fail "a source file was installed under $PREFIX/include"
fi
# Scenario: no installed header includes a source file (ADR 0022). The source
# tree is checked by cmake/check_header_prints.py; this checks the copies that
# actually reach a consumer.
source_includes=$(grep -rInE \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"][^>"]+\.(cpp|cc|c)[>"]' \
    --include='*.hpp' "$NEXIGEN_INCLUDE" || true)
if [[ -n "$source_includes" ]]; then
    printf '%s\n' "$source_includes" | head -5 >&2
    fail "an installed header includes a source file"
fi

# @scenario packaging#Headers are installed
for required_module in core chrono logging metrics tracing diagnostics app exec; do
    module_dir="$NEXIGEN_INCLUDE/$required_module"
    [[ -d "$module_dir" ]] || \
        fail "required module headers are missing: nexigen/$required_module"
    if ! find "$module_dir" -name '*.hpp' -not -path '*/detail/*' | grep -q .; then
        fail "required module has no installed public headers: nexigen/$required_module"
    fi
done

# The installed public set is complete (per installed module, the installed
# public header count equals the non-detail header count in the source tree). A
# COM-free build omits the COM-gated adapter headers, so there the count is a
# subset; every installed header must still exist in the source public set.
installed_total=$(find "$NEXIGEN_INCLUDE" -name '*.hpp' -not -path '*/detail/*' | wc -l)
source_total=0
for module_dir in "$NEXIGEN_INCLUDE"/*/; do
    module="$(basename "$module_dir")"
    installed=$(find "$module_dir" -name '*.hpp' -not -path '*/detail/*' | wc -l)
    source=$(find "$SOURCE_DIR/include/nexigen/$module" -name '*.hpp' \
        -not -path '*/detail/*' | wc -l)
    if [[ "$COM_BUILD" == "ON" ]]; then
        if [[ "$installed" -ne "$source" ]]; then
            fail "$module: $installed installed header(s), $source public source header(s)"
        fi
    elif [[ "$installed" -gt "$source" ]]; then
        fail "$module: $installed installed header(s) exceed $source public source header(s)"
    fi
    source_total=$((source_total + source))
done
# @scenario com/transport-backend#Public COM headers are identical across backends
while IFS= read -r header; do
    rel="${header#"$NEXIGEN_INCLUDE"/}"
    source_header="$SOURCE_DIR/include/nexigen/$rel"
    [[ -f "$source_header" ]] || fail "installed header has no public source: nexigen/$rel"
    if [[ "$rel" == com/* ]]; then
        cmp -s "$header" "$source_header" || \
            fail "installed COM header differs from its shared source: nexigen/$rel"
        if grep -qE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]iox2|namespace[[:space:]]+iox2([[:space:]]|\{)' \
                "$header"; then
            fail "installed COM header leaks iceoryx2: nexigen/$rel"
        fi
    fi
done < <(find "$NEXIGEN_INCLUDE" -name '*.hpp' -not -path '*/detail/*' | sort)
if [[ "$COM_BUILD" == "ON" && "$installed_total" -ne "$source_total" ]]; then
    fail "installed header count $installed_total != public source count $source_total"
fi

# @scenario packaging#Every installed header compiles on its own
# @scenario quality/detail-privacy#Each installed header compiles alone
# @scenario quality/detail-privacy#A missing include is caught before release
# One TU per installed header, generated from the installed tree and compiled
# against the package.
NEXIGEN_PUBLIC_HEADER_TARGETS="nexigen::core;nexigen::chrono;nexigen::logging;\
nexigen::metrics;nexigen::tracing;nexigen::diagnostics;nexigen::contracts;\
nexigen::app;nexigen::exec;nexigen::recorder;nexigen::wire;nexigen::hw_can;\
nexigen::canopen;nexigen::canopen::decode;nexigen::canopen_observability;nexigen::com;nexigen::phm;\
nexigen::sm;nexigen::synchro;nexigen::hw_can_com;nexigen::recorder_com;\
nexigen::logging_com;nexigen::metrics_com;nexigen::tracing_com;\
nexigen::state_client;nexigen::exec_control;nexigen::recorder_export;\
nexigen::can_tool_common;nexigen::can_tool_cli"
if ! cmake -S "$SCRIPT_DIR/public_headers" -B "$PREFIX/public-headers-build" \
        -G Ninja \
        -DCMAKE_BUILD_TYPE=Debug \
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
        -DCMAKE_PREFIX_PATH="$PREFIX_PATH" \
        -DNEXIGEN_INSTALL_INCLUDE="$PREFIX/include" \
        -DNEXIGEN_PUBLIC_HEADER_TARGETS="$NEXIGEN_PUBLIC_HEADER_TARGETS" \
        "${EXTRA_CMAKE_ARGS[@]}"; then
    fail "configuring the public-header self-containment build failed"
fi
# @scenario wire/can-vocabulary#A moved header compiles standalone
if ! cmake --build "$PREFIX/public-headers-build"; then
    fail "an installed public header does not compile on its own"
fi
if grep -oE -- '(-I|-isystem|-iquote)[^," ]*' "$PREFIX/public-headers-build/compile_commands.json" | \
        grep -Ei 'iox2|iceoryx2' >/dev/null; then
    fail "public-header compile commands contain an iceoryx2 include path"
fi
if grep -oE -- '-D[^," ]*' "$PREFIX/public-headers-build/compile_commands.json" | \
        grep -Ei 'iox2|iceoryx2' >/dev/null; then
    fail "public-header compile commands contain an iceoryx2 compile definition"
fi

# @scenario packaging#External discovery succeeds
CONSUMER_EXTRA_ARGS=()
if [[ "$COM_BUILD" == "ON" && "$COM_BACKEND" == "stub" ]]; then
    CONSUMER_EXTRA_ARGS+=("-DNEXIGEN_EXPECT_STUB=ON")
fi
cmake -S "$SCRIPT_DIR/consumer" -B "$PREFIX/consumer-build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    -DCMAKE_PREFIX_PATH="$PREFIX_PATH" \
    "${CONSUMER_EXTRA_ARGS[@]}" \
    "${EXTRA_CMAKE_ARGS[@]}"

if grep -oE -- '(-I|-isystem|-iquote)[^," ]*' "$PREFIX/consumer-build/compile_commands.json" | \
        grep -Ei 'iox2|iceoryx2' >/dev/null; then
    fail "consumer compile commands contain an iceoryx2 include path"
fi
if grep -oE -- '-D[^," ]*' "$PREFIX/consumer-build/compile_commands.json" | \
        grep -Ei 'iox2|iceoryx2' >/dev/null; then
    fail "consumer compile commands contain an iceoryx2 compile definition"
fi

# @scenario packaging#Incompatible version is rejected
VERSION_CHECK_LOG="$PREFIX/version-check.log"
if cmake -S "$SCRIPT_DIR/version_check" -B "$PREFIX/version-check-build" -G Ninja \
        -DCMAKE_PREFIX_PATH="$PREFIX_PATH" "${EXTRA_CMAKE_ARGS[@]}" \
        >"$VERSION_CHECK_LOG" 2>&1; then
    fail "find_package(nexigen 0.2 CONFIG REQUIRED) unexpectedly succeeded"
fi
if ! grep -q 'nexigen' "$VERSION_CHECK_LOG" || ! grep -q '0\.2' "$VERSION_CHECK_LOG"; then
    cat "$VERSION_CHECK_LOG" >&2
    fail "incompatible-version diagnostic does not name nexigen and requested version 0.2"
fi

# @scenario packaging#Consumer links without manual dependency setup
cmake --build "$PREFIX/consumer-build" --target nexigen_consumer
"$PREFIX/consumer-build/nexigen_consumer"

# Compiled JSON definitions (change json-out-of-line-core, generalised by
# json-out-of-line-modules): the installed header declares the pair and the
# installed module archive defines it.
cmake --build "$PREFIX/consumer-build" --target \
    nexigen_error_code_json_consumer \
    nexigen_exec_json_consumer \
    nexigen_chrono_json_consumer \
    nexigen_canopen_json_consumer \
    nexigen_tracing_json_consumer \
    nexigen_metrics_json_consumer \
    nexigen_app_json_consumer \
    nexigen_contracts_json_consumer \
    nexigen_hw_json_consumer \
    nexigen_recorder_json_consumer \
    nexigen_logging_json_consumer \
    nexigen_core_json_consumer \
    nexigen_runtime_json_consumer \
    nexigen_diagnostics_json_consumer
"$PREFIX/consumer-build/nexigen_error_code_json_consumer"
"$PREFIX/consumer-build/nexigen_exec_json_consumer"
"$PREFIX/consumer-build/nexigen_chrono_json_consumer"
"$PREFIX/consumer-build/nexigen_canopen_json_consumer"
"$PREFIX/consumer-build/nexigen_tracing_json_consumer"
"$PREFIX/consumer-build/nexigen_metrics_json_consumer"
"$PREFIX/consumer-build/nexigen_app_json_consumer"
"$PREFIX/consumer-build/nexigen_contracts_json_consumer"
"$PREFIX/consumer-build/nexigen_hw_json_consumer"
"$PREFIX/consumer-build/nexigen_recorder_json_consumer"
"$PREFIX/consumer-build/nexigen_logging_json_consumer"
"$PREFIX/consumer-build/nexigen_core_json_consumer"
"$PREFIX/consumer-build/nexigen_runtime_json_consumer"
"$PREFIX/consumer-build/nexigen_diagnostics_json_consumer"

cmake --build "$PREFIX/consumer-build" --target nexigen_telemetry_core_custom_consumer
"$PREFIX/consumer-build/nexigen_telemetry_core_custom_consumer"
cmake --build "$PREFIX/consumer-build" --target nexigen_metrics_meter_consumer
"$PREFIX/consumer-build/nexigen_metrics_meter_consumer"
if [[ "$COM_BUILD" == "ON" ]]; then
    cmake --build "$PREFIX/consumer-build" --target nexigen_com_seam_consumer
    "$PREFIX/consumer-build/nexigen_com_seam_consumer"
    cmake --build "$PREFIX/consumer-build"
    "$PREFIX/consumer-build/nexigen_builtin_policy_consumer"
    "$PREFIX/consumer-build/nexigen_custom_policy_consumer"
    if [[ -x "$PREFIX/consumer-build/nexigen_synchro_json_consumer" ]]; then
        "$PREFIX/consumer-build/nexigen_synchro_json_consumer"
    fi
    if [[ -x "$PREFIX/consumer-build/nexigen_phm_json_consumer" ]]; then
        "$PREFIX/consumer-build/nexigen_phm_json_consumer"
    fi
    if [[ -x "$PREFIX/consumer-build/nexigen_sm_json_consumer" ]]; then
        "$PREFIX/consumer-build/nexigen_sm_json_consumer"
    fi
else
    echo "smoke_test: COM-gated consumers skipped (COM off)"
fi

# @scenario packaging#COM-enabled configure builds all five
