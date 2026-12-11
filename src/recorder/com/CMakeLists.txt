add_library(nexigen_recorder_com INTERFACE)
add_library(nexigen::recorder_com ALIAS nexigen_recorder_com)
target_include_directories(nexigen_recorder_com INTERFACE
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(nexigen_recorder_com INTERFACE nexigen_recorder nexigen_com)

target_sources(nexigen_recorder_com
    INTERFACE
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../../include/nexigen/recorder/video_drain.hpp"
        "../../../include/nexigen/recorder/video_drain_stats.hpp"
        "../../../include/nexigen/recorder/video_subscription.hpp"
)
