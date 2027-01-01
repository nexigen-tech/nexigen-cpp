# nexigen-metrics-bridge — suite-managed unprivileged host metrics bridge
# (change nexigen-metrics-bridge). Linux/COM-only; no installed headers.
set(NEXIGEN_METRICS_BRIDGE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

add_library(nexigen_metrics_bridge_model STATIC
    src/bridge_config.cpp
    src/metric_catalog.cpp)
add_library(nexigen::tools::bridge::model ALIAS nexigen_metrics_bridge_model)
target_include_directories(nexigen_metrics_bridge_model PUBLIC
    $<BUILD_INTERFACE:${NEXIGEN_METRICS_BRIDGE_DIR}/include>)
target_compile_definitions(nexigen_metrics_bridge_model PUBLIC
    JSON_NOEXCEPTION=1
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_metrics_bridge_model PUBLIC
    nexigen_core nexigen_runtime nexigen_metrics nexigen_contracts nexigen_com
    nexigen_probe_protocol)

add_library(nexigen_metrics_bridge_l1 STATIC
    src/l1_collector.cpp)
add_library(nexigen::tools::bridge::l1 ALIAS nexigen_metrics_bridge_l1)
target_include_directories(nexigen_metrics_bridge_l1 PUBLIC
    $<BUILD_INTERFACE:${NEXIGEN_METRICS_BRIDGE_DIR}/include>)
target_compile_definitions(nexigen_metrics_bridge_l1 PUBLIC
    JSON_NOEXCEPTION=1
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_metrics_bridge_l1 PUBLIC nexigen_core nexigen_host_facts)

add_library(nexigen_metrics_bridge_l2 STATIC
    src/probe_l2_client.cpp)
add_library(nexigen::tools::bridge::l2 ALIAS nexigen_metrics_bridge_l2)
target_include_directories(nexigen_metrics_bridge_l2 PUBLIC
    $<BUILD_INTERFACE:${NEXIGEN_METRICS_BRIDGE_DIR}/include>)
target_compile_definitions(nexigen_metrics_bridge_l2 PUBLIC
    JSON_NOEXCEPTION=1
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_metrics_bridge_l2 PUBLIC nexigen_core nexigen_probe_protocol)

add_library(nexigen_metrics_bridge_publisher STATIC
    src/bridge_publisher.cpp
    src/bridge_runtime_collectors.cpp
    src/bridge_runtime_session.cpp
    src/bridge_runtime_control.cpp
    src/bridge_cli.cpp)
add_library(nexigen::tools::bridge::publisher ALIAS nexigen_metrics_bridge_publisher)
target_include_directories(nexigen_metrics_bridge_publisher PUBLIC
    $<BUILD_INTERFACE:${NEXIGEN_METRICS_BRIDGE_DIR}/include>)
target_compile_definitions(nexigen_metrics_bridge_publisher PUBLIC
    JSON_NOEXCEPTION=1
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_metrics_bridge_publisher PUBLIC
    nexigen_metrics_bridge_model nexigen_metrics_bridge_l1 nexigen_metrics_bridge_l2
    nexigen_metrics_com nexigen_logging_com nexigen_metrics nexigen_logging
    nexigen_chrono nexigen_core nexigen_runtime nexigen_app nexigen_phm
    nexigen_recorder nexigen_probe_protocol Threads::Threads)

add_executable(nexigen-metrics-bridge main.cpp)
target_include_directories(nexigen-metrics-bridge PRIVATE
    ${NEXIGEN_METRICS_BRIDGE_DIR}
    ${NEXIGEN_METRICS_BRIDGE_DIR}/include)
target_compile_definitions(nexigen-metrics-bridge PRIVATE
    JSON_NOEXCEPTION=1
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen-metrics-bridge PRIVATE nexigen_metrics_bridge_publisher)
install(TARGETS nexigen-metrics-bridge RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

if(NEXIGEN_BUILD_TESTS)
    add_executable(nexigen_metrics_bridge_config_tests tests/bridge_config_test.cpp)
    target_link_libraries(nexigen_metrics_bridge_config_tests PRIVATE
        nexigen_metrics_bridge_model nexigen_core nexigen_runtime)
    target_include_directories(nexigen_metrics_bridge_config_tests PRIVATE
        ${NEXIGEN_METRICS_BRIDGE_DIR}/tests)
    add_test(NAME nexigen_metrics_bridge_config_tests
             COMMAND nexigen_metrics_bridge_config_tests)
    set_tests_properties(nexigen_metrics_bridge_config_tests PROPERTIES
        TIMEOUT 120 LABELS "tools;bridge")

    add_executable(nexigen_metrics_bridge_catalog_tests tests/metric_catalog_test.cpp)
    target_link_libraries(nexigen_metrics_bridge_catalog_tests PRIVATE
        nexigen_metrics_bridge_model nexigen_metrics nexigen_core
        nexigen_probe_protocol nexigen_contracts)
    target_include_directories(nexigen_metrics_bridge_catalog_tests PRIVATE
        ${NEXIGEN_METRICS_BRIDGE_DIR}/tests)
    add_test(NAME nexigen_metrics_bridge_catalog_tests
             COMMAND nexigen_metrics_bridge_catalog_tests)
    set_tests_properties(nexigen_metrics_bridge_catalog_tests PROPERTIES
        TIMEOUT 120 LABELS "tools;bridge")

    add_executable(nexigen_metrics_bridge_l1_tests tests/l1_collector_test.cpp)
    target_link_libraries(nexigen_metrics_bridge_l1_tests PRIVATE
        nexigen_metrics_bridge_l1 nexigen_core)
    target_include_directories(nexigen_metrics_bridge_l1_tests PRIVATE
        ${NEXIGEN_METRICS_BRIDGE_DIR}/tests
        ${CMAKE_SOURCE_DIR}/tools/host-facts/tests)
    target_compile_definitions(nexigen_metrics_bridge_l1_tests PRIVATE
        NEXIGEN_HOST_FACTS_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/tools/host-facts/tests/fixtures")
    add_test(NAME nexigen_metrics_bridge_l1_tests COMMAND nexigen_metrics_bridge_l1_tests)
    set_tests_properties(nexigen_metrics_bridge_l1_tests PROPERTIES
        TIMEOUT 120 LABELS "tools;bridge")

    add_executable(nexigen_metrics_bridge_l2_tests tests/probe_l2_test.cpp)
    target_link_libraries(nexigen_metrics_bridge_l2_tests PRIVATE
        nexigen_metrics_bridge_l2 nexigen_metrics_bridge_model
        nexigen_probe_protocol nexigen_core Threads::Threads)
    target_include_directories(nexigen_metrics_bridge_l2_tests PRIVATE
        ${NEXIGEN_METRICS_BRIDGE_DIR}/tests)
    add_test(NAME nexigen_metrics_bridge_l2_tests COMMAND nexigen_metrics_bridge_l2_tests)
    set_tests_properties(nexigen_metrics_bridge_l2_tests PROPERTIES
        TIMEOUT 120 LABELS "tools;bridge")

    add_executable(nexigen_metrics_bridge_publisher_tests tests/bridge_publisher_test.cpp)
    target_link_libraries(nexigen_metrics_bridge_publisher_tests PRIVATE
        nexigen_metrics_bridge_publisher nexigen_metrics_bridge_model
        nexigen_metrics_bridge_l1 nexigen_metrics_bridge_l2
        nexigen_metrics_com nexigen_metrics nexigen_com nexigen_logging
        nexigen_chrono nexigen_core nexigen_runtime nexigen_app nexigen_phm
        nexigen_probe_protocol Threads::Threads)
    target_include_directories(nexigen_metrics_bridge_publisher_tests PRIVATE
        ${NEXIGEN_METRICS_BRIDGE_DIR}/tests)
    add_test(NAME nexigen_metrics_bridge_publisher_tests
             COMMAND nexigen_metrics_bridge_publisher_tests)
    set_tests_properties(nexigen_metrics_bridge_publisher_tests PROPERTIES
        TIMEOUT 300 LABELS "tools;bridge")

    add_test(NAME nexigen_metrics_bridge_build_contract
        COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/build_contract_test.sh
                $<TARGET_FILE:nexigen-metrics-bridge> ${CMAKE_SOURCE_DIR}
                ${CMAKE_BINARY_DIR})
    set_tests_properties(nexigen_metrics_bridge_build_contract PROPERTIES
        TIMEOUT 60 LABELS "tools;bridge")

    add_executable(nexigen_metrics_bridge_runtime_tests
        ${CMAKE_SOURCE_DIR}/tests/exec/metrics_bridge_runtime_test.cpp)
    target_link_libraries(nexigen_metrics_bridge_runtime_tests PRIVATE
        nexigen_exec nexigen_core nexigen_runtime nexigen_chrono nexigen_app nexigen_recorder
        nexigen_com nexigen_logging nexigen_metrics nexigen_contracts Threads::Threads)
    target_compile_definitions(nexigen_metrics_bridge_runtime_tests PRIVATE JSON_NOEXCEPTION=1)
    add_test(NAME nexigen_metrics_bridge_runtime_tests
             COMMAND nexigen_metrics_bridge_runtime_tests $<TARGET_FILE:nexigen-metrics-bridge>)
    set_tests_properties(nexigen_metrics_bridge_runtime_tests PROPERTIES
        TIMEOUT 120 LABELS "tools;bridge")
endif()
