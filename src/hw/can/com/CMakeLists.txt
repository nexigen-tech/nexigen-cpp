file(GLOB NEXIGEN_HW_CAN_COM_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_hw_can_com STATIC ${NEXIGEN_HW_CAN_COM_SOURCES})
add_library(nexigen::hw::can::com ALIAS nexigen_hw_can_com)
target_include_directories(nexigen_hw_can_com PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_link_libraries(nexigen_hw_can_com PUBLIC
    nexigen_hw_can nexigen_com nexigen_app nexigen_chrono nexigen_recorder
    PRIVATE Threads::Threads)

target_sources(nexigen_hw_can_com
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../../../include/nexigen/hw/can/com/can_channel_status_schema.hpp"
        "../../../../include/nexigen/hw/can/com/can_client.hpp"
        "../../../../include/nexigen/hw/can/com/can_message_batch_schema.hpp"
        "../../../../include/nexigen/hw/can/com/can_publisher.hpp"
        "../../../../include/nexigen/hw/can/com/can_receiver.hpp"
        "../../../../include/nexigen/hw/can/com/can_transmitter.hpp"
        "../../../../include/nexigen/hw/can/com/can_transport.hpp"
        "../../../../include/nexigen/hw/can/com/vendor_can_driver.hpp"
        "../../../../include/nexigen/hw/can/com/virtual_can_driver.hpp"
)
