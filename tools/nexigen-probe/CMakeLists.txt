# nexigen-probe — opt-in privileged read-only L2 host probe (change nexigen-probe).
# Built only when NEXIGEN_BUILD_PROBE=ON (Linux-only); no COM/Rust/install headers.
set(NEXIGEN_PROBE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

set(NEXIGEN_PROBE_CORE_SOURCES
    src/probe_config_json.cpp
    src/probe_config_parse.cpp
    src/probe_capabilities.cpp
    src/probe_platform.cpp
    src/probe_lifecycle.cpp
    src/probe_health.cpp
    src/probe_offline.cpp
    src/probe_placement.cpp
    src/probe_resources.cpp
    src/probe_latest_values.cpp
    src/probe_client_registry.cpp
    src/generated/json_schema_validation.cpp)
add_library(nexigen_probe_core STATIC ${NEXIGEN_PROBE_CORE_SOURCES})
add_library(nexigen::tools::probe::core ALIAS nexigen_probe_core)
target_include_directories(nexigen_probe_core PUBLIC
    $<BUILD_INTERFACE:${NEXIGEN_PROBE_DIR}/include>)
target_link_libraries(nexigen_probe_core PUBLIC
    nexigen_probe_protocol nexigen_core nexigen_runtime)
target_compile_definitions(nexigen_probe_core PUBLIC
    JSON_NOEXCEPTION=1
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)

set(NEXIGEN_PROBE_L2_SOURCES
    src/probe_l2_enums.cpp
    src/probe_l2_source.cpp
    src/probe_identity.cpp
    src/probe_pmu.cpp
    src/probe_resctrl.cpp
    src/probe_ebpf.cpp
    src/probe_nvme.cpp
    src/probe_gpu.cpp)
add_library(nexigen_probe_l2 STATIC ${NEXIGEN_PROBE_L2_SOURCES})
add_library(nexigen::tools::probe::l2 ALIAS nexigen_probe_l2)
target_include_directories(nexigen_probe_l2 PUBLIC
    $<BUILD_INTERFACE:${NEXIGEN_PROBE_DIR}/include>)
target_link_libraries(nexigen_probe_l2 PUBLIC nexigen_probe_core)

add_library(nexigen_probe_service STATIC
    src/probe_service.cpp
    src/probe_service_endpoint.cpp
    src/probe_service_dispatch.cpp
    src/probe_service_lifecycle.cpp
    src/probe_client.cpp
    src/probe_cli_options.cpp
    src/probe_cli_commands.cpp
    src/probe_cli_offline.cpp)
add_library(nexigen::tools::probe::service ALIAS nexigen_probe_service)
target_include_directories(nexigen_probe_service PUBLIC
    $<BUILD_INTERFACE:${NEXIGEN_PROBE_DIR}/include>)
target_link_libraries(nexigen_probe_service PUBLIC
    nexigen_probe_l2 nexigen_probe_core nexigen_probe_protocol
    nexigen_core nexigen_runtime nexigen_chrono Threads::Threads)

add_executable(nexigen-probe main.cpp)
target_link_libraries(nexigen-probe PRIVATE
    nexigen_probe_service nexigen_probe_l2 nexigen_probe_core nexigen_probe_protocol
    nexigen_core nexigen_runtime nexigen_chrono Threads::Threads)
target_include_directories(nexigen-probe PRIVATE ${NEXIGEN_PROBE_DIR})
target_compile_definitions(nexigen-probe PRIVATE
    JSON_NOEXCEPTION=1
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)

install(TARGETS nexigen-probe RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

if(NEXIGEN_BUILD_TESTS)
    add_executable(nexigen_probe_core_tests
        tests/probe_core_main.cpp
        tests/probe_core_test.cpp
        tests/probe_test_support.hpp)
    target_link_libraries(nexigen_probe_core_tests PRIVATE
        nexigen_probe_service nexigen_probe_l2 nexigen_probe_core
        nexigen_probe_protocol nexigen_core nexigen_runtime
        nexigen_json_contract_support Threads::Threads)
    target_include_directories(nexigen_probe_core_tests PRIVATE
        ${NEXIGEN_PROBE_DIR}/tests)
    target_compile_definitions(nexigen_probe_core_tests PRIVATE
        NEXIGEN_SCHEMA_EXAMPLE_DIR="${CMAKE_SOURCE_DIR}/schemas/examples")
    add_test(NAME nexigen_probe_core_tests COMMAND nexigen_probe_core_tests)
    set_tests_properties(nexigen_probe_core_tests PROPERTIES
        TIMEOUT 180 LABELS "tools;probe")

    add_executable(nexigen_probe_l2_tests
        tests/probe_l2_test.cpp
        tests/probe_l2_runtime_test.cpp
        tests/probe_l2_collectors_test.cpp
        tests/probe_test_support.hpp)
    target_link_libraries(nexigen_probe_l2_tests PRIVATE
        nexigen_probe_l2 nexigen_probe_core nexigen_probe_protocol
        nexigen_core nexigen_runtime Threads::Threads)
    target_include_directories(nexigen_probe_l2_tests PRIVATE
        ${NEXIGEN_PROBE_DIR}/tests)
    target_compile_definitions(nexigen_probe_l2_tests PRIVATE
        $<$<AND:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>,$<NOT:$<BOOL:${NEXIGEN_ENABLE_TSAN}>>,$<NOT:$<BOOL:${NEXIGEN_ENABLE_ASAN}>>>:NEXIGEN_PROBE_LATENCY_GATE=1>)
    add_test(NAME nexigen_probe_l2_tests COMMAND nexigen_probe_l2_tests)
    set_tests_properties(nexigen_probe_l2_tests PROPERTIES
        TIMEOUT 300 LABELS "tools;probe;latency")

    add_executable(nexigen_probe_service_tests
        tests/probe_service_test.cpp
        tests/probe_service_components_test.cpp
        tests/probe_service_endpoint_test.cpp
        tests/probe_test_support.hpp)
    target_link_libraries(nexigen_probe_service_tests PRIVATE
        nexigen_probe_service nexigen_probe_l2 nexigen_probe_core
        nexigen_probe_protocol nexigen_core nexigen_runtime
        nexigen_chrono Threads::Threads)
    target_include_directories(nexigen_probe_service_tests PRIVATE
        ${NEXIGEN_PROBE_DIR}/tests)
    add_test(NAME nexigen_probe_service_tests COMMAND nexigen_probe_service_tests)
    set_tests_properties(nexigen_probe_service_tests PROPERTIES
        TIMEOUT 300 LABELS "tools;probe")

    add_executable(nexigen_probe_cli_tests
        tests/probe_cli_main.cpp
        tests/probe_cli_test.cpp
        tests/probe_test_support.hpp)
    target_link_libraries(nexigen_probe_cli_tests PRIVATE
        nexigen_probe_service nexigen_probe_l2 nexigen_probe_core
        nexigen_probe_protocol nexigen_core nexigen_runtime
        nexigen_chrono Threads::Threads)
    target_include_directories(nexigen_probe_cli_tests PRIVATE
        ${NEXIGEN_PROBE_DIR}/tests)
    add_test(NAME nexigen_probe_cli_tests COMMAND nexigen_probe_cli_tests)
    set_tests_properties(nexigen_probe_cli_tests PROPERTIES
        TIMEOUT 300 LABELS "tools;probe")

    add_test(NAME nexigen_probe_build_contract
        COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/build_contract_test.sh
                $<TARGET_FILE:nexigen-probe> ${CMAKE_SOURCE_DIR})
    set_tests_properties(nexigen_probe_build_contract PROPERTIES
        TIMEOUT 60 LABELS "tools;probe")
endif()
