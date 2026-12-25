# nexigen::exec — one rank-6 module split into ordered sub-area STATIC targets
# under the INTERFACE `nexigen_exec` umbrella (change decompose-exec, design
# D1). Every exec header is owned by exactly one sub-area target; the COM-gated
# `nexigen_state_client` and `nexigen_exec_control` keep their headers and
# translation units.

# --- manifest/layout sub-area ---------------------------------------------
add_library(nexigen_exec_manifest STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/vocabulary_json.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/execution_dependency.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/platform_controls.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/root_function_group.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/instance/deterministic_client.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/instance/machine_manifest.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/instance/manifest_accessor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/process/process_lifecycle.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/resource/admission_control.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/resource/cgroup_accounting.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/resource/cgroup_budget.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/resource/cpu_stat.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/resource/host_capacity.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/resource/throttle_tracker.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/state/state_dependent_startup_config.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/suite/suite_helpers.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/suite/metrics_bridge_config.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/suite/recorder_config.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/suite/suite_launch_plan.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/suite/suite_manifest.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/suite/suite_manifest_validation.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/suite/suite_status_snapshot.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/suite/suite_telemetry_paths.cpp")
target_include_directories(nexigen_exec_manifest PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_exec_manifest PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_exec_manifest PUBLIC
    nexigen_core nexigen_runtime nexigen_chrono nexigen_contracts nexigen_app)

# --- state-control sub-area ------------------------------------------------
add_library(nexigen_exec_state_control STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/state/execution_state_tracker.cpp")
target_include_directories(nexigen_exec_state_control PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_exec_state_control PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_exec_state_control PUBLIC
    nexigen_exec_manifest nexigen_core nexigen_contracts)

# --- supervision sub-area --------------------------------------------------
add_library(nexigen_exec_supervision STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/control/control_host.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/execution_manager.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/execution_manager_launch.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/execution_manager_logging.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/execution_manager_metric_sink.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/execution_manager_metrics.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/execution_time_monitor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/function_group_registry.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/instance/instance_lifecycle.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/instance/instance_stop.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/process/child_process.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/process/child_setup.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/state/time_base_gate.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/suite/suite_control.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/suite/suite_reporting.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/suite/suite_supervisor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/suite/suite_telemetry_profile.cpp")
target_include_directories(nexigen_exec_supervision PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_exec_supervision PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_exec_supervision PUBLIC
    nexigen_exec_manifest nexigen_exec_state_control nexigen_core nexigen_runtime
    nexigen_chrono nexigen_app nexigen_contracts nexigen_logging nexigen_metrics
    PRIVATE nexigen_recorder Threads::Threads)

# --- primary umbrella ------------------------------------------------------
add_library(nexigen_exec INTERFACE)
add_library(nexigen::exec ALIAS nexigen_exec)
target_include_directories(nexigen_exec INTERFACE
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_exec INTERFACE
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_exec INTERFACE
    nexigen_exec_manifest nexigen_exec_state_control nexigen_exec_supervision)

# --- owned public headers (manifest/layout) -------------------------------
target_sources(nexigen_exec_manifest
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/exec/control/execution_dependency.hpp"
        "../../include/nexigen/exec/control/platform_controls.hpp"
        "../../include/nexigen/exec/control/root_function_group.hpp"
        "../../include/nexigen/exec/control/start_options.hpp"
        "../../include/nexigen/exec/instance/app_spec.hpp"
        "../../include/nexigen/exec/instance/deterministic_client.hpp"
        "../../include/nexigen/exec/instance/instance_file_io.hpp"
        "../../include/nexigen/exec/instance/instance_layout.hpp"
        "../../include/nexigen/exec/instance/instance_settings.hpp"
        "../../include/nexigen/exec/instance/machine_manifest.hpp"
        "../../include/nexigen/exec/instance/manifest_accessor.hpp"
        "../../include/nexigen/exec/instance/settings_digest.hpp"
        "../../include/nexigen/exec/process/executable_digest.hpp"
        "../../include/nexigen/exec/process/exit_metadata.hpp"
        "../../include/nexigen/exec/process/process_lifecycle.hpp"
        "../../include/nexigen/exec/process/process_state.hpp"
        "../../include/nexigen/exec/process/process_type.hpp"
        "../../include/nexigen/exec/process/terminated_by.hpp"
        "../../include/nexigen/exec/resource/admission_control.hpp"
        "../../include/nexigen/exec/resource/cgroup_budget.hpp"
        "../../include/nexigen/exec/resource/host_capacity.hpp"
        "../../include/nexigen/exec/resource/resource_metadata.hpp"
        "../../include/nexigen/exec/state/state_dependent_startup_config.hpp"
        "../../include/nexigen/exec/suite/impact_on_app_suite_operability.hpp"
        "../../include/nexigen/exec/suite/metrics_bridge_config.hpp"
        "../../include/nexigen/exec/suite/suite_app_metadata.hpp"
        "../../include/nexigen/exec/suite/suite_app_status.hpp"
        "../../include/nexigen/exec/suite/suite_exit.hpp"
        "../../include/nexigen/exec/suite/recorder_config.hpp"
        "../../include/nexigen/exec/suite/suite_manifest.hpp"
        "../../include/nexigen/exec/suite/suite_metadata.hpp"
        "../../include/nexigen/exec/suite/suite_paths.hpp"
        "../../include/nexigen/exec/suite/suite_state.hpp"
        "../../include/nexigen/exec/suite/suite_status.hpp"
        "../../include/nexigen/exec/suite/suite_status_app.hpp"
        "../../include/nexigen/exec/suite/suite_status_snapshot.hpp"
)
target_sources(nexigen_exec_manifest
    PRIVATE
        "../../include/nexigen/exec/control/detail/start_report.hpp"
        "../../include/nexigen/exec/detail/cgroup_accounting.hpp"
        "../../include/nexigen/exec/detail/suite_telemetry_profile.hpp"
        "../../include/nexigen/exec/detail/sys_helpers.hpp"
        "../../include/nexigen/exec/process/detail/path_utils.hpp"
        "../../include/nexigen/exec/resource/detail/cpu_stat.hpp"
        "../../include/nexigen/exec/resource/detail/cpu_validation.hpp"
        "../../include/nexigen/exec/resource/detail/throttle_tracker.hpp"
        "../../include/nexigen/exec/suite/detail/suite_helpers.hpp"
        "../../include/nexigen/exec/suite/detail/run_scope_check.hpp"
        "../../include/nexigen/exec/suite/detail/suite_json.hpp"
        "../../include/nexigen/exec/suite/detail/suite_launch_plan.hpp"
)

# --- owned public headers (state control) ---------------------------------
target_sources(nexigen_exec_state_control
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/exec/state/execution_state_tracker.hpp"
        "../../include/nexigen/exec/state/unrecoverable_state.hpp"
)

# --- owned public headers (supervision) -----------------------------------
target_sources(nexigen_exec_supervision
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/exec/control/control_host.hpp"
        "../../include/nexigen/exec/control/execution_manager.hpp"
        "../../include/nexigen/exec/control/execution_manager_logging.hpp"
        "../../include/nexigen/exec/control/execution_manager_metric_sink.hpp"
        "../../include/nexigen/exec/control/execution_manager_metrics.hpp"
        "../../include/nexigen/exec/control/function_group_registry.hpp"
        "../../include/nexigen/exec/instance/instance_lifecycle.hpp"
        "../../include/nexigen/exec/process/child_process.hpp"
        "../../include/nexigen/exec/suite/app_suite.hpp"
        "../../include/nexigen/exec/suite/suite_control.hpp"
)
target_sources(nexigen_exec_supervision
    PRIVATE
        "../../include/nexigen/exec/control/detail/execution_time_monitor.hpp"
        "../../include/nexigen/exec/instance/detail/instance_stop.hpp"
        "../../include/nexigen/exec/process/detail/child_setup.hpp"
        "../../include/nexigen/exec/state/detail/time_base_gate.hpp"
        "../../include/nexigen/exec/suite/detail/suite_reporting.hpp"
        "../../include/nexigen/exec/suite/detail/suite_runtime_state.hpp"
        "../../include/nexigen/exec/suite/detail/suite_supervisor.hpp"
)

nexigen_precompile(nexigen_exec_manifest)
nexigen_precompile(nexigen_exec_state_control)
nexigen_precompile(nexigen_exec_supervision)

if(NEXIGEN_ENABLE_COM)
    target_compile_definitions(nexigen_exec_manifest PRIVATE NEXIGEN_ENABLE_COM=1)
    target_link_libraries(nexigen_exec_manifest PUBLIC nexigen_com)
    target_compile_definitions(nexigen_exec_supervision PRIVATE NEXIGEN_ENABLE_COM=1)
    target_link_libraries(nexigen_exec_supervision PUBLIC nexigen_logging_com nexigen_com)
endif()
