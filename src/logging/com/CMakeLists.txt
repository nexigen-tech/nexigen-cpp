add_library(nexigen_logging_com INTERFACE)
add_library(nexigen::logging_com ALIAS nexigen_logging_com)
target_include_directories(nexigen_logging_com INTERFACE
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(nexigen_logging_com INTERFACE nexigen_logging nexigen_com)

target_sources(nexigen_logging_com
    INTERFACE
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../../include/nexigen/logging/iceoryx2_logger.hpp"
        "../../../include/nexigen/logging/iceoryx2_logger_config.hpp"
        "../../../include/nexigen/logging/iceoryx2_sink.hpp"
        "../../../include/nexigen/logging/log_daemon_config.hpp"
        "../../../include/nexigen/logging/log_service_options.hpp"
        "../../../include/nexigen/logging/log_service_shape.hpp"
)
