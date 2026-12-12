file(GLOB NEXIGEN_CANOPEN_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_canopen STATIC ${NEXIGEN_CANOPEN_SOURCES})
add_library(nexigen::canopen ALIAS nexigen_canopen)

target_include_directories(nexigen_canopen PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(nexigen_canopen PUBLIC nexigen_core nexigen_hw_can)

target_sources(nexigen_canopen
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/canopen/co_service.hpp"
        "../../include/nexigen/canopen/cob_id_binding.hpp"
        "../../include/nexigen/canopen/cob_id_conflict.hpp"
        "../../include/nexigen/canopen/cob_id_route.hpp"
        "../../include/nexigen/canopen/cob_id_router.hpp"
        "../../include/nexigen/canopen/eds_access.hpp"
        "../../include/nexigen/canopen/eds_cob_id_entry.hpp"
        "../../include/nexigen/canopen/eds_data_kind.hpp"
        "../../include/nexigen/canopen/eds_data_type_info.hpp"
        "../../include/nexigen/canopen/eds_diagnostic.hpp"
        "../../include/nexigen/canopen/eds_dictionary.hpp"
        "../../include/nexigen/canopen/eds_limits.hpp"
        "../../include/nexigen/canopen/eds_mapping_entry.hpp"
        "../../include/nexigen/canopen/eds_numeric.hpp"
        "../../include/nexigen/canopen/eds_object.hpp"
        "../../include/nexigen/canopen/eds_object_type.hpp"
        "../../include/nexigen/canopen/eds_parse_result.hpp"
        "../../include/nexigen/canopen/eds_parser.hpp"
        "../../include/nexigen/canopen/eds_pdo_mapping.hpp"
        "../../include/nexigen/canopen/emcy_code.hpp"
        "../../include/nexigen/canopen/emcy_event.hpp"
        "../../include/nexigen/canopen/heartbeat_event.hpp"
        "../../include/nexigen/canopen/heartbeat_timeout.hpp"
        "../../include/nexigen/canopen/monitor.hpp"
        "../../include/nexigen/canopen/monitor_frame_result.hpp"
        "../../include/nexigen/canopen/nmt_command.hpp"
        "../../include/nexigen/canopen/nmt_command_event.hpp"
        "../../include/nexigen/canopen/nmt_state.hpp"
        "../../include/nexigen/canopen/pdo_config.hpp"
        "../../include/nexigen/canopen/pdo_config_tracker.hpp"
        "../../include/nexigen/canopen/pdo_config_write.hpp"
        "../../include/nexigen/canopen/pdo_decode.hpp"
        "../../include/nexigen/canopen/pdo_decode_result.hpp"
        "../../include/nexigen/canopen/pdo_signal.hpp"
        "../../include/nexigen/canopen/sdo_abort_code.hpp"
        "../../include/nexigen/canopen/sdo_assembler.hpp"
        "../../include/nexigen/canopen/sdo_completed_write.hpp"
        "../../include/nexigen/canopen/sdo_event.hpp"
        "../../include/nexigen/canopen/sdo_event_kind.hpp"
)

add_subdirectory(decode)
