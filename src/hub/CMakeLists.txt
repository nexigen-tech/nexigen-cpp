file(GLOB NEXIGEN_HUB_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_hub STATIC ${NEXIGEN_HUB_SOURCES})
add_library(nexigen::hub ALIAS nexigen_hub)

target_include_directories(nexigen_hub PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_hub PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_hub PUBLIC nexigen_core nexigen_exec
    PRIVATE Threads::Threads)

target_sources(nexigen_hub
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/hub/discovery.hpp"
        "../../include/nexigen/hub/gap_marker.hpp"
        "../../include/nexigen/hub/http_server.hpp"
        "../../include/nexigen/hub/hub_app.hpp"
        "../../include/nexigen/hub/hub_attempt.hpp"
        "../../include/nexigen/hub/hub_instance.hpp"
        "../../include/nexigen/hub/hub_run.hpp"
        "../../include/nexigen/hub/hub_stream.hpp"
        "../../include/nexigen/hub/hub_suite.hpp"
        "../../include/nexigen/hub/hub_tree.hpp"
        "../../include/nexigen/hub/stream_kind.hpp"
        "../../include/nexigen/hub/stream_record.hpp"
        "../../include/nexigen/hub/streaming.hpp"
        "../../include/nexigen/hub/web_assets.hpp"
)

target_sources(nexigen_hub
    PRIVATE
        "../../include/nexigen/hub/detail/http_parse.hpp"
)
nexigen_precompile(nexigen_hub)
