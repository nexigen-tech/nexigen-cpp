# Compiled since json-out-of-line-core: the vocabulary headers declare their
# JSON pair with <nlohmann/json_fwd.hpp> and the definitions live in the two
# units below, so a consumer that serialises resolves them from this archive.
file(GLOB NEXIGEN_CORE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_core STATIC ${NEXIGEN_CORE_SOURCES})
add_library(nexigen::core ALIAS nexigen_core)

target_include_directories(nexigen_core PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_features(nexigen_core PUBLIC cxx_std_23)
target_link_libraries(nexigen_core PUBLIC
    $<BUILD_INTERFACE:nexigen_options>
    $<BUILD_INTERFACE:nlohmann_json::nlohmann_json>
    Threads::Threads)
target_compile_definitions(nexigen_core PUBLIC JSON_NOEXCEPTION=1)
target_compile_definitions(nexigen_core PUBLIC
    $<$<PLATFORM_ID:Linux>:_POSIX_C_SOURCE=200809L>)
target_compile_definitions(nexigen_core PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)

target_sources(nexigen_core
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/core/app_id.hpp"
        "../../include/nexigen/core/concepts/diagnostic_logger_concept.hpp"
        "../../include/nexigen/core/concepts/level_logger_concept.hpp"
        "../../include/nexigen/core/concepts/logger_concept.hpp"
        "../../include/nexigen/core/concepts/message_concept.hpp"
        "../../include/nexigen/core/concepts/meter_concept.hpp"
        "../../include/nexigen/core/concepts/sink_concept.hpp"
        "../../include/nexigen/core/concurrency_policy.hpp"
        "../../include/nexigen/core/diagnostic_binding.hpp"
        "../../include/nexigen/core/diagnostic_event.hpp"
        "../../include/nexigen/core/diagnostic_kind.hpp"
        "../../include/nexigen/core/diagnostic_source.hpp"
        "../../include/nexigen/core/enum_engine.hpp"
        "../../include/nexigen/core/enum_traits.hpp"
        "../../include/nexigen/core/error_code.hpp"
        "../../include/nexigen/core/fault_injection.hpp"
        "../../include/nexigen/core/fixed_writer.hpp"
        "../../include/nexigen/core/http_parse.hpp"
        "../../include/nexigen/core/int128.hpp"
        "../../include/nexigen/core/integrity/crc32c.hpp"
        "../../include/nexigen/core/integrity/crc64.hpp"
        "../../include/nexigen/core/integrity/digest_compare.hpp"
        "../../include/nexigen/core/integrity/sha256.hpp"
        "../../include/nexigen/core/integrity/verified_file.hpp"
        "../../include/nexigen/core/json_field.hpp"
        "../../include/nexigen/core/log_level.hpp"
        "../../include/nexigen/core/null_diagnostic_logger.hpp"
        "../../include/nexigen/core/null_meter.hpp"
        "../../include/nexigen/core/pch.hpp"
        "../../include/nexigen/core/result.hpp"
        "../../include/nexigen/core/serialization_mandate.hpp"
        "../../include/nexigen/core/settings_diagnostic.hpp"
        "../../include/nexigen/core/settings_io.hpp"
        "../../include/nexigen/core/settings_paths.hpp"
        "../../include/nexigen/core/settings_source.hpp"
        "../../include/nexigen/core/sink_binding.hpp"
        "../../include/nexigen/core/sink_io.hpp"
        "../../include/nexigen/core/sink_pack.hpp"
)
nexigen_precompile(nexigen_core)

