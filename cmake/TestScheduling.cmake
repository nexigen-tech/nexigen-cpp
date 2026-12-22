# Shared CTest scheduling helpers (ADR 0080).
#
# CTest RUN_SERIAL TRUE gives a test exclusive access to the whole machine:
# CTest runs it only while no other test is executing, so it serializes against
# every test in the suite. Use it only for tests whose contract depends on
# wall-clock, latency, affinity or timing isolation, and list those tests with
# a reason in quality/run-serial-allowlist.tsv.
#
# RESOURCE_LOCK only serializes tests that share the named lock domain; tests
# using it may overlap unrelated tests. Use it for heavy e2e/smoke/tool tests
# that must not run together but do not need the machine to themselves.

function(nexigen_test_mutual_exclusion)
    if(NOT ARGN)
        message(FATAL_ERROR
            "nexigen_test_mutual_exclusion needs at least one test name")
    endif()
    set_tests_properties(${ARGN} PROPERTIES
        RESOURCE_LOCK "nexigen-heavy-com")
endfunction()

function(nexigen_test_exclusive)
    if(NOT ARGN)
        message(FATAL_ERROR
            "nexigen_test_exclusive needs at least one test name")
    endif()
    set_tests_properties(${ARGN} PROPERTIES
        RESOURCE_LOCK "nexigen-heavy-com"
        RUN_SERIAL TRUE)
endfunction()
