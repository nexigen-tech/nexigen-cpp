file(GLOB NEXIGEN_SYNCHRO_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_synchro STATIC ${NEXIGEN_SYNCHRO_SOURCES})
add_library(nexigen::synchro ALIAS nexigen_synchro)

target_include_directories(nexigen_synchro PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_synchro PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_synchro
    PUBLIC nexigen_com nexigen_chrono nexigen_logging nexigen_metrics nexigen_core
    nexigen_runtime
    nexigen_wire PRIVATE Threads::Threads)

target_sources(nexigen_synchro
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/synchro/late_event_policy.hpp"
        "../../include/nexigen/synchro/past_target_policy.hpp"
        "../../include/nexigen/synchro/start_mode.hpp"
        "../../include/nexigen/synchro/start_policy.hpp"
        "../../include/nexigen/synchro/sync_channel_config.hpp"
        "../../include/nexigen/synchro/sync_clock.hpp"
        "../../include/nexigen/synchro/sync_config.hpp"
        "../../include/nexigen/synchro/sync_consumer.hpp"
        "../../include/nexigen/synchro/sync_consumer_config.hpp"
        "../../include/nexigen/synchro/sync_consumer_state.hpp"
        "../../include/nexigen/synchro/sync_consumer_stats.hpp"
        "../../include/nexigen/synchro/sync_context.hpp"
        "../../include/nexigen/synchro/sync_error.hpp"
        "../../include/nexigen/synchro/sync_error_kind.hpp"
        "../../include/nexigen/synchro/sync_faults.hpp"
        "../../include/nexigen/synchro/sync_generator.hpp"
        "../../include/nexigen/synchro/sync_generator_stats.hpp"
        "../../include/nexigen/synchro/sync_payload.hpp"
        "../../include/nexigen/synchro/sync_payload_schema.hpp"
        "../../include/nexigen/synchro/sync_runner.hpp"
        "../../include/nexigen/synchro/sync_schedule.hpp"
        "../../include/nexigen/synchro/sync_state.hpp"
        "../../include/nexigen/synchro/sync_tracker.hpp"
)

# Definitions support (change synchro-header-compile-surface, ADR 0053): the
# three COM-only template definitions headers are installed from
# cmake/definitions-support.tsv and are not part of the public FILE_SET HEADERS.
target_sources(nexigen_synchro PRIVATE
    "../../include/nexigen/synchro/detail/sync_generator_impl.hpp"
    "../../include/nexigen/synchro/detail/sync_consumer_impl.hpp"
    "../../include/nexigen/synchro/detail/sync_runner_impl.hpp"
)

nexigen_precompile(nexigen_synchro)
