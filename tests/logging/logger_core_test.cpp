// nexigen::logging — parity suite for the shared detail::LoggerCore shell
// (change extract-logging-logger-core, design D7).
//
// The three async loggers now inherit one implementation of level control,
// meter binding, flush/quiescence, drop snapshots, writer diagnostics and the
// two shared capacity accessors. This suite exercises exactly that surface on
// the concrete types so a future edit cannot re-diverge them.
#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>

namespace {

template <class Logger, class Config, class Meter, class = void>
struct CanInitializeWithMeter : std::false_type {};

template <class Logger, class Config, class Meter>
struct CanInitializeWithMeter<Logger, Config, Meter,
                              std::void_t<decltype(std::declval<Logger&>().initialize(
                                  std::declval<const Config&>(), std::declval<Meter*>()))>>
    : std::true_type {};

// @scenario logging/multi-producer#Null meter removes counter code
static_assert(
    CanInitializeWithMeter<ConsoleLogger<64, 128>, ConsoleLogDraft, core::NullMeter>::value);
static_assert(
    !CanInitializeWithMeter<ConsoleLogger<64, 128>, ConsoleLogDraft, CountingMeter>::value);
static_assert(CanInitializeWithMeter<FileLogger<64, 128>, FileLogDraft, core::NullMeter>::value);
static_assert(!CanInitializeWithMeter<FileLogger<64, 128>, FileLogDraft, CountingMeter>::value);

/// Per-run base directory under the shared scratch root; the file logger
/// creates the leaf directory itself.
const char* core_base() {
    alignas(64) static char base[512];
    static const bool initialized = [] {
        std::snprintf(base, sizeof base, "/tmp/opencode/nexigen-core-%d", ::getpid());
        reset_path(base); // a recycled PID must not seed this run with stale files
        return true;
    }();
    (void)initialized;
    return base;
}

/// Wait until the background consumer published readiness.
template <class Logger> void wait_writer(Logger& logger) {
    for (int i = 0; i < 5000 && !logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(logger.writer_started());
}

/// @brief Exercise the members every async logger inherits from LoggerCore.
///
/// Deliberately asserts behavior only: no `sizeof`, no `is_base_of`, no
/// protected-member access. That keeps the suite a parity gate instead of a
/// freeze on the current implementation layout.
///
/// @tparam Logger Concrete logger type under test.
/// @param logger Initialized logger whose writer already started.
/// @param expected_capacity Expected per-shard ring capacity.
/// @param expected_message_capacity Expected inline argument-blob size.
/// @param expected_name Prefix the logger's `to_string()` must start with.
template <class Logger>
void exercise_common(Logger& logger, std::size_t expected_capacity,
                     std::size_t expected_message_capacity, const char* expected_name) {
    wait_writer(logger);
    NX_CHECK(logger.writer_start_code() == ErrorCode::Ok);
    // @scenario logging/logger-concept#A clean sink reports zero
    NX_CHECK(logger.skipped_records() == 0U); // a clean sink tracks no skips

    // Compile-time capacities are shared through the core.
    NX_CHECK(Logger::capacity() == expected_capacity);
    NX_CHECK(Logger::message_capacity() == expected_message_capacity);
    NX_CHECK(Logger::max_threads() == 32U);

    // Writer diagnostics: affinity surface exists and is queryable.
    const std::uint64_t mask = logger.writer_mask();
    static_cast<void>(mask); // inherited affinity was not requested
    const nexigen::runtime::ThreadApplyReport& report = logger.writer_thread_report();
    static_cast<void>(report);

    // Level control travels through the shared relaxed cell.
    NX_CHECK(logger.level() == LogLevel::Info);
    logger.set_level(LogLevel::Debug);
    NX_CHECK(logger.level() == LogLevel::Debug);
    logger.set_level(LogLevel::Verbose);
    NX_CHECK(logger.level() == LogLevel::Verbose);

    // A `core::NullMeter` instantiation accepts any meter and creates nothing.
    NX_CHECK(logger.bind_meter(static_cast<core::NullMeter*>(nullptr)).has_value());

    // Record methods and the control-plane barrier.
    logger.info("logger core parity {}", 7);
    logger.warning("logger core parity warning");
    NX_CHECK(logger.flush().has_value());
    // The async loggers expose the last flush failure diagnostic; a clean flush
    // leaves it empty (spec logging/logger-concept).
    NX_CHECK(logger.flush_diagnostic().empty());
    NX_CHECK(logger.pending() == 0U);

    // Drop snapshot exposes every cause.
    const DroppedStats drops = logger.dropped();
    static_cast<void>(drops.rate_limited);
    static_cast<void>(drops.buffer_full);
    static_cast<void>(drops.slot_exhausted);

    // Diagnostic prefix comes from the core; the logger appends its suffix.
    const std::string dump = logger.to_string();
    NX_CHECK(dump.find(expected_name) == 0U);
    NX_CHECK(dump.find("shard_capacity=") != std::string::npos);
    NX_CHECK(dump.find("message_capacity=") != std::string::npos);
    NX_CHECK(dump.find("dropped=") != std::string::npos);
    // The shared skipped snapshot is always rendered; a clean sink reports 0.
    NX_CHECK(dump.find("skipped=" + std::to_string(logger.skipped_records())) != std::string::npos);

    // Quiescence is terminal and idempotent through the shared implementation.
    NX_CHECK(logger.quiesce().has_value());
    NX_CHECK(logger.quiesce().has_value());
}

/// (a) ConsoleLogger: the newly widened surface compiles and behaves.
// @scenario logging/config-api#Logger runtime and diagnostics are unchanged

void test_console_core_parity() {
    ConsoleLogger<256, 128> logger{};
    ConsoleLogDraft cfg{};
    cfg.policy.initial_level = LogLevel::Info;
    NX_CHECK(logger.initialize(cfg).has_value());

    // A repeated initialize is rejected without disturbing the running worker.
    const core::Status second = logger.initialize(cfg);
    NX_CHECK(!second.has_value());
    NX_CHECK(second.error() == ErrorCode::Conflict);

    exercise_common(logger, 256, 128, "ConsoleLogger(");
}

/// (b) FileLogger: same shared shell, sink-specific suffix retained.
void test_file_core_parity() {
    FileLogger<256, 128> logger{};
    FileLogDraft cfg{};
    cfg.app_name = "unit";
    cfg.base_dir = core_base();
    cfg.file_name = "core.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    NX_CHECK(logger.initialize(cfg).has_value());
    logger.error("failed: {}", ErrorCode::SystemError);

    // The rejected second call leaves the live sink in place: the record
    // written by exercise_common still reaches the original file.
    // @scenario logging/logger-quiescence#Initialize while running is rejected
    const core::Status second = logger.initialize(cfg);
    NX_CHECK(!second.has_value());
    NX_CHECK(second.error() == ErrorCode::Conflict);

    exercise_common(logger, 256, 128, "FileLogger(");
    NX_CHECK(logger.to_string().find("writer_started=") != std::string::npos);

    char path[640];
    std::snprintf(path, sizeof path, "%s/core.jsonl", core_base());
    char content[40096];
    const std::size_t size = read_whole_file(path, content);
    NX_CHECK(size != SIZE_MAX);
    NX_CHECK(std::string_view(content, size).find("logger core parity 7") !=
             std::string_view::npos);
    // @scenario core/result#Error code formats inside a log call
    NX_CHECK(std::string_view(content, size).find("failed: SystemError") != std::string_view::npos);
}

/// (c) A real meter still binds through the inherited entry point.
void test_metered_core_binding() {
    CountingMeter meter{};
    ConsoleLogger<256, 128, 32, CountingMeter> logger{};
    ConsoleLogDraft cfg{};
    cfg.policy.initial_level = LogLevel::Info;
    NX_CHECK(logger.initialize(cfg, &meter).has_value());
    wait_writer(logger);
    logger.info("metered core path");
    NX_CHECK(logger.flush().has_value());
    NX_CHECK(meter.accepted.value.load(std::memory_order_relaxed) >= 1U);
    NX_CHECK(logger.quiesce().has_value());
}

/// (d) NullLogger and CompositeLogger keep the async writer surface out but
/// expose the zero/aggregate flush diagnostic snapshots.
template <class T>
concept HasWriterMask = requires(T logger) { logger.writer_mask(); };

template <class T>
concept HasMessageCapacity = requires(T logger) { logger.message_capacity(); };

/// @brief A logger exposing the uniform explicit-config initializer.
template <class Logger>
concept HasExplicitConfigInitializer =
    requires(Logger& logger, const typename Logger::Config& cfg) {
        { logger.initialize(cfg) } -> std::same_as<core::Status>;
    };

/// @brief A logger exposing a zero-argument config initializer.
template <class Logger>
concept HasZeroArgInitializer = requires(Logger& logger) { logger.initialize(); };

/// @brief A logger exposing the async last-flush diagnostic.
template <class T>
concept HasFlushDiagnostic = requires(T logger) {
    { logger.flush_diagnostic() } -> std::same_as<std::string_view>;
};

// @scenario logging/logger-concept#Explicit config compiles for every logger
static_assert(HasExplicitConfigInitializer<ConsoleLogger<>>,
              "ConsoleLogger must accept an explicit Config");
static_assert(HasExplicitConfigInitializer<FileLogger<>>,
              "FileLogger must accept an explicit Config");
static_assert(HasExplicitConfigInitializer<ComLogger<>>,
              "ComLogger must accept an explicit Config");
// @scenario logging/logger-concept#Console has no zero-argument config overload
static_assert(!HasZeroArgInitializer<ConsoleLogger<>>,
              "ConsoleLogger must not expose a zero-argument initialize()");

/// @brief Startup diagnostics: failures name their cause, success clears them.
void test_startup_diagnostics() {
    // An empty required base directory names the rejected field.
    FileLogger<64, 128> file{};
    nexigen::logging::Settings bad{};
    bad = bad.with_sinks(bad.sinks().with_file(nexigen::logging::FileSinkSettings{std::string{}}));
    const core::Status rejected = file.initialize(bad);
    NX_CHECK(!rejected.has_value());
    NX_CHECK(rejected.error() == ErrorCode::InvalidArgument);
    // @scenario logging/logger-concept#Invalid file config names the field
    NX_CHECK(file.startup_diagnostic() == "base_dir");
    NX_CHECK(!file.writer_started());
    const std::string file_failed = file.to_string();
    NX_CHECK(file_failed.find("skipped=0") != std::string::npos);
    // @scenario logging/logger-concept#Failed initialization renders the reason
    NX_CHECK(file_failed.find("startup=base_dir") != std::string::npos);

    // A valid console configuration initializes and exposes no startup
    // diagnostic. Background placement is app-level, so there is no console
    // thread-spec rejection path left.
    ConsoleLogger<64, 128> console{};
    ConsoleLogDraft console_cfg{};
    NX_CHECK(console.initialize(console_cfg).has_value());
    // @scenario logging/logger-concept#Successful initialization clears the diagnostic
    NX_CHECK(console.startup_diagnostic().empty());
    // @scenario logging/logger-concept#Successful initialization omits startup
    NX_CHECK(console.to_string().find("startup=") == std::string::npos);
    NX_CHECK(console.quiesce().has_value());

    // A successful file initialization also omits the startup field.
    FileLogger<64, 128> file_ok{};
    FileLogDraft file_cfg{};
    file_cfg.app_name = "unit";
    file_cfg.base_dir = core_base();
    file_cfg.file_name = "startup.jsonl";
    file_cfg.file.rotation.kind = RotationSchedule::None;
    NX_CHECK(file_ok.initialize(file_cfg).has_value());
    NX_CHECK(file_ok.startup_diagnostic().empty());
    const std::string file_dump = file_ok.to_string();
    NX_CHECK(file_dump.find("skipped=0") != std::string::npos);
    NX_CHECK(file_dump.find("startup=") == std::string::npos);
    NX_CHECK(file_ok.quiesce().has_value());
}

void test_non_async_types_unchanged() {
    static_assert(!HasWriterMask<NullLogger>,
                  "NullLogger must stay free of the async writer surface");
    static_assert(!HasMessageCapacity<NullLogger>,
                  "NullLogger must stay free of the async capacity surface");
    static_assert(HasWriterMask<ConsoleLogger<>>);
    static_assert(HasMessageCapacity<ConsoleLogger<>>);
    static_assert(HasWriterMask<FileLogger<>>);
    static_assert(HasMessageCapacity<FileLogger<>>);
    static_assert(HasFlushDiagnostic<ConsoleLogger<>>,
                  "ConsoleLogger must expose the last flush diagnostic");
    static_assert(HasFlushDiagnostic<FileLogger<>>,
                  "FileLogger must expose the last flush diagnostic");
    static_assert(HasFlushDiagnostic<NullLogger>,
                  "NullLogger must expose an empty flush diagnostic");
    static_assert(HasFlushDiagnostic<CompositeLogger<NullLogger>>,
                  "a composite must aggregate its members' flush diagnostics");
}

} // namespace

void suite_logger_core() {
    run_suite("logger_core", [] {
        test_console_core_parity();
        test_file_core_parity();
        test_metered_core_binding();
        test_startup_diagnostics();
        test_non_async_types_unchanged();
    });
}
