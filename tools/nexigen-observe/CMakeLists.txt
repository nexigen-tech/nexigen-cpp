# nexigen-observe — read-only observability console (Linux/COM-only, no installed headers).
set(NEXIGEN_OBSERVE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(NEXIGEN_OBSERVE_INCLUDE "${NEXIGEN_OBSERVE_DIR}/include")
set(NEXIGEN_OBSERVE_GENERATED "${NEXIGEN_OBSERVE_DIR}/src/assets/generated_assets.cpp")

find_package(Python3 COMPONENTS Interpreter)
if(NOT Python3_EXECUTABLE)
    message(FATAL_ERROR "nexigen-observe requires Python 3 for build-time asset embedding")
endif()

file(GLOB_RECURSE NEXIGEN_OBSERVE_UI_FILES CONFIGURE_DEPENDS
    "${NEXIGEN_OBSERVE_DIR}/ui/*")
add_custom_command(
    OUTPUT "${NEXIGEN_OBSERVE_GENERATED}"
    COMMAND "${Python3_EXECUTABLE}" "${NEXIGEN_OBSERVE_DIR}/scripts/embed_assets.py"
            --ui-dir "${NEXIGEN_OBSERVE_DIR}/ui"
            --output "${NEXIGEN_OBSERVE_GENERATED}"
    DEPENDS "${NEXIGEN_OBSERVE_DIR}/scripts/embed_assets.py" ${NEXIGEN_OBSERVE_UI_FILES}
    COMMENT "Embedding nexigen-observe UI assets"
    VERBATIM)
add_custom_target(nexigen_observe_assets_generate DEPENDS "${NEXIGEN_OBSERVE_GENERATED}")

add_library(nexigen_observe_model STATIC
    src/model/types.cpp
    src/model/config.cpp
    src/model/time_series.cpp
    src/generated/json_schema_validation.cpp)
target_include_directories(nexigen_observe_model PUBLIC "${NEXIGEN_OBSERVE_INCLUDE}")
target_compile_definitions(nexigen_observe_model PUBLIC JSON_NOEXCEPTION=1 _GNU_SOURCE)
target_link_libraries(nexigen_observe_model PUBLIC
    nexigen_core nexigen_chrono nexigen_runtime nlohmann_json::nlohmann_json)

add_library(nexigen_observe_host STATIC src/host/host_collector.cpp)
target_include_directories(nexigen_observe_host PUBLIC "${NEXIGEN_OBSERVE_INCLUDE}")
target_compile_definitions(nexigen_observe_host PUBLIC JSON_NOEXCEPTION=1 _GNU_SOURCE)
target_link_libraries(nexigen_observe_host PUBLIC
    nexigen_observe_model nexigen_core nexigen_runtime nexigen_host_facts)

add_library(nexigen_observe_log STATIC
    src/log/observe_console_ring.cpp
    src/log/observe_log.cpp
    src/log/observe_placement.cpp)
target_include_directories(nexigen_observe_log PUBLIC "${NEXIGEN_OBSERVE_INCLUDE}")
target_compile_definitions(nexigen_observe_log PUBLIC JSON_NOEXCEPTION=1 _GNU_SOURCE)
target_link_libraries(nexigen_observe_log PUBLIC
    nexigen_observe_model nexigen_logging nexigen_runtime nexigen_core)

add_library(nexigen_observe_live STATIC
    src/live/live_ring.cpp
    src/live/live_model.cpp
    src/live/live_model_proc.cpp
    src/live/live_model_offline.cpp
    src/live/live_model_views.cpp
    src/live/history.cpp
    src/live/snapshot_builder.cpp
    src/live/live_collector.cpp)
target_include_directories(nexigen_observe_live PUBLIC "${NEXIGEN_OBSERVE_INCLUDE}")
target_compile_definitions(nexigen_observe_live PUBLIC JSON_NOEXCEPTION=1 _GNU_SOURCE)
target_link_libraries(nexigen_observe_live PUBLIC
    nexigen_observe_model nexigen_observe_host nexigen_observe_log
    nexigen_com nexigen_chrono nexigen_exec nexigen_phm nexigen_sm nexigen_contracts
    nexigen_recorder nexigen_logging nexigen_metrics nexigen_tracing nexigen_core
    nexigen_runtime)

find_package(OpenSSL 3 QUIET)
add_library(nexigen_observe_http STATIC
    src/http/http_server.cpp
    src/http/observe_http_router.cpp
    src/http/observe_http_sse.cpp
    src/http/observe_http_transport.cpp
    src/http/sse_queue.cpp
    src/http/observe_security.cpp)
target_include_directories(nexigen_observe_http PUBLIC "${NEXIGEN_OBSERVE_INCLUDE}")
target_compile_definitions(nexigen_observe_http PUBLIC JSON_NOEXCEPTION=1 _GNU_SOURCE)
target_link_libraries(nexigen_observe_http PUBLIC
    nexigen_observe_model nexigen_observe_live nexigen_observe_log
    nexigen_core nexigen_runtime)
if(OpenSSL_FOUND)
    target_compile_definitions(nexigen_observe_http PUBLIC NEXIGEN_OBSERVE_HAS_TLS=1)
    target_link_libraries(nexigen_observe_http PRIVATE OpenSSL::SSL OpenSSL::Crypto)
endif()

add_library(nexigen_observe_ui_assets STATIC "${NEXIGEN_OBSERVE_GENERATED}")
add_dependencies(nexigen_observe_ui_assets nexigen_observe_assets_generate)
target_include_directories(nexigen_observe_ui_assets PUBLIC "${NEXIGEN_OBSERVE_INCLUDE}")
target_compile_definitions(nexigen_observe_ui_assets PUBLIC JSON_NOEXCEPTION=1 _GNU_SOURCE)
target_link_libraries(nexigen_observe_ui_assets PUBLIC nexigen_options)
target_link_libraries(nexigen_observe_http PUBLIC nexigen_observe_ui_assets)

add_executable(nexigen-observe main.cpp)
target_include_directories(nexigen-observe PRIVATE "${NEXIGEN_OBSERVE_INCLUDE}")
target_compile_definitions(nexigen-observe PRIVATE JSON_NOEXCEPTION=1 _GNU_SOURCE)
target_link_libraries(nexigen-observe PRIVATE
    nexigen_observe_model nexigen_observe_host nexigen_observe_live nexigen_observe_log
    nexigen_observe_http nexigen_observe_ui_assets Threads::Threads)

add_test(NAME nexigen_observe_help COMMAND nexigen-observe --help)
set_tests_properties(nexigen_observe_help PROPERTIES TIMEOUT 60 LABELS "tools;observe")

add_test(NAME nexigen_observe_build_contract
    COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/build_contract_test.sh
            $<TARGET_FILE:nexigen-observe> ${CMAKE_SOURCE_DIR} ${CMAKE_BINARY_DIR})
set_tests_properties(nexigen_observe_build_contract PROPERTIES
    TIMEOUT 60 LABELS "tools;observe")

if(NEXIGEN_BUILD_TESTS)
    add_executable(nexigen_observe_model_tests tests/model_test.cpp)
    target_link_libraries(nexigen_observe_model_tests PRIVATE nexigen_observe_model)
    target_include_directories(nexigen_observe_model_tests PRIVATE "${NEXIGEN_OBSERVE_INCLUDE}")
    add_test(NAME nexigen_observe_model_tests COMMAND nexigen_observe_model_tests)
    set_tests_properties(nexigen_observe_model_tests PROPERTIES TIMEOUT 120 LABELS "tools;observe")
target_compile_definitions(nexigen_observe_model_tests PRIVATE
    NEXIGEN_SCHEMA_EXAMPLE_DIR="${CMAKE_SOURCE_DIR}/schemas/examples")

    add_executable(nexigen_observe_host_tests tests/host_test.cpp)
    target_link_libraries(nexigen_observe_host_tests PRIVATE nexigen_observe_host)
    target_include_directories(nexigen_observe_host_tests PRIVATE
        "${NEXIGEN_OBSERVE_INCLUDE}"
        ${CMAKE_SOURCE_DIR}/tools/host-facts/tests)
    target_compile_definitions(nexigen_observe_host_tests PRIVATE
        NEXIGEN_HOST_FACTS_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/tools/host-facts/tests/fixtures")
    add_test(NAME nexigen_observe_host_tests COMMAND nexigen_observe_host_tests)
    set_tests_properties(nexigen_observe_host_tests PROPERTIES TIMEOUT 120 LABELS "tools;observe")
target_compile_definitions(nexigen_observe_host_tests PRIVATE
    NEXIGEN_SCHEMA_EXAMPLE_DIR="${CMAKE_SOURCE_DIR}/schemas/examples")

    add_executable(nexigen_observe_log_tests tests/log_test.cpp)
    target_link_libraries(nexigen_observe_log_tests PRIVATE nexigen_observe_log)
    target_include_directories(nexigen_observe_log_tests PRIVATE "${NEXIGEN_OBSERVE_INCLUDE}")
    add_test(NAME nexigen_observe_log_tests COMMAND nexigen_observe_log_tests)
    set_tests_properties(nexigen_observe_log_tests PROPERTIES TIMEOUT 120 LABELS "tools;observe")

    add_executable(nexigen_observe_live_tests tests/live_test.cpp)
    target_link_libraries(nexigen_observe_live_tests PRIVATE nexigen_observe_live)
    target_include_directories(nexigen_observe_live_tests PRIVATE "${NEXIGEN_OBSERVE_INCLUDE}")
    add_test(NAME nexigen_observe_live_tests COMMAND nexigen_observe_live_tests)
    set_tests_properties(nexigen_observe_live_tests PROPERTIES TIMEOUT 120 LABELS "tools;observe")
target_compile_definitions(nexigen_observe_live_tests PRIVATE
    NEXIGEN_SCHEMA_EXAMPLE_DIR="${CMAKE_SOURCE_DIR}/schemas/examples")

    add_executable(nexigen_observe_live_collector_tests tests/live_collector_test.cpp)
    target_link_libraries(nexigen_observe_live_collector_tests PRIVATE nexigen_observe_live)
    target_include_directories(nexigen_observe_live_collector_tests PRIVATE "${NEXIGEN_OBSERVE_INCLUDE}")
    add_test(NAME nexigen_observe_live_collector_tests COMMAND nexigen_observe_live_collector_tests)
    set_tests_properties(nexigen_observe_live_collector_tests PROPERTIES TIMEOUT 120 LABELS "tools;observe")

    add_executable(nexigen_observe_http_tests tests/http_test.cpp)
    target_link_libraries(nexigen_observe_http_tests PRIVATE nexigen_observe_http)
    target_include_directories(nexigen_observe_http_tests PRIVATE "${NEXIGEN_OBSERVE_INCLUDE}")
    add_test(NAME nexigen_observe_http_tests COMMAND nexigen_observe_http_tests)
    set_tests_properties(nexigen_observe_http_tests PROPERTIES TIMEOUT 120 LABELS "tools;observe")
target_compile_definitions(nexigen_observe_http_tests PRIVATE
    NEXIGEN_SCHEMA_EXAMPLE_DIR="${CMAKE_SOURCE_DIR}/schemas/examples")

    # JSON schema conformance for observe API/SSE/snapshot/UI/config (+ probe
    # config when available) through generated descriptors (ADR 0109).
    add_executable(nexigen_observe_json_schema_conformance_tests
        tests/json_schema_conformance_test.cpp)
    target_link_libraries(nexigen_observe_json_schema_conformance_tests PRIVATE
        nexigen_observe_http nexigen_observe_model nexigen_json_contract_support
        nexigen_core nexigen_runtime nexigen_exec Threads::Threads)
    target_include_directories(nexigen_observe_json_schema_conformance_tests PRIVATE
        "${NEXIGEN_OBSERVE_INCLUDE}")
    target_compile_definitions(nexigen_observe_json_schema_conformance_tests PRIVATE
        NEXIGEN_SCHEMA_EXAMPLE_DIR="${CMAKE_SOURCE_DIR}/schemas/examples"
        NEXIGEN_TEST_HAS_OBSERVE=1)
    if(NEXIGEN_BUILD_PROBE)
        target_link_libraries(nexigen_observe_json_schema_conformance_tests PRIVATE
            nexigen_probe_core)
        target_compile_definitions(nexigen_observe_json_schema_conformance_tests PRIVATE
            NEXIGEN_TEST_HAS_PROBE=1)
    else()
        target_sources(nexigen_observe_json_schema_conformance_tests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/../nexigen-probe/src/generated/json_schema_validation.cpp")
    endif()
    add_test(NAME nexigen_observe_json_schema_conformance_tests
        COMMAND nexigen_observe_json_schema_conformance_tests)
    set_tests_properties(nexigen_observe_json_schema_conformance_tests PROPERTIES
        TIMEOUT 300 LABELS "contracts;json-schema;tools;observe")

    add_executable(nexigen_observe_asset_tests tests/asset_test.cpp)
    target_link_libraries(nexigen_observe_asset_tests PRIVATE nexigen_observe_ui_assets)
    target_include_directories(nexigen_observe_asset_tests PRIVATE "${NEXIGEN_OBSERVE_INCLUDE}")
    add_test(NAME nexigen_observe_asset_tests
             COMMAND nexigen_observe_asset_tests ${CMAKE_SOURCE_DIR})
    set_tests_properties(nexigen_observe_asset_tests PROPERTIES TIMEOUT 120 LABELS "tools;observe")

    add_test(NAME nexigen_observe_ui_static_test
             COMMAND "${Python3_EXECUTABLE}" ${CMAKE_CURRENT_SOURCE_DIR}/tests/ui_static_test.py
                     ${CMAKE_SOURCE_DIR})
    set_tests_properties(nexigen_observe_ui_static_test PROPERTIES TIMEOUT 120 LABELS "tools;observe")

    add_test(NAME nexigen_observe_guard_test
             COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/guard_test.sh
                     $<TARGET_FILE:nexigen-observe> ${CMAKE_SOURCE_DIR})
    set_tests_properties(nexigen_observe_guard_test PROPERTIES TIMEOUT 120 LABELS "tools;observe")

    add_test(NAME nexigen_observe_tls_test
             COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/tls_test.sh
                     $<TARGET_FILE:nexigen-observe>)
    set_tests_properties(nexigen_observe_tls_test PROPERTIES TIMEOUT 120 LABELS "tools;observe")

    add_test(NAME nexigen_observe_readonly_test
             COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/readonly_cli_test.sh
                     $<TARGET_FILE:nexigen-observe>)
    set_tests_properties(nexigen_observe_readonly_test PROPERTIES TIMEOUT 120 LABELS "tools;observe")
endif()
