add_library(nexigen_metrics_com INTERFACE)
add_library(nexigen::metrics_com ALIAS nexigen_metrics_com)
target_include_directories(nexigen_metrics_com INTERFACE
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(nexigen_metrics_com INTERFACE nexigen_metrics nexigen_com)

target_sources(nexigen_metrics_com
    INTERFACE
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../../include/nexigen/metrics/iceoryx2_metric_sink.hpp"
        "../../../include/nexigen/metrics/iceoryx2_metric_sink_config.hpp"
        "../../../include/nexigen/metrics/metric_daemon_config.hpp"
)
# Internal daemon HTTP front: owned by the COM adapter that names the
# daemon configuration header; not installed and not in the public set.
target_sources(nexigen_metrics_com PRIVATE
    "../../../include/nexigen/metrics/detail/http_front.hpp"
)
