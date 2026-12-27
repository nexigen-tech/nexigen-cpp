// nexigen::integration — receiver application (change add-suite-2-apps;
// spec examples/suite-2-apps).
//
// Subscribes to the generator's DataSample stream over nexigen::com, inherits
// the incoming TraceHeader into its own spans (cross-process trace linking),
// and meters/logs each received sample. Telemetry reaches the daemons through
// the iceoryx2 sinks; spans additionally land in a JSON-lines file via the
// composite sink so the shared trace id is observable.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <unistd.h>

#include <nexigen/app/telemetry_core.hpp>
#include <nexigen/app/command_line.hpp>
#include <nexigen/app/detail/telemetry_core_impl.hpp>
#include "../../app/time_base_fixture.hpp"
#include <nexigen/chrono/null_sink.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/sample.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/iceoryx2_logger.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>
#include <nexigen/metrics/policy_enums.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/tracing/iceoryx2_trace_sink.hpp>
#include <nexigen/tracing/iceoryx2_trace_sink_config.hpp>
#include <nexigen/tracing/scoped_span.hpp>
#include <nexigen/tracing/span_kind.hpp>
#include <nexigen/tracing/span_status.hpp>
#include <nexigen/tracing/trace_header.hpp>

#include "data_sample.hpp"

namespace {

namespace app = nexigen::app;
namespace core = nexigen::core;
namespace chrono = nexigen::chrono;
namespace logging = nexigen::logging;
namespace metrics = nexigen::metrics;
namespace tracing = nexigen::tracing;
namespace com = nexigen::com;

using metrics::AccessPolicy;
using metrics::ConcurrencyPolicy;
using metrics::ResetPolicy;
constexpr ConcurrencyPolicy kMultiThreaded = ConcurrencyPolicy::MultiThreaded;
constexpr AccessPolicy kReadable = AccessPolicy::Readable;
constexpr ResetPolicy kResetOnRead = ResetPolicy::ResetOnRead;

constexpr std::string_view kDataService = "Nexigen/Demo/DataStream";

// Standalone (non-suite) defaults, used by the CTest smoke run.
constexpr std::string_view kStandaloneSettingsDir = "./nexigen-suite-2-apps-settings";
constexpr std::string_view kStandaloneOutputDir = "./nexigen-suite-2-apps-output";
constexpr std::uint64_t kDefaultWorkerSeconds = 2;

// Shared telemetry node, outliving the heap-allocated TelemetryCore.
com::Node* telemetry_node() noexcept {
    static std::optional<com::Node> node = []() -> std::optional<com::Node> {
        auto created = com::Node::create();
        if (!created) {
            return std::nullopt;
        }
        return std::optional<com::Node>{std::move(*created)};
    }();
    return node.has_value() ? &*node : nullptr;
}

struct SuitePolicy {
    using Logger = logging::Iceoryx2Logger<>;
    using MetricsSink = metrics::Iceoryx2MetricSink;
    using TraceSink = tracing::Iceoryx2TraceSink;
    using Sink = chrono::NullSink;

    static core::Status emplace_logger(std::optional<Logger>& out,
                                       const logging::Settings& settings,
                                       const nexigen::app::TelemetryIdentity& identity) noexcept {
        logging::LoggerPolicyConfig::Builder policy_builder;
        policy_builder.set_initial_level(settings.options().initial_log_level())
            .set_worker_poll_interval_us(settings.options().worker_poll_interval_us())
            .set_spam_protection(settings.options().spam_protection());
        auto policy = policy_builder.build();
        if (!policy) {
            return std::unexpected(policy.error());
        }
        logging::ValidatedIceoryx2LoggerConfig::Builder builder;
        builder.set_app_id(identity.app_id.empty() ? nexigen::core::AppId::from_literal("RECV")
                                                   : identity.app_id);
        if (!settings.sinks().iceoryx2().service_name.empty()) {
            builder.set_service_name(settings.sinks().iceoryx2().service_name);
        }
        builder.set_policy(std::move(*policy));
        builder.set_throttle(settings.sinks().iceoryx2().throttle);
        const auto validated = builder.build();
        if (!validated) {
            return std::unexpected(validated.error());
        }
        out.emplace();
        return out->initialize(*validated);
    }

    static core::Status
    emplace_metrics_sink(std::optional<MetricsSink>& out, const metrics::Settings& settings,
                         const nexigen::app::TelemetryIdentity& identity) noexcept {
        com::Node* node = telemetry_node();
        if (node == nullptr) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        metrics::ValidatedIceoryx2MetricSinkConfig::Builder builder;
        if (!settings.sinks().iceoryx2().service_name.empty()) {
            builder.set_service_name(settings.sinks().iceoryx2().service_name);
        }
        builder.set_subscriber_max_buffer_size(
            settings.sinks().iceoryx2().subscriber_max_buffer_size);
        builder.set_app_id(identity.app_id.empty() ? nexigen::core::AppId::from_literal("RECV")
                                                   : identity.app_id);
        const auto validated = builder.build();
        if (!validated) {
            return std::unexpected(validated.error());
        }
        out.emplace(*validated, node);
        return out->start();
    }

    static core::Status
    emplace_trace_sink(std::optional<TraceSink>& out, const tracing::Settings& settings,
                       const nexigen::app::TelemetryIdentity& identity) noexcept {
        com::Node* node = telemetry_node();
        if (node == nullptr) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        tracing::ValidatedIceoryx2TraceSinkConfig::Builder builder;
        if (!settings.sinks().iceoryx2().service_name.empty()) {
            builder.set_service_name(settings.sinks().iceoryx2().service_name);
        }
        builder.set_subscriber_max_buffer_depth(
            settings.sinks().iceoryx2().subscriber_max_buffer_depth);
        builder.set_app_id(identity.app_id.empty() ? nexigen::core::AppId::from_literal("RECV")
                                                   : identity.app_id);
        const auto validated = builder.build();
        if (!validated) {
            return std::unexpected(validated.error());
        }
        out.emplace(*validated, node);
        return {};
    }
};

constexpr std::string_view kLoggingSettings = R"({
  "initial_log_level": "info",
  "spsc_ring_buffer_capacity": 128,
  "message_capacity": 128,
  "max_producer_threads": 32,
  "sinks": { "iceoryx2": { "throttle": {
    "enabled": false, "max_records_per_window": 0, "window_ns": 0
  } } }
}
)";

constexpr std::string_view kMetricsSettings = R"({
  "collect_interval_ns": 1000000000,
  "max_counters": 16,
  "max_gauges": 16,
  "sinks": { "iceoryx2": { "subscriber_max_buffer_size": 256 } }
}
)";

constexpr std::string_view kTracingSettings = R"({
  "max_tracers": 4,
  "sinks": { "iceoryx2": { "subscriber_max_buffer_depth": 1024 } }
}
)";

constexpr std::string_view kChronoSettings = R"({
  "collect_interval_ns": 1000000000
}
)";

std::optional<std::string_view> env(std::string_view name) {
    const char* value = std::getenv(std::string(name).c_str());
    if (value == nullptr) {
        return std::nullopt;
    }
    return std::string_view{value};
}

std::uint64_t env_u64(std::string_view name, std::uint64_t fallback) {
    const std::optional<std::string_view> value = env(name);
    if (!value.has_value() || value->empty()) {
        return fallback;
    }
    std::uint64_t out = 0;
    for (const char c : *value) {
        if (c < '0' || c > '9') {
            return fallback;
        }
        out = out * 10U + static_cast<std::uint64_t>(c - '0');
    }
    return out;
}

void print_error(std::string_view message) {
    std::fprintf(stderr, "ex_receiver: %s\n", std::string(message).c_str());
}

int fail(std::string_view message) {
    print_error(message);
    return 1;
}

std::string_view render_error(core::ErrorCode error) noexcept {
    return core::to_string(error);
}
std::string_view render_error(com::Error error) noexcept {
    return com::to_string(error);
}

template <class Result> int fail_status(std::string_view action, const Result& status) {
    print_error(std::string(action) + " failed: " + std::string(render_error(status.error())));
    return 1;
}

bool write_settings_file(std::string_view path, std::string_view contents) {
    const std::string target(path);
    const std::string temp = target + ".tmp." + std::to_string(static_cast<long>(::getpid()));
    {
        std::ofstream file{temp, std::ios::out | std::ios::trunc};
        if (!file) {
            print_error("cannot open settings file: " + temp);
            return false;
        }
        file << contents;
        file.close();
        if (!file) {
            print_error("cannot write settings file: " + temp);
            std::error_code ignored;
            std::filesystem::remove(temp, ignored);
            return false;
        }
    }
    std::error_code error;
    std::filesystem::rename(temp, target, error);
    if (error) {
        std::filesystem::remove(temp, error);
        print_error("cannot replace settings file: " + target);
        return false;
    }
    return true;
}

bool prepare_standalone() {
    std::error_code ec;
    std::filesystem::remove_all(std::filesystem::path(kStandaloneOutputDir), ec);
    std::filesystem::create_directories(std::filesystem::path(kStandaloneOutputDir), ec);
    std::filesystem::create_directories(std::filesystem::path(kStandaloneSettingsDir), ec);
    const std::pair<std::string_view, std::string_view> files[] = {
        {"logging.json", kLoggingSettings},
        {"metrics.json", kMetricsSettings},
        {"tracing.json", kTracingSettings},
        {"chrono.json", kChronoSettings},
    };
    for (const auto& [name, contents] : files) {
        const std::string path = std::string(kStandaloneSettingsDir) + "/" + std::string(name);
        if (!write_settings_file(path, contents)) {
            return false;
        }
    }
    return true;
}

bool has_directory_option(std::span<const std::string_view> args) {
    for (const std::string_view token : args) {
        if (token == "--") {
            break;
        }
        if (token.starts_with("-s") || token.starts_with("--settings")) {
            return true;
        }
    }
    return false;
}

std::optional<int> prepare_command_line(int argc, char* argv[], std::vector<std::string_view>& args,
                                        app::CommandLineOptions& options) {
    args.reserve(static_cast<std::size_t>(argc > 0 ? argc - 1 : 0) + 2);
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }
    bool help_requested = false;
    for (const std::string_view token : args) {
        if (token == "-h" || token == "--help") {
            help_requested = true;
            break;
        }
    }
    if (!help_requested && !has_directory_option(args)) {
        if (!prepare_standalone()) {
            return 1;
        }
        args.emplace_back("--settings");
        args.emplace_back(kStandaloneSettingsDir);
    }
    const app::CommandLineResult parsed =
        app::parse_command_line(std::span<const std::string_view>{args});
    if (!parsed.has_value()) {
        for (const auto& diagnostic : parsed.error().diagnostics) {
            std::fprintf(stderr, "ex_receiver: %s: %s\n", diagnostic.option.c_str(),
                         diagnostic.message.c_str());
        }
        const std::string_view usage = app::command_line_usage();
        static_cast<void>(std::fwrite(usage.data(), 1, usage.size(), stderr));
        return 2;
    }
    options = *parsed;
    if (options.help) {
        const std::string_view usage = app::command_line_usage();
        static_cast<void>(std::fwrite(usage.data(), 1, usage.size(), stdout));
        return 0;
    }
    return std::nullopt;
}

using TelemetryCore = app::TelemetryCore<SuitePolicy, 256, 8>;

core::Status initialize_infrastructure(TelemetryCore& infra, const app::CommandLineOptions& options,
                                       app::Settings& loaded) {
    static nexigen::examples::LocalTimeBase time_base{"suite2"};
    const core::Status loaded_status = app::load_app_settings(options, loaded);
    loaded = loaded.with_chrono(loaded.chrono().with_segment_name(time_base.name()));
    if (!loaded_status) {
        for (const auto& diagnostic : loaded.logging().diagnostics()) {
            print_error("logging: " + diagnostic.to_string());
        }
        for (const auto& diagnostic : loaded.metrics().diagnostics()) {
            print_error("metrics: " + diagnostic.to_string());
        }
        for (const auto& diagnostic : loaded.tracing().diagnostics()) {
            print_error("tracing: " + diagnostic.to_string());
        }
        for (const auto& diagnostic : loaded.chrono().diagnostics()) {
            print_error("chrono: " + diagnostic.to_string());
        }
        return loaded_status;
    }
    const core::Status initialized = infra.initialize(loaded);
    if (initialized) {
        return initialized;
    }
    for (const auto& diagnostic : loaded.logging().diagnostics()) {
        print_error("logging: " + diagnostic.to_string());
    }
    for (const auto& diagnostic : loaded.metrics().diagnostics()) {
        print_error("metrics: " + diagnostic.to_string());
    }
    for (const auto& diagnostic : loaded.tracing().diagnostics()) {
        print_error("tracing: " + diagnostic.to_string());
    }
    for (const auto& diagnostic : loaded.chrono().diagnostics()) {
        print_error("chrono: " + diagnostic.to_string());
    }
    return initialized;
}

} // namespace

int main(int argc, char* argv[]) {
    const bool run_forever = env("NEXIGEN_RUN_FOREVER").value_or("") == "1";
    const std::uint64_t worker_seconds = env_u64("NEXIGEN_WORKER_SECONDS", kDefaultWorkerSeconds);

    std::vector<std::string_view> args;
    app::CommandLineOptions options;
    const std::optional<int> early_exit = prepare_command_line(argc, argv, args, options);
    if (early_exit.has_value()) {
        return *early_exit;
    }

    auto created = app::make_telemetry_core<SuitePolicy, 256, 8>();
    if (!created.has_value()) {
        return fail("make_telemetry_core failed");
    }
    auto infra = std::move(*created);

    app::Settings loaded{};
    const core::Status initialized = initialize_infrastructure(*infra, options, loaded);
    if (!initialized) {
        return fail_status("TelemetryCore::initialize", initialized);
    }

    (*infra->logger())->info("receiver ready");

    const auto meter = infra->meter("receiver", "1.0");
    if (!meter.has_value()) {
        static_cast<void>(infra->shutdown());
        return fail_status("TelemetryCore::meter", meter);
    }
    const auto counter =
        (*meter)->create_counter<kMultiThreaded, kReadable, kResetOnRead>("samples_received");
    if (!counter.has_value()) {
        static_cast<void>(infra->shutdown());
        return fail("counter could not be created");
    }

    const auto tracer = infra->tracer_for("receiver.loop");
    if (!tracer.has_value()) {
        static_cast<void>(infra->shutdown());
        return fail_status("TelemetryCore::tracer_for", tracer);
    }

    auto node = com::Node::create();
    if (!node.has_value()) {
        static_cast<void>(infra->shutdown());
        return fail_status("com::Node::create", node);
    }
    auto service = com::ServiceName::create(std::string(kDataService).c_str());
    if (!service.has_value()) {
        static_cast<void>(infra->shutdown());
        return fail_status("com::ServiceName::create", service);
    }
    auto subscriber =
        com::Subscriber<suite2_apps::DataSample, tracing::TraceHeader>::create(*node, *service);
    if (!subscriber.has_value()) {
        static_cast<void>(infra->shutdown());
        return fail_status("com::Subscriber::create", subscriber);
    }

    const auto start = std::chrono::steady_clock::now();
    const std::chrono::steady_clock::time_point deadline =
        run_forever ? std::chrono::steady_clock::time_point::max()
                    : start + std::chrono::seconds{worker_seconds};
    std::uint64_t received = 0;
    constexpr std::chrono::milliseconds kPollPeriod{100};

    const app::StopReason reason = infra->run([&]() -> bool {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(kPollPeriod);

        for (;;) {
            auto result = subscriber->receive();
            if (!result.has_value()) {
                (*infra->logger())->warning("receive failed: {}", com::to_string(result.error()));
                break;
            }
            if (!result->has_value()) {
                break; // queue empty
            }
            auto& sample = **result;
            const suite2_apps::DataSample& payload = sample.payload();
            const tracing::TraceHeader& header = sample.user_header();

            // Link this thread's next span to the incoming trace.
            auto& context = tracing::current_trace_context();
            context.trace_id = header.trace_id;
            context.source_span_id = header.source_span_id;

            auto span = (*tracer)->start_span("process-sample", tracing::SpanKind::Consumer);
            static_cast<void>(
                span.set_attribute("sequence", static_cast<std::int64_t>(payload.sequence)));
            (*counter)->inc();
            (*infra->logger())
                ->debug("received sample seq={} message={} trace_id={:016x}", payload.sequence,
                        static_cast<const char*>(payload.message), header.trace_id.value());
            static_cast<void>(span.set_status(tracing::SpanStatus::Ok));
            ++received;
        }
        return true;
    });

    const core::Status shutdown_status = infra->shutdown();
    if (!shutdown_status) {
        return fail_status("TelemetryCore::shutdown", shutdown_status);
    }

    std::printf("ex_receiver: done (samples=%llu, reason=%s)\n",
                static_cast<unsigned long long>(received),
                std::string(app::to_string(reason)).c_str());
    return 0;
}
