file(GLOB NEXIGEN_PHM_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_phm STATIC ${NEXIGEN_PHM_SOURCES})
add_library(nexigen::phm ALIAS nexigen_phm)

target_include_directories(nexigen_phm PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_phm PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_phm PUBLIC nexigen_contracts nexigen_com
    PRIVATE Threads::Threads)

target_sources(nexigen_phm
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/phm/checkpoint.hpp"
        "../../include/nexigen/phm/checkpoint_claim.hpp"
        "../../include/nexigen/phm/checkpoint_identity.hpp"
        "../../include/nexigen/phm/claim_publisher.hpp"
        "../../include/nexigen/phm/claim_registry.hpp"
        "../../include/nexigen/phm/em_lifecycle.hpp"
        "../../include/nexigen/phm/fault_kind.hpp"
        "../../include/nexigen/phm/fault_log_verify.hpp"
        "../../include/nexigen/phm/fault_storage.hpp"
        "../../include/nexigen/phm/health_channel.hpp"
        "../../include/nexigen/phm/health_state.hpp"
        "../../include/nexigen/phm/logical_fork.hpp"
        "../../include/nexigen/phm/phm_manifest.hpp"
        "../../include/nexigen/phm/posix_watchdog_device.hpp"
        "../../include/nexigen/phm/recovery.hpp"
        "../../include/nexigen/phm/recovery_ack.hpp"
        "../../include/nexigen/phm/recovery_ack_tracker.hpp"
        "../../include/nexigen/phm/recovery_action.hpp"
        "../../include/nexigen/phm/recovery_outcome.hpp"
        "../../include/nexigen/phm/recovery_reason.hpp"
        "../../include/nexigen/phm/recovery_request.hpp"
        "../../include/nexigen/phm/recovery_response.hpp"
        "../../include/nexigen/phm/security_event.hpp"
        "../../include/nexigen/phm/security_event_kind.hpp"
        "../../include/nexigen/phm/supervised_entity.hpp"
        "../../include/nexigen/phm/supervision_status.hpp"
        "../../include/nexigen/phm/supervisor.hpp"
        "../../include/nexigen/phm/watchdog.hpp"
        "../../include/nexigen/phm/watchdog_config.hpp"
        "../../include/nexigen/phm/watchdog_device.hpp"
        "../../include/nexigen/phm/watchdog_state.hpp"
)
nexigen_precompile(nexigen_phm)
