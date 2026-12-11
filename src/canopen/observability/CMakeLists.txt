file(GLOB NEXIGEN_CANOPEN_OBSERVABILITY_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/detail/*.cpp")

add_library(nexigen_canopen_observability STATIC
    ${NEXIGEN_CANOPEN_OBSERVABILITY_SOURCES})
add_library(nexigen::canopen::observability ALIAS nexigen_canopen_observability)

target_include_directories(nexigen_canopen_observability PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(nexigen_canopen_observability PUBLIC
    nexigen_canopen nexigen_logging nexigen_metrics)

target_sources(nexigen_canopen_observability
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../../include/nexigen/canopen/observability/can_open_error_domain.hpp"
        "../../../include/nexigen/canopen/observability/can_open_log_policy.hpp"
        "../../../include/nexigen/canopen/observability/can_open_runtime_state.hpp"
        "../../../include/nexigen/canopen/observability/cold_path_logging.hpp"
)

target_sources(nexigen_canopen_observability
    PRIVATE
        "../../../include/nexigen/canopen/observability/detail/bus_meter_identity.hpp"
        "../../../include/nexigen/canopen/observability/detail/bus_meter_registry.hpp"
        "../../../include/nexigen/canopen/observability/detail/episode_gate.hpp"
        "../../../include/nexigen/canopen/observability/detail/error_gate.hpp"
        "../../../include/nexigen/canopen/observability/detail/metric_mapping.hpp"
        "../../../include/nexigen/canopen/observability/detail/runtime_metrics.hpp"
)
nexigen_precompile(nexigen_canopen_observability)
