# nexigen::exec — multi-application suite demonstration (ex_suite_app).
#
# One configurable binary reused as three distinct instances by the suite
# manifest; see examples/suite/run_suite_demo.sh and
# openspec/changes/add-suite-demo for the scenario.
nexigen_add_example(ex_suite_app ex_suite_app.cpp nexigen::app)
if(NEXIGEN_ENABLE_COM)
    target_link_libraries(ex_suite_app PRIVATE
        nexigen::com nexigen::logging_com nexigen::metrics_com nexigen::tracing_com)
    target_compile_definitions(ex_suite_app PRIVATE NEXIGEN_EXAMPLE_ICEORYX2=1)
endif()

# Invalid settings must fail visibly before the workload
# (spec examples/suite-demo, scenario "Failure to initialize is visible").
add_test(NAME ex_suite_app_invalid_settings
    COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/check_invalid_settings.sh
        $<TARGET_FILE:ex_suite_app>)
set_tests_properties(ex_suite_app_invalid_settings PROPERTIES
    TIMEOUT 60 LABELS "examples")
nexigen_test_mutual_exclusion(ex_suite_app_invalid_settings)
