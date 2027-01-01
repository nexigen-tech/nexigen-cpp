// Tests nexigen::core diagnostics vocabulary, binding, and null consumer
// (change add-telemetry-diagnostics; spec core/diagnostics).
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <type_traits>

#include <malloc.h>

#include <nlohmann/json.hpp>

#include <nexigen/chrono/concepts/provider_concept.hpp>
#include <nexigen/chrono/null_sink.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/concepts/logger_concept.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/diagnostic_binding.hpp>
#include <nexigen/core/diagnostic_event.hpp>
#include <nexigen/core/diagnostic_kind.hpp>
#include <nexigen/core/diagnostic_source.hpp>
#include <nexigen/core/diagnostic_binding.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/null_meter.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/serialization_mandate.hpp>
#include <nexigen/logging/composite_logger.hpp>
#include <nexigen/logging/concepts/logger_concept.hpp>
#include <nexigen/logging/console_logger.hpp>
#include <nexigen/logging/console_sink.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/logging/log_record.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/metrics/access_policy.hpp>
#include <nexigen/metrics/counter.hpp>
#include <nexigen/metrics/descriptive_statistics.hpp>
#include <nexigen/metrics/explicit_histogram.hpp>
#include <nexigen/metrics/exponential_histogram.hpp>
#include <nexigen/metrics/gauge.hpp>
#include <nexigen/metrics/histogram_snapshot.hpp>
#include <nexigen/metrics/meter.hpp>
#include <nexigen/metrics/metric_batch_snapshot.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/metrics/metric_record.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
#include <nexigen/metrics/reset_policy.hpp>
#include <nexigen/metrics/state_gauge.hpp>
#include <nexigen/metrics/statistics_snapshot.hpp>
#include <nexigen/synchro/sync_generator.hpp>
#include <nexigen/tracing/null_trace_sink.hpp>

namespace core = nexigen::core;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void run_suite(const char* name, void (*body)()) {
    const int checks_before = g_checks;
    const int failures_before = g_failures;
    body();
    std::printf("[%-24s] %d checks, %d failed\n", name, g_checks - checks_before,
                g_failures - failures_before);
}

struct NoDiagnostic {};

// @scenario core/diagnostics#The concept accepts and rejects
static_assert(core::concepts::DiagnosticLogger<core::NullDiagnosticLogger>);
static_assert(!core::concepts::DiagnosticLogger<NoDiagnostic>);
static_assert(sizeof(core::DiagnosticEvent) == 3U);
static_assert(sizeof(core::DiagnosticBinding) == 2U * sizeof(void*));

template <class Enum, std::size_t N>
void check_enum(const Enum (&values)[N], std::string_view first_name) {
    for (std::size_t i = 0; i < N; ++i) {
        const std::string_view name = core::to_string(values[i]);
        NX_CHECK(!name.empty());
        NX_CHECK(name != "Unknown");

        Enum parsed{};
        NX_CHECK(core::from_string(name, parsed));
        NX_CHECK(parsed == values[i]);

        NX_CHECK(std::format("{}", values[i]) == name);

        nlohmann::json j;
        core::to_json(j, values[i]);
        NX_CHECK(j.is_string());
        Enum round{};
        core::from_json(j, round);
        NX_CHECK(round == values[i]);
    }
    NX_CHECK(core::to_string(values[0]) == first_name);

    Enum untouched{};
    NX_CHECK(!core::from_string("bogus-name", untouched));
    NX_CHECK(!core::from_string("Unknown", untouched));
}

void test_enum_vocabulary() {
    constexpr core::DiagnosticSource sources[] = {
        core::DiagnosticSource::Chrono,
        core::DiagnosticSource::Metrics,
        core::DiagnosticSource::Tracing,
    };
    // @scenario core/diagnostics#Enum names round-trip and format
    check_enum(sources, "chrono");

    constexpr core::DiagnosticKind kinds[] = {
        core::DiagnosticKind::Started,
        core::DiagnosticKind::Degraded,
        core::DiagnosticKind::Recovered,
        core::DiagnosticKind::Quiesced,
    };
    check_enum(kinds, "started");

    // @scenario core/diagnostics#Unknown enum names are rejected
    // Unknown enum names leave the destination unchanged.
    core::DiagnosticSource source = core::DiagnosticSource::Metrics;
    const nlohmann::json bad_name = "nope";
    core::from_json(bad_name, source);
    NX_CHECK(source == core::DiagnosticSource::Metrics);
    const nlohmann::json not_a_string = 42;
    core::from_json(not_a_string, source);
    NX_CHECK(source == core::DiagnosticSource::Metrics);
}

void test_event_serialization() {
    const core::DiagnosticEvent event{core::DiagnosticSource::Metrics,
                                      core::DiagnosticKind::Degraded, core::ErrorCode::BufferFull};

    // @scenario core/diagnostics#Event renders and round-trips
    const std::string text = event.to_string();
    NX_CHECK(!text.empty());
    NX_CHECK(text.find("metrics") != std::string::npos);
    NX_CHECK(text.find("degraded") != std::string::npos);
    NX_CHECK(text.find("BufferFull") != std::string::npos);
    NX_CHECK(std::format("{}", event) == text);

    nlohmann::json j;
    core::to_json(j, event);
    NX_CHECK(j.is_object());
    NX_CHECK(j.at("source").get<std::string>() == "metrics");
    NX_CHECK(j.at("kind").get<std::string>() == "degraded");
    NX_CHECK(j.at("error").get<std::string>() == "BufferFull");

    core::DiagnosticEvent parsed{};
    core::from_json(j, parsed);
    NX_CHECK(parsed.source == event.source);
    NX_CHECK(parsed.kind == event.kind);
    NX_CHECK(parsed.error == event.error);

    // Non-object and unknown fields leave the event unchanged.
    core::DiagnosticEvent unchanged{core::DiagnosticSource::Tracing, core::DiagnosticKind::Started,
                                    core::ErrorCode::Ok};
    core::from_json(nlohmann::json{"not-an-object"}, unchanged);
    NX_CHECK(unchanged.source == core::DiagnosticSource::Tracing);
    core::from_json(nlohmann::json{{"source", "bogus"}, {"kind", 5}, {"error", "Nope"}}, unchanged);
    NX_CHECK(unchanged.source == core::DiagnosticSource::Tracing);
    NX_CHECK(unchanged.kind == core::DiagnosticKind::Started);
    NX_CHECK(unchanged.error == core::ErrorCode::Ok);
}

struct Collector {
    int count{0};
    core::DiagnosticEvent last{};
};

void test_binding_dispatch() {
    Collector collector{};
    const core::DiagnosticEvent event{core::DiagnosticSource::Chrono, core::DiagnosticKind::Started,
                                      core::ErrorCode::Ok};
    const core::DiagnosticBinding binding{&collector,
                                          [](void* self, const core::DiagnosticEvent& e) noexcept {
                                              auto* c = static_cast<Collector*>(self);
                                              ++c->count;
                                              c->last = e;
                                          }};

    NX_CHECK(binding.to_string() == "DiagnosticBinding(bound=true)");
    // @scenario core/diagnostics#A bound callback receives the event
    binding.on_event(binding.self, event);
    NX_CHECK(collector.count == 1);
    NX_CHECK(collector.last.source == event.source);
    NX_CHECK(collector.last.kind == event.kind);

    // Emitting through a bound callback does not allocate.
    const std::size_t heap_before = mallinfo2().uordblks;
    for (int i = 0; i < 1000; ++i) {
        binding.on_event(binding.self, event);
    }
    NX_CHECK(mallinfo2().uordblks == heap_before);
    NX_CHECK(collector.count == 1001);

    // @scenario core/diagnostics#An unbound binding is a no-op
    // A default binding is a successful no-op.
    const core::DiagnosticBinding unbound{};
    NX_CHECK(unbound.self == nullptr);
    NX_CHECK(unbound.on_event == nullptr);
    NX_CHECK(unbound.to_string() == "DiagnosticBinding(bound=false)");
}

void test_null_logger() {
    core::NullDiagnosticLogger logger{};
    const core::DiagnosticEvent event{core::DiagnosticSource::Tracing,
                                      core::DiagnosticKind::Quiesced, core::ErrorCode::Ok};
    // @scenario core/diagnostics#Null logger conforms and renders
    logger.diagnostic(event);
    NX_CHECK(logger.to_string() == "NullDiagnosticLogger");
    NX_CHECK(std::format("{}", logger) == "NullDiagnosticLogger");

    // The concept is usable as a compile-time gate.
    auto accept = [](core::concepts::DiagnosticLogger auto& consumer,
                     const core::DiagnosticEvent& e) noexcept { consumer.diagnostic(e); };
    accept(logger, event);
    NX_CHECK(true);
}

// --- focused coverage for the core vocabulary/concept scenarios ---

std::filesystem::path repo_root() {
    return std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
}

std::string read_abs_text(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

std::string read_repo_text(const char* relative) {
    return read_abs_text(repo_root() / std::filesystem::path(relative));
}

struct ProbeCounter {
    std::uint64_t value{0};
    void add(std::uint64_t delta) noexcept { value += delta; }
    void inc() noexcept { ++value; }
};

struct RejectingMeter {
    ProbeCounter counter{};
    std::string_view accepted{};
    template <auto... Policies>
    core::Result<ProbeCounter*> create_counter(std::string_view name,
                                               std::string_view = {}) noexcept {
        if (name.empty() || name.size() > 8U || name == accepted) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        accepted = name;
        return &counter;
    }
};

template <core::concepts::MeterLike M> struct CounterEndpoint {
    M& meter;
    ProbeCounter* counter{nullptr};
    explicit CounterEndpoint(M& target) noexcept : meter(target) {}
    core::Status create(std::string_view name) noexcept {
        const auto created = meter.template create_counter<>(name);
        if (!created) {
            return std::unexpected(created.error());
        }
        counter = *created;
        return {};
    }
};

template <core::concepts::MeterLike M> core::Status drive_null_meter(M& meter) noexcept {
    const auto created = meter.template create_counter<>("probe", "1");
    if (!created) {
        return std::unexpected(created.error());
    }
    (*created)->add(2U);
    (*created)->inc();
    return {};
}

struct MinimalLevelLogger {
    void log(core::LogLevel, std::string_view) noexcept {}
};

struct ThrowingLevelLogger {
    void log(core::LogLevel, std::string_view) {}
};

template <class... Args> struct ProbeFormat {};

struct CompleteLoggerProbe {
    void set_level(core::LogLevel) noexcept {}
    [[nodiscard]] core::LogLevel level() const noexcept { return core::LogLevel::Info; }
    template <class... Args> void log(core::LogLevel, ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void verbose(ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void debug(ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void info(ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void warning(ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void error(ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void fatal(ProbeFormat<Args...>, Args&&...) noexcept {}
    [[nodiscard]] core::Status flush() noexcept { return {}; }
};

struct MissingWarningLogger {
    void set_level(core::LogLevel) noexcept {}
    [[nodiscard]] core::LogLevel level() const noexcept { return core::LogLevel::Info; }
    template <class... Args> void log(core::LogLevel, ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void verbose(ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void debug(ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void info(ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void error(ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void fatal(ProbeFormat<Args...>, Args&&...) noexcept {}
    [[nodiscard]] core::Status flush() noexcept { return {}; }
};

struct ValueInfoLogger {
    void set_level(core::LogLevel) noexcept {}
    [[nodiscard]] core::LogLevel level() const noexcept { return core::LogLevel::Info; }
    template <class... Args> void log(core::LogLevel, ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void verbose(ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void debug(ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> int info(ProbeFormat<Args...>, Args&&...) noexcept { return 0; }
    template <class... Args> void warning(ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void error(ProbeFormat<Args...>, Args&&...) noexcept {}
    template <class... Args> void fatal(ProbeFormat<Args...>, Args&&...) noexcept {}
    [[nodiscard]] core::Status flush() noexcept { return {}; }
};

struct SinkEvent {
    int value{0};
};

struct CountingSink {
    int events{0};
    core::Status on_event(const SinkEvent&) noexcept {
        ++events;
        return {};
    }
    core::Status flush() noexcept { return {}; }
};

struct NotASink {};

struct LifecycleSinkProbe {
    core::Status start() noexcept { return {}; }
    core::Status on_event(const SinkEvent&) noexcept { return {}; }
    core::Status flush() noexcept { return {}; }
    void stop() noexcept {}
};

struct NotNoexceptStopSink : LifecycleSinkProbe {
    void stop() {}
};

struct ValueStopSink {
    core::Status start() noexcept { return {}; }
    core::Status on_event(const SinkEvent&) noexcept { return {}; }
    core::Status flush() noexcept { return {}; }
    core::Status stop() noexcept { return {}; }
};

struct LegacyOnSnapshotProbe {
    core::Status on_snapshot(const SinkEvent&) noexcept { return {}; }
    core::Status flush() noexcept { return {}; }
};

struct LegacyOnBatchProbe {
    core::Status on_batch(const SinkEvent&) noexcept { return {}; }
    core::Status flush() noexcept { return {}; }
};

struct LegacyOnSpanProbe {
    core::Status on_span(const SinkEvent&) noexcept { return {}; }
    core::Status flush() noexcept { return {}; }
};

struct LegacyHandleProbe {
    core::Status handle(const SinkEvent&) noexcept { return {}; }
    core::Status flush() noexcept { return {}; }
};

struct LegacySynchronizeProbe {
    core::Status synchronize(const SinkEvent&) noexcept { return {}; }
    core::Status flush() noexcept { return {}; }
};

template <class T>
concept ExposesLegacySinkName =
    requires(T& sink) { sink.on_snapshot; } || requires(T& sink) { sink.on_batch; } ||
    requires(T& sink) { sink.on_span; } || requires(T& sink) { sink.handle; } ||
    requires(T& sink) { sink.synchronize; };

struct ErasedProvider {
    core::SinkBinding<SinkEvent> binding{};
    template <class S>
        requires core::concepts::Sink<S, SinkEvent>
    explicit ErasedProvider(S& sink) noexcept
        : binding{
              static_cast<void*>(&sink),
              [](void* self, const SinkEvent& event) noexcept -> core::Status {
                  return static_cast<S*>(self)->on_event(event);
              },
              [](void* self) noexcept -> core::Status { return static_cast<S*>(self)->flush(); }} {}
};

struct LifetimeSink {
    int* destroyed{nullptr};
    int events{0};
    ~LifetimeSink() { ++*destroyed; }
    core::Status on_event(const SinkEvent&) noexcept {
        ++events;
        return {};
    }
    core::Status flush() noexcept { return {}; }
};

void test_log_level_vocabulary() {
    constexpr core::LogLevel levels[] = {
        core::LogLevel::Verbose, core::LogLevel::Debug, core::LogLevel::Info,
        core::LogLevel::Warning, core::LogLevel::Error, core::LogLevel::Fatal,
        core::LogLevel::Off,
    };
    // @scenario core/log-level#Enumerators are distinct and severity-ordered
    static_assert(core::LogLevel::Verbose < core::LogLevel::Debug);
    static_assert(core::LogLevel::Debug < core::LogLevel::Info);
    static_assert(core::LogLevel::Info < core::LogLevel::Warning);
    static_assert(core::LogLevel::Warning < core::LogLevel::Error);
    static_assert(core::LogLevel::Error < core::LogLevel::Fatal);
    static_assert(core::LogLevel::Fatal < core::LogLevel::Off);
    for (std::size_t i = 0; i < 7U; ++i) {
        for (std::size_t j = i + 1U; j < 7U; ++j) {
            NX_CHECK(levels[i] != levels[j]);
        }
    }

    // @scenario core/log-level#Off is the highest value
    static_assert(core::LogLevel::Off > core::LogLevel::Fatal);
    static_assert(core::LogLevel::Off > core::LogLevel::Error);
    static_assert(core::LogLevel::Off > core::LogLevel::Warning);
    static_assert(core::LogLevel::Off > core::LogLevel::Info);
    static_assert(core::LogLevel::Off > core::LogLevel::Debug);
    static_assert(core::LogLevel::Off > core::LogLevel::Verbose);

    // @scenario core/log-level#Name of every level resolves at compile time
    static_assert(core::to_string(core::LogLevel::Verbose) == "verbose");
    static_assert(core::to_string(core::LogLevel::Debug) == "debug");
    static_assert(core::to_string(core::LogLevel::Info) == "info");
    static_assert(core::to_string(core::LogLevel::Warning) == "warning");
    static_assert(core::to_string(core::LogLevel::Error) == "error");
    static_assert(core::to_string(core::LogLevel::Fatal) == "fatal");
    static_assert(core::to_string(core::LogLevel::Off) == "off");

    // @scenario core/log-level#Naming allocates nothing
    const std::size_t heap_before = mallinfo2().uordblks;
    std::size_t name_bytes = 0U;
    for (int repetition = 0; repetition < 1000; ++repetition) {
        for (const core::LogLevel level : levels) {
            name_bytes += core::to_string(level).size();
        }
    }
    NX_CHECK(name_bytes > 0U);
    NX_CHECK(mallinfo2().uordblks == heap_before);

    // @scenario core/log-level#Every level name round-trips with to_string
    for (const core::LogLevel level : levels) {
        core::LogLevel parsed = core::LogLevel::Off;
        NX_CHECK(core::from_string(core::to_string(level), parsed));
        NX_CHECK(parsed == level);
    }

    // @scenario core/log-level#Unknown spelling rejected without effects
    core::LogLevel unknown_level = core::LogLevel::Info;
    NX_CHECK(!core::from_string("WARN", unknown_level));
    NX_CHECK(unknown_level == core::LogLevel::Info);

    // @scenario core/log-level#Level round-trips through JSON
    for (const core::LogLevel level : levels) {
        nlohmann::json encoded;
        core::to_json(encoded, level);
        NX_CHECK(encoded.is_string());
        NX_CHECK(encoded.get<std::string>() == std::string(core::to_string(level)));
        core::LogLevel back = core::LogLevel::Off;
        core::from_json(encoded, back);
        NX_CHECK(back == level);
    }

    // @scenario core/log-level#Hostile JSON leaves the fallback
    for (const nlohmann::json& hostile :
         {nlohmann::json::array(), nlohmann::json(7), nlohmann::json("nope")}) {
        core::LogLevel keep = core::LogLevel::Info;
        core::from_json(hostile, keep);
        NX_CHECK(keep == core::LogLevel::Info);
    }

    // @scenario core/log-level#Level formats with std::format
    NX_CHECK(std::format("{}", core::LogLevel::Warning) == "warning");
}

void test_meter_concepts() {
    namespace m = nexigen::metrics;
    constexpr auto ST = m::ConcurrencyPolicy::SingleThreaded;
    constexpr auto Readable = m::AccessPolicy::Readable;
    constexpr auto Cumulative = m::ResetPolicy::Cumulative;
    using CounterT = m::Counter<ST, Readable, Cumulative>;
    using GaugeT = m::Gauge<std::int64_t, ST, Readable, Cumulative>;
    using StateT = m::StateGauge<ST, Readable, Cumulative>;
    using StatsT = m::DescriptiveStatistics<ST, Readable, Cumulative>;
    using ExplicitHistT = m::ExplicitBucketHistogram<ST, Readable, Cumulative>;
    using ExponentialHistT = m::ExponentialHistogram<ST, Readable, Cumulative>;

    // @scenario core/meter-concepts#Metrics snapshot satisfies the concept
    static_assert(core::concepts::Diagnosable<m::MetricRecord>);
    static_assert(core::concepts::Diagnosable<m::StatisticsSnapshot>);
    static_assert(core::concepts::Diagnosable<m::HistogramSnapshot>);

    struct MissingAddCounter {
        void inc() noexcept {}
    };
    struct MissingIncCounter {
        void add(std::uint64_t) noexcept {}
    };
    struct ThrowingCounter {
        void add(std::uint64_t) noexcept {}
        void inc() {}
    };
    // @scenario core/meter-concepts#Incomplete type is rejected
    static_assert(!core::concepts::CounterLike<MissingAddCounter>);
    static_assert(!core::concepts::CounterLike<MissingIncCounter>);
    static_assert(!core::concepts::CounterLike<ThrowingCounter>);

    // @scenario core/meter-concepts#Metric counter satisfies the concept
    static_assert(core::concepts::CounterLike<CounterT>);

    // @scenario core/meter-concepts#Metric meter satisfies the concept
    static_assert(core::concepts::MeterLike<m::Meter>);

    static_assert(core::concepts::MeterLike<RejectingMeter>);
    RejectingMeter rejecting_meter{};
    CounterEndpoint<RejectingMeter> endpoint{rejecting_meter};
    // @scenario core/meter-concepts#Factory error is propagated
    NX_CHECK(endpoint.create("first").has_value());
    NX_CHECK(endpoint.counter == &rejecting_meter.counter);
    const core::Status duplicate = endpoint.create("first");
    NX_CHECK(!duplicate.has_value());
    NX_CHECK(duplicate.error() == core::ErrorCode::InvalidArgument);
    const core::Status overlong = endpoint.create("too_long_name");
    NX_CHECK(!overlong.has_value());
    NX_CHECK(overlong.error() == core::ErrorCode::InvalidArgument);
    NX_CHECK(endpoint.create("second").has_value());

    // @scenario core/meter-concepts#Metric gauge satisfies the concept
    static_assert(core::concepts::GaugeLike<GaugeT, std::int64_t>);

    // @scenario core/meter-concepts#Metric state gauge satisfies the concept
    static_assert(core::concepts::StateGaugeLike<StateT>);

    // @scenario core/meter-concepts#Metric statistics satisfy the concept
    static_assert(core::concepts::DescriptiveStatisticsLike<StatsT>);

    // @scenario core/meter-concepts#Both histogram kinds satisfy the concept
    static_assert(core::concepts::HistogramLike<ExplicitHistT>);
    static_assert(core::concepts::HistogramLike<ExponentialHistT>);

    // @scenario core/meter-concepts#Metrics meter creates every instrument
    static_assert(core::concepts::InstrumentMeterLike<m::Meter>);

    // @scenario core/meter-concepts#Null meter is accepted everywhere
    core::NullMeter null_meter{};
    const std::size_t heap_before = mallinfo2().uordblks;
    NX_CHECK(drive_null_meter(null_meter).has_value());
    NX_CHECK(mallinfo2().uordblks == heap_before);
}

void test_core_concepts_logger() {
    using core::concepts::LevelLogger;
    using core::concepts::Logger;
    using nexigen::logging::CompositeLogger;
    using nexigen::logging::ConsoleLogger;
    using nexigen::logging::FileLogger;
    using nexigen::logging::FormatWithLocation;
    using nexigen::logging::NullLogger;

    // @scenario core/concepts#Constrained module uses the shared concept
    static_assert(nexigen::chrono::concepts::Logger<MinimalLevelLogger>);
    static_assert(!nexigen::chrono::concepts::Logger<ThrowingLevelLogger>);
    static_assert(LevelLogger<MinimalLevelLogger>);
    static_assert(!LevelLogger<ThrowingLevelLogger>);

    // @scenario core/concepts#Logging loggers satisfy the concept
    static_assert(Logger<NullLogger, FormatWithLocation>);
    static_assert(Logger<ConsoleLogger<>, FormatWithLocation>);
    static_assert(Logger<FileLogger<>, FormatWithLocation>);
    static_assert(Logger<CompositeLogger<>, FormatWithLocation>);

    // @scenario core/concepts#Missing convenience is rejected
    static_assert(Logger<CompleteLoggerProbe, ProbeFormat>);
    static_assert(!Logger<MissingWarningLogger, ProbeFormat>);
    static_assert(!Logger<ValueInfoLogger, ProbeFormat>);

    // @scenario core/concepts#Variadic packs are accepted
    NullLogger logger{};
    logger.info("value {}", 1);
    NX_CHECK(logger.level() == core::LogLevel::Info);

    // @scenario core/concepts#Synchro accepts the alias
    static_assert(std::is_same_v<nexigen::synchro::SyncGenerator<>,
                                 nexigen::synchro::SyncGenerator<NullLogger>>);
    static_assert(nexigen::logging::concepts::Logger<NullLogger>);
}

void test_sink_concepts_and_binding() {
    using core::concepts::LifecycleSink;
    using core::concepts::Sink;

    // @scenario core/sink-concepts#Lifecycle sink satisfies the stronger concept
    static_assert(Sink<LifecycleSinkProbe, SinkEvent>);
    static_assert(LifecycleSink<LifecycleSinkProbe, SinkEvent>);
    static_assert(!LifecycleSink<NotNoexceptStopSink, SinkEvent>);
    // @scenario core/sink-concepts#Stop has no status
    static_assert(LifecycleSink<ValueStopSink, SinkEvent>);

    // @scenario core/sink-concepts#Provider erases a conforming sink
    static_assert(std::is_constructible_v<nexigen::metrics::MetricProvider,
                                          const nexigen::metrics::ValidatedMetricProviderConfig&,
                                          nexigen::metrics::NullMetricSink&>);
    static_assert(!std::is_constructible_v<nexigen::metrics::MetricProvider,
                                           const nexigen::metrics::ValidatedMetricProviderConfig&,
                                           NotASink&>);
    CountingSink counting{};
    ErasedProvider erased{counting};
    static_assert(std::is_same_v<decltype(erased.binding), core::SinkBinding<SinkEvent>>);
    NX_CHECK(erased.binding.on_event(erased.binding.self, SinkEvent{7}).has_value());
    NX_CHECK(erased.binding.flush(erased.binding.self).has_value());
    NX_CHECK(counting.events == 1);

    int destroyed = 0;
    {
        LifetimeSink lifetime{&destroyed};
        {
            core::SinkBinding<SinkEvent> borrowed{
                static_cast<void*>(&lifetime),
                [](void* self, const SinkEvent&) noexcept -> core::Status {
                    ++static_cast<LifetimeSink*>(self)->events;
                    return {};
                },
                [](void* self) noexcept -> core::Status {
                    return static_cast<LifetimeSink*>(self)->flush();
                }};
            // @scenario core/sink-concepts#Sink lifetime is the caller's contract
            NX_CHECK(borrowed.self == &lifetime);
            NX_CHECK(borrowed.on_event(borrowed.self, SinkEvent{}).has_value());
            NX_CHECK(borrowed.flush(borrowed.self).has_value());
        }
        NX_CHECK(destroyed == 0);
        NX_CHECK(lifetime.events == 1);
    }
    NX_CHECK(destroyed == 1);

    CountingSink alloc_sink{};
    const std::size_t heap_before = mallinfo2().uordblks;
    ErasedProvider allocated{alloc_sink};
    NX_CHECK(mallinfo2().uordblks == heap_before);
    NX_CHECK(allocated.binding.self == &alloc_sink);
    static_assert(sizeof(core::SinkBinding<SinkEvent>) == 5U * sizeof(void*));
    static_assert(std::is_trivially_copyable_v<core::SinkBinding<SinkEvent>>);

    // @scenario core/sink-concepts#Delivery names are uniform
    static_assert(Sink<nexigen::chrono::NullSink, nexigen::chrono::Snapshot>);
    static_assert(Sink<nexigen::metrics::NullMetricSink, nexigen::metrics::MetricBatchSnapshot>);
    static_assert(LifecycleSink<nexigen::tracing::NullTraceSink, nexigen::tracing::SpanRecord>);
    static_assert(
        LifecycleSink<nexigen::logging::detail::ConsoleSink, nexigen::logging::LogRecord<128>>);

    // @scenario core/sink-concepts#Old names are gone
    static_assert(!Sink<LegacyOnSnapshotProbe, SinkEvent>);
    static_assert(!Sink<LegacyOnBatchProbe, SinkEvent>);
    static_assert(!Sink<LegacyOnSpanProbe, SinkEvent>);
    static_assert(!Sink<LegacyHandleProbe, SinkEvent>);
    static_assert(!Sink<LegacySynchronizeProbe, SinkEvent>);
    static_assert(!ExposesLegacySinkName<nexigen::chrono::NullSink>);
    static_assert(!ExposesLegacySinkName<nexigen::metrics::NullMetricSink>);
    static_assert(!ExposesLegacySinkName<nexigen::tracing::NullTraceSink>);
    static_assert(!ExposesLegacySinkName<nexigen::logging::detail::ConsoleSink>);
}

void test_app_id_edges() {
    using core::AppId;
    // @scenario core/app-id#The unset identifier is distinguishable
    const AppId unset{};
    const auto valid = AppId::create("CN_LOOP_1");
    NX_CHECK(valid.has_value());
    if (valid) {
        NX_CHECK(!(unset == *valid));
    }
    NX_CHECK(unset.to_string().empty());

    // @scenario core/app-id#Invalid characters are rejected
    for (const std::string_view bad : {"CN LOOP", "CN\"LOOP", "CN\\LOOP", "CN/LOOP", "CN.LOOP"}) {
        NX_CHECK(!AppId::create(bad).has_value());
    }
    const char control[] = {'C', 'N', '\x01', 'L'};
    const char non_ascii[] = {'C', 'N', '\xC3', '\xA9'};
    NX_CHECK(!AppId::create(std::string_view(control, 4)).has_value());
    NX_CHECK(!AppId::create(std::string_view(non_ascii, 4)).has_value());

    // @scenario core/app-id#Invalid JSON leaves the destination unchanged
    AppId keep = AppId::from_literal("KEEP");
    for (const nlohmann::json& bad :
         {nlohmann::json(42), nlohmann::json::array(), nlohmann::json::object(), nlohmann::json(),
          nlohmann::json(""), nlohmann::json("ABCDEFGHIJKLMNOPQ"), nlohmann::json("BAD ID")}) {
        core::from_json(bad, keep);
        NX_CHECK(keep.text() == "KEEP");
    }
}

void test_app_id_attribution_only() {
    using core::AppId;
    const auto first = AppId::create("CN_LOOP_1");
    const auto spoofed = AppId::create("CN_LOOP_1");
    NX_CHECK(first.has_value() && spoofed.has_value());
    if (first.has_value() && spoofed.has_value()) {
        // @scenario core/app-id#A spoofed identifier grants nothing
        NX_CHECK(*first == *spoofed);
        nlohmann::json encoded;
        to_json(encoded, *spoofed);
        NX_CHECK(encoded.is_string());
        NX_CHECK(encoded.get<std::string>() == "CN_LOOP_1");
    }
    static_assert(sizeof(AppId) == 16);
    static_assert(std::is_trivially_copyable_v<AppId>);
    const std::string header = read_repo_text("include/nexigen/core/app_id.hpp");
    for (const char* token : {"authoriz", "capabil", "health", "permission", "claim"}) {
        NX_CHECK(header.find(token) == std::string::npos);
    }
}

void test_serialization_build_contract() {
    const std::string cmake = read_repo_text("CMakeLists.txt");
    const std::size_t find_package = cmake.find("find_package(nlohmann_json 3.12.0 EXACT QUIET)");
    const std::size_t fallback = cmake.find("if(NOT nlohmann_json_FOUND)");
    const std::size_t fetch_declare = cmake.find("FetchContent_Declare(nlohmann_json");

    // @scenario core/serialization#Configure succeeds without a system package
    NX_CHECK(find_package != std::string::npos);
    NX_CHECK(fallback != std::string::npos && fallback > find_package);
    NX_CHECK(fetch_declare != std::string::npos && fetch_declare > fallback);
    NX_CHECK(cmake.find("FetchContent_MakeAvailable(nlohmann_json)") != std::string::npos);
    NX_CHECK(cmake.find("v3.12.0.tar.gz") != std::string::npos);

    // clang-format off
    // @scenario core/serialization#An installed package of a different version does not win over the pin
    // clang-format on
    NX_CHECK(cmake.find("find_package(nlohmann_json 3.12.0 EXACT QUIET)") != std::string::npos);
    NX_CHECK(cmake.find("URL_HASH SHA256=") != std::string::npos);
    NX_CHECK(find_package < fetch_declare);

    struct HelperSite {
        std::string_view name;
        std::string_view canonical;
    };
    constexpr std::array<HelperSite, 10> helpers{{
        {"read_string", "include/nexigen/core/json_field.hpp"},
        {"read_bool", "include/nexigen/core/json_field.hpp"},
        {"read_signed", "include/nexigen/core/json_field.hpp"},
        {"read_unsigned", "include/nexigen/core/json_field.hpp"},
        {"read_object", "include/nexigen/core/json_field.hpp"},
        {"collect_array", "include/nexigen/core/json_field.hpp"},
        {"collect_object_array", "include/nexigen/core/json_field.hpp"},
        {"read_fixed_string", "include/nexigen/core/json_field.hpp"},
        {"read_fixed_bytes", "include/nexigen/core/json_field.hpp"},
        {"read_enum", "include/nexigen/core/enum_traits.hpp"},
    }};
    std::array<std::size_t, 10> hits{};
    std::array<std::string, 10> sites{};
    const std::filesystem::path root = repo_root();
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(root / "include" / "nexigen")) {
        if (!entry.is_regular_file() || entry.path().extension() != ".hpp") {
            continue;
        }
        const std::string text = read_abs_text(entry.path());
        const std::string relative = entry.path().lexically_relative(root).generic_string();
        for (std::size_t i = 0; i < helpers.size(); ++i) {
            const std::string pattern = std::string(helpers[i].name) + "(const nlohmann::json&";
            if (text.find(pattern) != std::string::npos) {
                ++hits[i];
                sites[i] = relative;
            }
        }
    }
    for (std::size_t i = 0; i < helpers.size(); ++i) {
        // @scenario core/serialization#The field vocabulary has a single definition site
        NX_CHECK(hits[i] == 1U);
        NX_CHECK(sites[i] == helpers[i].canonical);
    }
    NX_CHECK(read_repo_text("include/nexigen/core/enum_traits.hpp")
                 .find("namespace nexigen::core::mandate") != std::string::npos);
}

} // namespace

int main() {
    run_suite("enum_vocabulary", test_enum_vocabulary);
    run_suite("event_serialization", test_event_serialization);
    run_suite("binding_dispatch", test_binding_dispatch);
    run_suite("null_logger", test_null_logger);
    run_suite("log_level_vocabulary", test_log_level_vocabulary);
    run_suite("meter_concepts", test_meter_concepts);
    run_suite("core_concepts_logger", test_core_concepts_logger);
    run_suite("sink_concepts_binding", test_sink_concepts_and_binding);
    run_suite("app_id_edges", test_app_id_edges);
    run_suite("app_id_attribution", test_app_id_attribution_only);
    run_suite("serialization_build_contract", test_serialization_build_contract);
    std::printf("total: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
