# nexigen::contracts — compiled payload vocabulary (ADR 0034).
#
# The JSON pair definitions for the payload headers compile here, so a consumer
# that does not serialise never pulls nlohmann/json.hpp through a contracts
# header. The module stays at its rank, keeps its include interface and export
# name, and is installed as an archive.
add_library(nexigen_contracts STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/application_lifecycle_event.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/metric_labels.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/vocabulary_json.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/sm_status_snapshot.cpp")
add_library(nexigen::contracts ALIAS nexigen_contracts)

target_include_directories(nexigen_contracts PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_link_libraries(nexigen_contracts PUBLIC nexigen_core)

target_sources(nexigen_contracts
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/contracts/application_lifecycle_event.hpp"
        "../../include/nexigen/contracts/application_phase.hpp"
        "../../include/nexigen/contracts/app_state.hpp"
        "../../include/nexigen/contracts/group_state_payload.hpp"
        "../../include/nexigen/contracts/metric_labels.hpp"
        "../../include/nexigen/contracts/recovery_ack.hpp"
        "../../include/nexigen/contracts/recovery_action.hpp"
        "../../include/nexigen/contracts/recovery_name_length.hpp"
        "../../include/nexigen/contracts/recovery_notification.hpp"
        "../../include/nexigen/contracts/recovery_outcome.hpp"
        "../../include/nexigen/contracts/recovery_reason.hpp"
        "../../include/nexigen/contracts/recovery_request.hpp"
        "../../include/nexigen/contracts/recovery_response.hpp"
        "../../include/nexigen/contracts/root_function_group.hpp"
        "../../include/nexigen/contracts/root_state_query.hpp"
        "../../include/nexigen/contracts/sm_group_status.hpp"
        "../../include/nexigen/contracts/sm_status_snapshot.hpp"
        "../../include/nexigen/contracts/state_ack.hpp"
        "../../include/nexigen/contracts/state_command.hpp"
        "../../include/nexigen/contracts/state_result.hpp"
        "../../include/nexigen/contracts/transition_result.hpp"
        "../../include/nexigen/contracts/trigger_request.hpp"
        "../../include/nexigen/contracts/trigger_response.hpp"
)
