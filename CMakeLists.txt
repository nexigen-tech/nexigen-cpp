cmake_minimum_required(VERSION 3.25)
project(nexigen-cpp VERSION 0.1.0 LANGUAGES CXX)
# Строгий стандарт C++23
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Генерируем compile_commands.json (нужен для умного автодополнения в IDE и для OpenCode)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Подключаем наши скрипты из папки cmake/
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)
include(Optimizations)
include(Sanitizers)
include(Format)
include(Complexity)
include(LatencyBenchmarks)
# speedup-validation-loop 1.4 (design D5): прозрачный компайл-кэш, когда
# ccache лежит на PATH; отсутствие — no-op (установка не требуется).
# Экспорт безопасен: CMAKE_*_COMPILER_LAUNCHER — переменная build-tree,
# в nexigenConfig.cmake не попадает.
find_program(NEXIGEN_CCACHE_PROGRAM NAMES ccache)
if(NEXIGEN_CCACHE_PROGRAM)
    set(CMAKE_CXX_COMPILER_LAUNCHER "${NEXIGEN_CCACHE_PROGRAM}")
    set(CMAKE_C_COMPILER_LAUNCHER "${NEXIGEN_CCACHE_PROGRAM}")
    message(STATUS "🧰 compile cache: ccache (${NEXIGEN_CCACHE_PROGRAM})")
else()
    message(STATUS "🧰 compile cache: ccache not on PATH (conda install -c conda-forge ccache)")
endif()

# Опция покрытия: инструментирует ВСЕ цели и добавляет target `coverage`.
option(NEXIGEN_ENABLE_COVERAGE "Instrument the build with GCC/Clang --coverage" OFF)
# Coverage thresholds live in one ratchet file (change quality-9-5, design D1).
# CMakeLists.txt, CI and the prose all read this file; none of them repeats a
# number. `cmake/check_ratchet.py` validates the format and rejects a decrease
# that is not backed by an ADR.
set(NEXIGEN_COVERAGE_RATCHET "${CMAKE_CURRENT_SOURCE_DIR}/quality/ratchet.tsv"
    CACHE FILEPATH "Single quality-threshold ratchet read by the coverage target")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${NEXIGEN_COVERAGE_RATCHET}")

# Test-only cold-path fault injection (Debug/coverage CI). The checks compile
# to constant false in production builds.
option(NEXIGEN_ENABLE_FAULT_INJECTION
    "Enable test-only fault injection hooks for cold-path syscalls" OFF)

# libFuzzer harnesses are Clang-only and not part of the default build.
option(NEXIGEN_BUILD_FUZZERS "Build libFuzzer harnesses (Clang only)" OFF)

# ns-class latency gates are meaningful only on dedicated hardware. Shared CI
# runners and containers cannot guarantee the 20 ns budget, so Release CI can
# turn the gates off while still exercising optimized code.
option(NEXIGEN_STRICT_LATENCY_TESTS
    "Enable ns-class latency gates in Release/RelWithDebInfo tests" ON)

# Portable distributions must not assume the build host's instruction set.
# The default keeps the native tuning used on dedicated HIL hardware.
option(NEXIGEN_NATIVE_ARCH
    "Use -march=native/-mtune=native in Release/RelWithDebInfo builds" ON)

# nexigen::com — SOA over iceoryx2 (change add-com-module). The dependency is
# Rust-based (cargo -> iceoryx2-ffi-c -> iceoryx2-bb-cxx -> iceoryx2-cxx), so
# the module and the whole Rust build chain sit behind this gate; OFF keeps
# every other target free of any Rust reference.
option(NEXIGEN_ENABLE_COM
    "Build nexigen::com (SOA over iceoryx2; requires the Rust toolchain)" OFF)

if(NEXIGEN_ENABLE_COVERAGE AND (NEXIGEN_ENABLE_ASAN OR NEXIGEN_ENABLE_TSAN))
    message(FATAL_ERROR "❌ Coverage cannot be combined with ASan/TSan in one build.")
endif()

# Создаем единую интерфейсную цель с правилами компиляции
add_library(nexigen_options INTERFACE)
include(GNUInstallDirs)

# Применяем функции из наших скриптов
nexigen_set_warnings(nexigen_options)
nexigen_set_optimizations(nexigen_options)
nexigen_set_sanitizers(nexigen_options)

if(NEXIGEN_ENABLE_COVERAGE)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "❌ NEXIGEN_ENABLE_COVERAGE requires GCC or Clang.")
    endif()
    message(STATUS "📊 Coverage instrumentation enabled (--coverage)")
    target_compile_options(nexigen_options INTERFACE --coverage)
    target_link_options(nexigen_options INTERFACE --coverage)
    # Forked execution manager children flush gcov counters before `_exit()`/`execvp()`.
    target_compile_definitions(nexigen_options INTERFACE
        NEXIGEN_ENABLE_COVERAGE=1)
endif()

if(NEXIGEN_ENABLE_FAULT_INJECTION)
    message(STATUS "🧪 Cold-path fault injection enabled")
    target_compile_definitions(nexigen_options INTERFACE
        NEXIGEN_ENABLE_FAULT_INJECTION=1)
endif()

# Настраиваем пути к заголовочным файлам
target_include_directories(nexigen_options INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

# =============================================================================
# nlohmann::json — vocabularies to_json/from_json для enum-контрактов
# (design D1 change add-serialization-and-wait-free-logging). Мандат 12
# (openspec/config.yaml): только nlohmann/json ровно v3.12.0 — системный
# пакет принимается лишь при EXACT-совпадении версии, любая другая версия
# уходит в закреплённый FetchContent-архив.
# JSON_NOEXCEPTION=1 определяется PUBLIC (INTERFACE): каждый consumer-TU
# обязан инклудить <nlohmann/json.hpp> при -fno-exceptions, иначе заголовки
# генерируют try/catch и падают на строгом флаге.
# =============================================================================
find_package(nlohmann_json 3.12.0 EXACT QUIET)
if(NOT nlohmann_json_FOUND)
    include(FetchContent)
    set(JSON_BuildTests OFF CACHE INTERNAL "")
    set(JSON_Install OFF CACHE INTERNAL "")
    FetchContent_Declare(nlohmann_json
        SYSTEM
        URL https://github.com/nlohmann/json/archive/refs/tags/v3.12.0.tar.gz
        URL_HASH SHA256=4b92eb0c06d10683f7447ce9406cb97cd4b453be18d7279320f7b2f025c10187)
    FetchContent_MakeAvailable(nlohmann_json)
endif()

# =============================================================================
# iceoryx2 — zero-copy IPC backend for nexigen::com (change add-com-module).
# Пин: коммит b0660b5b3574d3cc18911f3c115e270630120b75. В репозитории нет
# тегов и GitHub-релизов; этот коммит — main на версии 0.10.999-dev, сразу
# после стабильного 0.10.0 (crates.io, 2026-09-18). Сборка вызывает cargo
# (Rust) — поэтому всё за гейтом NEXIGEN_ENABLE_COM.
# =============================================================================
if(NEXIGEN_ENABLE_COM)
    include(FetchContent)
    # Мандат проекта — std::expected: переводим биндинг с iox2-expected на
    # стандартный. Примеры/тесты iceoryx2 не собираем (BUILD_EXAMPLES OFF по
    # умолчанию — фиксируем явно).
    set(IOX2_BB_CXX_CONFIG_USE_STD_EXPECTED ON CACHE BOOL "" FORCE)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(iceoryx2
        SYSTEM
        GIT_REPOSITORY https://github.com/ekxide/iceoryx2.git
        GIT_TAG b0660b5b3574d3cc18911f3c115e270630120b75
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(iceoryx2)
endif()

# =============================================================================
# Modules: one file per module (change module-surface, design D4). Each
# src/<module>/CMakeLists.txt owns its target, sources, header file sets,
# links, definitions and PCH; the root only orchestrates.
# =============================================================================
include(Pch)

find_package(Threads REQUIRED)
add_subdirectory(src/core)
add_subdirectory(src/runtime)
add_subdirectory(src/wire)
add_subdirectory(src/chrono)
add_subdirectory(src/contracts)
add_subdirectory(src/diagnostics)
add_subdirectory(src/logging)
add_subdirectory(src/metrics)
add_subdirectory(src/tracing)
add_subdirectory(src/recorder)
add_subdirectory(src/app)
add_subdirectory(src/exec)
add_subdirectory(src/hw/can)
add_subdirectory(src/hub)
add_subdirectory(src/canopen)
add_subdirectory(src/canopen/observability)

if(NEXIGEN_ENABLE_COM)
    add_subdirectory(src/com)
    add_subdirectory(src/phm)
    add_subdirectory(src/sm)
    add_subdirectory(src/synchro)
    add_subdirectory(src/logging/com)
    add_subdirectory(src/metrics/com)
    add_subdirectory(src/tracing/com)
    add_subdirectory(src/recorder/com)
    add_subdirectory(src/hw/can/com)
    add_subdirectory(src/exec/state_client)
    add_subdirectory(src/exec/control)
endif()

# =============================================================================
# Опции сборки: юнит-тесты и runnable-примеры (включены по умолчанию).
# enable_testing() поднимаем на уровень обеих веток: ctest должен видеть
# примеры даже при -DNEXIGEN_BUILD_TESTS=OFF.
# =============================================================================
option(NEXIGEN_BUILD_TESTS "Build nexigen unit tests" ON)
option(NEXIGEN_BUILD_EXAMPLES "Build nexigen runnable examples" ON)
option(NEXIGEN_BUILD_TOOLS "Build nexigen command-line tools" ON)
# Realtime log viewer (change add-realtime-log-viewer): Linux-only GUI tool
# over the live LogFrame service. Requires NEXIGEN_ENABLE_COM because the
# capture backend is a com::Subscriber.
option(NEXIGEN_BUILD_LOGVIEW "Build the nexigen-logview realtime log viewer" OFF)
option(NEXIGEN_LOGVIEW_GUI
    "Build the nexigen-logview GLFW/ImGui window (needs X11/OpenGL development packages)"
    ON)
if(NEXIGEN_BUILD_LOGVIEW AND NOT NEXIGEN_ENABLE_COM)
    message(FATAL_ERROR "❌ NEXIGEN_BUILD_LOGVIEW requires NEXIGEN_ENABLE_COM=ON.")
endif()
if(NEXIGEN_BUILD_LOGVIEW AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "❌ NEXIGEN_BUILD_LOGVIEW is supported on Linux only.")
endif()

# Realtime CAN/CAN-FD viewer (change add-can-monitor-view): Linux-only GUI tool
# over the existing nexigen/hw/can services. Read-only; the capture backend is a
# com::EventConsumerSet, so NEXIGEN_ENABLE_COM=ON is required.
option(NEXIGEN_BUILD_CANVIEW "Build the nexigen-canview realtime CAN monitor" OFF)
option(NEXIGEN_CANVIEW_GUI
    "Build the nexigen-canview GLFW/ImGui window (needs X11/OpenGL development packages)"
    ON)
if(NEXIGEN_BUILD_CANVIEW AND NOT NEXIGEN_ENABLE_COM)
    message(FATAL_ERROR "❌ NEXIGEN_BUILD_CANVIEW requires NEXIGEN_ENABLE_COM=ON.")
endif()
if(NEXIGEN_BUILD_CANVIEW AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "❌ NEXIGEN_BUILD_CANVIEW is supported on Linux only.")
endif()

# Realtime named video viewer (change video-streams): Linux-only GUI tool over
# per-stream `Video/<name>` services. Requires COM for the capture backend.
option(NEXIGEN_BUILD_VIDEOVIEW "Build the nexigen-videoview realtime video viewer" OFF)
option(NEXIGEN_VIDEOVIEW_GUI
    "Build the nexigen-videoview GLFW/ImGui window (needs X11/OpenGL development packages)"
    ON)
if(NEXIGEN_BUILD_VIDEOVIEW AND NOT NEXIGEN_ENABLE_COM)
    message(FATAL_ERROR "❌ NEXIGEN_BUILD_VIDEOVIEW requires NEXIGEN_ENABLE_COM=ON.")
endif()
if(NEXIGEN_BUILD_VIDEOVIEW AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "❌ NEXIGEN_BUILD_VIDEOVIEW is supported on Linux only.")
endif()

# Shared ImGui/GLFW/ImPlot targets: fetched once for every GUI tool that is
# enabled. Headless builds never reach this block.
if((NEXIGEN_BUILD_LOGVIEW AND NEXIGEN_LOGVIEW_GUI)
   OR (NEXIGEN_BUILD_CANVIEW AND NEXIGEN_CANVIEW_GUI)
   OR (NEXIGEN_BUILD_VIDEOVIEW AND NEXIGEN_VIDEOVIEW_GUI))
    include(GuiDependencies)
endif()

option(NEXIGEN_ENABLE_MCAP "Build MCAP output support for nexigen-export" OFF)
option(NEXIGEN_BUILD_STORAGE_BENCHMARKS
    "Build the opt-in recorder storage-format benchmarks (MCAP vs .nxrec)" OFF)

if(NEXIGEN_BUILD_TESTS OR NEXIGEN_BUILD_EXAMPLES OR NEXIGEN_BUILD_LOGVIEW
   OR NEXIGEN_BUILD_CANVIEW OR NEXIGEN_BUILD_VIDEOVIEW)
    enable_testing()
endif()

include(Quarantine)
add_subdirectory(tools/can-support)
if(NEXIGEN_BUILD_TESTS)
    add_subdirectory(tests)
endif()

if(NEXIGEN_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(NEXIGEN_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

if(NEXIGEN_BUILD_STORAGE_BENCHMARKS)
    add_subdirectory(benchmarks/recorder)
endif()
nexigen_add_latency_benchmarks()
include(Coverage)
include(Fuzzers)

# =============================================================================
# Install, export and package configuration.
#
# The export set exposes the in-tree alias names (nexigen::core, ...) and keeps
# build-only flags out of consumer targets: nexigen_options is attached through
# $<BUILD_INTERFACE:...>, so the installed nexigen::core carries only
# cxx_std_23, JSON_NOEXCEPTION and the public platform definitions.
# =============================================================================
include(CMakePackageConfigHelpers)

set(NEXIGEN_EXPORT_TARGETS
    nexigen_core nexigen_runtime
    nexigen_chrono
    nexigen_logging
    nexigen_metrics
    nexigen_tracing
    nexigen_diagnostics
    nexigen_contracts
    nexigen_app
    nexigen_exec nexigen_exec_manifest nexigen_exec_supervision nexigen_exec_state_control
    nexigen_hub
    nexigen_recorder nexigen_wire
    nexigen_hw_can
    nexigen_canopen nexigen_canopen_decode nexigen_canopen_observability)
if(NEXIGEN_ENABLE_COM)
    list(APPEND NEXIGEN_EXPORT_TARGETS nexigen_com nexigen_phm nexigen_sm nexigen_synchro
         nexigen_hw_can_com nexigen_recorder_com nexigen_logging_com
         nexigen_metrics_com nexigen_tracing_com nexigen_state_client
         nexigen_exec_control)
endif()

set_target_properties(nexigen_core        PROPERTIES EXPORT_NAME core)
set_target_properties(nexigen_runtime     PROPERTIES EXPORT_NAME runtime)
set_target_properties(nexigen_chrono      PROPERTIES EXPORT_NAME chrono)
set_target_properties(nexigen_logging     PROPERTIES EXPORT_NAME logging)
set_target_properties(nexigen_metrics     PROPERTIES EXPORT_NAME metrics)
set_target_properties(nexigen_tracing     PROPERTIES EXPORT_NAME tracing)
set_target_properties(nexigen_diagnostics PROPERTIES EXPORT_NAME diagnostics)
set_target_properties(nexigen_contracts PROPERTIES EXPORT_NAME contracts)
set_target_properties(nexigen_app         PROPERTIES EXPORT_NAME app)
set_target_properties(nexigen_exec      PROPERTIES EXPORT_NAME exec)
set_target_properties(nexigen_exec_manifest PROPERTIES EXPORT_NAME exec_manifest)
set_target_properties(nexigen_exec_supervision PROPERTIES EXPORT_NAME exec_supervision)
set_target_properties(nexigen_exec_state_control PROPERTIES EXPORT_NAME exec_state_control)
set_target_properties(nexigen_hub         PROPERTIES EXPORT_NAME hub)
set_target_properties(nexigen_recorder    PROPERTIES EXPORT_NAME recorder)
set_target_properties(nexigen_wire        PROPERTIES EXPORT_NAME wire)
set_target_properties(nexigen_hw_can      PROPERTIES EXPORT_NAME hw_can)
set_target_properties(nexigen_canopen     PROPERTIES EXPORT_NAME canopen)
set_target_properties(nexigen_canopen_decode PROPERTIES EXPORT_NAME canopen::decode)
set_target_properties(nexigen_canopen_observability PROPERTIES EXPORT_NAME canopen_observability)
if(NEXIGEN_ENABLE_COM)
    set_target_properties(nexigen_com     PROPERTIES EXPORT_NAME com)
    set_target_properties(nexigen_phm     PROPERTIES EXPORT_NAME phm)
    set_target_properties(nexigen_sm      PROPERTIES EXPORT_NAME sm)
    set_target_properties(nexigen_synchro PROPERTIES EXPORT_NAME synchro)
    set_target_properties(nexigen_hw_can_com PROPERTIES EXPORT_NAME hw_can_com)
    set_target_properties(nexigen_recorder_com PROPERTIES EXPORT_NAME recorder_com)
    set_target_properties(nexigen_logging_com PROPERTIES EXPORT_NAME logging_com)
    set_target_properties(nexigen_metrics_com PROPERTIES EXPORT_NAME metrics_com)
    set_target_properties(nexigen_tracing_com PROPERTIES EXPORT_NAME tracing_com)
    set_target_properties(nexigen_state_client PROPERTIES EXPORT_NAME state_client)
    set_target_properties(nexigen_exec_control PROPERTIES EXPORT_NAME exec_control)
endif()

# Definitions support (custom-policy-definitions, decompose-exec, app-compile-surface-wave2,
# metrics-meter-compile-surface): nine installed support headers. TelemetryCore, COM-free
# policy support and the metrics meter definitions support install in both COM modes;
# application/Iceoryx2 support is COM-only.
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/include/nexigen/app/detail/telemetry_core_impl.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/nexigen/app/detail/policies_impl.hpp" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/nexigen/app/detail")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/include/nexigen/metrics/detail/meter_impl.hpp" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/nexigen/metrics/detail")
if(NEXIGEN_ENABLE_COM)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/include/nexigen/app/detail/application_impl.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/nexigen/app/detail/application_impl_definitions.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/nexigen/app/detail/application_impl_state.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/nexigen/app/detail/application_instruments_definitions.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/nexigen/app/detail/application_supervision.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/nexigen/app/detail/iceoryx2_policy_impl.hpp" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/nexigen/app/detail")
endif()
# The installed header tree is the public FILE_SET HEADERS (change
# module-surface, design D6) plus the definitions-support headers above; other
# private file sets and internal sources stay out without a PATTERN hack.
install(TARGETS ${NEXIGEN_EXPORT_TARGETS}
        EXPORT nexigenTargets
        FILE_SET HEADERS DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")

install(EXPORT nexigenTargets
        FILE nexigenTargets.cmake
        NAMESPACE nexigen::
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/nexigen")

# The exported COM targets borrow iceoryx2-cxx::static-lib-cxx. Resolve it in
# the installed package when this build exported COM (change split-application
# packaging verification); COM-free packages leave the substitution empty.
if(NEXIGEN_ENABLE_COM)
    set(NEXIGEN_CONFIG_COM_DEPENDENCY "find_dependency(iceoryx2-cxx)")
else()
    set(NEXIGEN_CONFIG_COM_DEPENDENCY "")
endif()
configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/nexigenConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/nexigenConfig.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/nexigen")

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/nexigenConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY SameMinorVersion)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/nexigenConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/nexigenConfigVersion.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/nexigen")
# Configure-equivalence fixture (change module-surface, task 3.1): when the
# variable names a file, dump every library target's sources, include dirs,
# defines, options, links and PCH for the per-module split to compare against.
set(NEXIGEN_CONFIGURE_BASELINE "" CACHE FILEPATH
    "Write the configured library targets to this file (module-surface fixture)")
include(ConfigureBaseline)
# Every configure leaves the current target properties in the build tree so
# `nexigen_configure_equivalence` can compare them with the committed fixture.
nexigen_write_configure_baseline("${CMAKE_BINARY_DIR}/configure-current.tsv")
if(NEXIGEN_CONFIGURE_BASELINE)
    nexigen_write_configure_baseline("${NEXIGEN_CONFIGURE_BASELINE}")
endif()
message(STATUS "⚡ nexigen-cpp configured [Build type: ${CMAKE_BUILD_TYPE}]")
