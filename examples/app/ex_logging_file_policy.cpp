// nexigen::app — runnable file-logging example.
//
// One main() creates a heap-only TelemetryCore with a FileLogger policy,
// writes a flat JSONL file, exercises a second producer thread, flushes and
// verifies the produced file. The time base is the in-process fixture used by
// the other app examples; production applications attach to nexigen-chronod.
//
// Run from a build tree:
//   cmake --build build-com -j 64 --target ex_logging_file_policy
//   ./build-com/examples/app/ex_logging_file_policy
// Output:
//   ./nexigen-logging-example/app.jsonl
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#include <nexigen/app/telemetry_core.hpp>
#include <nexigen/app/detail/telemetry_core_impl.hpp>
#include <nexigen/chrono/null_sink.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
#include <nexigen/tracing/null_trace_sink.hpp>

#include "time_base_fixture.hpp"

namespace {

namespace app = nexigen::app;
namespace core = nexigen::core;
namespace logging = nexigen::logging;
namespace metrics = nexigen::metrics;
namespace tracing = nexigen::tracing;

constexpr std::string_view kOutputDir = "./nexigen-logging-example";

/// Stateless policy: one FileLogger, flat directory, no rotation.
///
/// The metrics and tracing sinks are null on purpose: this example is about
/// logging, and the TelemetryCore still requires all three components.
struct FilePolicy {
    using Logger = logging::FileLogger<>;
    using MetricsSink = metrics::NullMetricSink;
    using TraceSink = tracing::NullTraceSink;

    static core::Status emplace_logger(std::optional<Logger>& out,
                                       const logging::Settings& settings,
                                       const nexigen::app::TelemetryIdentity& identity) noexcept {
        const core::Status capacity =
            logging::check_capacity<Logger::capacity(), Logger::max_threads(), 128>(settings);
        if (!capacity) {
            return capacity;
        }
        const auto base = logging::make_validated_file_logger_config(settings);
        if (!base) {
            return std::unexpected(base.error());
        }
        logging::ValidatedFileLoggerConfig::Builder cfg_builder;
        cfg_builder.set_app_name(std::string(identity.app_name))
            .set_base_dir(std::string(base->base_dir()))
            .set_file_name(std::string(base->file_name()))
            .set_policy(base->policy())
            .set_throttle(base->throttle())
            .set_file(base->file())
            .set_worker_thread(base->worker_thread());
        auto rotation = logging::RotationConfig::Builder(base->file().rotation())
                            .set_kind(logging::RotationSchedule::None)
                            .build();
        if (!rotation) {
            return std::unexpected(rotation.error());
        }
        auto file_policy = logging::FileLogPolicy::Builder(base->file())
                               .set_rotation(std::move(*rotation))
                               .build();
        if (!file_policy) {
            return std::unexpected(file_policy.error());
        }
        cfg_builder.set_file(std::move(*file_policy));
        const auto validated = cfg_builder.build();
        if (!validated) {
            return std::unexpected(validated.error());
        }
        out.emplace();
        return out->initialize(*validated);
    }

    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings&,
                                             const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }

    static core::Status emplace_trace_sink(std::optional<TraceSink>& out, const tracing::Settings&,
                                           const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }
};

int fail(std::string_view message) {
    std::fprintf(stderr, "ex_logging_file_policy: %.*s\n", static_cast<int>(message.size()),
                 message.data());
    return 1;
}

std::size_t count_lines(const std::string& path) {
    std::ifstream in{path};
    std::size_t lines = 0;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty()) {
            ++lines;
        }
    }
    return lines;
}

} // namespace

int main() {
    nexigen::examples::LocalTimeBase time_base{"logging-file"};
    if (!time_base.is_open()) {
        return fail("local time base could not be created");
    }

    auto created = app::make_telemetry_core<FilePolicy, 256, 8>();
    if (!created.has_value()) {
        return fail("make_telemetry_core failed");
    }
    auto infra = std::move(*created);

    logging::Sinks::Builder sinks_builder;
    sinks_builder.set_file(logging::FileSinkSettings{std::string(kOutputDir), 0ULL});
    auto sinks = sinks_builder.build();
    logging::LoggerOptions::Builder options_builder;
    options_builder.set_initial_log_level(core::LogLevel::Debug);
    auto logger_options = options_builder.build();
    if (!sinks || !logger_options) {
        return fail("logging settings build failed");
    }
    logging::Settings::Builder logging_builder;
    logging_builder.set_sinks(std::move(*sinks)).set_options(std::move(*logger_options));
    auto logging_settings = logging_builder.build();
    nexigen::chrono::Settings::Builder chrono_builder;
    chrono_builder.set_segment_name(time_base.name());
    auto chrono_settings = chrono_builder.build();
    if (!logging_settings || !chrono_settings) {
        return fail("settings build failed");
    }
    app::Settings::Builder settings_builder;
    settings_builder.set_app_name("logging-example")
        .set_logging(std::move(*logging_settings))
        .set_chrono(std::move(*chrono_settings));
    auto settings = settings_builder.build();
    if (!settings) {
        return fail("app settings build failed");
    }

    const core::Status initialized = infra->initialize(*settings);
    if (!initialized) {
        return fail("TelemetryCore::initialize failed");
    }

    (*infra->logger())->info("infrastructure ready: app={}", std::string_view{"logging-example"});
    (*infra->logger())->debug("debug detail: shard={}", 0);
    (*infra->logger())->warning("warning goes to the file too");

    std::thread producer(
        [&infra] { (*infra->logger())->info("record from a second producer thread"); });
    producer.join();

    std::uint32_t ticks = 0;
    const app::StopReason reason = infra->run([&] {
        (*infra->logger())->info("tick {}", ++ticks);
        if (ticks == 3) {
            infra->request_stop(app::StopReason::Requested);
        }
    });
    if (reason != app::StopReason::Requested) {
        return fail("run() did not return Requested");
    }

    const core::Status flushed = (*infra->logger())->flush();
    if (!flushed) {
        return fail("logger flush failed");
    }
    const logging::DroppedStats dropped = (*infra->logger())->dropped();

    const core::Status shutdown = infra->shutdown();
    if (!shutdown) {
        return fail("TelemetryCore::shutdown failed");
    }

    const std::string path = std::string(kOutputDir) + "/app.jsonl";
    const std::size_t lines = count_lines(path);
    std::printf("ex_logging_file_policy: OK (ticks=%u, lines=%zu, dropped=%llu, file=%s)\n", ticks,
                lines, static_cast<unsigned long long>(dropped.total()), path.c_str());
    return lines >= 6 ? 0 : 1;
}
