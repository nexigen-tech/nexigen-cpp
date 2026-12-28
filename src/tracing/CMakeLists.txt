file(GLOB NEXIGEN_TRACING_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
if(NOT NEXIGEN_TRACING_SOURCES)
    set(NEXIGEN_TRACING_PLACEHOLDER
        "${CMAKE_CURRENT_BINARY_DIR}/tracing_scaffold.cpp")
    file(WRITE "${NEXIGEN_TRACING_PLACEHOLDER}"
"// nexigen::tracing scaffolding placeholder: exists only while src/tracing/\n"
"// holds no real cold-path units; removed from the build automatically once\n"
"// the first src/tracing/*.cpp lands (glob is CONFIGURE_DEPENDS).\n"
"namespace nexigen::tracing { extern const bool scaffolded = true; }\n")
    list(APPEND NEXIGEN_TRACING_SOURCES "${NEXIGEN_TRACING_PLACEHOLDER}")
endif()

add_library(nexigen_tracing STATIC ${NEXIGEN_TRACING_SOURCES})
add_library(nexigen::tracing ALIAS nexigen_tracing)

target_include_directories(nexigen_tracing PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_tracing PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_tracing PUBLIC nexigen_core nexigen_runtime nexigen_chrono
    PRIVATE Threads::Threads)

target_sources(nexigen_tracing PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/generated/json_schema_validation.cpp")

target_sources(nexigen_tracing
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/tracing/active_span_stack.hpp"
        "../../include/nexigen/tracing/chrome_trace_sink.hpp"
        "../../include/nexigen/tracing/chrome_trace_sink_config.hpp"
        "../../include/nexigen/tracing/composite_trace_sink.hpp"
        "../../include/nexigen/tracing/concepts/tracer_concept.hpp"
        "../../include/nexigen/tracing/console_trace_sink.hpp"
        "../../include/nexigen/tracing/dropped_stats.hpp"
        "../../include/nexigen/tracing/iceoryx2_trace_sink_settings.hpp"
        "../../include/nexigen/tracing/json_file_trace_sink.hpp"
        "../../include/nexigen/tracing/json_file_trace_sink_config.hpp"
        "../../include/nexigen/tracing/null_trace_sink.hpp"
        "../../include/nexigen/tracing/rotation_policy.hpp"
        "../../include/nexigen/tracing/sampling_decision.hpp"
        "../../include/nexigen/tracing/scoped_span.hpp"
        "../../include/nexigen/tracing/span_context.hpp"
        "../../include/nexigen/tracing/span_frame.hpp"
        "../../include/nexigen/tracing/span_kind.hpp"
        "../../include/nexigen/tracing/span_record.hpp"
        "../../include/nexigen/tracing/span_status.hpp"
        "../../include/nexigen/tracing/trace_context.hpp"
        "../../include/nexigen/tracing/tracer.hpp"
        "../../include/nexigen/tracing/tracer_provider.hpp"
        "../../include/nexigen/tracing/tracer_provider_config.hpp"
        "../../include/nexigen/tracing/tracing_settings.hpp"
)

target_sources(nexigen_tracing
    PRIVATE
        "../../include/nexigen/tracing/detail/affinity.hpp"
        "../../include/nexigen/tracing/detail/attribute_format.hpp"
        "../../include/nexigen/tracing/detail/location_intern.hpp"
        "../../include/nexigen/tracing/detail/span_ring.hpp"
        "../../include/nexigen/tracing/detail/text_format.hpp"
        "../../include/nexigen/tracing/detail/tracer_provider_impl.hpp"
        "../../include/nexigen/tracing/detail/trace_dump.hpp"
)
nexigen_precompile(nexigen_tracing)
