file(GLOB NEXIGEN_APP_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
# Application<Policy> is a COM-only facade: its compiled body and the explicit
# policy instantiations are added inside the COM gate.
list(FILTER NEXIGEN_APP_SOURCES EXCLUDE REGEX
    "/(application[^/]*|settings_bootstrap|telemetry_core_iceoryx2|lifecycle_reporter_json)\\.cpp$")

add_library(nexigen_app STATIC ${NEXIGEN_APP_SOURCES})
add_library(nexigen::app ALIAS nexigen_app)

target_include_directories(nexigen_app PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_app PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_app PUBLIC nexigen_core nexigen_runtime nexigen_chrono
    nexigen_contracts nexigen_logging nexigen_metrics nexigen_tracing
    PRIVATE Threads::Threads)
if(NEXIGEN_ENABLE_COM)
    target_link_libraries(nexigen_app PUBLIC nexigen_com nexigen_phm nexigen_sm)
    target_sources(nexigen_app PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/application.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/settings_bootstrap.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/application_console.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/application_file.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/application_iceoryx2.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/lifecycle_reporter_json.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/telemetry_core_iceoryx2.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/application_null.cpp")
endif()

target_sources(nexigen_app
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/app/app_settings.hpp"
        "../../include/nexigen/app/application_lifecycle_event.hpp"
        "../../include/nexigen/app/application_phase.hpp"
        "../../include/nexigen/app/app_settings_paths.hpp"
        "../../include/nexigen/app/command_line.hpp"
        "../../include/nexigen/app/command_line_diagnostic.hpp"
        "../../include/nexigen/app/command_line_error.hpp"
        "../../include/nexigen/app/command_line_options.hpp"
        "../../include/nexigen/app/diagnostic_forwarder.hpp"
        "../../include/nexigen/app/policies/console_policy.hpp"
        "../../include/nexigen/app/policies/file_policy.hpp"
        "../../include/nexigen/app/policies/null_policy.hpp"
        "../../include/nexigen/app/policies/policies.hpp"
        "../../include/nexigen/app/run_identity.hpp"
        "../../include/nexigen/app/stop_reason.hpp"
        "../../include/nexigen/app/supervision_channels.hpp"
        "../../include/nexigen/app/supervision_settings.hpp"
        "../../include/nexigen/app/telemetry_core.hpp"
        "../../include/nexigen/app/telemetry_identity.hpp"
        "../../include/nexigen/app/telemetry_layout.hpp"
        "../../include/nexigen/app/telemetry_paths.hpp"
        "../../include/nexigen/app/time_base_mode.hpp"
)

# Definitions support (change decompose-exec, app-compile-surface-wave2):
# the TelemetryCore and policy definitions headers are COM-free and installed
# unconditionally; they are not public API and not part of the public
# FILE_SET HEADERS.
target_sources(nexigen_app PRIVATE
    "../../include/nexigen/app/detail/telemetry_core_impl.hpp"
    "../../include/nexigen/app/detail/policies_impl.hpp"
    "../../include/nexigen/app/detail/embedded_time_base.hpp")

nexigen_precompile(nexigen_app)

# COM-facing public headers: a COM-free package does not install them, because
# they include com headers that the package does not ship (spec packaging,
# change install-public-surface). Ownership still lists them for COM builds.
if(NEXIGEN_ENABLE_COM)
    target_sources(nexigen_app
        PUBLIC
        FILE_SET HEADERS
        BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
        FILES
            "../../include/nexigen/app/application.hpp"
            "../../include/nexigen/app/application_create_error.hpp"
            "../../include/nexigen/app/application_lifecycle_reporter.hpp"
            "../../include/nexigen/app/application_events.hpp"
            "../../include/nexigen/app/application_ports.hpp"
            "../../include/nexigen/app/application_templates.hpp"
            "../../include/nexigen/app/policies/iceoryx2_policy.hpp"
    )

    # Definitions support (change custom-policy-definitions): the headers a
    # custom-policy translation unit includes. They are installed explicitly and
    # are not part of the public FILE_SET HEADERS, so they do not count in the
    # package's public surface. Listing them as internal sources also satisfies
    # the ownership gate for a detail/ header.
    target_sources(nexigen_app PRIVATE
        "../../include/nexigen/app/detail/application_impl_definitions.hpp"
        "../../include/nexigen/app/detail/application_impl_state.hpp"
        "../../include/nexigen/app/detail/application_instruments_definitions.hpp"
        "../../include/nexigen/app/detail/iceoryx2_policy_impl.hpp")
endif()
