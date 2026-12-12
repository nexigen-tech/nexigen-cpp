file(GLOB NEXIGEN_HW_CAN_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_hw_can STATIC ${NEXIGEN_HW_CAN_SOURCES})
add_library(nexigen::hw::can ALIAS nexigen_hw_can)

target_include_directories(nexigen_hw_can PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(nexigen_hw_can PUBLIC nexigen_core)

target_sources(nexigen_hw_can
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../../include/nexigen/hw/can/can_channel_config.hpp"
        "../../../include/nexigen/hw/can/can_channel_name.hpp"
        "../../../include/nexigen/hw/can/can_channel_set.hpp"
        "../../../include/nexigen/hw/can/can_channel_state.hpp"
        "../../../include/nexigen/hw/can/can_channel_status.hpp"
        "../../../include/nexigen/hw/can/can_channel_tracker.hpp"
        "../../../include/nexigen/hw/can/can_driver.hpp"
        "../../../include/nexigen/hw/can/can_driver_capabilities.hpp"
        "../../../include/nexigen/hw/can/can_error_flags.hpp"
        "../../../include/nexigen/hw/can/can_event_code.hpp"
        "../../../include/nexigen/hw/can/can_frame_flags.hpp"
        "../../../include/nexigen/hw/can/can_message.hpp"
        "../../../include/nexigen/hw/can/can_message_ring.hpp"
        "../../../include/nexigen/hw/can/can_message_batch.hpp"
        "../../../include/nexigen/hw/can/can_message_kind.hpp"
        "../../../include/nexigen/hw/can/can_message_origin.hpp"
        "../../../include/nexigen/hw/can/can_monitor_filter.hpp"
        "../../../include/nexigen/hw/can/can_service_names.hpp"
        "../../../include/nexigen/hw/can/can_timestamp_source.hpp"
        "../../../include/nexigen/hw/can/can_tool_options.hpp"
        "../../../include/nexigen/hw/can/eds_binding.hpp"
        "../../../include/nexigen/hw/can/i_can_message_sink.hpp"
)

