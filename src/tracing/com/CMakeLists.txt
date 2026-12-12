add_library(nexigen_tracing_com STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/iceoryx2_trace_sink_json.cpp")
add_library(nexigen::tracing_com ALIAS nexigen_tracing_com)
target_include_directories(nexigen_tracing_com PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(nexigen_tracing_com PUBLIC nexigen_tracing nexigen_com)

target_sources(nexigen_tracing_com
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../../include/nexigen/tracing/iceoryx2_trace_sink.hpp"
        "../../../include/nexigen/tracing/iceoryx2_trace_sink_config.hpp"
        "../../../include/nexigen/tracing/trace_daemon_config.hpp"
        "../../../include/nexigen/tracing/trace_header.hpp"
)
