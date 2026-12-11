file(GLOB NEXIGEN_LOGGING_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_logging STATIC ${NEXIGEN_LOGGING_SOURCES})
add_library(nexigen::logging ALIAS nexigen_logging)

target_include_directories(nexigen_logging PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_logging PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_logging PUBLIC nexigen_core nexigen_chrono
    PRIVATE Threads::Threads)

target_sources(nexigen_logging
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/logging/affinity.hpp"
        "../../include/nexigen/logging/arg_pack.hpp"
        "../../include/nexigen/logging/async_worker.hpp"
        "../../include/nexigen/logging/bounded_sink.hpp"
        "../../include/nexigen/logging/composite_logger.hpp"
        "../../include/nexigen/logging/concepts/logger_concept.hpp"
        "../../include/nexigen/logging/concepts/quiescable_logger_concept.hpp"
        "../../include/nexigen/logging/console_logger.hpp"
        "../../include/nexigen/logging/console_logger_config.hpp"
        "../../include/nexigen/logging/console_sink.hpp"
        "../../include/nexigen/logging/dropped_stats.hpp"
        "../../include/nexigen/logging/file_logger.hpp"
        "../../include/nexigen/logging/file_logger_config.hpp"
        "../../include/nexigen/logging/file_sink.hpp"
        "../../include/nexigen/logging/fixed_text.hpp"
        "../../include/nexigen/logging/format_param.hpp"
        "../../include/nexigen/logging/format_with_location.hpp"
        "../../include/nexigen/logging/json_writer.hpp"
        "../../include/nexigen/logging/level_control.hpp"
        "../../include/nexigen/logging/log_frame.hpp"
        "../../include/nexigen/logging/log_record.hpp"
        "../../include/nexigen/logging/log_service_capacity.hpp"
        "../../include/nexigen/logging/logger_cold_path.hpp"
        "../../include/nexigen/logging/logger_convenience.hpp"
        "../../include/nexigen/logging/logger_core.hpp"
        "../../include/nexigen/logging/logger_options.hpp"
        "../../include/nexigen/logging/null_logger.hpp"
        "../../include/nexigen/logging/producer.hpp"
        "../../include/nexigen/logging/record_sink_concept.hpp"
        "../../include/nexigen/logging/rotation.hpp"
        "../../include/nexigen/logging/rotation_config.hpp"
        "../../include/nexigen/logging/rotation_schedule.hpp"
        "../../include/nexigen/logging/rotation_scratch.hpp"
        "../../include/nexigen/logging/settings.hpp"
        "../../include/nexigen/logging/shard_state.hpp"
        "../../include/nexigen/logging/spam_protection.hpp"
        "../../include/nexigen/logging/spam_protection_config.hpp"
        "../../include/nexigen/logging/spam_shard_state.hpp"
        "../../include/nexigen/logging/throttle_config.hpp"
)

target_sources(nexigen_logging
    PRIVATE
        "../../include/nexigen/logging/detail/config_json.hpp"
)
nexigen_precompile(nexigen_logging)
