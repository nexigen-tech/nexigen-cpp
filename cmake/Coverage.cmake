# =============================================================================
# Target `coverage`: очищает счётчики, прогоняет unit-тесты и печатает
# line-coverage по модулям через gcov JSON. Требует NEXIGEN_ENABLE_COVERAGE=ON
# и NEXIGEN_BUILD_TESTS=ON; внешние gcovr/lcov не нужны.
# =============================================================================
if(NEXIGEN_ENABLE_COVERAGE)
    if(NOT NEXIGEN_BUILD_TESTS)
        message(FATAL_ERROR "❌ NEXIGEN_ENABLE_COVERAGE requires NEXIGEN_BUILD_TESTS=ON.")
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    find_program(GCOV_EXECUTABLE gcov REQUIRED)

    # Per-module floors are a regression ratchet measured on the current tree:
    # each is a few tenths below the observed value. Raising one requires new
    # tests, which is the point. COM-only modules are scored only when built.
    # The values come from quality/ratchet.tsv, never from this file.
    if(NOT EXISTS "${NEXIGEN_COVERAGE_RATCHET}")
        message(FATAL_ERROR "❌ Coverage ratchet not found: ${NEXIGEN_COVERAGE_RATCHET}")
    endif()
    file(STRINGS "${NEXIGEN_COVERAGE_RATCHET}" _nexigen_ratchet_lines)
    set(NEXIGEN_COVERAGE_MODULE_GATES)
    set(NEXIGEN_COVERAGE_BRANCH_GATES)
    set(NEXIGEN_COVERAGE_FILE_GATES)
    set(NEXIGEN_COVERAGE_FAIL_UNDER 0)
    set(_nexigen_coverage_scopes
        core chrono logging metrics tracing diagnostics app exec canopen wire hw recorder
        contracts)
    # Count enabled realtime viewer headless builds. Viewer coverage is either
    # all three viewers or none: a partial viewer coverage tree would silently
    # mis-size the aggregate scope and fail to score the missing buckets.
    set(_nexigen_enabled_viewer_count 0)
    foreach(_nexigen_viewer_option
            NEXIGEN_BUILD_CANVIEW NEXIGEN_BUILD_LOGVIEW NEXIGEN_BUILD_VIDEOVIEW)
        if(${_nexigen_viewer_option})
            math(EXPR _nexigen_enabled_viewer_count "${_nexigen_enabled_viewer_count} + 1")
        endif()
    endforeach()
    if(_nexigen_enabled_viewer_count GREATER 0
       AND _nexigen_enabled_viewer_count LESS 3)
        message(FATAL_ERROR
            "❌ coverage with viewers requires all three "
            "NEXIGEN_BUILD_CANVIEW=ON, NEXIGEN_BUILD_LOGVIEW=ON and "
            "NEXIGEN_BUILD_VIDEOVIEW=ON (${_nexigen_enabled_viewer_count} of 3 enabled)")
    endif()
    set(_nexigen_coverage_total_scope "-")
    if(NEXIGEN_ENABLE_COM)
        list(APPEND _nexigen_coverage_scopes com phm sm tools tools-hw synchro)
        if(_nexigen_enabled_viewer_count EQUAL 3)
            set(_nexigen_coverage_total_scope com-viewers)
        else()
            set(_nexigen_coverage_total_scope com)
        endif()
    endif()
    # The realtime viewers are scored as their own buckets when their headless
    # builds are configured (change quality-9-5, design D3).
    if(NEXIGEN_BUILD_CANVIEW)
        list(APPEND _nexigen_coverage_scopes canview)
    endif()
    if(NEXIGEN_BUILD_LOGVIEW)
        list(APPEND _nexigen_coverage_scopes logview)
    endif()
    if(NEXIGEN_BUILD_VIDEOVIEW)
        list(APPEND _nexigen_coverage_scopes videoview)
    endif()
    # A module's compiled source set differs between the builds: the COM build
    # compiles extra policy and transport translation units, so a single floor
    # cannot hold for both. `coverage.module.com` overrides the module floor
    # only when the COM build is configured; the plain `coverage.module` row
    # stays the non-COM floor.
    set(_nexigen_coverage_com_module_scopes)
    set(_nexigen_coverage_covered_module_scopes)
    if(NEXIGEN_ENABLE_COM)
        foreach(_nexigen_ratchet_line IN LISTS _nexigen_ratchet_lines)
            if(_nexigen_ratchet_line MATCHES "^coverage\\.module\\.com\t")
                string(REPLACE "\t" ";" _nexigen_ratchet_cells "${_nexigen_ratchet_line}")
                list(GET _nexigen_ratchet_cells 1 _nexigen_com_scope)
                list(GET _nexigen_ratchet_cells 2 _nexigen_com_floor)
                if(_nexigen_com_scope IN_LIST _nexigen_coverage_scopes)
                    list(APPEND _nexigen_coverage_com_module_scopes "${_nexigen_com_scope}")
                    list(APPEND _nexigen_coverage_covered_module_scopes "${_nexigen_com_scope}")
                    list(APPEND NEXIGEN_COVERAGE_MODULE_GATES
                        --module-fail-under "${_nexigen_com_scope}=${_nexigen_com_floor}")
                endif()
            endif()
        endforeach()
    endif()
    set(_nexigen_coverage_total_row_matched FALSE)
    foreach(_nexigen_ratchet_line IN LISTS _nexigen_ratchet_lines)
        if(_nexigen_ratchet_line MATCHES "^#" OR _nexigen_ratchet_line STREQUAL "")
            continue()
        endif()
        string(REPLACE "\t" ";" _nexigen_ratchet_cells "${_nexigen_ratchet_line}")
        list(GET _nexigen_ratchet_cells 0 _nexigen_gate)
        list(GET _nexigen_ratchet_cells 1 _nexigen_scope)
        list(GET _nexigen_ratchet_cells 2 _nexigen_floor)
        if(_nexigen_gate STREQUAL "coverage.total"
           AND _nexigen_scope STREQUAL _nexigen_coverage_total_scope)
            set(NEXIGEN_COVERAGE_FAIL_UNDER "${_nexigen_floor}")
            set(_nexigen_coverage_total_row_matched TRUE)
        elseif(_nexigen_gate STREQUAL "coverage.module"
               AND _nexigen_scope IN_LIST _nexigen_coverage_scopes)
            if(NOT _nexigen_scope IN_LIST _nexigen_coverage_com_module_scopes)
                list(APPEND NEXIGEN_COVERAGE_MODULE_GATES
                    --module-fail-under "${_nexigen_scope}=${_nexigen_floor}")
            endif()
            list(APPEND _nexigen_coverage_covered_module_scopes "${_nexigen_scope}")
        elseif(_nexigen_gate STREQUAL "coverage.branch"
               AND _nexigen_scope IN_LIST _nexigen_coverage_scopes)
            list(APPEND NEXIGEN_COVERAGE_BRANCH_GATES
                --branch-fail-under "${_nexigen_scope}=${_nexigen_floor}")
        elseif(_nexigen_gate STREQUAL "coverage.file" AND NEXIGEN_ENABLE_COM)
            list(APPEND NEXIGEN_COVERAGE_FILE_GATES
                --file-fail-under "${_nexigen_scope}=${_nexigen_floor}")
        endif()
    endforeach()
    if(NOT _nexigen_coverage_total_row_matched)
        message(FATAL_ERROR
            "❌ coverage ratchet has no coverage.total row for scope "
            "'${_nexigen_coverage_total_scope}' in ${NEXIGEN_COVERAGE_RATCHET}")
    endif()
    foreach(_nexigen_scope IN LISTS _nexigen_coverage_scopes)
        if(NOT _nexigen_scope IN_LIST _nexigen_coverage_covered_module_scopes)
            message(FATAL_ERROR
                "❌ coverage ratchet has no coverage.module row for module "
                "'${_nexigen_scope}' in ${NEXIGEN_COVERAGE_RATCHET}")
        endif()
    endforeach()

    set(_nexigen_coverage_viewer_depends)
    foreach(_nexigen_viewer_test
            nexigen_canview_tests
            nexigen_logview_tests
            nexigen_logview_transport_tests
            nexigen_videoview_tests
            nexigen_videoview_transport_tests)
        if(TARGET ${_nexigen_viewer_test})
            list(APPEND _nexigen_coverage_viewer_depends ${_nexigen_viewer_test})
        endif()
    endforeach()

    add_custom_target(coverage
        # The denominator is the compiled source set, so every configured target
        # must actually produce its object files before the report runs.
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --parallel
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/coverage_report.py
                --clean-only --build-dir ${CMAKE_BINARY_DIR}
        # Tool entry-point glue tests count toward coverage too. The
        # deterministic argument-help, hostile-config, required-spec,
        # safety-section, usage, identity, safety-loop, CLI and live-daemon
        # lifecycle tests drive each daemon's argument parsing, validation,
        # startup and shutdown. Live COM services stay serialized via
        # RUN_SERIAL/RESOURCE_LOCK, and the coverage target itself runs tests
        # without parallelism. The hardware tool help tests are deterministic
        # and included; the hardware entry points are exercised further by
        # nexigen_can_tool_cli (change coverage-debt-wave2, task 1.1).
        COMMAND ${CMAKE_CTEST_COMMAND} --test-dir ${CMAKE_BINARY_DIR}
                --output-on-failure
                -R "^(nexigen_.*_tests|nexigen_(exec|chronod|phmd|sm|em|logd|metricsd|traced|recd|export|canrx|cantx|canmon|canvbus|observe|metrics_bridge|host_facts)_.*|nexigen_can_tool_cli|nexigen_(canview|logview|videoview)_.*|can_virtual_e2e|can_fault_seed_smoke|can_heartbeat_smoke|can_decode_smoke)$"
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/coverage_report.py
                --build-dir ${CMAKE_BINARY_DIR}
                --source-dir ${CMAKE_CURRENT_SOURCE_DIR}
                --gcov ${GCOV_EXECUTABLE}
                --compile-commands ${CMAKE_BINARY_DIR}/compile_commands.json
                --exclusions ${CMAKE_CURRENT_SOURCE_DIR}/cmake/coverage-exclusions.tsv
                --require-exclusion
                --fail-under ${NEXIGEN_COVERAGE_FAIL_UNDER}
                ${NEXIGEN_COVERAGE_MODULE_GATES}
                ${NEXIGEN_COVERAGE_BRANCH_GATES}
                ${NEXIGEN_COVERAGE_FILE_GATES}
        DEPENDS
            nexigen_core_tests
            nexigen_chrono_tests
            nexigen_chrono_branch_tests
            nexigen_logging_tests
            nexigen_metrics_tests
            nexigen_tracing_tests
            nexigen_diagnostics_tests
            nexigen_app_tests
            nexigen_exec_tests
            nexigen_app_suite_tests
            nexigen_suite_supervisor_tests
            nexigen_exec_registry_tests
            nexigen_exec_logging_tests
            nexigen_exec_time_budgets_tests
            ${_nexigen_coverage_viewer_depends}
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        USES_TERMINAL
        VERBATIM
        COMMENT "Running unit tests under coverage and aggregating gcov data")
endif()

