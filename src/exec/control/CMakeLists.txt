add_library(nexigen_exec_control STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../control/control_host_com.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../control/execution_manager_metric_sink_com.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../control/recovery_handler.cpp")
target_include_directories(nexigen_exec_control PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_exec_control PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_exec_control PUBLIC nexigen_state_client nexigen_com
    PRIVATE nexigen_metrics_com)

target_sources(nexigen_exec_control
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../../include/nexigen/exec/control/recovery_handler.hpp"
        "../../../include/nexigen/exec/recovery_handler.hpp"
)
