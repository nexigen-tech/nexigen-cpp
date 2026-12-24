file(GLOB NEXIGEN_RECORDER_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_recorder STATIC ${NEXIGEN_RECORDER_SOURCES})
add_library(nexigen::recorder ALIAS nexigen_recorder)

target_include_directories(nexigen_recorder PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(nexigen_recorder PUBLIC nexigen_core nexigen_runtime nexigen_chrono
    PRIVATE nexigen_logging nexigen_tracing nexigen_wire)

target_sources(nexigen_recorder
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/recorder/builtin_schemas.hpp"
        "../../include/nexigen/recorder/channel_declare.hpp"
        "../../include/nexigen/recorder/config_loader.hpp"
        "../../include/nexigen/recorder/dataset_info.hpp"
        "../../include/nexigen/recorder/event_gap_tracker.hpp"
        "../../include/nexigen/recorder/export_selection.hpp"
        "../../include/nexigen/recorder/payload_decoder.hpp"
        "../../include/nexigen/recorder/record_shard.hpp"
        "../../include/nexigen/recorder/recorder_daemon_config.hpp"
        "../../include/nexigen/recorder/recorder_state.hpp"
        "../../include/nexigen/recorder/recorder_status.hpp"
        "../../include/nexigen/recorder/recorder_types.hpp"
        "../../include/nexigen/recorder/schema_declare.hpp"
        "../../include/nexigen/recorder/segment_info.hpp"
        "../../include/nexigen/recorder/session_manifest.hpp"
        "../../include/nexigen/recorder/session_reader.hpp"
        "../../include/nexigen/recorder/session_tail.hpp"
        "../../include/nexigen/recorder/session_tail_config.hpp"
        "../../include/nexigen/recorder/session_tail_status.hpp"
        "../../include/nexigen/recorder/session_writer.hpp"
        "../../include/nexigen/recorder/tail_gap.hpp"
        "../../include/nexigen/recorder/storage_settings.hpp"
        "../../include/nexigen/recorder/time_base_resolver.hpp"
        "../../include/nexigen/recorder/time_base_session_bridge.hpp"
        "../../include/nexigen/recorder/wire_types.hpp"
)
