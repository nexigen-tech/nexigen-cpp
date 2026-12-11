file(GLOB NEXIGEN_SM_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_sm STATIC ${NEXIGEN_SM_SOURCES})
add_library(nexigen::sm ALIAS nexigen_sm)

target_include_directories(nexigen_sm PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_sm PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_sm PUBLIC nexigen_contracts nexigen_com
    PRIVATE Threads::Threads)

target_sources(nexigen_sm
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/sm/group_state_payload.hpp"
        "../../include/nexigen/sm/lightweight_state_machine.hpp"
        "../../include/nexigen/sm/lsm_runtime.hpp"
        "../../include/nexigen/sm/recovery_handler.hpp"
        "../../include/nexigen/sm/recovery_notification.hpp"
        "../../include/nexigen/sm/root_lifecycle.hpp"
        "../../include/nexigen/sm/root_state.hpp"
        "../../include/nexigen/sm/sm_manifest.hpp"
        "../../include/nexigen/sm/sm_metrics.hpp"
        "../../include/nexigen/sm/state_manager.hpp"
        "../../include/nexigen/sm/state_publication.hpp"
        "../../include/nexigen/sm/transition_audit.hpp"
        "../../include/nexigen/sm/transition_preparation.hpp"
        "../../include/nexigen/sm/transition_record.hpp"
        "../../include/nexigen/sm/transition_result.hpp"
        "../../include/nexigen/sm/trigger_request.hpp"
        "../../include/nexigen/sm/trigger_response.hpp"
        "../../include/nexigen/sm/ucm.hpp"
        "../../include/nexigen/sm/update_coordinator.hpp"
)
nexigen_precompile(nexigen_sm)
