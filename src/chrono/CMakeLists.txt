file(GLOB NEXIGEN_CHRONO_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_chrono STATIC ${NEXIGEN_CHRONO_SOURCES})
add_library(nexigen::chrono ALIAS nexigen_chrono)

target_include_directories(nexigen_chrono PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_chrono PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_chrono PUBLIC nexigen_core PRIVATE Threads::Threads)

target_sources(nexigen_chrono
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/chrono/adjtimex_status.hpp"
        "../../include/nexigen/chrono/affinity.hpp"
        "../../include/nexigen/chrono/boot_identity.hpp"
        "../../include/nexigen/chrono/civil_time.hpp"
        "../../include/nexigen/chrono/composite_sink.hpp"
        "../../include/nexigen/chrono/concepts/logger_concept.hpp"
        "../../include/nexigen/chrono/concepts/provider_concept.hpp"
        "../../include/nexigen/chrono/concepts/sink_concept.hpp"
        "../../include/nexigen/chrono/concepts/stamper_concept.hpp"
        "../../include/nexigen/chrono/console_sink.hpp"
        "../../include/nexigen/chrono/daemon_runtime.hpp"
        "../../include/nexigen/chrono/device_access_mode.hpp"
        "../../include/nexigen/chrono/domain_coefficient.hpp"
        "../../include/nexigen/chrono/domain_map.hpp"
        "../../include/nexigen/chrono/json_file_sink.hpp"
        "../../include/nexigen/chrono/json_file_sink_config.hpp"
        "../../include/nexigen/chrono/kalman2.hpp"
        "../../include/nexigen/chrono/lock_state.hpp"
        "../../include/nexigen/chrono/log_binding.hpp"
        "../../include/nexigen/chrono/null_sink.hpp"
        "../../include/nexigen/chrono/phc_cross_timestamp.hpp"
        "../../include/nexigen/chrono/provider.hpp"
        "../../include/nexigen/chrono/provider_config.hpp"
        "../../include/nexigen/chrono/provider_kind.hpp"
        "../../include/nexigen/chrono/service_flags.hpp"
        "../../include/nexigen/chrono/settings.hpp"
        "../../include/nexigen/chrono/snapshot.hpp"
        "../../include/nexigen/chrono/stamp_source.hpp"
        "../../include/nexigen/chrono/sync_mode.hpp"
        "../../include/nexigen/chrono/tai_deadline.hpp"
        "../../include/nexigen/chrono/time_base_access.hpp"
        "../../include/nexigen/chrono/time_base_block.hpp"
        "../../include/nexigen/chrono/time_base_client.hpp"
        "../../include/nexigen/chrono/time_base_clock.hpp"
        "../../include/nexigen/chrono/time_base_daemon_config.hpp"
        "../../include/nexigen/chrono/time_base_device.hpp"
        "../../include/nexigen/chrono/time_base_estimator.hpp"
        "../../include/nexigen/chrono/time_base_history_entry.hpp"
        "../../include/nexigen/chrono/time_base_history_writer.hpp"
        "../../include/nexigen/chrono/time_base_host_domain.hpp"
        "../../include/nexigen/chrono/time_base_publisher.hpp"
        "../../include/nexigen/chrono/time_base_segment.hpp"
        "../../include/nexigen/chrono/time_base_seqlock.hpp"
        "../../include/nexigen/chrono/time_base_status.hpp"
        "../../include/nexigen/chrono/time_domain.hpp"
        "../../include/nexigen/chrono/time_domain_class.hpp"
        "../../include/nexigen/chrono/time_snapshot.hpp"
        "../../include/nexigen/chrono/time_sync_monitor.hpp"
        "../../include/nexigen/chrono/time_sync_policy.hpp"
        "../../include/nexigen/chrono/time_sync_sample.hpp"
        "../../include/nexigen/chrono/time_sync_status.hpp"
        "../../include/nexigen/chrono/timestamp.hpp"
        "../../include/nexigen/chrono/utc_offset.hpp"
        "../../include/nexigen/chrono/worker.hpp"
)

target_sources(nexigen_chrono
    PRIVATE
        "../../include/nexigen/chrono/detail/deadline.hpp"
)
nexigen_precompile(nexigen_chrono)
