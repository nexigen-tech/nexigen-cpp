# --- Per-config timeouts for the script-based hardware/CAN tests -------------
# Скрипты поднимают по 3-5 процессов и ждут фиксированные окна, поэтому
# инструментированные сборки (ASan/TSan) тратят на старт/join заметно больше
# wall-clock времени. Номинальный бюджет нормальной сборки даёт там ложные
# `***Timeout` (issue .scratch/can-tsan-fault-seed-flake). Масштабируем бюджет
# по конфигурации, не меняя поведение самих тестов.
if(NEXIGEN_ENABLE_TSAN)
    set(NEXIGEN_SCRIPT_TEST_TIMEOUT_SCALE 3)
elseif(NEXIGEN_ENABLE_ASAN)
    set(NEXIGEN_SCRIPT_TEST_TIMEOUT_SCALE 2)
else()
    set(NEXIGEN_SCRIPT_TEST_TIMEOUT_SCALE 1)
endif()

# Backend selection (change com-transport-backend-seam): only the production
# iceoryx2 backend runs the transport-backed runtime suites. The non-production
# stub build builds the libraries, the public-header probe and the seam smoke.
set(NEXIGEN_COM_BACKEND_IS_ICEORYX2 FALSE)
if(NEXIGEN_ENABLE_COM AND NEXIGEN_COM_BACKEND STREQUAL "iceoryx2")
    set(NEXIGEN_COM_BACKEND_IS_ICEORYX2 TRUE)
endif()

# @brief Set TIMEOUT scaled for the current sanitizer configuration.
# @param test_name CTest test name.
# @param base_seconds Budget of a non-instrumented build.
function(nexigen_set_script_test_timeout test_name base_seconds)
    math(EXPR scaled_timeout "${base_seconds} * ${NEXIGEN_SCRIPT_TEST_TIMEOUT_SCALE}")
    set_tests_properties(${test_name} PROPERTIES TIMEOUT ${scaled_timeout})
endfunction()

# Юнит-тесты nexigen::core: один TU с zero-dependency харнесом (см. design.md D4).
add_executable(nexigen_core_tests
    core/core_test.cpp
    core/core_runtime_test.cpp
    core/core_contract_test.cpp)
target_link_libraries(nexigen_core_tests PRIVATE nexigen_core nexigen_runtime)

add_test(NAME nexigen_core_tests COMMAND nexigen_core_tests)
# Поднять таймаут: 1M-элементный стресс-тест медленно работает под TSan.
set_tests_properties(nexigen_core_tests PROPERTIES TIMEOUT 600)

# JSON-free core vocabulary (change slim-result-header): light headers,
# alias identity, and the unchanged umbrella JSON/formatter output.
add_executable(nexigen_core_json_free_tests core/json_free_vocabulary_test.cpp)
target_link_libraries(nexigen_core_json_free_tests PRIVATE nexigen_core)

add_test(NAME nexigen_core_json_free_tests COMMAND nexigen_core_json_free_tests)
set_tests_properties(nexigen_core_json_free_tests PROPERTIES TIMEOUT 120)

# Light-header half: includes only error_code.hpp / enum_engine.hpp.
add_executable(nexigen_core_json_free_light_tests core/json_free_light_test.cpp)
target_link_libraries(nexigen_core_json_free_light_tests PRIVATE nexigen_core)

add_test(NAME nexigen_core_json_free_light_tests COMMAND nexigen_core_json_free_light_tests)
set_tests_properties(nexigen_core_json_free_light_tests PROPERTIES TIMEOUT 120)

# Shared private JSON-schema validation runtime branches (ADR 0123).
add_executable(nexigen_core_json_schema_runtime_tests core/json_schema_runtime_test.cpp)
target_link_libraries(nexigen_core_json_schema_runtime_tests PRIVATE nexigen_core)

add_test(NAME nexigen_core_json_schema_runtime_tests COMMAND nexigen_core_json_schema_runtime_tests)
set_tests_properties(nexigen_core_json_schema_runtime_tests PROPERTIES TIMEOUT 120)

# Standalone compile of serialization_mandate.hpp without the umbrella.
add_executable(nexigen_core_mandate_standalone_tests core/mandate_standalone_test.cpp)
target_include_directories(nexigen_core_mandate_standalone_tests PRIVATE
    "${PROJECT_SOURCE_DIR}/include")
target_compile_features(nexigen_core_mandate_standalone_tests PRIVATE cxx_std_23)
# Every project TU carries the build-mode RTTI/exception flag (ADR 0048).
target_link_libraries(nexigen_core_mandate_standalone_tests PRIVATE nexigen_options)

add_test(NAME nexigen_core_mandate_standalone_tests
    COMMAND nexigen_core_mandate_standalone_tests)
set_tests_properties(nexigen_core_mandate_standalone_tests PROPERTIES TIMEOUT 120)

# WorkerThread + ThreadSpec fallback (change add-worker-thread).
add_executable(nexigen_core_worker_thread_tests core/worker_thread_test.cpp)
target_link_libraries(nexigen_core_worker_thread_tests PRIVATE nexigen_core nexigen_runtime Threads::Threads)

add_test(NAME nexigen_core_worker_thread_tests COMMAND nexigen_core_worker_thread_tests)
set_tests_properties(nexigen_core_worker_thread_tests PROPERTIES TIMEOUT 120)

# Diagnostics vocabulary, binding, and null consumer (change add-telemetry-diagnostics).
add_executable(nexigen_core_diagnostic_tests core/diagnostic_test.cpp)
target_link_libraries(nexigen_core_diagnostic_tests PRIVATE nexigen_core)

add_test(NAME nexigen_core_diagnostic_tests COMMAND nexigen_core_diagnostic_tests)
set_tests_properties(nexigen_core_diagnostic_tests PROPERTIES TIMEOUT 120)

# Negative-compile probe (dedup-sink-plumbing, spec core/sink-plumbing):
# probe TU должен НЕ собраться — static_assert'ы пака обязаны сработать.
# SCR-файл намеренно вне таргетов (см. tests/core/neg/).
add_test(NAME nexigen_sink_pack_negative_compile
         COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/core/negative_compile.sh
                 ${CMAKE_CXX_COMPILER}
                 ${CMAKE_CURRENT_SOURCE_DIR}/core/neg/sink_pack_negative.cpp
                 ${PROJECT_SOURCE_DIR}/include)
set_tests_properties(nexigen_sink_pack_negative_compile PROPERTIES TIMEOUT 120)

# Negative-compile probe: a non-power-of-two SpscRingBuffer capacity must fail
# the compile-time static_assert (spec core/spsc-ring-buffer).
add_test(NAME nexigen_spsc_capacity_negative_compile
         COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/core/negative_compile.sh
                 ${CMAKE_CXX_COMPILER}
                 ${CMAKE_CURRENT_SOURCE_DIR}/core/neg/spsc_capacity_negative.cpp
                 ${PROJECT_SOURCE_DIR}/include)
set_tests_properties(nexigen_spsc_capacity_negative_compile PROPERTIES TIMEOUT 120)

# Negative-compile probe: an AppId literal outside the permitted alphabet must
# be rejected at compile time (spec core/app-id "Identifier construction never
# truncates"; used by the ComPolicy tag static_assert).
add_test(NAME nexigen_app_id_negative_compile
         COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/core/negative_compile.sh
                 ${CMAKE_CXX_COMPILER}
                 ${CMAKE_CURRENT_SOURCE_DIR}/core/neg/invalid_app_id_negative.cpp
                 ${PROJECT_SOURCE_DIR}/include)
set_tests_properties(nexigen_app_id_negative_compile PROPERTIES TIMEOUT 120)

# Юнит-тесты nexigen::chrono: один TU (тот же харнес D4): timestamp/stamp/
# utc_offset/time_format; calibrate() спит ~2 мс — потоки линкуем.
add_executable(nexigen_chrono_tests
    chrono/chrono_test.cpp
    chrono/chrono_provider_test.cpp
    chrono/chrono_wave1_test.cpp)
target_link_libraries(nexigen_chrono_tests PRIVATE nexigen_chrono Threads::Threads)

add_test(NAME nexigen_chrono_tests COMMAND nexigen_chrono_tests)

add_executable(nexigen_chrono_counters_tests chrono/provider_counters_test.cpp)
target_link_libraries(nexigen_chrono_counters_tests PRIVATE nexigen_chrono Threads::Threads)
add_test(NAME nexigen_chrono_counters_tests COMMAND nexigen_chrono_counters_tests)
set_tests_properties(nexigen_chrono_tests PROPERTIES TIMEOUT 600)

add_executable(nexigen_chrono_config_api_tests chrono/chrono_config_api_test.cpp)
target_link_libraries(nexigen_chrono_config_api_tests PRIVATE nexigen_chrono Threads::Threads)
add_test(NAME nexigen_chrono_config_api_tests COMMAND nexigen_chrono_config_api_tests)
set_tests_properties(nexigen_chrono_config_api_tests PROPERTIES TIMEOUT 120)

add_executable(nexigen_config_api_retirement_tests config/config_api_retirement_test.cpp)
target_link_libraries(nexigen_config_api_retirement_tests PRIVATE nexigen_app nexigen_logging nexigen_metrics nexigen_tracing nexigen_chrono Threads::Threads)
add_test(NAME nexigen_config_api_retirement_tests COMMAND nexigen_config_api_retirement_tests)
set_tests_properties(nexigen_config_api_retirement_tests PROPERTIES TIMEOUT 120)

# Глубина ветвей chrono (change quality-9-5): cold-path JSON, boot identity,
# дисциплина adjtimex, D1-D3 backend'ы и Kalman-сатурация.
add_executable(nexigen_chrono_branch_tests chrono/branch_depth_test.cpp)
target_link_libraries(nexigen_chrono_branch_tests PRIVATE nexigen_chrono Threads::Threads)
add_test(NAME nexigen_chrono_branch_tests COMMAND nexigen_chrono_branch_tests)
set_tests_properties(nexigen_chrono_branch_tests PROPERTIES TIMEOUT 300)

# Time-base service (change add-time-base-service): vocabularies, shared-memory
# block layout, seqlock, segment lifecycle and client contract.
add_executable(nexigen_chrono_time_base_tests
    chrono/time_base_test.cpp
    chrono/time_base_client_test.cpp
    chrono/time_base_contract_test.cpp)
target_link_libraries(nexigen_chrono_time_base_tests PRIVATE nexigen_chrono Threads::Threads)

add_test(NAME nexigen_chrono_time_base_tests COMMAND nexigen_chrono_time_base_tests)
set_tests_properties(nexigen_chrono_time_base_tests PROPERTIES TIMEOUT 300)

if(NEXIGEN_COM_BACKEND_IS_ICEORYX2)
    add_executable(nexigen_chronod_observability_tests
        chrono/chronod_observability_test.cpp)
    target_link_libraries(nexigen_chronod_observability_tests PRIVATE
        nexigen_chrono nexigen_metrics nexigen_metrics_com nexigen_logging
        nexigen_logging_com nexigen_com nexigen_recorder nexigen_runtime Threads::Threads)
    add_test(NAME nexigen_chronod_observability_tests
        COMMAND nexigen_chronod_observability_tests)
    set_tests_properties(nexigen_chronod_observability_tests PROPERTIES TIMEOUT 60)
endif()

# Юнит-тесты nexigen::logging: один TU на сущность (design.md D18/D4), потоки и
# аффинность требуют полного времени; тот же увеличенный таймаут под TSan.
add_executable(nexigen_logging_tests
    logging/main.cpp
    logging/logging_test_support.cpp
    logging/log_level_test.cpp
    logging/fixed_text_test.cpp
    logging/log_record_test.cpp
    logging/producer_test.cpp
    logging/latency_test.cpp
    logging/null_logger_test.cpp
    logging/console_logger_test.cpp
    logging/logger_core_test.cpp
    logging/json_format_test.cpp
    logging/affinity_test.cpp
    logging/rotation_test.cpp
    logging/file_logger_test.cpp
    logging/composite_logger_test.cpp
    logging/enum_vocabulary_test.cpp
    logging/logger_options_test.cpp
    logging/spam_protection_test.cpp
    logging/async_worker_test.cpp
    logging/stress_test.cpp
    logging/throughput_test.cpp
    logging/settings_test.cpp
    logging/worker_test.cpp
    logging/logger_counters_test.cpp
    logging/suppression_test.cpp
    logging/quiescence_test.cpp
    logging/log_frame_test.cpp
    logging/log_daemon_config_test.cpp
    logging/retention_test.cpp
    logging/worker_placement_test.cpp)
target_link_libraries(nexigen_logging_tests PRIVATE nexigen_logging Threads::Threads)
target_compile_definitions(nexigen_logging_tests PRIVATE NEXIGEN_LOGGING_TESTING)
target_compile_definitions(nexigen_logging_tests PRIVATE
    NEXIGEN_SCHEMA_EXAMPLE_DIR="${CMAKE_SOURCE_DIR}/schemas/examples")
# Ворота латентности логирования ≤25 ns (ADR 0073) включаются только в Release/RelWithDebInfo (design D18):
# числа под Debug/санитайзерами нерепрезентативны, тест тогда проверяет только
# корректность (bounded-time, non-blocking), но не наносекунды.
if(NEXIGEN_STRICT_LATENCY_TESTS)
    target_compile_definitions(nexigen_logging_tests PRIVATE
        $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:NEXIGEN_LOGGING_STRICT_LATENCY>)
endif()

add_test(NAME nexigen_logging_tests COMMAND nexigen_logging_tests)
# Strict latency gates measure wall time: run alone under `ctest -j` so
# parallel tests cannot inflate the measured nanoseconds (P2-26).
set_tests_properties(nexigen_logging_tests PROPERTIES TIMEOUT 600)
nexigen_test_exclusive(nexigen_logging_tests)

# Общие константы ёмкости лог-сервиса (change fix-log-subscriber-capacity).
# Отдельный исполняемый файл: заголовок COM-free и обязан собираться в
# конфигурации без NEXIGEN_ENABLE_COM.
add_executable(nexigen_log_service_capacity_tests
    logging/log_service_capacity_test.cpp)
target_link_libraries(nexigen_log_service_capacity_tests PRIVATE nexigen_logging)
# The capacity test also asserts that the documented table matches the
# constants, so it needs the source root at test time.
target_compile_definitions(nexigen_log_service_capacity_tests PRIVATE
    NEXIGEN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

add_test(NAME nexigen_log_service_capacity_tests
    COMMAND nexigen_log_service_capacity_tests)
set_tests_properties(nexigen_log_service_capacity_tests PROPERTIES TIMEOUT 60)

# Юнит-тесты nexigen::metrics: один TU на сущность (design.md D16), потоки и
# аффинность требуют полного времени; тот же увеличенный таймаут под TSan.
add_executable(nexigen_metrics_tests
    metrics/main.cpp
    metrics/metrics_test_support.cpp
    metrics/policy_enums_test.cpp
    metrics/metric_concept_test.cpp
    metrics/metric_labels_test.cpp
    metrics/observable_counter_test.cpp
    metrics/meter_test.cpp
    metrics/counter_test.cpp
    metrics/gauge_test.cpp
    metrics/state_gauge_test.cpp
    metrics/descriptive_statistics_test.cpp
    metrics/explicit_histogram_test.cpp
    metrics/exponential_histogram_test.cpp
    metrics/composite_metric_sink_test.cpp
    metrics/metric_provider_test.cpp
    metrics/metric_provider_harvester_test.cpp
    metrics/metric_provider_wave3_test.cpp
    metrics/serialization_test.cpp
    metrics/sinks_test.cpp
    metrics/metric_frame_test.cpp
    metrics/metric_daemon_config_test.cpp
    metrics/com_metric_sink_config_test.cpp
    metrics/daemon_components_test.cpp
    metrics/latency_test.cpp)
target_link_libraries(nexigen_metrics_tests PRIVATE nexigen_metrics Threads::Threads)
target_compile_definitions(nexigen_metrics_tests PRIVATE
    NEXIGEN_SCHEMA_EXAMPLE_DIR="${CMAKE_SOURCE_DIR}/schemas/examples")

# Meter declaration/definitions compile-surface probes (change
# metrics-meter-compile-surface): declaration-only inclusion compiles and links
# without the installed support header, Meter creation fails to link without
# it, and adding the support header makes creation compile, link and run.
add_executable(nexigen_metrics_declaration_only_probe
    metrics/compile_surface/meter_declaration_only.cpp)
target_link_libraries(nexigen_metrics_declaration_only_probe PRIVATE nexigen_metrics)
add_test(NAME nexigen_metrics_declaration_only_probe
    COMMAND nexigen_metrics_declaration_only_probe)
set_tests_properties(nexigen_metrics_declaration_only_probe PROPERTIES
    TIMEOUT 120 LABELS "metrics;compile-surface")

add_executable(nexigen_metrics_meter_create_probe
    metrics/compile_surface/meter_create_with_support.cpp)
target_link_libraries(nexigen_metrics_meter_create_probe PRIVATE nexigen_metrics)
add_test(NAME nexigen_metrics_meter_create_probe COMMAND nexigen_metrics_meter_create_probe)
set_tests_properties(nexigen_metrics_meter_create_probe PROPERTIES
    TIMEOUT 120 LABELS "metrics;compile-surface")

add_executable(nexigen_metrics_create_without_support_negative EXCLUDE_FROM_ALL
    metrics/compile_surface/meter_create_without_support.cpp)
target_link_libraries(nexigen_metrics_create_without_support_negative PRIVATE nexigen_metrics)
# CTest runs these nested build-directory targets concurrently by default;
# serialize them so parallel ninja invocations cannot corrupt .ninja_log or
# multiply a rebuild across jobs.
add_test(NAME nexigen_metrics_create_without_support_negative_link
    COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target
            nexigen_metrics_create_without_support_negative)
set_tests_properties(nexigen_metrics_create_without_support_negative_link PROPERTIES
    WILL_FAIL TRUE TIMEOUT 300 LABELS "metrics;negative"
    RESOURCE_LOCK "nexigen-build-tree")
# Ворота латентности включаются только в Release/RelWithDebInfo (design D16):
# числа под Debug/санитайзерами нерепрезентативны, тест тогда проверяет только
# корректность (bounded-time, non-blocking), но не наносекунды.
if(NEXIGEN_STRICT_LATENCY_TESTS)
    target_compile_definitions(nexigen_metrics_tests PRIVATE
        $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:NEXIGEN_METRICS_STRICT_LATENCY>)
endif()

add_test(NAME nexigen_metrics_tests COMMAND nexigen_metrics_tests)
set_tests_properties(nexigen_metrics_tests PROPERTIES TIMEOUT 600)
nexigen_test_exclusive(nexigen_metrics_tests)

# Юнит-тесты nexigen::tracing: один TU на сущность (design D14), потоки и
# аффинность требуют полного времени; тот же увеличенный таймаут под TSan.
add_executable(nexigen_tracing_tests
    tracing/main.cpp
    tracing/tracing_test_support.cpp
    tracing/span_enums_test.cpp
    tracing/span_context_test.cpp
    tracing/attributes_test.cpp
    tracing/span_record_test.cpp
    tracing/span_frame_test.cpp
    tracing/tracer_concept_test.cpp
    tracing/sinks_test.cpp
    tracing/scoped_span_test.cpp
    tracing/latency_test.cpp
    tracing/tracing_settings_test.cpp
    tracing/tracer_provider_test.cpp
    tracing/provider_counters_test.cpp
    tracing/record_format_test.cpp
    tracing/trace_propagation_test.cpp)
target_link_libraries(nexigen_tracing_tests PRIVATE nexigen_tracing Threads::Threads)
target_compile_definitions(nexigen_tracing_tests PRIVATE
    NEXIGEN_SCHEMA_EXAMPLE_DIR="${CMAKE_SOURCE_DIR}/schemas/examples")
# Ворота латентности (≤20 ns lifecycle / ≤2 ns short-circuit) включаются
# только в Release/RelWithDebInfo (design D14): числа под Debug/санитайзерами
# нерепрезентативны, тест тогда проверяет только корректность.
if(NEXIGEN_STRICT_LATENCY_TESTS)
    target_compile_definitions(nexigen_tracing_tests PRIVATE
        $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:NEXIGEN_TRACING_STRICT_LATENCY>)
endif()

add_test(NAME nexigen_tracing_tests COMMAND nexigen_tracing_tests)
set_tests_properties(nexigen_tracing_tests PROPERTIES TIMEOUT 600)
nexigen_test_exclusive(nexigen_tracing_tests)

# Юнит-тесты nexigen::diagnostics: один TU (тот же харнес D4): enum-контракт
# сериализации, Stopwatch, ScopedStopwatch.
add_executable(nexigen_diagnostics_tests diagnostics/diagnostics_test.cpp)
target_link_libraries(nexigen_diagnostics_tests PRIVATE nexigen_diagnostics)
# Ворота латентности включаются только в Release/RelWithDebInfo (design D10):
# числа под Debug/санитайзерами нерепрезентативны, тест тогда проверяет только
# корректность (bounded-time, non-blocking), но не наносекунды.
if(NEXIGEN_STRICT_LATENCY_TESTS)
    target_compile_definitions(nexigen_diagnostics_tests PRIVATE
        $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:NEXIGEN_DIAGNOSTICS_STRICT_LATENCY>)
endif()

add_test(NAME nexigen_diagnostics_tests COMMAND nexigen_diagnostics_tests)
set_tests_properties(nexigen_diagnostics_tests PROPERTIES TIMEOUT 600)
nexigen_test_exclusive(nexigen_diagnostics_tests)

# Юнит-тесты nexigen::app: settings loaders, lifecycle, signalfd watcher.
# Потоки и реальные сигналы требуют полного времени. Один TU на сущность:
# правка настроек не пересобирает инфраструктуру, а падение сразу указывает
# на файл-владелец (см. app_test_support.hpp).
add_executable(nexigen_app_tests
    app/main.cpp
    app/stop_reason_test.cpp
    app/command_line_test.cpp
    app/app_settings_test.cpp
    app/telemetry_layout_test.cpp
    app/telemetry_core_test.cpp
    app/telemetry_core_lifecycle_test.cpp
    app/telemetry_core_contract_test.cpp
    app/supervision_channels_test.cpp
    app/time_base_e2e_test.cpp
    app/policies_test.cpp
    app/self_metrics_test.cpp)
target_link_libraries(nexigen_app_tests PRIVATE nexigen_app nexigen_recorder Threads::Threads)

add_test(NAME nexigen_app_tests COMMAND nexigen_app_tests)
set_tests_properties(nexigen_app_tests PROPERTIES TIMEOUT 600)
nexigen_test_exclusive(nexigen_app_tests)

# Declaration-only fixture (change split-application, task 1.2): one TU compiled
# against the facade header with the library flags. The dependency file is the
# reproducible closure claim; the budget gate checks the same header. The
# facade is a COM-only surface, so the fixture builds only with COM enabled.
if(NEXIGEN_ENABLE_COM)
    add_library(nexigen_app_compile_surface_fixture OBJECT
        app/compile_surface/declaration_only.cpp)
    target_link_libraries(nexigen_app_compile_surface_fixture PRIVATE nexigen_app)
endif()

# Negative-compile probe: a policy missing a component/hook must not satisfy
# InfrastructurePolicy (spec app/policies "Invalid policy is rejected at
# compile time").
get_target_property(_nexigen_json_includes nlohmann_json::nlohmann_json
    INTERFACE_INCLUDE_DIRECTORIES)
set(_nexigen_json_inc_flags "")
foreach(_nexigen_json_inc IN LISTS _nexigen_json_includes)
    list(APPEND _nexigen_json_inc_flags "-I${_nexigen_json_inc}")
endforeach()
add_test(NAME nexigen_app_policy_negative_compile
    COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/core/negative_compile.sh
        ${CMAKE_CXX_COMPILER}
        ${CMAKE_CURRENT_SOURCE_DIR}/app/neg/invalid_policy_negative.cpp
        ${PROJECT_SOURCE_DIR}/include
        ${_nexigen_json_inc_flags})
set_tests_properties(nexigen_app_policy_negative_compile PROPERTIES TIMEOUT 120)
unset(_nexigen_json_inc)
unset(_nexigen_json_includes)
unset(_nexigen_json_inc_flags)

# Wire CAN vocabulary golden layout, identity and formatting/JSON contracts.
add_executable(nexigen_wire_tests
    wire/can/can_wire_golden_test.cpp
    wire/can/can_vocabulary_test.cpp
    wire/schema/schema_layout_test.cpp)
target_link_libraries(nexigen_wire_tests PRIVATE nexigen_wire)
add_test(NAME nexigen_wire_tests COMMAND nexigen_wire_tests)
set_tests_properties(nexigen_wire_tests PROPERTIES TIMEOUT 60 LABELS "wire;can")

# Hardware CAN core model: COM-free types, validation, JSON and service names.
add_executable(nexigen_hw_can_tests hw/can/can_vocabulary_test.cpp)
target_link_libraries(nexigen_hw_can_tests PRIVATE nexigen_hw_can)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(nexigen_can_vcan_probe hw/can/can_vcan_probe.cpp)
    target_link_libraries(nexigen_can_vcan_probe PRIVATE nexigen_hw_can Threads::Threads)
    add_test(NAME can_vcan_smoke
        COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/hw/can/can_vcan_smoke.sh
            $<TARGET_FILE:nexigen_can_vcan_probe>)
    set_tests_properties(can_vcan_smoke PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "hw;can")
    nexigen_set_script_test_timeout(can_vcan_smoke 30)
endif()

add_test(NAME nexigen_hw_can_tests COMMAND nexigen_hw_can_tests)
set_tests_properties(nexigen_hw_can_tests PROPERTIES TIMEOUT 120 LABELS "hw;can")

# The shared CAN option parser: decode capability gating and `--eds` syntax
# (change canmon-decode, task 2.1).
add_executable(nexigen_can_tool_options_tests tools/can_tool_options_test.cpp)
target_link_libraries(nexigen_can_tool_options_tests PRIVATE nexigen_can_tool_support)
add_test(NAME nexigen_can_tool_options_tests COMMAND nexigen_can_tool_options_tests)
set_tests_properties(nexigen_can_tool_options_tests PROPERTIES TIMEOUT 60 LABELS "tools;can")

# Transport-independent CANopen core: EDS, PDO, SDO, routing and vocabulary.
add_executable(nexigen_canopen_tests canopen/canopen_core_test.cpp)
target_link_libraries(nexigen_canopen_tests PRIVATE nexigen_canopen)

add_test(NAME nexigen_canopen_tests COMMAND nexigen_canopen_tests)
set_tests_properties(nexigen_canopen_tests PROPERTIES TIMEOUT 120 LABELS "canopen")

# CANopen composition layer (change canopen-decoders): frame decoders, the node
# registry, the router rebuild and the EDS cache, built without any viewer.
# The golden file pins the decoded text/JSON forms produced before the move.
add_executable(nexigen_canopen_decode_tests
    canopen/decode_main.cpp
    canopen/decode_test.cpp
    canopen/decode_edges_test.cpp
    canopen/decode_golden_test.cpp)
target_link_libraries(nexigen_canopen_decode_tests PRIVATE nexigen_canopen_decode)
target_compile_definitions(nexigen_canopen_decode_tests PRIVATE
    NEXIGEN_DECODE_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/canopen/fixtures"
    NEXIGEN_DECODE_GOLDEN_FILE="${CMAKE_CURRENT_SOURCE_DIR}/canopen/fixtures/decode_golden.txt")

add_test(NAME nexigen_canopen_decode_tests COMMAND nexigen_canopen_decode_tests)
set_tests_properties(nexigen_canopen_decode_tests PROPERTIES TIMEOUT 120 LABELS "canopen")

# Fixture check for the canmon decode mode (change canmon-decode, task 1.2):
# the smoke EDS parses through EdsLibrary and carries the expected objects.
add_executable(nexigen_can_decode_fixture_tests hw/can/can_decode_fixture_test.cpp)
target_link_libraries(nexigen_can_decode_fixture_tests PRIVATE nexigen_canopen_decode)
target_compile_definitions(nexigen_can_decode_fixture_tests PRIVATE
    NEXIGEN_CAN_DECODE_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/hw/can/fixtures")
add_test(NAME nexigen_can_decode_fixture_tests COMMAND nexigen_can_decode_fixture_tests)
set_tests_properties(nexigen_can_decode_fixture_tests PROPERTIES
    TIMEOUT 60 LABELS "hw;can;canopen")

# The canmon decode renderer: text and JSON shapes without a bus
# (change canmon-decode, task 3.3).
add_executable(nexigen_canmon_decode_output_tests
    tools/canmon_decode_output_test.cpp
    ${CMAKE_SOURCE_DIR}/tools/nexigen-canmon/decode_output.cpp)
target_link_libraries(nexigen_canmon_decode_output_tests PRIVATE nexigen_canopen_decode)
add_test(NAME nexigen_canmon_decode_output_tests COMMAND nexigen_canmon_decode_output_tests)
set_tests_properties(nexigen_canmon_decode_output_tests PROPERTIES
    TIMEOUT 60 LABELS "tools;can")

# Runtime-owned CANopen observability (change add-canopen-observability):
# vocabulary, Tier 1 registration, error gate, cold-path helpers, and the
# hot-path benchmark. The source root is passed in for the core-purity scan.
add_executable(nexigen_canopen_observability_tests
    canopen/observability/main.cpp
    canopen/observability/observability_test_support.cpp
    canopen/observability/vocabulary_test.cpp
    canopen/observability/runtime_metrics_test.cpp
    canopen/observability/error_gate_test.cpp
    canopen/observability/allocation_test.cpp
    canopen/observability/cold_path_test.cpp
    canopen/observability/metric_mapping_test.cpp
    canopen/observability/benchmark_test.cpp)
target_link_libraries(nexigen_canopen_observability_tests PRIVATE
    nexigen_canopen_observability Threads::Threads)
target_compile_definitions(nexigen_canopen_observability_tests PRIVATE
    NEXIGEN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
if(NEXIGEN_STRICT_LATENCY_TESTS)
    target_compile_definitions(nexigen_canopen_observability_tests PRIVATE
        $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:NEXIGEN_CANOPEN_OBSERVABILITY_STRICT_LATENCY>)
endif()

add_test(NAME nexigen_canopen_observability_tests
         COMMAND nexigen_canopen_observability_tests)
set_tests_properties(nexigen_canopen_observability_tests PROPERTIES
    TIMEOUT 300 LABELS "canopen")
nexigen_test_exclusive(nexigen_canopen_observability_tests)

# Declaration-only TelemetryCore compile-surface probe and COM-free built-in
# link probes (change decompose-exec): the probe includes only the public
# declaration surface; each link probe links the library instantiation.
add_library(nexigen_telemetry_core_compile_surface_probe OBJECT
    app/compile_surface/telemetry_core_declaration_only.cpp)
target_link_libraries(nexigen_telemetry_core_compile_surface_probe PRIVATE nexigen_app)

foreach(_nexigen_tc_probe IN ITEMS Console File Null)
    string(TOUPPER "${_nexigen_tc_probe}" _nexigen_tc_upper)
    string(TOLOWER "${_nexigen_tc_probe}" _nexigen_tc_lower)
    set(_nexigen_tc_target "nexigen_telemetry_core_builtin_${_nexigen_tc_lower}_link_probe")
    add_executable(${_nexigen_tc_target}
        app/compile_surface/telemetry_core_builtin_probe.cpp)
    target_compile_definitions(${_nexigen_tc_target} PRIVATE
        "NEXIGEN_PROBE_${_nexigen_tc_upper}")
    target_link_libraries(${_nexigen_tc_target} PRIVATE
        nexigen_app nexigen_logging nexigen_metrics nexigen_tracing Threads::Threads)
    add_test(NAME ${_nexigen_tc_target} COMMAND ${_nexigen_tc_target})
    set_tests_properties(${_nexigen_tc_target} PROPERTIES
        TIMEOUT 120 LABELS "app;link")
endforeach()
unset(_nexigen_tc_probe)
unset(_nexigen_tc_upper)
unset(_nexigen_tc_lower)
unset(_nexigen_tc_target)

# Negative probe: a custom TelemetryCore policy without the definitions
# support header must fail the build (link with undefined references).
add_executable(nexigen_telemetry_core_custom_without_impl_negative EXCLUDE_FROM_ALL
    app/compile_surface/telemetry_core_custom_without_impl.cpp)
target_link_libraries(nexigen_telemetry_core_custom_without_impl_negative PRIVATE
    nexigen_app nexigen_logging nexigen_metrics nexigen_tracing Threads::Threads)
add_test(NAME nexigen_telemetry_core_custom_without_impl_negative_link
    COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target
            nexigen_telemetry_core_custom_without_impl_negative)
set_tests_properties(nexigen_telemetry_core_custom_without_impl_negative_link PROPERTIES
    WILL_FAIL TRUE TIMEOUT 300 LABELS "app;negative"
    RESOURCE_LOCK "nexigen-build-tree")

if(NEXIGEN_COM_BACKEND_IS_ICEORYX2)
    # Policy declaration compile-surface probe: the public policy headers compile
    # without the definitions-support headers or the JSON parser (change
    # app-compile-surface-wave2, task 1.3).
    add_library(nexigen_app_policy_declarations_probe OBJECT
        app/compile_surface/policy_declarations_only.cpp)
    target_link_libraries(nexigen_app_policy_declarations_probe PRIVATE nexigen_app)

    # Optional definitions probes: a lifecycle-only custom policy compiles with
    # the core header alone; instruments/events are explicit opt-ins (task 2.3).
    foreach(_nexigen_feature_probe IN ITEMS core_only with_instruments with_events)
        add_executable(nexigen_app_custom_${_nexigen_feature_probe}_probe
            app/compile_surface/custom_policy_${_nexigen_feature_probe}.cpp)
        target_link_libraries(nexigen_app_custom_${_nexigen_feature_probe}_probe PRIVATE
            nexigen_app nexigen_logging nexigen_metrics nexigen_tracing nexigen_com
            Threads::Threads)
        add_test(NAME nexigen_app_custom_${_nexigen_feature_probe}_probe
            COMMAND nexigen_app_custom_${_nexigen_feature_probe}_probe)
        set_tests_properties(nexigen_app_custom_${_nexigen_feature_probe}_probe PROPERTIES
            TIMEOUT 120 LABELS "app;compile-surface")
    endforeach()
    unset(_nexigen_feature_probe)

    foreach(_nexigen_optional_negative IN ITEMS missing_instruments missing_events)
        # Compile the negative probe from a generated copy outside the source
        # tree so clang-tidy's selected corpus does not report its intentional
        # missing-definition diagnostic as a new header finding.
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/negative")
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/app/compile_surface/custom_policy_${_nexigen_optional_negative}.cpp"
            "${CMAKE_CURRENT_BINARY_DIR}/negative/custom_policy_${_nexigen_optional_negative}.cpp"
            COPYONLY)
        add_executable(nexigen_app_custom_policy_${_nexigen_optional_negative}_negative
            EXCLUDE_FROM_ALL
            "${CMAKE_CURRENT_BINARY_DIR}/negative/custom_policy_${_nexigen_optional_negative}.cpp")
        target_link_libraries(nexigen_app_custom_policy_${_nexigen_optional_negative}_negative
            PRIVATE nexigen_app nexigen_logging nexigen_metrics nexigen_tracing nexigen_com
            Threads::Threads)
        add_test(NAME nexigen_app_custom_policy_${_nexigen_optional_negative}_negative_link
            COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target
                    nexigen_app_custom_policy_${_nexigen_optional_negative}_negative)
        set_tests_properties(nexigen_app_custom_policy_${_nexigen_optional_negative}_negative_link
            PROPERTIES WILL_FAIL TRUE TIMEOUT 300 LABELS "app;negative"
            RESOURCE_LOCK "nexigen-build-tree")
    endforeach()
    unset(_nexigen_optional_negative)

    # Declaration-only negative probe: link against the public headers and the
    # JSON forward-declaration target only, not nexigen_app (whose built-in
    # units intentionally include policies_impl.hpp and define the inline
    # hooks). Without policies_impl.hpp the hook address stays unresolved.
    add_executable(nexigen_app_policy_hooks_without_support_negative EXCLUDE_FROM_ALL
        app/compile_surface/policy_hooks_without_support.cpp)
    target_include_directories(nexigen_app_policy_hooks_without_support_negative PRIVATE
        "${PROJECT_SOURCE_DIR}/include")
    target_compile_features(nexigen_app_policy_hooks_without_support_negative PRIVATE
        cxx_std_23)
    target_link_libraries(nexigen_app_policy_hooks_without_support_negative PRIVATE
        nlohmann_json::nlohmann_json nexigen_options)
    add_test(NAME nexigen_app_policy_hooks_without_support_negative_link
        COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target
                nexigen_app_policy_hooks_without_support_negative)
    set_tests_properties(nexigen_app_policy_hooks_without_support_negative_link
        PROPERTIES WILL_FAIL TRUE TIMEOUT 300 LABELS "app;negative"
        RESOURCE_LOCK "nexigen-build-tree")

    # Behaviour oracle for the compile-surface split (task 2.2): identity,
    # time-base mode, and supervision established before `run`.
    add_executable(nexigen_app_compile_surface_tests app/compile_surface/behaviour_guard_test.cpp)
    target_link_libraries(nexigen_app_compile_surface_tests PRIVATE
        nexigen_app nexigen_logging nexigen_metrics nexigen_tracing nexigen_com
        Threads::Threads)
    add_test(NAME nexigen_app_compile_surface_tests
             COMMAND nexigen_app_compile_surface_tests)
    set_tests_properties(nexigen_app_compile_surface_tests PROPERTIES
        TIMEOUT 300)
    nexigen_test_mutual_exclusion(nexigen_app_compile_surface_tests)

    # One link probe per built-in policy: each references a non-template member
    # and therefore fails unless the library's explicit instantiation exists.
    foreach(_nexigen_probe IN ITEMS Console File Com Null)
        string(TOUPPER "${_nexigen_probe}" _nexigen_probe_upper)
        string(TOLOWER "${_nexigen_probe}" _nexigen_probe_lower)
        set(_nexigen_probe_target "nexigen_app_builtin_${_nexigen_probe_lower}_link_probe")
        add_executable(${_nexigen_probe_target}
            app/compile_surface/builtin_policy_probe.cpp)
        target_compile_definitions(${_nexigen_probe_target} PRIVATE
            "NEXIGEN_PROBE_${_nexigen_probe_upper}")
        target_link_libraries(${_nexigen_probe_target} PRIVATE
            nexigen_app nexigen_logging nexigen_metrics nexigen_tracing nexigen_com
            Threads::Threads)
        add_test(NAME ${_nexigen_probe_target} COMMAND ${_nexigen_probe_target})
        set_tests_properties(${_nexigen_probe_target} PROPERTIES
            TIMEOUT 120 LABELS "app;link")
    endforeach()
    unset(_nexigen_probe)
    unset(_nexigen_probe_upper)
    unset(_nexigen_probe_lower)
    unset(_nexigen_probe_target)

    # COM-gated TelemetryCore link probe for the canonical Com policy.
    add_executable(nexigen_telemetry_core_builtin_com_link_probe
        app/compile_surface/telemetry_core_builtin_probe.cpp)
    target_compile_definitions(nexigen_telemetry_core_builtin_com_link_probe PRIVATE
        NEXIGEN_PROBE_COM)
    target_link_libraries(nexigen_telemetry_core_builtin_com_link_probe PRIVATE
        nexigen_app nexigen_logging nexigen_metrics nexigen_tracing nexigen_com
        Threads::Threads)
    add_test(NAME nexigen_telemetry_core_builtin_com_link_probe
        COMMAND nexigen_telemetry_core_builtin_com_link_probe)
    set_tests_properties(nexigen_telemetry_core_builtin_com_link_probe PROPERTIES
        TIMEOUT 120 LABELS "app;link")

    # Negative probe: a custom policy without the definitions header must fail.
    # The target is excluded from the default build; CTest builds it and inverts
    # the result.
    add_executable(nexigen_app_custom_policy_without_impl_negative EXCLUDE_FROM_ALL
        app/compile_surface/custom_policy_without_impl.cpp)
    target_link_libraries(nexigen_app_custom_policy_without_impl_negative PRIVATE
        nexigen_app nexigen_logging nexigen_metrics nexigen_tracing nexigen_com
        Threads::Threads)
    add_test(NAME nexigen_app_custom_policy_without_impl_negative_link
        COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target
                nexigen_app_custom_policy_without_impl_negative)
    set_tests_properties(nexigen_app_custom_policy_without_impl_negative_link PROPERTIES
        WILL_FAIL TRUE TIMEOUT 300 LABELS "app;negative"
        RESOURCE_LOCK "nexigen-build-tree")

    target_compile_definitions(nexigen_app_tests PRIVATE NEXIGEN_TEST_HAS_APP_COM=1)

    # COM-gated App<Policy> runtime tests: embedded time base, ports, signals.
    add_executable(nexigen_app_runtime_com_tests
        app/app_runtime_test.cpp
        app/app_runtime_ports_test.cpp
        app/app_runtime_supervision_test.cpp)
    target_link_libraries(nexigen_app_runtime_com_tests PRIVATE
        nexigen_app nexigen_logging nexigen_metrics nexigen_tracing nexigen_com
        Threads::Threads)
    add_test(NAME nexigen_app_runtime_com_tests COMMAND nexigen_app_runtime_com_tests)
    set_tests_properties(nexigen_app_runtime_com_tests PROPERTIES TIMEOUT 600)
    nexigen_test_mutual_exclusion(nexigen_app_runtime_com_tests)

    add_executable(nexigen_app_phase_tests app/application_phase_test.cpp)
    target_link_libraries(nexigen_app_phase_tests PRIVATE
        nexigen_app nexigen_logging nexigen_metrics nexigen_tracing nexigen_com
        Threads::Threads)
    add_test(NAME nexigen_app_phase_tests COMMAND nexigen_app_phase_tests)
    set_tests_properties(nexigen_app_phase_tests PROPERTIES TIMEOUT 300)
    nexigen_test_mutual_exclusion(nexigen_app_phase_tests)

    add_executable(nexigen_app_supervision_snapshot_tests app/runtime_supervision_snapshot_test.cpp)
    target_link_libraries(nexigen_app_supervision_snapshot_tests PRIVATE
        nexigen_app nexigen_logging nexigen_metrics nexigen_tracing nexigen_com
        Threads::Threads)
    add_test(NAME nexigen_app_supervision_snapshot_tests COMMAND nexigen_app_supervision_snapshot_tests)
    set_tests_properties(nexigen_app_supervision_snapshot_tests PROPERTIES TIMEOUT 300)
    nexigen_test_mutual_exclusion(nexigen_app_supervision_snapshot_tests)

    # Shared CAN tool producer/subscription helpers (task 5.2).
    if(TARGET nexigen_hw_can_com)
        add_executable(nexigen_can_tool_common_tests tools/can_tool_common_test.cpp)
        target_link_libraries(nexigen_can_tool_common_tests PRIVATE
            nexigen_app nexigen_hw_can_com nexigen_com nexigen_logging nexigen_metrics
            nexigen_tracing nexigen_can_tool_support Threads::Threads)
        add_test(NAME nexigen_can_tool_common_tests COMMAND nexigen_can_tool_common_tests)
        set_tests_properties(nexigen_can_tool_common_tests PROPERTIES TIMEOUT 120)
        nexigen_test_mutual_exclusion(nexigen_can_tool_common_tests)
    endif()

    if(NEXIGEN_BUILD_TOOLS)
        add_executable(nexigen_can_test_sender hw/can/can_test_sender.cpp)
        target_link_libraries(nexigen_can_test_sender PRIVATE nexigen_can_tool_support nexigen_hw_can_com)
        add_executable(nexigen_can_decode_sender hw/can/can_decode_sender.cpp)
        target_link_libraries(nexigen_can_decode_sender PRIVATE nexigen_can_tool_support nexigen_hw_can_com)
        add_test(NAME can_virtual_e2e
            COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/hw/can/can_virtual_e2e.sh
                $<TARGET_FILE:nexigen-canvbus>
                $<TARGET_FILE:nexigen-canrx>
                $<TARGET_FILE:nexigen-cantx>
                $<TARGET_FILE:nexigen-canmon>
                $<TARGET_FILE:nexigen_can_test_sender>)
        set_tests_properties(can_virtual_e2e PROPERTIES LABELS "hw;can;e2e")
        nexigen_test_mutual_exclusion(can_virtual_e2e)
        nexigen_set_script_test_timeout(can_virtual_e2e 60)

        add_test(NAME can_fault_seed_smoke
            COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/hw/can/can_fault_seed_smoke.sh
                $<TARGET_FILE:nexigen-canvbus>
                $<TARGET_FILE:nexigen-canrx>
                $<TARGET_FILE:nexigen-cantx>
                $<TARGET_FILE:nexigen-canmon>
                $<TARGET_FILE:nexigen_can_test_sender>)
        set_tests_properties(can_fault_seed_smoke PROPERTIES LABELS "hw;can;e2e")
        nexigen_test_mutual_exclusion(can_fault_seed_smoke)
        nexigen_set_script_test_timeout(can_fault_seed_smoke 60)

        add_test(NAME can_heartbeat_smoke
            COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/hw/can/can_heartbeat_smoke.sh
                $<TARGET_FILE:nexigen-canvbus>
                $<TARGET_FILE:nexigen-canrx>
                $<TARGET_FILE:nexigen-canmon>)
        set_tests_properties(can_heartbeat_smoke PROPERTIES LABELS "hw;can;e2e")
        nexigen_test_mutual_exclusion(can_heartbeat_smoke)
        nexigen_set_script_test_timeout(can_heartbeat_smoke 30)

        # Decode mode against the virtual bus (change canmon-decode, task 4.2).
        add_test(NAME can_decode_smoke
            COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/hw/can/can_decode_smoke.sh
                $<TARGET_FILE:nexigen-canvbus>
                $<TARGET_FILE:nexigen-canrx>
                $<TARGET_FILE:nexigen-cantx>
                $<TARGET_FILE:nexigen-canmon>
                $<TARGET_FILE:nexigen_can_decode_sender>
                ${CMAKE_CURRENT_SOURCE_DIR}/hw/can/fixtures/node5.eds)
        set_tests_properties(can_decode_smoke PROPERTIES
            LABELS "hw;can;e2e"
            SKIP_RETURN_CODE 77)
        nexigen_test_mutual_exclusion(can_decode_smoke)
        nexigen_set_script_test_timeout(can_decode_smoke 60)
    endif()

    if(NEXIGEN_BUILD_TOOLS)
        # Shared parser/error contract for the four coverable CAN entry points
        # (change raise-aggregate-coverage, task 2.3).
        add_test(NAME nexigen_can_tool_cli
            COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tools/can_tool_cli_test.sh
                $<TARGET_FILE:nexigen-canrx>
                $<TARGET_FILE:nexigen-cantx>
                $<TARGET_FILE:nexigen-canmon>
                $<TARGET_FILE:nexigen-canvbus>
                ${CMAKE_CURRENT_SOURCE_DIR}/hw/can/fixtures/node5.eds
                $<TARGET_FILE:nexigen-canrx-hw>
                $<TARGET_FILE:nexigen-cantx-hw>)
        set_tests_properties(nexigen_can_tool_cli PROPERTIES
            TIMEOUT 120 LABELS "tools;can")
        nexigen_test_mutual_exclusion(nexigen_can_tool_cli)
    endif()

    add_executable(nexigen_hw_can_bridge_tests hw/can/can_bridge_test.cpp)
    target_link_libraries(nexigen_hw_can_bridge_tests PRIVATE nexigen_hw_can_com Threads::Threads)
    add_test(NAME nexigen_hw_can_bridge_tests COMMAND nexigen_hw_can_bridge_tests)
    set_tests_properties(nexigen_hw_can_bridge_tests PROPERTIES TIMEOUT 60 LABELS "hw;can")
    nexigen_test_mutual_exclusion(nexigen_hw_can_bridge_tests)
    # The full-queue assertion races the publisher worker unless main and worker
    # share one CPU; isolate this test the same way as nexigen_can_client_tests.
    set_tests_properties(nexigen_hw_can_bridge_tests PROPERTIES PROCESSOR_AFFINITY TRUE)

    add_executable(nexigen_can_client_tests tools/can_client_test.cpp)
    target_link_libraries(nexigen_can_client_tests PRIVATE nexigen_can_tool_support nexigen_hw_can_com Threads::Threads)
    add_test(NAME nexigen_can_client_tests COMMAND nexigen_can_client_tests)
    set_tests_properties(nexigen_can_client_tests PROPERTIES TIMEOUT 60 LABELS "tools;can")
    nexigen_test_mutual_exclusion(nexigen_can_client_tests)
    # The full-queue assertion races the client's publisher worker unless main
    # and worker share one CPU; CTest affinity makes that isolation explicit.
    set_tests_properties(nexigen_can_client_tests PROPERTIES PROCESSOR_AFFINITY TRUE)

    add_executable(nexigen_hw_can_transport_tests hw/can/can_transport_test.cpp)
    target_link_libraries(nexigen_hw_can_transport_tests PRIVATE nexigen_hw_can_com)
    add_test(NAME nexigen_hw_can_transport_tests COMMAND nexigen_hw_can_transport_tests)
    set_tests_properties(nexigen_hw_can_transport_tests PROPERTIES TIMEOUT 60 LABELS "hw;can")

    add_executable(nexigen_quickstart_sender app/quickstart_sender.cpp)
    target_link_libraries(nexigen_quickstart_sender PRIVATE nexigen_com Threads::Threads)

    if(NEXIGEN_BUILD_EXAMPLES)
        add_test(NAME ex_app_quickstart_contract
            COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/app/quickstart_contract.sh
                $<TARGET_FILE:ex_app_quickstart>
                ${PROJECT_SOURCE_DIR}/examples/app/ex_app_quickstart.cpp)
        set_tests_properties(ex_app_quickstart_contract PROPERTIES
            TIMEOUT 30 LABELS examples)

        # Quickstart smoke: start, let it settle, then send SIGTERM and require 0.
        add_test(NAME ex_app_quickstart_smoke
            COMMAND bash -c
                "$<TARGET_FILE:ex_app_quickstart> --app-id QSTRT & pid=$!; sleep 2; kill -TERM $pid; wait $pid")
        set_tests_properties(ex_app_quickstart_smoke PROPERTIES TIMEOUT 30 LABELS examples)
        nexigen_test_mutual_exclusion(ex_app_quickstart_smoke)

        # The recorder round-trip needs the example plus the recorder tools;
        # sanitizer trees build with NEXIGEN_BUILD_TOOLS=OFF.
        if(NEXIGEN_BUILD_TOOLS)
            add_test(NAME quickstart_recorder_smoke
                COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/app/quickstart_recorder_smoke.sh
                    $<TARGET_FILE:ex_app_quickstart>
                    $<TARGET_FILE:nexigen_quickstart_sender>
                    $<TARGET_FILE:nexigen-recd>
                    $<TARGET_FILE:nexigen-export>)
            set_tests_properties(quickstart_recorder_smoke PROPERTIES
                TIMEOUT 60 LABELS "examples;recorder")
            nexigen_test_mutual_exclusion(quickstart_recorder_smoke)
        endif()
    endif()

    # COM-gated policy test: ComPolicy diagnostics, app tag and log frame.
    add_executable(nexigen_app_policies_com_tests app/policies_com_test.cpp)
    target_link_libraries(nexigen_app_policies_com_tests PRIVATE
        nexigen_app nexigen_logging_com nexigen_metrics_com nexigen_tracing_com nexigen_com
        Threads::Threads)
    add_test(NAME nexigen_app_policies_com_tests COMMAND nexigen_app_policies_com_tests)
    set_tests_properties(nexigen_app_policies_com_tests PROPERTIES TIMEOUT 600)
    nexigen_test_mutual_exclusion(nexigen_app_policies_com_tests)
endif()

# Юнит-тесты nexigen::exec: создание каталогов, metadata, генерация настроек.
add_executable(nexigen_exec_tests
    exec/execution_manager_test.cpp
    exec/execution_manager_process_test.cpp
    exec/execution_manager_privilege_test.cpp)
target_link_libraries(nexigen_exec_tests PRIVATE nexigen_exec Threads::Threads)

add_test(NAME nexigen_exec_tests COMMAND nexigen_exec_tests)
set_tests_properties(nexigen_exec_tests PROPERTIES TIMEOUT 600)

add_executable(nexigen_exec_status_snapshot_tests exec/status_snapshot_test.cpp)
target_link_libraries(nexigen_exec_status_snapshot_tests PRIVATE nexigen_exec Threads::Threads)
add_test(NAME nexigen_exec_status_snapshot_tests COMMAND nexigen_exec_status_snapshot_tests)
set_tests_properties(nexigen_exec_status_snapshot_tests PROPERTIES TIMEOUT 120)

add_executable(nexigen_exec_cgroup_accounting_tests exec/cgroup_accounting_test.cpp)
target_link_libraries(nexigen_exec_cgroup_accounting_tests PRIVATE nexigen_exec Threads::Threads)
add_test(NAME nexigen_exec_cgroup_accounting_tests COMMAND nexigen_exec_cgroup_accounting_tests)
set_tests_properties(nexigen_exec_cgroup_accounting_tests PROPERTIES TIMEOUT 300)

# Юнит-тесты suite-манифеста, политики рестартов и артефактов.
add_executable(nexigen_app_suite_tests
    exec/app_suite_test.cpp
    exec/app_suite_manifest_test.cpp
    exec/app_suite_state_test.cpp
    exec/app_suite_policy_test.cpp
    exec/app_suite_artifacts_test.cpp
    exec/app_suite_launch_test.cpp)
target_link_libraries(nexigen_app_suite_tests PRIVATE nexigen_exec Threads::Threads)
target_compile_definitions(nexigen_app_suite_tests PRIVATE
    NEXIGEN_SCHEMA_EXAMPLE_DIR="${CMAKE_SOURCE_DIR}/schemas/examples")
if(NEXIGEN_COM_BACKEND_IS_ICEORYX2)
    target_link_libraries(nexigen_app_suite_tests PRIVATE nexigen_exec_control nexigen_com)
    target_compile_definitions(nexigen_app_suite_tests PRIVATE NEXIGEN_TEST_HAS_COM=1)
endif()

add_test(NAME nexigen_app_suite_tests COMMAND nexigen_app_suite_tests)
set_tests_properties(nexigen_app_suite_tests PROPERTIES TIMEOUT 900)

add_executable(nexigen_exec_telemetry_tests exec/app_suite_telemetry_test.cpp)
target_link_libraries(nexigen_exec_telemetry_tests PRIVATE nexigen_exec Threads::Threads)
target_compile_definitions(nexigen_exec_telemetry_tests PRIVATE
    NEXIGEN_SCHEMA_EXAMPLE_DIR="${CMAKE_SOURCE_DIR}/schemas/examples")
if(NEXIGEN_COM_BACKEND_IS_ICEORYX2)
    target_link_libraries(nexigen_exec_telemetry_tests PRIVATE
        nexigen_exec_control nexigen_com nexigen_logging_com nexigen_metrics_com
        nexigen_logging nexigen_metrics nexigen_recorder nexigen_runtime)
    target_compile_definitions(nexigen_exec_telemetry_tests PRIVATE NEXIGEN_TEST_HAS_COM=1)
endif()
add_test(NAME nexigen_exec_telemetry_tests COMMAND nexigen_exec_telemetry_tests)
set_tests_properties(nexigen_exec_telemetry_tests PROPERTIES TIMEOUT 120)

# Metrics-bridge suite manifest section, validation, generated config and
# launch-argument surface (change nexigen-metrics-bridge).
add_executable(nexigen_metrics_bridge_suite_tests exec/metrics_bridge_suite_test.cpp)
target_link_libraries(nexigen_metrics_bridge_suite_tests PRIVATE
    nexigen_exec nexigen_core nexigen_runtime nexigen_chrono nexigen_recorder
    nexigen_app nexigen_contracts nexigen_logging nexigen_metrics Threads::Threads)
target_compile_definitions(nexigen_metrics_bridge_suite_tests PRIVATE
    NEXIGEN_SCHEMA_EXAMPLE_DIR="${CMAKE_SOURCE_DIR}/schemas/examples")
add_test(NAME nexigen_metrics_bridge_suite_tests COMMAND nexigen_metrics_bridge_suite_tests)
set_tests_properties(nexigen_metrics_bridge_suite_tests PROPERTIES TIMEOUT 120)

if(NEXIGEN_COM_BACKEND_IS_ICEORYX2)
    add_executable(nexigen_metrics_bridge_em_gating_tests exec/metrics_bridge_em_gating_test.cpp)
    target_link_libraries(nexigen_metrics_bridge_em_gating_tests PRIVATE
        nexigen_state_client nexigen_exec nexigen_core nexigen_runtime nexigen_app
        nexigen_recorder nexigen_com Threads::Threads)
    add_test(NAME nexigen_metrics_bridge_em_gating_tests
        COMMAND nexigen_metrics_bridge_em_gating_tests)
    set_tests_properties(nexigen_metrics_bridge_em_gating_tests PROPERTIES TIMEOUT 120)
endif()

# Suite supervisor control-host boundary and gate-OFF dependency gating
# (change close-hygiene, task 2.2): a fake ControlHost drives the installed
# start/stop/restart/recovery handlers in the forked supervisor.
add_executable(nexigen_suite_supervisor_tests exec/suite_supervisor_control_test.cpp)
target_link_libraries(nexigen_suite_supervisor_tests PRIVATE nexigen_exec Threads::Threads)
add_test(NAME nexigen_suite_supervisor_tests COMMAND nexigen_suite_supervisor_tests)
set_tests_properties(nexigen_suite_supervisor_tests PROPERTIES TIMEOUT 600)

# Юнит-тесты Function Group registry, dependency/root-state JSON и Machine
# Manifest (change quality-9-5, coverage depth): без COM, чтобы не-COM
# coverage-сборка не считала эти TU нулевыми.
add_executable(nexigen_exec_registry_tests exec/registry_test.cpp)
target_link_libraries(nexigen_exec_registry_tests PRIVATE nexigen_exec Threads::Threads)

add_test(NAME nexigen_exec_registry_tests COMMAND nexigen_exec_registry_tests)
set_tests_properties(nexigen_exec_registry_tests PROPERTIES TIMEOUT 300)

# Stop-path primitives: group signalling, settle polling and exit-record
# finalization (change raise-aggregate-coverage, task 3.2).
add_executable(nexigen_instance_stop_tests exec/instance_stop_test.cpp)
target_link_libraries(nexigen_instance_stop_tests PRIVATE nexigen_exec Threads::Threads)
add_test(NAME nexigen_instance_stop_tests COMMAND nexigen_instance_stop_tests)
set_tests_properties(nexigen_instance_stop_tests PROPERTIES TIMEOUT 120)

# Instance layout and atomic JSON file I/O error branches (change
# raise-aggregate-coverage, task 3.2).
add_executable(nexigen_instance_io_tests exec/instance_io_test.cpp)
target_link_libraries(nexigen_instance_io_tests PRIVATE nexigen_exec Threads::Threads)
add_test(NAME nexigen_instance_io_tests COMMAND nexigen_instance_io_tests)
set_tests_properties(nexigen_instance_io_tests PROPERTIES TIMEOUT 120)

# Pure suite planning helpers: initial state and dependency-ordered
# termination (change raise-aggregate-coverage, task 3.2).
add_executable(nexigen_suite_helpers_tests exec/suite_helpers_test.cpp)
target_link_libraries(nexigen_suite_helpers_tests PRIVATE nexigen_exec Threads::Threads)
add_test(NAME nexigen_suite_helpers_tests COMMAND nexigen_suite_helpers_tests)
set_tests_properties(nexigen_suite_helpers_tests PROPERTIES TIMEOUT 120)

# Low-level supervisor helpers: pipe I/O, liveness, /proc identity and the
# start-report handshake (change raise-aggregate-coverage, task 3.2).
add_executable(nexigen_sys_helpers_tests exec/sys_helpers_test.cpp)
target_link_libraries(nexigen_sys_helpers_tests PRIVATE nexigen_exec Threads::Threads)
add_test(NAME nexigen_sys_helpers_tests COMMAND nexigen_sys_helpers_tests)
set_tests_properties(nexigen_sys_helpers_tests PROPERTIES TIMEOUT 120)

# Cold child-setup primitives: cgroup, capabilities, credentials, resources
# (change raise-aggregate-coverage, task 3.2).
add_executable(nexigen_child_setup_tests exec/child_setup_test.cpp)
target_link_libraries(nexigen_child_setup_tests PRIVATE nexigen_exec Threads::Threads)
add_test(NAME nexigen_child_setup_tests COMMAND nexigen_child_setup_tests)
set_tests_properties(nexigen_child_setup_tests PROPERTIES TIMEOUT 120)

# ARXML parser and manifest-detection edge paths (change
# raise-aggregate-coverage, task 3.1).
add_executable(nexigen_exec_manifest_accessor_tests exec/manifest_accessor_test.cpp)
target_link_libraries(nexigen_exec_manifest_accessor_tests PRIVATE nexigen_exec Threads::Threads)
add_test(NAME nexigen_exec_manifest_accessor_tests COMMAND nexigen_exec_manifest_accessor_tests)
set_tests_properties(nexigen_exec_manifest_accessor_tests PROPERTIES TIMEOUT 120)

# Юнит-тесты ChildProcess — жизненный цикл одного дочернего приложения.
add_executable(nexigen_child_process_tests exec/child_process_test.cpp)
target_link_libraries(nexigen_child_process_tests PRIVATE nexigen_exec Threads::Threads)

add_test(NAME nexigen_child_process_tests COMMAND nexigen_child_process_tests)
set_tests_properties(nexigen_child_process_tests PROPERTIES TIMEOUT 300)

add_executable(nexigen_exec_logging_tests exec/execution_manager_logging_test.cpp)
target_link_libraries(nexigen_exec_logging_tests PRIVATE nexigen_exec Threads::Threads)

add_test(NAME nexigen_exec_logging_tests COMMAND nexigen_exec_logging_tests)
set_tests_properties(nexigen_exec_logging_tests PROPERTIES TIMEOUT 300)

# Юнит-тесты обнаружения execution-time budget violation: cpu.stat, throttled
# state, per-group meter и edge-triggered log на tick'е супервизора.
add_executable(nexigen_exec_edge_paths_tests exec/exec_edge_paths_test.cpp)
target_link_libraries(nexigen_exec_edge_paths_tests PRIVATE nexigen_exec Threads::Threads)
add_test(NAME nexigen_exec_edge_paths_tests COMMAND nexigen_exec_edge_paths_tests)
set_tests_properties(nexigen_exec_edge_paths_tests PROPERTIES TIMEOUT 120)

add_executable(nexigen_exec_time_budgets_tests exec/execution_time_budgets_test.cpp)
target_link_libraries(nexigen_exec_time_budgets_tests PRIVATE nexigen_exec Threads::Threads)

add_test(NAME nexigen_exec_time_budgets_tests COMMAND nexigen_exec_time_budgets_tests)
set_tests_properties(nexigen_exec_time_budgets_tests PROPERTIES TIMEOUT 300)

# Юнит-тесты nexigen::com — словарь ошибок, имена сервисов, Node и концепт
# Message<T>. Только при NEXIGEN_ENABLE_COM=ON (зависимость от iceoryx2).
if(NEXIGEN_ENABLE_COM)
    add_library(nexigen_com_public_headers_probe OBJECT
        com/stub_public_headers_probe.cpp)
    target_link_libraries(nexigen_com_public_headers_probe PRIVATE nexigen_com)
endif()

if(NEXIGEN_COM_BACKEND_IS_ICEORYX2)
    add_executable(nexigen_com_tests
        com/com_test_support.cpp
        com/com_vocabulary_test.cpp
        com/run_scope_test.cpp
        com/com_pubsub_test.cpp
        com/com_services_test.cpp
        com/com_e2e_test.cpp
        com/com_failures_test.cpp
        com/com_failures_wave1_test.cpp
        com/com_failures_wave1_events_test.cpp
        com/backend_seam_test.cpp
        com/com_test_main.cpp
        com/telemetry_spool_test.cpp)
    target_link_libraries(nexigen_com_tests PRIVATE nexigen_com iceoryx2-cxx::static-lib-cxx Threads::Threads)

    add_test(NAME nexigen_com_tests COMMAND nexigen_com_tests)
    set_tests_properties(nexigen_com_tests PROPERTIES TIMEOUT 600)
    nexigen_test_mutual_exclusion(nexigen_com_tests)

    add_executable(nexigen_com_spool_config_api_tests
        com/telemetry_spool_config_api_test.cpp)
    target_link_libraries(nexigen_com_spool_config_api_tests PRIVATE
        nexigen_com Threads::Threads)
    add_test(NAME nexigen_com_spool_config_api_tests
        COMMAND nexigen_com_spool_config_api_tests)
    set_tests_properties(nexigen_com_spool_config_api_tests PROPERTIES TIMEOUT 120)

    add_executable(nexigen_error_mapping_tests com/error_mapping_test.cpp)
    target_link_libraries(nexigen_error_mapping_tests PRIVATE nexigen_com iceoryx2-cxx::static-lib-cxx)

    add_test(NAME nexigen_error_mapping_tests COMMAND nexigen_error_mapping_tests)
    set_tests_properties(nexigen_error_mapping_tests PROPERTIES TIMEOUT 60)

    add_executable(nexigen_com_branch_tests com/branch_depth_test.cpp)
    target_link_libraries(nexigen_com_branch_tests PRIVATE nexigen_com)

    add_test(NAME nexigen_com_branch_tests COMMAND nexigen_com_branch_tests)
    set_tests_properties(nexigen_com_branch_tests PROPERTIES TIMEOUT 60)

    add_executable(nexigen_event_system_tests
        com/event_system_test_support.cpp
        com/event_system_vocabulary_test.cpp
        com/event_system_transport_test.cpp
        com/event_system_waitset_test.cpp
        com/event_system_test_main.cpp)
    target_link_libraries(nexigen_event_system_tests PRIVATE nexigen_com iceoryx2-cxx::static-lib-cxx Threads::Threads)
    target_compile_definitions(nexigen_event_system_tests PRIVATE NEXIGEN_EVENT_SYSTEM_TESTING)

    add_test(NAME nexigen_event_system_tests COMMAND nexigen_event_system_tests)
    set_tests_properties(nexigen_event_system_tests PROPERTIES TIMEOUT 600)

    # Микробенч латентности горячего пути логгера поверх iceoryx2
    # (change bench-log-iceoryx2-latency): печатает медиану/p99/p99.9/max,
    # строгий sanity-гейт (a+event <= 2 мкс) только в Release x86-64.
    add_executable(nexigen_com_latency_tests com/latency_test.cpp)
    target_link_libraries(nexigen_com_latency_tests PRIVATE nexigen_com Threads::Threads)
    if(NEXIGEN_STRICT_LATENCY_TESTS)
        target_compile_definitions(nexigen_com_latency_tests PRIVATE
            $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:NEXIGEN_COM_STRICT_LATENCY>)
    endif()

    add_test(NAME nexigen_com_latency_tests COMMAND nexigen_com_latency_tests)
    set_tests_properties(nexigen_com_latency_tests PROPERTIES TIMEOUT 600)
    nexigen_test_exclusive(nexigen_com_latency_tests)

    # Юнит-тесты nexigen::phm — health channel, supervision, recovery, manifest.
    add_executable(nexigen_phm_tests
        phm/phm_test.cpp
        phm/phm_manifest_watchdog_test.cpp
        phm/phm_identity_entity_test.cpp)
    target_link_libraries(nexigen_phm_tests PRIVATE nexigen_phm Threads::Threads)

    add_test(NAME nexigen_phm_tests COMMAND nexigen_phm_tests)
    set_tests_properties(nexigen_phm_tests PROPERTIES TIMEOUT 600)
    nexigen_test_mutual_exclusion(nexigen_phm_tests)

    add_executable(nexigen_phm_observability_tests phm/phm_observability_test.cpp)
    target_link_libraries(nexigen_phm_observability_tests PRIVATE nexigen_phm Threads::Threads)
    add_test(NAME nexigen_phm_observability_tests COMMAND nexigen_phm_observability_tests)
    set_tests_properties(nexigen_phm_observability_tests PROPERTIES TIMEOUT 120)

    add_executable(nexigen_phm_status_snapshot_tests phm/phm_status_snapshot_test.cpp)
    target_link_libraries(nexigen_phm_status_snapshot_tests PRIVATE nexigen_phm Threads::Threads)
    add_test(NAME nexigen_phm_status_snapshot_tests COMMAND nexigen_phm_status_snapshot_tests)
    set_tests_properties(nexigen_phm_status_snapshot_tests PROPERTIES TIMEOUT 120)

    add_executable(nexigen_phmd_internal_tests phm/phmd_internal_test.cpp)
    target_link_libraries(nexigen_phmd_internal_tests PRIVATE
        nexigen_phmd_runtime nexigen_phm nexigen_sm nexigen_logging_com nexigen_metrics_com
        nexigen_logging nexigen_metrics nexigen_com nexigen_recorder nexigen_runtime
        nexigen_chrono nexigen_core Threads::Threads)
    target_compile_definitions(nexigen_phmd_internal_tests PRIVATE
        NEXIGEN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    add_test(NAME nexigen_phmd_internal_tests COMMAND nexigen_phmd_internal_tests)
    set_tests_properties(nexigen_phmd_internal_tests PROPERTIES TIMEOUT 120)
    nexigen_test_mutual_exclusion(nexigen_phmd_internal_tests)

    # Юнит-тесты nexigen::sm — state machine, arbitration, ipc, recovery, telemetry.
    add_executable(nexigen_sm_tests
        sm/sm_test.cpp
        sm/sm_root_ucm_test.cpp
        sm/sm_lsm_test.cpp
        sm/sm_lsm_runtime_json_test.cpp
        sm/sm_daemon_behaviour_test.cpp)
    target_link_libraries(nexigen_sm_tests PRIVATE
        nexigen_sm_runtime nexigen_sm nexigen_phm nexigen_com nexigen_logging_com
        nexigen_metrics_com nexigen_logging nexigen_metrics nexigen_recorder nexigen_runtime
        Threads::Threads)

    add_test(NAME nexigen_sm_tests COMMAND nexigen_sm_tests)
    set_tests_properties(nexigen_sm_tests PROPERTIES TIMEOUT 600)
    nexigen_test_mutual_exclusion(nexigen_sm_tests)

    add_executable(nexigen_sm_observability_tests
        sm/sm_observability_test.cpp
        sm/sm_ipc_wiring_test.cpp)
    target_link_libraries(nexigen_sm_observability_tests PRIVATE nexigen_sm_runtime nexigen_sm
        nexigen_phm nexigen_com nexigen_logging_com nexigen_metrics_com nexigen_logging
        nexigen_metrics nexigen_recorder nexigen_runtime iceoryx2-cxx::static-lib-cxx
        Threads::Threads)
    add_test(NAME nexigen_sm_observability_tests COMMAND nexigen_sm_observability_tests)
    set_tests_properties(nexigen_sm_observability_tests PROPERTIES TIMEOUT 120)
    nexigen_test_mutual_exclusion(nexigen_sm_observability_tests)

    add_executable(nexigen_sm_status_snapshot_tests sm/sm_status_snapshot_test.cpp)
    target_link_libraries(nexigen_sm_status_snapshot_tests PRIVATE nexigen_sm iceoryx2-cxx::static-lib-cxx Threads::Threads)
    add_test(NAME nexigen_sm_status_snapshot_tests COMMAND nexigen_sm_status_snapshot_tests)
    set_tests_properties(nexigen_sm_status_snapshot_tests PROPERTIES TIMEOUT 120)
    nexigen_test_mutual_exclusion(nexigen_sm_status_snapshot_tests)

    add_executable(nexigen_recd_internal_tests tools/recd_internal_test.cpp)
    target_link_libraries(nexigen_recd_internal_tests PRIVATE
        nexigen_recd_runtime nexigen_recorder_com nexigen_recorder nexigen_chrono nexigen_sm
        nexigen_com nexigen_logging nexigen_tracing nexigen_runtime nexigen_core Threads::Threads)
    add_test(NAME nexigen_recd_internal_tests COMMAND nexigen_recd_internal_tests)
    set_tests_properties(nexigen_recd_internal_tests PROPERTIES TIMEOUT 120)

    add_executable(nexigen_chronod_internal_tests tools/chronod_internal_test.cpp)
    target_link_libraries(nexigen_chronod_internal_tests PRIVATE
        nexigen_chrono nexigen_recorder nexigen_com nexigen_logging_com nexigen_metrics_com
        nexigen_logging nexigen_metrics nexigen_runtime nexigen_core Threads::Threads)
    add_test(NAME nexigen_chronod_internal_tests COMMAND nexigen_chronod_internal_tests)
    set_tests_properties(nexigen_chronod_internal_tests PROPERTIES TIMEOUT 120)

    add_executable(nexigen_sm_internal_tests tools/sm_internal_test.cpp)
    target_link_libraries(nexigen_sm_internal_tests PRIVATE
        nexigen_sm_runtime nexigen_sm nexigen_phm nexigen_logging_com nexigen_metrics_com
        nexigen_recorder nexigen_logging nexigen_metrics nexigen_com nexigen_runtime nexigen_core
        Threads::Threads)
    target_compile_definitions(nexigen_sm_internal_tests PRIVATE
        NEXIGEN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    add_test(NAME nexigen_sm_internal_tests COMMAND nexigen_sm_internal_tests)
    set_tests_properties(nexigen_sm_internal_tests PROPERTIES TIMEOUT 120)

    add_executable(nexigen_rootfg_runtime_fixture_tests
        tools/rootfg_runtime_fixture_test.cpp)
    target_link_libraries(nexigen_rootfg_runtime_fixture_tests PRIVATE
        nexigen_exec nexigen_chrono nexigen_recorder nexigen_sm nexigen_phm
        nexigen_runtime nexigen_core Threads::Threads)
    target_compile_definitions(nexigen_rootfg_runtime_fixture_tests PRIVATE
        NEXIGEN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    add_test(NAME nexigen_rootfg_runtime_fixture_tests
        COMMAND nexigen_rootfg_runtime_fixture_tests)
    set_tests_properties(nexigen_rootfg_runtime_fixture_tests PROPERTIES TIMEOUT 60)

    # Юнит-тесты nexigen::exec::StateClient (change add-sm).
    add_executable(nexigen_state_client_tests
        exec/state_client_test.cpp
        exec/state_client_rootfg_test.cpp
        exec/state_client_foundation_test.cpp)
    target_link_libraries(nexigen_state_client_tests PRIVATE
        nexigen_state_client nexigen_com nexigen_sm Threads::Threads)

    add_test(NAME nexigen_state_client_tests COMMAND nexigen_state_client_tests)
    set_tests_properties(nexigen_state_client_tests PROPERTIES TIMEOUT 600)
    nexigen_test_mutual_exclusion(nexigen_state_client_tests)

    # Branch-focused StateClient coverage (change raise-aggregate-coverage,
    # task 3.2): deterministic handlers and tracker, no child processes.
    add_executable(nexigen_state_client_branch_tests exec/state_client_branch_test.cpp)
    target_link_libraries(nexigen_state_client_branch_tests PRIVATE
        nexigen_state_client nexigen_com Threads::Threads)
    add_test(NAME nexigen_state_client_branch_tests
             COMMAND nexigen_state_client_branch_tests)
    set_tests_properties(nexigen_state_client_branch_tests PROPERTIES TIMEOUT 300)
    nexigen_test_mutual_exclusion(nexigen_state_client_branch_tests)

    # Юнит-тесты оркестрации EM (change add-em-orchestration).
    add_executable(nexigen_em_orchestration_tests exec/em_orchestration_test.cpp)
    target_link_libraries(nexigen_em_orchestration_tests PRIVATE
        nexigen_state_client nexigen_com nexigen_sm Threads::Threads)

    add_test(NAME nexigen_em_orchestration_tests COMMAND nexigen_em_orchestration_tests)
    set_tests_properties(nexigen_em_orchestration_tests PROPERTIES TIMEOUT 600)

    # Suite control host (change unify-exec-suite-control-path): readiness
    # gating, start/stop handlers, and restart reset through the COM host.
    add_executable(nexigen_suite_control_tests exec/suite_control_test.cpp)
    target_link_libraries(nexigen_suite_control_tests PRIVATE
        nexigen_exec_control nexigen_com nexigen_sm nexigen_phm iceoryx2-cxx::static-lib-cxx Threads::Threads)

    add_test(NAME nexigen_suite_control_tests COMMAND nexigen_suite_control_tests)
    set_tests_properties(nexigen_suite_control_tests PROPERTIES TIMEOUT 600)
    nexigen_test_mutual_exclusion(nexigen_suite_control_tests)

    add_executable(nexigen_em_status_snapshot_tests exec/em_status_snapshot_test.cpp)
    target_link_libraries(nexigen_em_status_snapshot_tests PRIVATE
        nexigen_exec_control nexigen_com nexigen_exec Threads::Threads)
    add_test(NAME nexigen_em_status_snapshot_tests COMMAND nexigen_em_status_snapshot_tests)
    set_tests_properties(nexigen_em_status_snapshot_tests PROPERTIES TIMEOUT 120)
    nexigen_test_mutual_exclusion(nexigen_em_status_snapshot_tests)

    # Execution-time metric sink (change execution-time-budgets): the COM
    # factory publishes a counter frame on the run-scoped metrics service.
    add_executable(nexigen_exec_time_budgets_com_tests exec/execution_time_budgets_com_test.cpp)
    target_link_libraries(nexigen_exec_time_budgets_com_tests PRIVATE
        nexigen_exec_control nexigen_com Threads::Threads)
    target_compile_definitions(nexigen_exec_time_budgets_com_tests PRIVATE NEXIGEN_ENABLE_COM=1)

    add_test(NAME nexigen_exec_time_budgets_com_tests COMMAND nexigen_exec_time_budgets_com_tests)
    set_tests_properties(nexigen_exec_time_budgets_com_tests PROPERTIES TIMEOUT 60)
    nexigen_test_mutual_exclusion(nexigen_exec_time_budgets_com_tests)

    # End-to-end trace propagation: com custom header + tracing context
    # (change add-trace-propagation).
    add_executable(nexigen_trace_roundtrip_tests tracing/trace_roundtrip_test.cpp)
    target_link_libraries(nexigen_trace_roundtrip_tests PRIVATE
        nexigen_com nexigen_tracing Threads::Threads)

    add_test(NAME nexigen_trace_roundtrip_tests COMMAND nexigen_trace_roundtrip_tests)
    set_tests_properties(nexigen_trace_roundtrip_tests PROPERTIES TIMEOUT 600)

    # Юнит-тесты nexigen::tracing::ComTraceSink (change
    # add-iceoryx2-trace-sink): round-trip, memo cache, overflow/sequence,
    # allocation freedom and the 400 ns on_event latency gate.
    add_executable(nexigen_tracing_com_tests
        tracing/com_trace_sink_test.cpp
        tracing/tracing_test_support.cpp)
    target_link_libraries(nexigen_tracing_com_tests PRIVATE
        nexigen_tracing_com Threads::Threads)
    if(NEXIGEN_STRICT_LATENCY_TESTS)
        target_compile_definitions(nexigen_tracing_com_tests PRIVATE
            $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:NEXIGEN_TRACING_STRICT_LATENCY>)
    endif()

    add_test(NAME nexigen_tracing_com_tests COMMAND nexigen_tracing_com_tests)
    set_tests_properties(nexigen_tracing_com_tests PROPERTIES TIMEOUT 600)
    nexigen_test_exclusive(nexigen_tracing_com_tests)

    # Юнит- и e2e-тесты TraceDaemon (change add-trace-daemon): ring, snapshot
    # format, retention, session drain/trigger/coalescing, readiness, mlock.
    add_executable(nexigen_trace_daemon_tests
        tracing/trace_daemon_test.cpp
        tracing/tracing_test_support.cpp)
    target_link_libraries(nexigen_trace_daemon_tests PRIVATE
        nexigen_tracing_com nexigen_chrono nexigen_sm Threads::Threads)

    add_test(NAME nexigen_trace_daemon_tests COMMAND nexigen_trace_daemon_tests)
    set_tests_properties(nexigen_trace_daemon_tests PROPERTIES TIMEOUT 600)

    # Юнит-тесты nexigen::logging::ComLogger (change add-iceoryx2-logger).
    add_executable(nexigen_logging_com_tests logging/com_logger_test.cpp)
    target_link_libraries(nexigen_logging_com_tests PRIVATE
        nexigen_logging_com Threads::Threads)

    add_test(NAME nexigen_logging_com_tests COMMAND nexigen_logging_com_tests)
    set_tests_properties(nexigen_logging_com_tests PROPERTIES TIMEOUT 600)

    # Юнит-тесты nexigen-logd (change add-log-daemon). The real-daemon e2e suite
    # runs the actual binary, so it is passed the target path when tools are
    # built (tests configure before tools, but the generator expression resolves
    # after both).
    add_executable(nexigen_logging_com_daemon_tests
        logging/log_daemon_test.cpp
        logging/log_daemon_real_test.cpp)
    target_link_libraries(nexigen_logging_com_daemon_tests PRIVATE
        nexigen_logging_com Threads::Threads)

    if(NEXIGEN_BUILD_TOOLS)
        add_test(NAME nexigen_logging_com_daemon_tests
            COMMAND nexigen_logging_com_daemon_tests $<TARGET_FILE:nexigen-logd>)
    else()
        add_test(NAME nexigen_logging_com_daemon_tests COMMAND nexigen_logging_com_daemon_tests)
    endif()
    set_tests_properties(nexigen_logging_com_daemon_tests PROPERTIES TIMEOUT 600)

    # Юнит-тесты nexigen::metrics::ComMetricSink (change add-metrics-daemon).
    add_executable(nexigen_metrics_com_tests metrics/com_metric_sink_test.cpp)
    target_link_libraries(nexigen_metrics_com_tests PRIVATE
        nexigen_metrics_com Threads::Threads)

    # The recorder daemon configuration and event gap tracker moved into
    # nexigen::recorder (change raise-tools-coverage, design D3); their tests
    # are part of nexigen_recorder_tests now.

    add_executable(nexigen_recd_producer tools/recd_producer.cpp)
    target_link_libraries(nexigen_recd_producer PRIVATE nexigen_com Threads::Threads)
    if(NEXIGEN_BUILD_TOOLS)
        add_test(NAME nexigen_recd_smoke
            COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tools/recd_smoke.sh
                    $<TARGET_FILE:nexigen-recd>
                    $<TARGET_FILE:nexigen_recd_producer>
                    $<TARGET_FILE:nexigen-export>)
        set_tests_properties(nexigen_recd_smoke PROPERTIES TIMEOUT 60 LABELS "tools")
        nexigen_test_mutual_exclusion(nexigen_recd_smoke)

        # Option parsing, unavailable-service and lifecycle contract for the
        # collector entry point (change raise-aggregate-coverage, task 2.1).
        add_test(NAME nexigen_recd_cli
            COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tools/recd_cli_test.sh
                    $<TARGET_FILE:nexigen-recd>)
        set_tests_properties(nexigen_recd_cli PROPERTIES
            TIMEOUT 60 LABELS "tools")
        nexigen_test_mutual_exclusion(nexigen_recd_cli)

        # Recorder readiness reporting contract: runtime EM event listener
        # checks Running after initialization, none on failure, none unnamed.
        add_executable(nexigen_recd_ready_probe tools/recd_ready_probe.cpp)
        target_link_libraries(nexigen_recd_ready_probe PRIVATE nexigen_com nexigen_contracts Threads::Threads)
        add_test(NAME nexigen_recd_ready
            COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tools/recd_ready_test.sh
                    $<TARGET_FILE:nexigen-recd>
                    $<TARGET_FILE:nexigen_recd_ready_probe>)
        set_tests_properties(nexigen_recd_ready PROPERTIES
            TIMEOUT 60 LABELS "tools")
        nexigen_test_mutual_exclusion(nexigen_recd_ready)
    endif()

    add_executable(nexigen_recd_schema_producer tools/recd_schema_producer.cpp)
    target_link_libraries(nexigen_recd_schema_producer PRIVATE nexigen_com Threads::Threads)
    if(NEXIGEN_BUILD_TOOLS)
        add_test(NAME nexigen_recd_schema_smoke
            COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tools/recd_schema_smoke.sh
                    $<TARGET_FILE:nexigen-recd>
                    $<TARGET_FILE:nexigen_recd_schema_producer>
                    $<TARGET_FILE:nexigen-export>)
        set_tests_properties(nexigen_recd_schema_smoke PROPERTIES TIMEOUT 60 LABELS "tools")
        nexigen_test_mutual_exclusion(nexigen_recd_schema_smoke)
    endif()

    add_executable(nexigen_recd_video_producer tools/recd_video_producer.cpp)
    target_link_libraries(nexigen_recd_video_producer PRIVATE nexigen_com Threads::Threads)
    if(NEXIGEN_BUILD_TOOLS)
        add_test(NAME nexigen_recd_video_smoke
            COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tools/recd_video_smoke.sh
                    $<TARGET_FILE:nexigen-recd>
                    $<TARGET_FILE:nexigen_recd_video_producer>
                    $<TARGET_FILE:nexigen-export>)
        set_tests_properties(nexigen_recd_video_smoke PROPERTIES TIMEOUT 60 LABELS "tools")
        nexigen_test_mutual_exclusion(nexigen_recd_video_smoke)
    endif()

    add_test(NAME nexigen_metrics_com_tests COMMAND nexigen_metrics_com_tests)
    set_tests_properties(nexigen_metrics_com_tests PROPERTIES TIMEOUT 600)

    add_executable(nexigen_com_metrics_tests metrics/com_endpoint_counters_test.cpp)
    target_link_libraries(nexigen_com_metrics_tests PRIVATE nexigen_metrics_com Threads::Threads)
    add_test(NAME nexigen_com_metrics_tests COMMAND nexigen_com_metrics_tests)
    set_tests_properties(nexigen_com_metrics_tests PROPERTIES TIMEOUT 60 LABELS "tools")

    # End-to-end MetricsDaemon pipeline (change add-metrics-daemon).
    add_executable(nexigen_metrics_daemon_tests metrics/metrics_daemon_test.cpp)
    target_link_libraries(nexigen_metrics_daemon_tests PRIVATE
        nexigen_metrics_com Threads::Threads)

    add_test(NAME nexigen_metrics_daemon_tests COMMAND nexigen_metrics_daemon_tests)
    set_tests_properties(nexigen_metrics_daemon_tests PROPERTIES TIMEOUT 600)

    # nexigen::synchro — synchronization event layer (change
    # add-synchro-event-sync): protocol grid, generator, consumer, runner,
    # integration, allocation, and logging suites.
    add_executable(nexigen_synchro_tests
        synchro/main.cpp
        synchro/synchro_test_support.cpp
        synchro/protocol_test.cpp
        synchro/schedule_tracker_test.cpp
        synchro/generator_test.cpp
        synchro/consumer_test.cpp
        synchro/runner_test.cpp
        synchro/integration_test.cpp)
    target_link_libraries(nexigen_synchro_tests PRIVATE
        nexigen_synchro Threads::Threads)
    target_compile_definitions(nexigen_synchro_tests PRIVATE NEXIGEN_SYNCHRO_TESTING)

    add_test(NAME nexigen_synchro_tests COMMAND nexigen_synchro_tests)
    set_tests_properties(nexigen_synchro_tests PROPERTIES TIMEOUT 900)
    nexigen_test_exclusive(nexigen_synchro_tests)

    # Synchro declaration/definitions compile-surface probes (change
    # synchro-header-compile-surface, ADR 0053): declaration-only inclusion
    # compiles and links without the installed support headers, adding them
    # instantiates/links/runs the templates, and creating a generator without
    # the support header fails to link.
    add_executable(nexigen_synchro_declaration_only_probe
        synchro/compile_surface/synchro_declaration_only.cpp)
    target_link_libraries(nexigen_synchro_declaration_only_probe PRIVATE nexigen_synchro)
    add_test(NAME nexigen_synchro_declaration_only_probe
        COMMAND nexigen_synchro_declaration_only_probe)
    set_tests_properties(nexigen_synchro_declaration_only_probe PROPERTIES
        TIMEOUT 120 LABELS "synchro;compile-surface")

    add_executable(nexigen_synchro_with_support_probe
        synchro/compile_surface/synchro_with_support.cpp)
    target_link_libraries(nexigen_synchro_with_support_probe PRIVATE nexigen_synchro)
    add_test(NAME nexigen_synchro_with_support_probe
        COMMAND nexigen_synchro_with_support_probe)
    set_tests_properties(nexigen_synchro_with_support_probe PROPERTIES
        TIMEOUT 120 LABELS "synchro;compile-surface")

    add_executable(nexigen_synchro_without_support_negative EXCLUDE_FROM_ALL
        synchro/compile_surface/synchro_without_support.cpp)
    target_link_libraries(nexigen_synchro_without_support_negative PRIVATE nexigen_synchro)
    add_test(NAME nexigen_synchro_without_support_negative_link
        COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target
                nexigen_synchro_without_support_negative)
    set_tests_properties(nexigen_synchro_without_support_negative_link PROPERTIES
        WILL_FAIL TRUE TIMEOUT 300 LABELS "synchro;negative"
        RESOURCE_LOCK "nexigen-build-tree")

    # Negative-compile probe: non-trivially-copyable payloads (owning string,
    # virtuals, containers) must be rejected by concepts::Message at compile
    # time. Тот же механизм, что tests/core/negative_compile.sh.
    # The explicit -frtti below is intentional: negative_compile.sh invokes the
    # compiler directly without CMake target options, so it is outside the
    # nexigen_options build-mode flag (ADR 0048).
    get_target_property(_nexigen_com_iox2_includes iceoryx2-cxx::static-lib-cxx
        INTERFACE_INCLUDE_DIRECTORIES)
    set(_nexigen_com_iox2_inc_flags "")
    foreach(_nexigen_com_inc IN LISTS _nexigen_com_iox2_includes)
        list(APPEND _nexigen_com_iox2_inc_flags "-I${_nexigen_com_inc}")
    endforeach()
    add_test(NAME nexigen_com_message_negative_compile
        COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/core/negative_compile.sh
            ${CMAKE_CXX_COMPILER}
            ${CMAKE_CURRENT_SOURCE_DIR}/com/neg/message_non_pod_negative.cpp
            ${PROJECT_SOURCE_DIR}/include
            -frtti
            ${_nexigen_com_iox2_inc_flags})
    set_tests_properties(nexigen_com_message_negative_compile PROPERTIES TIMEOUT 300)
    unset(_nexigen_com_inc)
    unset(_nexigen_com_iox2_includes)
    unset(_nexigen_com_iox2_inc_flags)
elseif(NEXIGEN_ENABLE_COM)
    add_executable(nexigen_com_stub_smoke_tests com/stub_backend_smoke_test.cpp)
    target_link_libraries(nexigen_com_stub_smoke_tests PRIVATE nexigen_com Threads::Threads)
    add_test(NAME nexigen_com_stub_smoke_tests COMMAND nexigen_com_stub_smoke_tests)
    set_tests_properties(nexigen_com_stub_smoke_tests PROPERTIES
        TIMEOUT 60 LABELS "com;stub")
endif()

if(NEXIGEN_BUILD_TOOLS AND NEXIGEN_COM_BACKEND_IS_ICEORYX2)
    # The CLI tests drive the real nexigen-exec binary, which exists only when
    # tools are built with COM enabled; COM-free and tools=OFF configure must
    # still succeed with the remaining suites (analysis 2026-11-03 #20).
    add_test(NAME nexigen_run_cli_tests
             COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/exec/cli_test.sh
                     $<TARGET_FILE:nexigen-exec>)
    set_tests_properties(nexigen_run_cli_tests PROPERTIES TIMEOUT 300)
    nexigen_test_mutual_exclusion(nexigen_run_cli_tests)
endif()

# =============================================================================
# speedup-validation-loop 1.3: PCH-прелюд и тестовым исполняемым (тот же
# compiled state, что у библиотек: verified-равные дефайны, design D2).
# if(TARGET)-guard переживает включение/выключение опциональных тестов.
# =============================================================================
include(Pch)
foreach(_nexigen_test
        nexigen_core_tests
        nexigen_chrono_tests
        nexigen_chrono_branch_tests
        nexigen_logging_tests
        nexigen_metrics_tests
        nexigen_tracing_tests
        nexigen_diagnostics_tests
        nexigen_app_tests
        nexigen_app_policies_com_tests
        nexigen_exec_tests
        nexigen_app_suite_tests
        nexigen_exec_registry_tests
        nexigen_child_process_tests
        nexigen_exec_logging_tests
        nexigen_exec_time_budgets_tests
        nexigen_com_tests
        nexigen_com_latency_tests
        nexigen_phm_tests
        nexigen_sm_tests
        nexigen_state_client_tests
        nexigen_em_orchestration_tests
        nexigen_suite_control_tests
        nexigen_exec_time_budgets_com_tests
        nexigen_trace_roundtrip_tests
        nexigen_logging_com_tests
        nexigen_logging_com_daemon_tests
        nexigen_synchro_tests
        nexigen_canopen_observability_tests
        nexigen_canopen_decode_tests)
    if(TARGET ${_nexigen_test})
        nexigen_precompile(${_nexigen_test})
    endif()
endforeach()
unset(_nexigen_test)

# Cyclomatic complexity gate (spec quality/code-structure): the same check the
# `complexity-check` target runs, reachable from ctest so a local run reaches
# the CI verdict. The script exits 77 when lizard is missing, which CTest
# reports as "Skipped" instead of a false pass.
find_program(NEXIGEN_COMPLEXITY_PYTHON NAMES python3 python)
if(NEXIGEN_COMPLEXITY_PYTHON)
    add_test(NAME nexigen_complexity_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_complexity.py"
                --threshold 15
                "${PROJECT_SOURCE_DIR}/include"
                "${PROJECT_SOURCE_DIR}/src"
                "${PROJECT_SOURCE_DIR}/tests"
                "${PROJECT_SOURCE_DIR}/tools"
                "${PROJECT_SOURCE_DIR}/benchmarks")
    set_tests_properties(nexigen_complexity_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)

    # JSON field-extraction vocabulary gate (spec core/serialization): the
    # `read_*`/`collect_*` field readers keep a single definition site in
    # core, so a new module cannot re-fork the vocabulary.
    add_test(NAME nexigen_json_vocabulary_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_json_field_vocabulary.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_json_vocabulary_gate PROPERTIES
        LABELS "quality" TIMEOUT 300)

    # Scenario-map floor/target/annotation self-test (spec
    # quality/definition-of-done): global and staged module ratchet rules.
    add_test(NAME nexigen_scenario_map_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/gen_scenario_map.py" --self-test)
    set_tests_properties(nexigen_scenario_map_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Scenario-map soundness fixture tests (spec quality/definition-of-done):
    # owner resolution, fail-closed gate diagnostics and validated ci: evidence.
    add_test(NAME nexigen_scenario_map_soundness_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/scenario_map_soundness_test.py")
    set_tests_properties(nexigen_scenario_map_soundness_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Risk-tiered traceability policy fixture tests (spec
    # quality/definition-of-done, ADR 0091): risk registry, per-capability
    # floors, tier shares, critical target and dated target expiry.
    add_test(NAME nexigen_traceability_risk_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/traceability_risk_test.py")
    set_tests_properties(nexigen_traceability_risk_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Traceability floor ratchet fixture tests (spec
    # quality/definition-of-done, ADR 0093): raised floors accepted, regressions
    # rejected, risk baseline decreases and removed rows rejected without ADR.
    add_test(NAME nexigen_traceability_floor_ratchet_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/traceability_floor_ratchet_test.py")
    set_tests_properties(nexigen_traceability_floor_ratchet_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Critical scenario traceability closure and fail-closed policy fixtures
    # (spec quality/critical-scenario-traceability, ADR 0128).
    add_test(NAME nexigen_critical_scenario_traceability_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/critical_scenario_traceability_test.py")
    set_tests_properties(nexigen_critical_scenario_traceability_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)

    # Standard scenario traceability closure and fail-closed policy fixtures
    # (spec quality/standard-scenario-traceability, ADR 0142).
    add_test(NAME nexigen_standard_scenario_traceability_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/standard_scenario_traceability_test.py")
    set_tests_properties(nexigen_standard_scenario_traceability_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)

    # Standard residual traceability closure and fail-closed fixtures
    # (spec quality/standard-residual-traceability, ADR 0146).
    add_test(NAME nexigen_standard_residual_traceability_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/standard_residual_traceability_test.py")
    set_tests_properties(nexigen_standard_residual_traceability_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)

    # Quality low-tier traceability closure and fail-closed fixtures
    # (spec quality/low-tier-traceability, ADR 0147).
    add_test(NAME nexigen_low_tier_traceability_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/low_tier_traceability_test.py")
    set_tests_properties(nexigen_low_tier_traceability_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)

    # Module layering gate (spec quality/module-layering): the rank table, the
    # foreign-detail rule and the shrink-only baseline, with the same inputs as
    # scripts/run-quality-gates.sh so both report the same verdict.
    add_test(NAME nexigen_layering_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_layering.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_layering_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Scenario tests for the layering gate itself.
    add_test(NAME nexigen_layering_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/layering_gate_test.py")
    set_tests_properties(nexigen_layering_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Reviewed layering rules gate (spec quality/module-layering): library entry
    # points, sibling daemon names and bare top-level detail namespaces.
    add_test(NAME nexigen_layering_review_rules_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_layering_review_rules.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_layering_review_rules_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_layering_review_rules_gate_selftest
        COMMAND bash -c
                "\"${NEXIGEN_COMPLEXITY_PYTHON}\" \"${PROJECT_SOURCE_DIR}/cmake/check_layering_review_rules.py\" --self-test && \"${NEXIGEN_COMPLEXITY_PYTHON}\" \"${PROJECT_SOURCE_DIR}/tests/quality/layering_review_rules_gate_test.py\"")
    set_tests_properties(nexigen_layering_review_rules_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Definitions-support registry gate (ADR 0051): validate the single
    # manifest consumed by CMake, layering, install-surface and packaging.
    add_test(NAME nexigen_definitions_support_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_definitions_support.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_definitions_support_gate PROPERTIES
        LABELS "quality" TIMEOUT 300)

    add_test(NAME nexigen_definitions_support_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/definitions_support_test.py")
    set_tests_properties(nexigen_definitions_support_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 300)

    # Architecture-docs parity gate (spec quality/module-layering): the three
    # module tables and the mermaid map must state the ranks of
    # cmake/layering.tsv, also run from scripts/run-quality-gates.sh.
    add_test(NAME nexigen_architecture_docs_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_architecture_docs.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_architecture_docs_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Scenario tests for the architecture-docs gate itself.
    add_test(NAME nexigen_architecture_docs_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/architecture_docs_gate_test.py")
    set_tests_properties(nexigen_architecture_docs_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Quality-gates numeric summary parity gate (spec
    # quality/quality-gates-doc-parity, ADR 0125): generated summary region in
    # docs/agents/quality-gates.md vs ratchet, risk, scenario-map, specs and
    # closure/test-size registries. Same command/root as the static runner.
    add_test(NAME nexigen_quality_gates_docs_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_quality_gates_docs.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_quality_gates_docs_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_quality_gates_docs_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/quality_gates_docs_gate_test.py")
    set_tests_properties(nexigen_quality_gates_docs_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Docs drift gate (spec quality/docs-drift): active-document local links,
    # backticked source/documentation paths and forbidden legacy tokens against
    # the reviewed allowlist. Same inputs as scripts/run-quality-gates.sh.
    add_test(NAME nexigen_docs_links_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_docs_links.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_docs_links_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Fixture scenarios for the docs drift gate itself.
    add_test(NAME nexigen_docs_links_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/docs_drift_gate_test.py")
    set_tests_properties(nexigen_docs_links_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Russian Word-export helper self-test (spec quality/docs-export): offline
    # converter/validation checks without LibreOffice. The .doc binaries stay
    # manual release-checklist artifacts and are never regenerated by CI.
    add_test(NAME nexigen_regenerate_rus_docs_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/scripts/regenerate-rus-docs.py" --self-test)
    set_tests_properties(nexigen_regenerate_rus_docs_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Entrypoint integration scenarios for the architecture-facts gate: the
    # shared runner and the CTest command fail on a stale fact, and the
    # pre-commit hook blocks a staged stale document. Both use a temporary copy
    # of the working tree and never write to the repository.
    add_test(NAME nexigen_architecture_facts_integration_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/architecture_facts_integration_test.py")
    set_tests_properties(nexigen_architecture_facts_integration_test PROPERTIES
        LABELS "quality" TIMEOUT 300)

    # Contract tests for the sequential full test matrix runner: the committed
    # eight-cell manifest, stub configure/build/ctest success and failure
    # paths, non-overlap, fail-fast/--keep-going and dry-run. No compiler or
    # build tree is required.
    add_test(NAME nexigen_test_matrix_runner_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/test_matrix_runner_test.py")
    set_tests_properties(nexigen_test_matrix_runner_test PROPERTIES
        LABELS "quality" TIMEOUT 300)

    # Contract tests for scripts/validate.sh --tier ci: sequential configured
    # trees, default -j 64 and missing-tree failure with stub cmake/ctest.
    add_test(NAME nexigen_validate_script_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/validate_script_test.py")
    set_tests_properties(nexigen_validate_script_test PROPERTIES
        LABELS "quality" TIMEOUT 300)

    # Contract tests for scripts/clean.sh: dry-run default, canonical keep
    # list, newest-file age, safety skips and explicit --only deletion.
    add_test(NAME nexigen_clean_builds_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/clean_builds_test.py")
    set_tests_properties(nexigen_clean_builds_test PROPERTIES
        LABELS "quality" TIMEOUT 300)

    # CTest scheduling policy (ADR 0080): RUN_SERIAL is reserved for
    # allowlisted timing-sensitive tests; raw assignments fail.
    add_test(NAME nexigen_test_scheduling_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_test_scheduling.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_test_scheduling_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_test_scheduling_gate_selftest
        COMMAND bash -c
                "\"${NEXIGEN_COMPLEXITY_PYTHON}\" \"${PROJECT_SOURCE_DIR}/cmake/check_test_scheduling.py\" --self-test && \"${NEXIGEN_COMPLEXITY_PYTHON}\" \"${PROJECT_SOURCE_DIR}/tests/quality/test_scheduling_policy_test.py\"")
    set_tests_properties(nexigen_test_scheduling_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Bounded-parallel static gate runner fixture tests (ADR 0080).
    add_test(NAME nexigen_quality_gate_runner_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/quality_gate_runner_test.py")
    set_tests_properties(nexigen_quality_gate_runner_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Compiler-free calibration of committed measurement samples (ADR 0078).
    add_test(NAME nexigen_measurement_calibration_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/measurement_calibration_test.py")
    set_tests_properties(nexigen_measurement_calibration_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Compiler-free spec consistency test (ADR 0084): definition-of-done,
    # compile-surface and public-surface values match their recorded authorities.
    add_test(NAME nexigen_spec_consistency_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/spec_consistency_test.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_spec_consistency_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Link-graph gate (spec quality/link-graph): the target-to-module table,
    # the include-versus-link rule, the rank direction and the shrink-only
    # baseline, with the same inputs as scripts/run-quality-gates.sh.
    add_test(NAME nexigen_link_graph_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_link_graph.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_link_graph_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Scenario tests for the link-graph gate itself.
    add_test(NAME nexigen_link_graph_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/link_graph_gate_test.py")
    set_tests_properties(nexigen_link_graph_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Scenario tests for cmake/check_latency.py (spec quality/latency): the
    # artifact schema, missing/stale/short rows, the p99.9 report and the
    # mixed-method warning.
    add_test(NAME nexigen_latency_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/latency_gate_test.py")
    set_tests_properties(nexigen_latency_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Release-bar verdicts, including the latency missing-artifact SKIP and the
    # `--strict` FAIL path.
    add_test(NAME nexigen_release_bar_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/release_bar.py" --self-test)
    set_tests_properties(nexigen_release_bar_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Coverage report self-test (spec quality/coverage): denominator, declared
    # exclusions and test-only tool source classification, compiler-free.
    add_test(NAME nexigen_coverage_report_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/coverage_report.py" --self-test)
    set_tests_properties(nexigen_coverage_report_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Report-only test-cycle wall-time budget helper (spec
    # quality/definition-of-done, ADR 0068): strict budget grammar, known
    # scopes, missing-observation SKIP and non-failing overrun reporting.
    add_test(NAME nexigen_test_cycle_report_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/report_test_cycle.py" --self-test)
    set_tests_properties(nexigen_test_cycle_report_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Compiler-free measurement-protocol self-tests (spec quality/header-cost,
    # ADR 0060): warmup/interleaved rounds, spread/schema and row preservation.
    add_test(NAME nexigen_measure_header_cost_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/measure_header_cost.py" --self-test)
    set_tests_properties(nexigen_measure_header_cost_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_measure_build_budget_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/measure_build_budget.py" --self-test)
    set_tests_properties(nexigen_measure_build_budget_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # clang-tidy gate (spec quality/tidy-baseline): the built-in rule self-test
    # (toolchain, version, grammar, families, PCH, write) and the scenario tests
    # with a stub analyzer (version gate before analysis, counted rows,
    # shrink-only matching, write mode, PCH substitution). Neither needs a
    # compiler, a build tree or the pinned wheel.
    add_test(NAME nexigen_tidy_gate_unit
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_tidy.py" --self-test)
    set_tests_properties(nexigen_tidy_gate_unit PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_tidy_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/tidy_gate_test.py")
    set_tests_properties(nexigen_tidy_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Configure-level isolation: the default tree has no nexigen-latency and the
    # opt-in tree leaves nexigen_exec sources/definitions unchanged.
    add_test(NAME nexigen_latency_isolation_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/latency_isolation_test.py"
                --source "${PROJECT_SOURCE_DIR}"
                --build-dir "${CMAKE_BINARY_DIR}"
                --cmake "${CMAKE_COMMAND}")
    set_tests_properties(nexigen_latency_isolation_test PROPERTIES
        LABELS "quality" TIMEOUT 300)

    # Packaging contract: tools ON generates install rules/targets for
    # nexigen-export, while tools OFF omits it (configure-only).
    add_test(NAME nexigen_packaging_tests
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/packaging/packaging_contract_test.py"
                --source-dir "${PROJECT_SOURCE_DIR}"
                --build-dir "${CMAKE_BINARY_DIR}"
                --cmake "${CMAKE_COMMAND}")
    set_tests_properties(nexigen_packaging_tests PROPERTIES
        LABELS "quality" TIMEOUT 300)
    # No shared lock: packaging_contract_test.py configures and builds only
    # isolated temporary directories and uses no raw iceoryx2 services.
    set_tests_properties(nexigen_packaging_tests PROPERTIES PROCESSORS 32)

    # Per-module CMake split equivalence (change module-surface): the current
    # configure must reproduce the target sources, includes, definitions,
    # options, links and PCH recorded in the committed fixture.
    if(NEXIGEN_ENABLE_COM AND NOT NEXIGEN_COM_BACKEND STREQUAL "stub")
        set(_nexigen_configure_fixture
            "${PROJECT_SOURCE_DIR}/tests/quality/fixtures/configure-baseline-com.tsv")
    elseif(NEXIGEN_ENABLE_COM)
        set(_nexigen_configure_fixture "")
    else()
        set(_nexigen_configure_fixture
            "${PROJECT_SOURCE_DIR}/tests/quality/fixtures/configure-baseline-nocom.tsv")
    endif()
    if(_nexigen_configure_fixture STREQUAL "")
        add_test(NAME nexigen_configure_equivalence
            COMMAND sh -c "echo 'configure-equivalence: skipped (stub backend)'; exit 77")
        set_tests_properties(nexigen_configure_equivalence PROPERTIES
            SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    else()
        add_test(NAME nexigen_configure_equivalence
            COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                    "${PROJECT_SOURCE_DIR}/cmake/check_configure_baseline.py"
                    "${_nexigen_configure_fixture}"
                    "${CMAKE_BINARY_DIR}/configure-current.tsv"
                    --label "${CMAKE_BUILD_TYPE}")
        set_tests_properties(nexigen_configure_equivalence PROPERTIES
            LABELS "quality" TIMEOUT 120)
    endif()

    # Installed header tree equals the public ownership set (change
    # module-surface). The complete surface exists only in a COM build, where
    # every exported adapter target contributes its file set; the non-COM entry
    # stays visible to traceability as an explicit skip.
    if(NEXIGEN_ENABLE_COM)
        add_test(NAME nexigen_install_surface_test
            COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                    "${PROJECT_SOURCE_DIR}/tests/quality/install_surface_test.py"
                    --build-dir "${CMAKE_BINARY_DIR}"
                    --source-dir "${PROJECT_SOURCE_DIR}")
        set_tests_properties(nexigen_install_surface_test PROPERTIES
            LABELS "quality" TIMEOUT 300)
    else()
        add_test(NAME nexigen_install_surface_test
            COMMAND sh -c "echo 'install-surface: skipped (COM off)'; exit 77")
        set_tests_properties(nexigen_install_surface_test PROPERTIES
            SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    endif()

    # Standalone include cost of the moved tool-support CanClient header
    # (advisory note in app/compile-surface: corroborating evidence only).
    # The header needs COM transport includes, so only COM builds measure it.
    if(NEXIGEN_ENABLE_COM)
        add_test(NAME nexigen_can_client_header_cost
            COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                    "${PROJECT_SOURCE_DIR}/cmake/check_can_client_header_cost.py"
                    --root "${PROJECT_SOURCE_DIR}"
                    --build-dir "${CMAKE_BINARY_DIR}")
        set_tests_properties(nexigen_can_client_header_cost PROPERTIES
            LABELS "tools;can" TIMEOUT 120)
    endif()

    # JSON-free header list (spec core/json-free-vocabulary): listed headers
    # must never reach an nlohmann include through their project closure.
    add_test(NAME nexigen_json_free_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_json_free.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_json_free_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Scenario tests for the JSON-free gate itself.
    add_test(NAME nexigen_json_free_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/json_free_gate_test.py")
    set_tests_properties(nexigen_json_free_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Header closure budget (change split-application, spec app/compile-surface):
    # the facade and the CAN adapter may not regrow their transitive include
    # surface. Same inputs as scripts/run-quality-gates.sh.
    add_test(NAME nexigen_header_closure_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_header_closure.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_header_closure_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_header_closure_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/header_closure_gate_test.py")
    set_tests_properties(nexigen_header_closure_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Header source-size budget (spec quality/header-cost, ADR 0089): any header
    # over 1 000 lines needs a shrink-only row, and every size-budgeted header
    # needs a closure-budget row.
    add_test(NAME nexigen_header_size_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_header_size.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_header_size_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_header_size_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/header_size_gate_test.py")
    set_tests_properties(nexigen_header_size_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Test-source size budget (spec quality/code-structure, ADR 0095): any test
    # source over 1 500 lines needs a shrink-only row.
    add_test(NAME nexigen_test_size_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_test_size.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_test_size_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_test_size_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/test_size_gate_test.py")
    set_tests_properties(nexigen_test_size_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Build budget (spec quality/header-cost): fan-in, public surface, the
    # header ratio (reference), JSON reach and closure concentration. The
    # self-test covers the reference row and both causal metrics without a
    # build tree.
    add_test(NAME nexigen_build_budget_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_build_budget.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_build_budget_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_build_budget_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_build_budget.py" --self-test)
    set_tests_properties(nexigen_build_budget_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Public-surface compression scenarios (ADR 0122, quality/public-surface-compression).
    add_test(NAME nexigen_public_surface_compression_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/public_surface_compression_test.py")
    set_tests_properties(nexigen_public_surface_compression_test PROPERTIES
        LABELS "quality" TIMEOUT 300)

    # Test-suite wave 3 retirement scenarios (ADR 0124, quality/test-suite-size-retirement).
    add_test(NAME nexigen_test_suite_retirement_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/test_suite_retirement_test.py")
    set_tests_properties(nexigen_test_suite_retirement_test PROPERTIES
        LABELS "quality" TIMEOUT 300)

    # com vocabulary/transport split (spec com/compiled-units): every com
    # header is classified, and a vocabulary header may not reach iceoryx2 or
    # nlohmann/json.hpp. Same inputs as scripts/run-quality-gates.sh.
    add_test(NAME nexigen_com_dependencies_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_com_dependencies.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_com_dependencies_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_com_dependencies_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/com_dependencies_gate_test.py")
    set_tests_properties(nexigen_com_dependencies_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)
    # The compile-cost probe measures standalone CPU time with a tight bound;
    # reserve a full parallel slot so it runs without host-load contention.
    set_tests_properties(nexigen_com_dependencies_gate_selftest PROPERTIES
        PROCESSORS 64)

    # Library headers must not print (spec app/compile-surface).
    add_test(NAME nexigen_header_prints_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_header_prints.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_header_prints_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_header_prints_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_header_prints.py" --self-test)
    set_tests_properties(nexigen_header_prints_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Module namespace gate (change runtime-namespace, ADR 0026): a public
    # header declares its names in its own module's namespace. Same inputs as
    # scripts/run-quality-gates.sh so both report the same verdict.
    add_test(NAME nexigen_module_namespace_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_module_namespace.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_module_namespace_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_module_namespace_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_module_namespace.py" --self-test)
    set_tests_properties(nexigen_module_namespace_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Viewer-duplication gate (spec quality/viewer-common): a viewer may not
    # re-fork a file the shared layer owns, and a reference to a shared header
    # the layer no longer ships fails. Same inputs as
    # scripts/run-quality-gates.sh so both report the same verdict.
    add_test(NAME nexigen_viewer_duplication_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_viewer_duplication.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_viewer_duplication_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_viewer_duplication_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_viewer_duplication.py" --self-test)
    set_tests_properties(nexigen_viewer_duplication_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Installed public surface: a detail-namespace helper is signature-backed or listed.
    add_test(NAME nexigen_public_surface_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_public_surface.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_public_surface_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_public_surface_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_public_surface.py" --self-test)
    set_tests_properties(nexigen_public_surface_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Privileged-tools boundary gate (spec quality/privileged-tools, ADR 0102):
    # registry, opt-in OFF option, read-only/token and packaging isolation.
    add_test(NAME nexigen_privileged_tools_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_privileged_tools.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_privileged_tools_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_privileged_tools_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/privileged_tools_gate_test.py")
    set_tests_properties(nexigen_privileged_tools_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Platform-contracts compatibility gate (spec quality/platform-contracts,
    # ADR 0104): registry, source markers, baseline version/ADR policy.
    add_test(NAME nexigen_contract_compatibility_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_contract_compatibility.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_contract_compatibility_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_contract_compatibility_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/platform_contracts_gate_test.py")
    set_tests_properties(nexigen_contract_compatibility_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Host-metric catalog contract gate (spec observe/host-metric-catalog,
    # ADR 0105): catalog schema, emitted metric extraction, baseline version
    # and platform-contract synchronization.
    add_test(NAME nexigen_host_metric_catalog_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_host_metrics_catalog.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_host_metric_catalog_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_host_metric_catalog_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/host_metric_catalog_gate_test.py")
    set_tests_properties(nexigen_host_metric_catalog_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Shared host-facts registry and adapter gate (change host-facts-layer,
    # ADR 0106): registry schema, one-to-one bridge coverage, observe paths,
    # read-only shared sources and platform contract synchronization.
    add_test(NAME nexigen_host_facts_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_host_facts.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_host_facts_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_host_facts_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/host_facts_gate_test.py")
    set_tests_properties(nexigen_host_facts_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Unified public construction-config API registry gate (spec
    # quality/config-api, ADR 0114): strict multi-module field registry, member
    # extraction, per-module rules and validated-type checks.
    add_test(NAME nexigen_config_api_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_config_api.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_config_api_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_config_api_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/config_api_gate_test.py")
    set_tests_properties(nexigen_config_api_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # External JSON schema compatibility gate (spec quality/json-schema-contracts,
    # ADR 0107): catalog schema, schema metadata/refs, golden examples,
    # platform-contract sync and baseline version/ADR compatibility.
    add_test(NAME nexigen_json_schema_compatibility_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_json_schema_compatibility.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_json_schema_compatibility_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_json_schema_compatibility_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/json_schema_compatibility_gate_test.py")
    set_tests_properties(nexigen_json_schema_compatibility_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Generated JSON schema descriptor drift gate (change json-schema-conformance,
    # ADR 0109): generator --check, manifest/descriptor/catalog parity + report.
    add_test(NAME nexigen_json_contract_generated_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_json_contract_generated.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_json_contract_generated_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_json_contract_generated_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/json_contract_generated_gate_test.py")
    set_tests_properties(nexigen_json_contract_generated_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # JSON schema field-coverage manifest/probe gate (change
    # json-schema-production-validation, ADR 0110).
    add_test(NAME nexigen_json_schema_field_coverage_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_json_schema_field_coverage.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_json_schema_field_coverage_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_json_schema_field_coverage_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/json_schema_field_coverage_gate_test.py")
    set_tests_properties(nexigen_json_schema_field_coverage_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # JSON schema profile/normalizer enforcement gate (change
    # json-schema-enforcement, ADR 0111).
    add_test(NAME nexigen_json_schema_enforcement_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_json_schema_enforcement.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_json_schema_enforcement_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_json_schema_enforcement_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/json_schema_enforcement_gate_test.py")
    set_tests_properties(nexigen_json_schema_enforcement_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Shared Python JSON schema engine and parity oracle.
    add_test(NAME nexigen_json_schema_engine_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/json_schema_engine_test.py")
    set_tests_properties(nexigen_json_schema_engine_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Shared JSON-schema runtime and profile contract scenarios (ADR 0123).
    add_test(NAME nexigen_json_schema_runtime_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/json_schema_runtime_test.py")
    set_tests_properties(nexigen_json_schema_runtime_test PROPERTIES
        LABELS "quality" TIMEOUT 300)

    # Compiled generated schema data and paired owner outputs (ADR 0126).
    add_test(NAME nexigen_json_schema_compiled_data_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/json_schema_compiled_data_test.py")
    set_tests_properties(nexigen_json_schema_compiled_data_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Compiled-data ownership and closeout scenarios (ADR 0127).
    add_test(NAME nexigen_json_schema_compiled_data_ownership_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/json_schema_compiled_data_ownership_test.py")
    set_tests_properties(nexigen_json_schema_compiled_data_ownership_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Tooling closeout efficiency and archive-fact ledger scenarios (ADR 0127).
    add_test(NAME nexigen_tooling_closeout_efficiency_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/tooling_closeout_efficiency_test.py")
    set_tests_properties(nexigen_tooling_closeout_efficiency_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    add_test(NAME nexigen_archive_fact_corrections_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/archive_fact_corrections_test.py")
    set_tests_properties(nexigen_archive_fact_corrections_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Quick architecture hygiene scenarios (ADR 0129).
    add_test(NAME nexigen_quick_architecture_hygiene_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/quick_architecture_hygiene_test.py")
    set_tests_properties(nexigen_quick_architecture_hygiene_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Low-risk public-surface retirement scenarios (ADR 0130).
    add_test(NAME nexigen_public_surface_retirement_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/public_surface_retirement_test.py")
    set_tests_properties(nexigen_public_surface_retirement_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Public-surface exception closure scenarios (ADR 0131).
    add_test(NAME nexigen_public_surface_exception_closure_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/public_surface_exception_closure_test.py")
    set_tests_properties(nexigen_public_surface_exception_closure_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Wide header closure scenarios (ADR 0132).
    add_test(NAME nexigen_wide_header_closure_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/wide_header_closure_test.py")
    set_tests_properties(nexigen_wide_header_closure_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # COM transport backend seam scenarios (ADR 0136).
    add_test(NAME nexigen_com_transport_backend_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/com_transport_backend_test.py")
    set_tests_properties(nexigen_com_transport_backend_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Hub retirement scenarios (ADR 0133).
    add_test(NAME nexigen_retire_nexigen_hub_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/retire_nexigen_hub_test.py")
    set_tests_properties(nexigen_retire_nexigen_hub_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Documentation record integrity scenarios (ADR 0134).
    add_test(NAME nexigen_documentation_integrity_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/documentation_integrity_test.py")
    set_tests_properties(nexigen_documentation_integrity_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Platform support tiers, build profiles and config-map scenarios (ADR 0141).
    add_test(NAME nexigen_platform_support_test
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/platform_support_test.py")
    set_tests_properties(nexigen_platform_support_test PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Detail-privacy gate (change install-public-surface, spec
    # quality/detail-privacy): a public header may not include its own
    # module's detail headers, and the dated baseline only shrinks. Same inputs
    # as scripts/run-quality-gates.sh so both report the same verdict.
    add_test(NAME nexigen_detail_privacy_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_detail_privacy.py"
                --root "${PROJECT_SOURCE_DIR}")
    set_tests_properties(nexigen_detail_privacy_gate PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Scenario tests for the detail-privacy gate itself.
    add_test(NAME nexigen_detail_privacy_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/detail_privacy_gate_test.py")
    set_tests_properties(nexigen_detail_privacy_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # No file-level include cycle in the project header graph.
    add_test(NAME nexigen_json_free_cycles
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/json_free_candidates.py" --cycles)
    set_tests_properties(nexigen_json_free_cycles PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # Regression self-tests for the lint guards (change
    # fix-naming-guard-digit-separators): an apostrophe digit separator must not
    # hide a following violation from the literal stripper.
    add_test(NAME nexigen_lint_guard_selftest
        COMMAND bash -c
                "\"${NEXIGEN_COMPLEXITY_PYTHON}\" \"${PROJECT_SOURCE_DIR}/cmake/check_naming.py\" --self-test && \"${NEXIGEN_COMPLEXITY_PYTHON}\" \"${PROJECT_SOURCE_DIR}/cmake/check_result_value.py\" --self-test && \"${NEXIGEN_COMPLEXITY_PYTHON}\" \"${PROJECT_SOURCE_DIR}/cmake/check_json_field_vocabulary.py\" --self-test")
    set_tests_properties(nexigen_lint_guard_selftest PROPERTIES
        LABELS "quality" TIMEOUT 120)

    # RTTI policy (ADR 0048): production sources are RTTI-free and every
    # project compile command carries the build-mode RTTI flag.
    add_test(NAME nexigen_rtti_gate
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/cmake/check_rtti_policy.py"
                --root "${PROJECT_SOURCE_DIR}"
                --compile-commands "${CMAKE_BINARY_DIR}/compile_commands.json"
                --expect-rtti "${NEXIGEN_ENABLE_COM}")
    set_tests_properties(nexigen_rtti_gate PROPERTIES
        LABELS "quality" TIMEOUT 300)

    add_test(NAME nexigen_rtti_gate_selftest
        COMMAND "${NEXIGEN_COMPLEXITY_PYTHON}"
                "${PROJECT_SOURCE_DIR}/tests/quality/rtti_gate_test.py")
    set_tests_properties(nexigen_rtti_gate_selftest PROPERTIES
        LABELS "quality" TIMEOUT 300)
else()
    message(WARNING "nexigen_complexity_gate not registered — python3 not found")
    # The link-graph gate reports itself skipped (never a false pass) when the
    # interpreter is unavailable, so the CTest entry stays meaningful without
    # python3.
    add_test(NAME nexigen_link_graph_gate
        COMMAND sh -c "echo 'link-graph: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_link_graph_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_link_graph_gate_selftest
        COMMAND sh -c "echo 'link-graph selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_link_graph_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_layering_gate
        COMMAND sh -c "echo 'layering: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_layering_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_layering_gate_selftest
        COMMAND sh -c "echo 'layering selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_layering_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_definitions_support_gate
        COMMAND sh -c "echo 'definitions-support gate: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_definitions_support_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_definitions_support_gate_selftest
        COMMAND sh -c "echo 'definitions-support gate selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_definitions_support_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_latency_gate_selftest
        COMMAND sh -c "echo 'latency gate selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_latency_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_release_bar_selftest
        COMMAND sh -c "echo 'release-bar selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_release_bar_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_measure_header_cost_selftest
        COMMAND sh -c "echo 'measure-header-cost selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_measure_header_cost_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_measure_build_budget_selftest
        COMMAND sh -c "echo 'measure-build-budget selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_measure_build_budget_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_test_cycle_report_selftest
        COMMAND sh -c "echo 'test-cycle report selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_test_cycle_report_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_latency_isolation_test
        COMMAND sh -c "echo 'latency isolation test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_latency_isolation_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_packaging_tests
        COMMAND sh -c "echo 'packaging contract test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_packaging_tests PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_test_matrix_runner_test
        COMMAND sh -c "echo 'test-matrix runner test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_test_matrix_runner_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_validate_script_test
        COMMAND sh -c "echo 'validate script test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_validate_script_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_clean_builds_test
        COMMAND sh -c "echo 'clean-builds test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_clean_builds_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_test_scheduling_gate
        COMMAND sh -c "echo 'test-scheduling gate: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_test_scheduling_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_test_scheduling_gate_selftest
        COMMAND sh -c "echo 'test-scheduling selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_test_scheduling_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_quality_gate_runner_test
        COMMAND sh -c "echo 'quality gate runner test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_quality_gate_runner_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_measurement_calibration_test
        COMMAND sh -c "echo 'measurement calibration test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_measurement_calibration_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_spec_consistency_test
        COMMAND sh -c "echo 'spec-consistency test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_spec_consistency_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_detail_privacy_gate
        COMMAND sh -c "echo 'detail-privacy: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_detail_privacy_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_detail_privacy_gate_selftest
        COMMAND sh -c "echo 'detail-privacy selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_detail_privacy_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_module_namespace_gate
        COMMAND sh -c "echo 'module-namespace: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_module_namespace_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_module_namespace_gate_selftest
        COMMAND sh -c "echo 'module-namespace selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_module_namespace_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_layering_review_rules_gate
        COMMAND sh -c "echo 'layering-review-rules: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_layering_review_rules_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_layering_review_rules_gate_selftest
        COMMAND sh -c "echo 'layering-review-rules selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_layering_review_rules_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_viewer_duplication_gate
        COMMAND sh -c "echo 'viewer-duplication: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_viewer_duplication_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_viewer_duplication_gate_selftest
        COMMAND sh -c "echo 'viewer-duplication selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_viewer_duplication_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_privileged_tools_gate
        COMMAND sh -c "echo 'privileged-tools gate: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_privileged_tools_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_privileged_tools_gate_selftest
        COMMAND sh -c "echo 'privileged-tools selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_privileged_tools_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_contract_compatibility_gate
        COMMAND sh -c "echo 'platform-contracts gate: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_contract_compatibility_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_contract_compatibility_gate_selftest
        COMMAND sh -c "echo 'platform-contracts selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_contract_compatibility_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_host_metric_catalog_gate
        COMMAND sh -c "echo 'host-metric-catalog gate: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_host_metric_catalog_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_host_metric_catalog_gate_selftest
        COMMAND sh -c "echo 'host-metric-catalog selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_host_metric_catalog_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_host_facts_gate
        COMMAND sh -c "echo 'host-facts gate: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_host_facts_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_host_facts_gate_selftest
        COMMAND sh -c "echo 'host-facts selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_host_facts_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_config_api_gate
        COMMAND sh -c "echo 'config-api gate: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_config_api_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_config_api_gate_selftest
        COMMAND sh -c "echo 'config-api selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_config_api_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_json_schema_compatibility_gate
        COMMAND sh -c "echo 'json-schema compatibility gate: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_json_schema_compatibility_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_json_schema_compatibility_gate_selftest
        COMMAND sh -c "echo 'json-schema compatibility selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_json_schema_compatibility_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_json_contract_generated_gate
        COMMAND sh -c "echo 'json-contract generated gate: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_json_contract_generated_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_json_contract_generated_gate_selftest
        COMMAND sh -c "echo 'json-contract generated selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_json_contract_generated_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_json_schema_field_coverage_gate
        COMMAND sh -c "echo 'json-schema field coverage gate: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_json_schema_field_coverage_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_json_schema_field_coverage_gate_selftest
        COMMAND sh -c "echo 'json-schema field coverage selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_json_schema_field_coverage_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_json_schema_engine_test
        COMMAND sh -c "echo 'json-schema engine test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_json_schema_engine_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_json_schema_runtime_test
        COMMAND sh -c "echo 'json-schema runtime test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_json_schema_runtime_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_json_schema_compiled_data_test
        COMMAND sh -c "echo 'json-schema compiled data test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_json_schema_compiled_data_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_json_schema_compiled_data_ownership_test
        COMMAND sh -c "echo 'json-schema compiled data ownership test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_json_schema_compiled_data_ownership_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_tooling_closeout_efficiency_test
        COMMAND sh -c "echo 'tooling closeout efficiency test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_tooling_closeout_efficiency_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_archive_fact_corrections_test
        COMMAND sh -c "echo 'archive fact corrections test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_archive_fact_corrections_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_quick_architecture_hygiene_test
        COMMAND sh -c "echo 'quick architecture hygiene test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_quick_architecture_hygiene_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_public_surface_retirement_test
        COMMAND sh -c "echo 'public surface retirement test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_public_surface_retirement_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_public_surface_exception_closure_test
        COMMAND sh -c "echo 'public surface exception closure test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_public_surface_exception_closure_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_wide_header_closure_test
        COMMAND sh -c "echo 'wide header closure test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_wide_header_closure_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_com_transport_backend_test
        COMMAND sh -c "echo 'com transport backend test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_com_transport_backend_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_retire_nexigen_hub_test
        COMMAND sh -c "echo 'retire nexigen hub test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_retire_nexigen_hub_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_documentation_integrity_test
        COMMAND sh -c "echo 'documentation integrity test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_documentation_integrity_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_platform_support_test
        COMMAND sh -c "echo 'platform support test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_platform_support_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_rtti_gate
        COMMAND sh -c "echo 'rtti-policy: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_rtti_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_rtti_gate_selftest
        COMMAND sh -c "echo 'rtti-policy selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_rtti_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_quality_gates_docs_gate
        COMMAND sh -c "echo 'quality-gates docs summary: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_quality_gates_docs_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_quality_gates_docs_gate_selftest
        COMMAND sh -c "echo 'quality-gates docs summary selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_quality_gates_docs_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_docs_links_gate
        COMMAND sh -c "echo 'docs-links: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_docs_links_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_docs_links_gate_selftest
        COMMAND sh -c "echo 'docs-links selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_docs_links_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_regenerate_rus_docs_selftest
        COMMAND sh -c "echo 'regenerate-rus-docs selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_regenerate_rus_docs_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_scenario_map_soundness_test
        COMMAND sh -c "echo 'scenario-map soundness test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_scenario_map_soundness_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_traceability_risk_test
        COMMAND sh -c "echo 'traceability risk test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_traceability_risk_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_traceability_floor_ratchet_test
        COMMAND sh -c "echo 'traceability floor ratchet test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_traceability_floor_ratchet_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_critical_scenario_traceability_test
        COMMAND sh -c "echo 'critical scenario traceability test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_critical_scenario_traceability_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_standard_scenario_traceability_test
        COMMAND sh -c "echo 'standard scenario traceability test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_standard_scenario_traceability_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_standard_residual_traceability_test
        COMMAND sh -c "echo 'standard residual traceability test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_standard_residual_traceability_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_low_tier_traceability_test
        COMMAND sh -c "echo 'low-tier traceability test: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_low_tier_traceability_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_header_size_gate
        COMMAND sh -c "echo 'header-size: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_header_size_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_header_size_gate_selftest
        COMMAND sh -c "echo 'header-size selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_header_size_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_test_size_gate
        COMMAND sh -c "echo 'test-size gate: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_test_size_gate PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_test_size_gate_selftest
        COMMAND sh -c "echo 'test-size selftest: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_test_size_gate_selftest PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 120)
    add_test(NAME nexigen_public_surface_compression_test
        COMMAND sh -c "echo 'public-surface-compression: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_public_surface_compression_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
    add_test(NAME nexigen_test_suite_retirement_test
        COMMAND sh -c "echo 'test-suite-retirement: skipped (python3 not found)'; exit 77")
    set_tests_properties(nexigen_test_suite_retirement_test PROPERTIES
        SKIP_RETURN_CODE 77 LABELS "quality" TIMEOUT 300)
endif()

# Юнит-тесты nexigen::recorder: raw session writer/reader, schema registry,
# dataset inventory, video references and recovery (change add-recorder-raw-format).
add_executable(nexigen_recorder_tests
    recorder/recorder_test.cpp
    recorder/recorder_storage_test.cpp
    recorder/recorder_video_test.cpp
    recorder/recorder_codec_test.cpp
    recorder/recorder_serialization_test.cpp
    recorder/recorder_validation_test.cpp
    recorder/recorder_telemetry_test.cpp
    recorder/recorder_v4_test.cpp)
target_link_libraries(nexigen_recorder_tests PRIVATE nexigen_recorder Threads::Threads)
target_compile_definitions(nexigen_recorder_tests PRIVATE
    NEXIGEN_SCHEMA_EXAMPLE_DIR="${CMAKE_SOURCE_DIR}/schemas/examples")

add_test(NAME nexigen_recorder_tests COMMAND nexigen_recorder_tests)
set_tests_properties(nexigen_recorder_tests PROPERTIES TIMEOUT 300 LABELS "recorder")

add_executable(nexigen_recorder_tail_tests recorder/recorder_tail_test.cpp)
target_link_libraries(nexigen_recorder_tail_tests PRIVATE nexigen_recorder Threads::Threads)
add_test(NAME nexigen_recorder_tail_tests COMMAND nexigen_recorder_tail_tests)
set_tests_properties(nexigen_recorder_tail_tests PROPERTIES TIMEOUT 300 LABELS "recorder")

# Video drain path (change video-as-com-stream): a frame published on a
# variable-size com topic lands in .nxvid and reads back byte-exact.
if(NEXIGEN_COM_BACKEND_IS_ICEORYX2)
    add_executable(nexigen_recorder_video_drain_tests recorder/video_drain_test.cpp)
    target_link_libraries(nexigen_recorder_video_drain_tests
        PRIVATE nexigen_recorder_com Threads::Threads)
    add_test(NAME nexigen_recorder_video_drain_tests COMMAND nexigen_recorder_video_drain_tests)
    set_tests_properties(nexigen_recorder_video_drain_tests
        PROPERTIES TIMEOUT 300 LABELS "recorder;com")
endif()

# JSON schema conformance (change json-schema-conformance, ADR 0109):
# shared parity fixtures + real config/manifest emitters and parsers validated
# through generated build-tree-only descriptors (COM-free compatible).
add_executable(nexigen_json_schema_conformance_tests
    contracts/json_schema_conformance_test.cpp)
target_link_libraries(nexigen_json_schema_conformance_tests PRIVATE
    nexigen_json_contract_support nexigen_core nexigen_runtime nexigen_chrono
    nexigen_logging nexigen_metrics nexigen_tracing nexigen_exec nexigen_recorder
    nexigen_app Threads::Threads)
if(NEXIGEN_ENABLE_COM)
    target_link_libraries(nexigen_json_schema_conformance_tests PRIVATE nexigen_com)
else()
    # COM-free schema conformance still exercises the spool config JSON
    # dialect; compile the config translation unit and generated validator unit
    # without the iceoryx2 module.
    target_sources(nexigen_json_schema_conformance_tests PRIVATE
        ${PROJECT_SOURCE_DIR}/src/com/telemetry_spool_config.cpp
        ${PROJECT_SOURCE_DIR}/src/com/generated/json_schema_validation.cpp)
endif()
target_sources(nexigen_json_schema_conformance_tests PRIVATE
    ${PROJECT_SOURCE_DIR}/tools/nexigen-observe/src/generated/json_schema_validation.cpp)
target_compile_definitions(nexigen_json_schema_conformance_tests PRIVATE
    NEXIGEN_SCHEMA_EXAMPLE_DIR="${CMAKE_SOURCE_DIR}/schemas/examples"
    NEXIGEN_PARITY_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/tests/contracts/fixtures/parity"
    NEXIGEN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
if(NEXIGEN_BUILD_PROBE)
    target_link_libraries(nexigen_json_schema_conformance_tests PRIVATE nexigen_probe_core)
    target_compile_definitions(nexigen_json_schema_conformance_tests PRIVATE
        NEXIGEN_TEST_HAS_PROBE=1)
else()
    target_sources(nexigen_json_schema_conformance_tests PRIVATE
        ${PROJECT_SOURCE_DIR}/tools/nexigen-probe/src/generated/json_schema_validation.cpp)
endif()
add_test(NAME nexigen_json_schema_conformance_tests
    COMMAND nexigen_json_schema_conformance_tests)
set_tests_properties(nexigen_json_schema_conformance_tests PROPERTIES
    TIMEOUT 300 LABELS "contracts;json-schema")

# Cross-module payload contract tests (change layering-contracts).
# The golden test freezes layout, text, JSON and transport type identity of
# every payload moved from exec/phm/sm into nexigen::contracts; the shim test
# pins the old exec/phm/sm names to the contracts types.
add_executable(nexigen_contracts_tests contracts/payload_golden_test.cpp)
target_link_libraries(nexigen_contracts_tests PRIVATE nexigen_contracts)
if(NEXIGEN_ENABLE_COM)
    target_compile_definitions(nexigen_contracts_tests PRIVATE NEXIGEN_CONTRACTS_COM=1)
    # The COM identity pin uses typeid and inherits -frtti from nexigen_options
    # through the COM build mode (ADR 0048); no source-level override is needed.
endif()
add_test(NAME nexigen_contracts_tests COMMAND nexigen_contracts_tests)
set_tests_properties(nexigen_contracts_tests PROPERTIES TIMEOUT 300 LABELS "contracts")
