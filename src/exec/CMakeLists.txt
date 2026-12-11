file(GLOB_RECURSE NEXIGEN_EXEC_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
# COM-only translation units live in their gated targets below.
list(FILTER NEXIGEN_EXEC_SOURCES EXCLUDE REGEX "state_client\\.cpp$")
list(FILTER NEXIGEN_EXEC_SOURCES EXCLUDE REGEX "control_host_com\\.cpp$")
list(FILTER NEXIGEN_EXEC_SOURCES EXCLUDE REGEX
    "execution_manager_metric_sink_com\\.cpp$")
list(FILTER NEXIGEN_EXEC_SOURCES EXCLUDE REGEX "recovery_handler\\.cpp$")

add_library(nexigen_exec STATIC ${NEXIGEN_EXEC_SOURCES})
add_library(nexigen::exec ALIAS nexigen_exec)

target_include_directories(nexigen_exec PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_exec PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_exec PUBLIC nexigen_core nexigen_app
    nexigen_contracts nexigen_metrics PRIVATE Threads::Threads)

target_sources(nexigen_exec
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/exec/resource/admission_control.hpp"
        "../../include/nexigen/exec/instance/app_spec.hpp"
        "../../include/nexigen/exec/app_state.hpp"
        "../../include/nexigen/exec/suite/app_suite.hpp"
        "../../include/nexigen/exec/resource/cgroup_budget.hpp"
        "../../include/nexigen/exec/process/child_process.hpp"
        "../../include/nexigen/exec/control/control_host.hpp"
        "../../include/nexigen/exec/instance/deterministic_client.hpp"
        "../../include/nexigen/exec/process/executable_digest.hpp"
        "../../include/nexigen/exec/control/execution_dependency.hpp"
        "../../include/nexigen/exec/control/execution_manager.hpp"
        "../../include/nexigen/exec/control/execution_manager_logging.hpp"
        "../../include/nexigen/exec/control/execution_manager_metric_sink.hpp"
        "../../include/nexigen/exec/control/execution_manager_metrics.hpp"
        "../../include/nexigen/exec/state/execution_state_tracker.hpp"
        "../../include/nexigen/exec/process/exit_metadata.hpp"
        "../../include/nexigen/exec/control/function_group_registry.hpp"
        "../../include/nexigen/exec/resource/host_capacity.hpp"
        "../../include/nexigen/exec/suite/impact_on_app_suite_operability.hpp"
        "../../include/nexigen/exec/instance/instance_file_io.hpp"
        "../../include/nexigen/exec/instance/instance_layout.hpp"
        "../../include/nexigen/exec/instance/instance_lifecycle.hpp"
        "../../include/nexigen/exec/instance/instance_settings.hpp"
        "../../include/nexigen/exec/instance/machine_manifest.hpp"
        "../../include/nexigen/exec/instance/manifest_accessor.hpp"
        "../../include/nexigen/exec/control/platform_controls.hpp"
        "../../include/nexigen/exec/process/process_lifecycle.hpp"
        "../../include/nexigen/exec/process/process_state.hpp"
        "../../include/nexigen/exec/process/process_type.hpp"
        "../../include/nexigen/exec/resource/resource_metadata.hpp"
        "../../include/nexigen/exec/control/root_function_group.hpp"
        "../../include/nexigen/exec/root_state_query.hpp"
        "../../include/nexigen/exec/instance/settings_digest.hpp"
        "../../include/nexigen/exec/control/start_options.hpp"
        "../../include/nexigen/exec/control/start_report.hpp"
        "../../include/nexigen/exec/state_ack.hpp"
        "../../include/nexigen/exec/state_command.hpp"
        "../../include/nexigen/exec/state/state_dependent_startup_config.hpp"
        "../../include/nexigen/exec/state_result.hpp"
        "../../include/nexigen/exec/suite/suite_app_metadata.hpp"
        "../../include/nexigen/exec/suite/suite_app_status.hpp"
        "../../include/nexigen/exec/suite/suite_control.hpp"
        "../../include/nexigen/exec/suite/suite_exit.hpp"
        "../../include/nexigen/exec/suite/suite_manifest.hpp"
        "../../include/nexigen/exec/suite/suite_metadata.hpp"
        "../../include/nexigen/exec/suite/suite_paths.hpp"
        "../../include/nexigen/exec/suite/suite_state.hpp"
        "../../include/nexigen/exec/suite/suite_status.hpp"
        "../../include/nexigen/exec/process/sys_helpers.hpp"
        "../../include/nexigen/exec/process/terminated_by.hpp"
        "../../include/nexigen/exec/state/unrecoverable_state.hpp"
        "../../include/nexigen/exec/app_suite.hpp"
        "../../include/nexigen/exec/impact_on_app_suite_operability.hpp"
        "../../include/nexigen/exec/suite_app_metadata.hpp"
        "../../include/nexigen/exec/suite_app_status.hpp"
        "../../include/nexigen/exec/suite_control.hpp"
        "../../include/nexigen/exec/suite_exit.hpp"
        "../../include/nexigen/exec/suite_manifest.hpp"
        "../../include/nexigen/exec/suite_metadata.hpp"
        "../../include/nexigen/exec/suite_paths.hpp"
        "../../include/nexigen/exec/suite_state.hpp"
        "../../include/nexigen/exec/suite_status.hpp"
        "../../include/nexigen/exec/app_spec.hpp"
        "../../include/nexigen/exec/deterministic_client.hpp"
        "../../include/nexigen/exec/instance_file_io.hpp"
        "../../include/nexigen/exec/instance_layout.hpp"
        "../../include/nexigen/exec/instance_lifecycle.hpp"
        "../../include/nexigen/exec/instance_settings.hpp"
        "../../include/nexigen/exec/machine_manifest.hpp"
        "../../include/nexigen/exec/manifest_accessor.hpp"
        "../../include/nexigen/exec/settings_digest.hpp"
        "../../include/nexigen/exec/child_process.hpp"
        "../../include/nexigen/exec/executable_digest.hpp"
        "../../include/nexigen/exec/exit_metadata.hpp"
        "../../include/nexigen/exec/process_lifecycle.hpp"
        "../../include/nexigen/exec/process_state.hpp"
        "../../include/nexigen/exec/process_type.hpp"
        "../../include/nexigen/exec/sys_helpers.hpp"
        "../../include/nexigen/exec/terminated_by.hpp"
        "../../include/nexigen/exec/cgroup_budget.hpp"
        "../../include/nexigen/exec/host_capacity.hpp"
        "../../include/nexigen/exec/resource_metadata.hpp"
        "../../include/nexigen/exec/admission_control.hpp"
        "../../include/nexigen/exec/control_host.hpp"
        "../../include/nexigen/exec/execution_dependency.hpp"
        "../../include/nexigen/exec/execution_manager.hpp"
        "../../include/nexigen/exec/execution_manager_logging.hpp"
        "../../include/nexigen/exec/execution_manager_metrics.hpp"
        "../../include/nexigen/exec/execution_manager_metric_sink.hpp"
        "../../include/nexigen/exec/function_group_registry.hpp"
        "../../include/nexigen/exec/platform_controls.hpp"
        "../../include/nexigen/exec/root_function_group.hpp"
        "../../include/nexigen/exec/start_options.hpp"
        "../../include/nexigen/exec/execution_state_tracker.hpp"
        "../../include/nexigen/exec/state_dependent_startup_config.hpp"
        "../../include/nexigen/exec/unrecoverable_state.hpp"
)

target_sources(nexigen_exec
    PRIVATE
        "../../include/nexigen/exec/process/detail/child_setup.hpp"
        "../../include/nexigen/exec/resource/detail/cpu_stat.hpp"
        "../../include/nexigen/exec/resource/detail/cpu_validation.hpp"
        "../../include/nexigen/exec/control/detail/execution_time_monitor.hpp"
        "../../include/nexigen/exec/instance/detail/instance_stop.hpp"
        "../../include/nexigen/exec/process/detail/path_utils.hpp"
        "../../include/nexigen/exec/state/detail/state_client_helpers.hpp"
        "../../include/nexigen/exec/suite/detail/suite_helpers.hpp"
        "../../include/nexigen/exec/suite/detail/suite_json.hpp"
        "../../include/nexigen/exec/suite/detail/suite_launch_plan.hpp"
        "../../include/nexigen/exec/suite/detail/suite_reporting.hpp"
        "../../include/nexigen/exec/suite/detail/suite_supervisor.hpp"
        "../../include/nexigen/exec/resource/detail/throttle_tracker.hpp"
        "../../include/nexigen/exec/state/detail/time_base_gate.hpp"
)
nexigen_precompile(nexigen_exec)

# COM-facing shim: not installed in a COM-free package.
if(NEXIGEN_ENABLE_COM)
    target_sources(nexigen_exec
        PUBLIC
        FILE_SET HEADERS
        BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
        FILES
            "../../include/nexigen/exec/application_state.hpp"
    )
endif()
