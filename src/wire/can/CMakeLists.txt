# CAN wire vocabulary: plain frame, batch and channel-status values shared by
# protocol modules, adapters and tools. Compiled since out-of-line JSON
# (ADR 0034): the headers declare their JSON pair with <nlohmann/json_fwd.hpp>
# and the definitions live in the units below.
file(GLOB NEXIGEN_WIRE_CAN_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_wire STATIC ${NEXIGEN_WIRE_CAN_SOURCES})
add_library(nexigen::wire ALIAS nexigen_wire)

target_include_directories(nexigen_wire PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(nexigen_wire PUBLIC nexigen_core)

target_sources(nexigen_wire
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../../include/nexigen/wire/can/can_channel_state.hpp"
        "../../../include/nexigen/wire/can/can_channel_status.hpp"
        "../../../include/nexigen/wire/can/can_error_flags.hpp"
        "../../../include/nexigen/wire/can/can_event_code.hpp"
        "../../../include/nexigen/wire/can/can_frame_flags.hpp"
        "../../../include/nexigen/wire/can/can_message.hpp"
        "../../../include/nexigen/wire/can/can_message_batch.hpp"
        "../../../include/nexigen/wire/can/can_message_kind.hpp"
        "../../../include/nexigen/wire/can/can_message_origin.hpp"
        "../../../include/nexigen/wire/can/can_timestamp_source.hpp"
)
nexigen_precompile(nexigen_wire)
