# Opt-in pinned-host latency benchmark (change latency-baseline).
#
# This tree is deliberately outside include/, src/ and tools/: the executable
# measures production code, is never installed and never becomes a dependency
# of a production target. Default builds do not enter this file.
#
# The harness is the only place the project pins a CPU for measurement, reads
# CLOCK_MONOTONIC_RAW and stores raw samples; production paths are unchanged.

add_executable(nexigen-latency
    main.cpp
    scenarios.cpp
    logging_scenario.cpp
    recorder_scenario.cpp
    supervisor_scenario.cpp
    suite_tick_benchmark.cpp
    suite_tick_benchmark.hpp)
target_link_libraries(nexigen-latency PRIVATE
    nexigen_options
    nexigen_core
    nexigen_chrono
    nexigen_logging
    nexigen_recorder
    nexigen_exec
    Threads::Threads)
target_include_directories(nexigen-latency PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR})

if(NEXIGEN_ENABLE_COM)
    target_sources(nexigen-latency PRIVATE com_scenarios.cpp)
    target_link_libraries(nexigen-latency PRIVATE nexigen_com)
    target_compile_definitions(nexigen-latency PRIVATE NEXIGEN_LATENCY_HAS_COM=1)
endif()

if(NEXIGEN_BUILD_TESTS)
    add_executable(nexigen_latency_stats_tests tests/stats_test.cpp)
    target_link_libraries(nexigen_latency_stats_tests PRIVATE
        nexigen_options
        nexigen_core)
    target_include_directories(nexigen_latency_stats_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR})
    add_test(NAME nexigen_latency_stats_tests COMMAND nexigen_latency_stats_tests)
    set_tests_properties(nexigen_latency_stats_tests PROPERTIES
        TIMEOUT 60 LABELS "latency-benchmark")

    find_program(NEXIGEN_LATENCY_PYTHON NAMES python3 python)
    if(NEXIGEN_LATENCY_PYTHON)
        set(_nexigen_latency_com_args "")
        if(NEXIGEN_ENABLE_COM)
            set(_nexigen_latency_com_args --com)
        endif()
        add_test(NAME nexigen_latency_binary_test
            COMMAND ${NEXIGEN_LATENCY_PYTHON}
                    ${CMAKE_CURRENT_SOURCE_DIR}/tests/latency_binary_test.py
                    --binary $<TARGET_FILE:nexigen-latency>
                    ${_nexigen_latency_com_args})
        set_tests_properties(nexigen_latency_binary_test PROPERTIES
            TIMEOUT 600 LABELS "latency-benchmark" SKIP_RETURN_CODE 77)
    else()
        add_test(NAME nexigen_latency_binary_test
            COMMAND sh -c "echo 'latency binary test: skipped (python3 not found)'; exit 77")
        set_tests_properties(nexigen_latency_binary_test PROPERTIES
            SKIP_RETURN_CODE 77 LABELS "latency-benchmark")
    endif()
endif()

# Deliberately no install()/export() rule: this target measures production
# code and is not a distributed artifact.
