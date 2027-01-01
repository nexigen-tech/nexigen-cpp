# nexigen_host_facts — shared build-tree-only read-only host/hardware facts
# layer (change host-facts-layer; ADR 0106). No installed headers, no rank.

add_library(nexigen_host_facts STATIC
    src/host_source_registry.cpp
    src/host_facts_collector.cpp
    src/host_parsers_proc_cpu.cpp
    src/host_parsers_proc_io.cpp
    src/host_parsers_proc_irq.cpp
    src/host_parsers_proc_rt.cpp
    src/host_parsers_sys.cpp
    src/host_facts_warnings.cpp)
add_library(nexigen::tools::host ALIAS nexigen_host_facts)

target_include_directories(nexigen_host_facts PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_definitions(nexigen_host_facts PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_host_facts PUBLIC nexigen_core nexigen_runtime)

if(NEXIGEN_BUILD_TESTS)
    add_executable(nexigen_host_facts_tests tests/host_facts_test.cpp)
    target_link_libraries(nexigen_host_facts_tests PRIVATE nexigen_host_facts)
    target_include_directories(nexigen_host_facts_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_compile_definitions(nexigen_host_facts_tests PRIVATE
        NEXIGEN_HOST_FACTS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    add_test(NAME nexigen_host_facts_tests COMMAND nexigen_host_facts_tests)
    set_tests_properties(nexigen_host_facts_tests PROPERTIES
        TIMEOUT 120 LABELS "tools;host-facts")
endif()
