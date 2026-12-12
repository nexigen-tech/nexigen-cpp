file(GLOB NEXIGEN_METRICS_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_metrics STATIC ${NEXIGEN_METRICS_SOURCES})
add_library(nexigen::metrics ALIAS nexigen_metrics)

target_include_directories(nexigen_metrics PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_metrics PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_metrics PUBLIC nexigen_core nexigen_runtime nexigen_chrono
    PRIVATE Threads::Threads)

target_sources(nexigen_metrics
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/metrics/access_policy.hpp"
        "../../include/nexigen/metrics/change_detection.hpp"
        "../../include/nexigen/metrics/composite_metric_sink.hpp"
        "../../include/nexigen/metrics/concurrency_policy.hpp"
        "../../include/nexigen/metrics/console_metric_sink.hpp"
        "../../include/nexigen/metrics/counter.hpp"
        "../../include/nexigen/metrics/descriptive_statistics.hpp"
        "../../include/nexigen/metrics/explicit_histogram.hpp"
        "../../include/nexigen/metrics/exponential_histogram.hpp"
        "../../include/nexigen/metrics/gauge.hpp"
        "../../include/nexigen/metrics/histogram_snapshot.hpp"
        "../../include/nexigen/metrics/instrument_facade.hpp"
        "../../include/nexigen/metrics/instrument_helpers.hpp"
        "../../include/nexigen/metrics/json_file_metric_sink.hpp"
        "../../include/nexigen/metrics/json_file_metric_sink_config.hpp"
        "../../include/nexigen/metrics/json_writer.hpp"
        "../../include/nexigen/metrics/meter.hpp"
        "../../include/nexigen/metrics/metric_batch_snapshot.hpp"
        "../../include/nexigen/metrics/concepts/metric_concept.hpp"
        "../../include/nexigen/metrics/metric_frame.hpp"
        "../../include/nexigen/metrics/metric_identity.hpp"
        "../../include/nexigen/metrics/metric_kind.hpp"
        "../../include/nexigen/metrics/metric_provider.hpp"
        "../../include/nexigen/metrics/metric_provider_config.hpp"
        "../../include/nexigen/metrics/metric_record.hpp"
        "../../include/nexigen/metrics/concepts/metric_sink_concept.hpp"
        "../../include/nexigen/metrics/metric_snapshot.hpp"
        "../../include/nexigen/metrics/metric_value.hpp"
        "../../include/nexigen/metrics/metrics_settings.hpp"
        "../../include/nexigen/metrics/null_metric_sink.hpp"
        "../../include/nexigen/metrics/policy_enums.hpp"
        "../../include/nexigen/metrics/reset_policy.hpp"
        "../../include/nexigen/metrics/scalar_value.hpp"
        "../../include/nexigen/metrics/seq_lock_bank.hpp"
        "../../include/nexigen/metrics/sharded_scalar.hpp"
        "../../include/nexigen/metrics/state_gauge.hpp"
        "../../include/nexigen/metrics/state_value.hpp"
        "../../include/nexigen/metrics/statistics_snapshot.hpp"
        "../../include/nexigen/metrics/thread_slot.hpp"
        "../../include/nexigen/metrics/welford.hpp"
)

target_sources(nexigen_metrics
    PRIVATE
        "../../include/nexigen/metrics/detail/affinity.hpp"
        "../../include/nexigen/metrics/detail/exposition_buffer.hpp"
        "../../include/nexigen/metrics/detail/history_writer.hpp"
        "../../include/nexigen/metrics/detail/http_front.hpp"
        "../../include/nexigen/metrics/detail/kind_registry.hpp"
        "../../include/nexigen/metrics/detail/layout.hpp"
        "../../include/nexigen/metrics/detail/metric_aggregator.hpp"
        "../../include/nexigen/metrics/detail/metric_http_server.hpp"
        "../../include/nexigen/metrics/detail/probes.hpp"
        "../../include/nexigen/metrics/detail/prometheus_render.hpp"
        "../../include/nexigen/metrics/detail/registry_slot.hpp"
)
nexigen_precompile(nexigen_metrics)
