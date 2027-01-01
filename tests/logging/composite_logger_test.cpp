// Split from composite_logger_test.cpp: nexigen::logging CompositeLogger.

#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

namespace {

// --- composite suite (task 7.1 / spec logging/composite-logger): virtual-free
// fan-out delivers identical records to every sink, one set_level re-thresholds
// the whole tree, get<Type>() sub-configuration takes effect through the
// member's own filter, calls below the composite's own level never reach any
// member, the empty pack is silent, and fold failures surface (last failure
// wins). The "invalid access" compile-time claim is proven by the scratch TU
// documented at the top of this file.

// Local aliases (commas inside <> would split the NX_CHECK macro).
using CompConsole = ConsoleLogger<64, 128>;
using CompFile = FileLogger<64, 128>;
using NestFile = FileLogger<32, 128>;
using MixFile = FileLogger<16, 128>;

using NullPairFanout = nexigen::core::sink_pack::Fanout<NullLogger, NullLogger>;
using PackProbe = CompositeLogger<NullLogger, NullLogger>;
// @scenario logging/composite-logger#Shared non-polymorphic pack supplies member plumbing
static_assert(
    std::is_base_of_v<nexigen::core::sink_pack::Fanout<NullLogger, NullLogger>, PackProbe>);
static_assert(PackProbe::size == 2U);
// @scenario logging/composite-logger#No virtual dispatch exists
static_assert(!std::is_polymorphic_v<PackProbe>);
static_assert(!std::is_polymorphic_v<nexigen::core::sink_pack::Fanout<NullLogger, NullLogger>>);
static_assert(!std::is_polymorphic_v<CompositeLogger<CompConsole, CompFile>>);

struct FanoutAccessProbe : nexigen::core::sink_pack::Fanout<CompConsole, CompFile> {
    using nexigen::core::sink_pack::Fanout<CompConsole, CompFile>::exactly_one;
};
// @scenario logging/composite-logger#Invalid access rejected at compile time
static_assert(!FanoutAccessProbe::exactly_one<NullLogger>());
static_assert(FanoutAccessProbe::exactly_one<CompConsole>());

/// Per-run composite scratch root under the shared scratch directory.
const char* composite_base() {
    alignas(64) static char base[512];
    static const bool initialized = [] {
        std::snprintf(base, sizeof base, "/tmp/opencode/nexigen-comp-%d", ::getpid());
        reset_path(base); // a recycled PID must not seed this run with stale files
        static_cast<void>(::mkdir(base, 0755));
        return true;
    }();
    (void)initialized;
    return base;
}

/// (a)+(b) empty pack is silent; one set_level re-thresholds the whole tree.
void test_composite_empty_and_propagation() {
    // --- (a) empty composite: concept-pinned above; every call OK, nothing emitted.
    {
        static CompositeLogger<> quiet{};
        quiet.set_level(LogLevel::Verbose); // would open every member to everything
        NX_CHECK(quiet.level() == LogLevel::Verbose);
        NX_CHECK(quiet.size == 0U);
        quiet.verbose("v");
        quiet.info("i");
        quiet.warning("w {}", 1);
        quiet.fatal("f");
        quiet.log(LogLevel::Error, "e");
        // @scenario logging/composite-logger#Empty composite is valid
        NX_CHECK(quiet.flush().has_value());
    }

    // --- (b) whole-tree propagation + index accessors. Duplicate member
    // types force the index form (the type form static_asserts uniqueness).
    {
        static CompositeLogger<NullLogger, NullLogger> pair{};
        pair.set_level(LogLevel::Error); // one call moves the whole tree
        // @scenario logging/composite-logger#One call moves the whole tree
        NX_CHECK(pair.level() == LogLevel::Error);
        // @scenario logging/composite-logger#Global level control fans out
        NX_CHECK(pair.get<0>().level() == LogLevel::Error);
        NX_CHECK(pair.get<1>().level() == LogLevel::Error);
        NX_CHECK(&pair.get<1>() == &static_cast<NullPairFanout&>(pair).get<1>());
        pair.info("below the whole tree"); // filtered short-circuit
        pair.set_level(LogLevel::Warning);
        NX_CHECK(pair.get<1>().level() == LogLevel::Warning);
        pair.warning("passes");
    }
}

/// (c) console + file fan-out through captured pipes.
void test_composite_fanout() {
    const char* comp_base = composite_base();

    // --- (c) console + file fan-out through captured pipes.
    int out_pipe[2]{};
    int err_pipe[2]{};
    NX_CHECK(::pipe(out_pipe) == 0);
    NX_CHECK(::pipe(err_pipe) == 0);
    const int saved_out = ::dup(STDOUT_FILENO);
    const int saved_err = ::dup(STDERR_FILENO);
    NX_CHECK(saved_out >= 0 && saved_err >= 0);
    NX_CHECK(::dup2(out_pipe[1], STDOUT_FILENO) == STDOUT_FILENO);
    NX_CHECK(::dup2(err_pipe[1], STDERR_FILENO) == STDERR_FILENO);

    {
        static CompositeLogger<ConsoleLogger<64, 128>, FileLogger<64, 128>> comp{};
        NX_CHECK(comp.get<0>().initialize(ConsoleLogDraft{}).has_value());
        FileLogDraft fcfg{};
        fcfg.app_name = "comp";
        fcfg.base_dir = comp_base;
        fcfg.file_name = "comp.jsonl";
        fcfg.file.rotation.kind = RotationSchedule::None;
        NX_CHECK(comp.get<CompFile>().initialize(fcfg).has_value());
        for (int i = 0;
             i < 5000 && (!comp.get<0>().writer_started() || !comp.get<1>().writer_started());
             ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(comp.get<0>().writer_started());
        NX_CHECK(comp.get<CompFile>().writer_started());

        comp.set_level(LogLevel::Info);
        NX_CHECK(comp.get<CompConsole>().level() == LogLevel::Info);
        NX_CHECK(comp.get<1>().level() == LogLevel::Info);

        // Fan-out: both sinks receive the identical record (spec scenario).
        comp.warning("composite fan-out");

        // Sub-logger-specific reconfiguration: file drops to Fatal while the
        // composite and console stay at Info (spec "Type-based reconfiguration").
        // @scenario logging/composite-logger#Both accessor forms address the same sink
        NX_CHECK(&comp.get<CompFile>() == &comp.get<1>());
        comp.get<CompFile>().set_level(LogLevel::Fatal);
        // @scenario logging/composite-logger#Type-based reconfiguration
        NX_CHECK(comp.level() == LogLevel::Info); // composite's own threshold unchanged
        comp.info("console only");
        comp.fatal("both again");

        // Composite short-circuit: own threshold Warning with BOTH members at
        // Verbose — the Info call returns OK without reaching any member.
        comp.set_level(LogLevel::Warning);
        comp.get<0>().set_level(LogLevel::Verbose);
        comp.get<CompFile>().set_level(LogLevel::Verbose);
        comp.info("shortcircuit info");
        comp.warning("shortcircuit warn");

        NX_CHECK(comp.flush().has_value());
    }

    // Restore the real terminals; close write ends so readers hit EOF.
    NX_CHECK(::dup2(saved_out, STDOUT_FILENO) == STDOUT_FILENO);
    NX_CHECK(::dup2(saved_err, STDERR_FILENO) == STDERR_FILENO);
    ::close(saved_out);
    ::close(saved_err);
    ::close(out_pipe[1]);
    ::close(err_pipe[1]);

    alignas(64) static char cout_buf[1 << 16];
    alignas(64) static char cerr_buf[1 << 16];
    const std::size_t cout_len = read_all(out_pipe[0], cout_buf, sizeof cout_buf);
    const std::size_t cerr_len = read_all(err_pipe[0], cerr_buf, sizeof cerr_buf);
    ::close(out_pipe[0]);
    ::close(err_pipe[0]);

    NX_CHECK(count_char(cout_buf, cout_len, '\n') == 1); // "console only"
    NX_CHECK(count_char(cerr_buf, cerr_len, '\n') == 3); // fan-out, fatal, sc-warn
    NX_CHECK(std::strstr(cout_buf, "console only") != nullptr);
    // @scenario logging/composite-logger#Composite short-circuit matches its own level
    NX_CHECK(std::strstr(cout_buf, "shortcircuit") == nullptr);
    // @scenario logging/composite-logger#Every sink receives every accepted record
    NX_CHECK(std::strstr(cerr_buf, "composite fan-out") != nullptr);
    NX_CHECK(std::strstr(cerr_buf, "both again") != nullptr);
    NX_CHECK(std::strstr(cerr_buf, "shortcircuit warn") != nullptr);
    NX_CHECK(std::strstr(cerr_buf, "shortcircuit info") == nullptr);
    NX_CHECK(std::strstr(cerr_buf, "console only") == nullptr);
    // identical record content reached both sinks: message + source location
    NX_CHECK(std::strstr(cerr_buf, "composite_logger_test.cpp:") != nullptr);
    NX_CHECK(std::strstr(cerr_buf, "test_composite") != nullptr);

    alignas(64) static char cpath[560];
    std::snprintf(cpath, sizeof cpath, "%s/comp.jsonl", comp_base);
    alignas(64) static char ccontent[40096];
    const std::size_t cn = read_whole_file(cpath, ccontent);
    NX_CHECK(cn != SIZE_MAX);
    NX_CHECK(file_line_count(cpath) == 3);
    // @scenario logging/composite-logger#Heterogeneous sinks receive the same record
    NX_CHECK(std::strstr(ccontent, "composite fan-out\"}") != nullptr);
    NX_CHECK(std::strstr(ccontent, "both again\"}") != nullptr);
    NX_CHECK(std::strstr(ccontent, "shortcircuit warn\"}") != nullptr);
    // @scenario logging/composite-logger#Per-sink configuration stays independent
    NX_CHECK(std::strstr(ccontent, "console only") == nullptr);      // member-level Fatal
    NX_CHECK(std::strstr(ccontent, "shortcircuit info") == nullptr); // composite short-circuit
    NX_CHECK(std::strstr(ccontent, "\"message\":\"[composite_logger_test.cpp:") != nullptr);
    NX_CHECK(std::strstr(ccontent, "test_composite") != nullptr);
}

/// (d) composite of composites reaches every leaf.
void test_composite_nested() {
    const char* comp_base = composite_base();

    // --- (d) composite of composites reaches every leaf (spec scenario):
    // two file leaves through different tree depths must hold the identical line.
    alignas(64) static char nest_a[560];
    alignas(64) static char nest_b[560];
    std::snprintf(nest_a, sizeof nest_a, "%.500s/nest-a", comp_base);
    std::snprintf(nest_b, sizeof nest_b, "%.500s/nest-b", comp_base);
    static_cast<void>(::mkdir(nest_a, 0755));
    static_cast<void>(::mkdir(nest_b, 0755));
    {
        using Inner = CompositeLogger<NullLogger, FileLogger<32, 128>>;
        static CompositeLogger<Inner, FileLogger<32, 128>> outer{};

        FileLogDraft a_cfg{};
        a_cfg.app_name = "nest";
        a_cfg.base_dir = nest_a;
        a_cfg.file_name = "leaf.jsonl";
        a_cfg.file.rotation.kind = RotationSchedule::None;
        NX_CHECK(outer.get<0>().get<NestFile>().initialize(a_cfg).has_value());
        FileLogDraft b_cfg = a_cfg;
        b_cfg.base_dir = nest_b;
        NX_CHECK(outer.get<NestFile>().initialize(b_cfg).has_value());
        for (int i = 0; i < 5000 && (!outer.get<0>().get<NestFile>().writer_started() ||
                                     !outer.get<1>().writer_started());
             ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(outer.get<0>().get<NestFile>().writer_started());
        NX_CHECK(outer.get<1>().writer_started());

        outer.warning("nested leaf");
        NX_CHECK(outer.flush().has_value());

        alignas(64) static char fa[592];
        alignas(64) static char fb[592];
        std::snprintf(fa, sizeof fa, "%s/leaf.jsonl", nest_a);
        std::snprintf(fb, sizeof fb, "%s/leaf.jsonl", nest_b);
        alignas(64) static char ca[40096];
        alignas(64) static char cb[40096];
        const std::size_t na_len = read_whole_file(fa, ca);
        const std::size_t nb_len = read_whole_file(fb, cb);
        NX_CHECK(na_len != SIZE_MAX && nb_len != SIZE_MAX);
        NX_CHECK(file_line_count(fa) == 1 && file_line_count(fb) == 1);
        // The record payload that reached each leaf is identical (the UTC
        // offset sampled by each sink's start may differ by ns — compare the
        // record-derived part: everything from the message field onwards).
        NX_CHECK(na_len == nb_len);
        const char* ma = std::strstr(ca, "\"message\":\"");
        const char* mb = std::strstr(cb, "\"message\":\"");
        NX_CHECK(ma != nullptr && mb != nullptr);
        if (ma != nullptr && mb != nullptr) {
            NX_CHECK(std::strcmp(ma, mb) == 0);
        }
        NX_CHECK(std::strstr(ca, "nested leaf\"}") != nullptr);
        // @scenario logging/composite-logger#Composite of composites works
        NX_CHECK(outer.to_string().find("CompositeLogger(level=") != std::string::npos);
    }
}

/// (e)+(f) log-fold and flush-fold failures surface from the first member.
void test_composite_failure_fold() {
    const char* comp_base = composite_base();

    // --- (e) log-fold failure surfacing: the FIRST member's RateLimited must
    // not be masked by the later NullLogger's OK (task 7.1: last FAILURE wins).
    alignas(64) static char thr_dir[560];
    std::snprintf(thr_dir, sizeof thr_dir, "%.500s/throttled", comp_base);
    static_cast<void>(::mkdir(thr_dir, 0755));
    {
        static CompositeLogger<FileLogger<16, 128>, NullLogger> mixed{};
        FileLogDraft cfg{};
        cfg.app_name = "mix";
        cfg.base_dir = thr_dir;
        cfg.file_name = "mix.jsonl";
        cfg.policy.initial_level = LogLevel::Verbose;
        cfg.file.rotation.kind = RotationSchedule::None;
        cfg.throttle =
            nexigen::test_support::throttle_config(true, 1ULL, 1'000'000'000ULL); // 1 record / 1 s
        NX_CHECK(mixed.get<0>().initialize(cfg).has_value());
        for (int i = 0; i < 5000 && !mixed.get<0>().writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(mixed.get<0>().writer_started());

        mixed.info("throttle first");
        mixed.info("throttle second"); // over the 1-per-window budget
        // Record methods return void: the drop is surfaced ONLY through the
        // member's own snapshot (spec logging/logger-concept drop semantics).
        NX_CHECK(mixed.get<MixFile>().dropped().rate_limited == 1ULL);
        NX_CHECK(mixed.get<MixFile>().dropped().slot_exhausted == 0ULL);
        NX_CHECK(mixed.flush().has_value());
        // tree dump nests the member dumps (spec composite-logger). Taken
        // AFTER the flush barrier: pending/dropped counters are quiescent,
        // so the free/member comparison is not racing the writer drain.
        const std::string comp_dump = mixed.to_string();
        // @scenario logging/composite-logger#Tree dump nests member dumps
        NX_CHECK(comp_dump.find("CompositeLogger(level=") == 0U);
        NX_CHECK(comp_dump.find("members=2") != std::string::npos);
        NX_CHECK(comp_dump.find("FileLogger(level=") != std::string::npos);
        NX_CHECK(comp_dump.find("NullLogger(level=") != std::string::npos);
        // @scenario logging/composite-logger#Composite diagnostics render
        NX_CHECK(to_string(mixed) == comp_dump);
    }

    // --- (f) flush-fold failure surfacing: a member whose flush fails
    // (/dev/full -> SystemError) keeps its error even when a later member's
    // flush answers OK.
    {
        static CompositeLogger<FileLogger<16, 128>, NullLogger> void_comp{};
        FileLogDraft cfg{};
        cfg.app_name = "void";
        cfg.base_dir = "/dev"; // mkdirat EEXIST-tolerated; /dev/full fails writes
        cfg.file_name = "full";
        cfg.policy.initial_level = LogLevel::Verbose;
        cfg.file.rotation.kind = RotationSchedule::None;
        NX_CHECK(void_comp.get<0>().initialize(cfg).has_value());
        for (int i = 0; i < 5000 && !void_comp.get<0>().writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(void_comp.get<0>().writer_started());
        void_comp.info("into the void"); // enqueue is wait-free regardless
        const Status f = void_comp.flush();
        // @scenario logging/composite-logger#Flush keeps the first failure
        NX_CHECK(!f.has_value());
        NX_CHECK(f.error() == ErrorCode::SystemError);
    }
}

/// Member double carrying deterministic diagnostic snapshots, so aggregate
/// dropped()/pending() folds are checkable without racing a background writer.
struct SnapshotProbe : NullLogger {
    DroppedStats stats{};
    std::size_t pending_count{};
    std::size_t skipped_count{};
    std::string_view flush_text{};
    std::string_view startup_text{};

    /// @brief Return the value configured through get<index>().
    [[nodiscard]] DroppedStats dropped() const noexcept { return stats; }
    /// @brief Return the value configured through get<index>().
    [[nodiscard]] std::size_t pending() const noexcept { return pending_count; }
    /// @brief Return the value configured through get<index>().
    [[nodiscard]] std::size_t skipped_records() const noexcept { return skipped_count; }
    /// @brief Return the value configured through get<index>().
    [[nodiscard]] std::string_view flush_diagnostic() const noexcept { return flush_text; }
    /// @brief Return the value configured through get<index>().
    [[nodiscard]] std::string_view startup_diagnostic() const noexcept { return startup_text; }
};

/// Conforming logger that deliberately has no diagnostic snapshots: it keeps
/// the rest of the logger surface but must make the composite aggregates
/// unavailable at compile time. The inherited snapshots are hidden, so the
/// constraint's requires-expression sees no callable snapshot methods.
struct SnapshotlessLogger : NullLogger {
private:
    using NullLogger::dropped;
    using NullLogger::pending;
    using NullLogger::skipped_records;
    using NullLogger::flush_diagnostic;
    using NullLogger::startup_diagnostic;
};

static_assert(nexigen::logging::concepts::Logger<SnapshotProbe>);
static_assert(nexigen::logging::concepts::Logger<SnapshotlessLogger>);

/// Availability probes: the inspected type must stay dependent for the call to
/// be a substitution failure rather than an ill-formed concrete expression.
template <class C>
concept HasAggregateDropped = requires(const C& c) {
    { c.dropped() } noexcept -> std::same_as<DroppedStats>;
};
template <class C>
concept HasAggregatePending = requires(const C& c) {
    { c.pending() } noexcept -> std::same_as<std::size_t>;
};
template <class C>
concept HasAggregateSkipped = requires(const C& c) {
    { c.skipped_records() } noexcept -> std::same_as<std::size_t>;
};
template <class C>
concept HasAggregateFlushDiagnostic = requires(const C& c) {
    { c.flush_diagnostic() } noexcept -> std::same_as<std::string_view>;
};
template <class C>
concept HasAggregateStartupDiagnostic = requires(const C& c) {
    { c.startup_diagnostic() } noexcept -> std::same_as<std::string_view>;
};

// Empty and Null composites expose zero snapshots.
static_assert(HasAggregateDropped<CompositeLogger<>>);
static_assert(HasAggregatePending<CompositeLogger<>>);
static_assert(HasAggregateSkipped<CompositeLogger<>>);
static_assert(HasAggregateFlushDiagnostic<CompositeLogger<>>);
static_assert(HasAggregateStartupDiagnostic<CompositeLogger<>>);
static_assert(HasAggregateDropped<CompositeLogger<NullLogger>>);
static_assert(HasAggregatePending<CompositeLogger<NullLogger>>);
static_assert(HasAggregateSkipped<CompositeLogger<NullLogger>>);
static_assert(HasAggregateFlushDiagnostic<CompositeLogger<NullLogger>>);
static_assert(HasAggregateStartupDiagnostic<CompositeLogger<NullLogger>>);
// A member without snapshots removes only the aggregate methods.
// @scenario logging/composite-logger#Members without snapshots are rejected at compile time
static_assert(!HasAggregateDropped<CompositeLogger<SnapshotlessLogger>>);
static_assert(!HasAggregatePending<CompositeLogger<SnapshotlessLogger>>);
// @scenario logging/composite-logger#Missing snapshots reject only the aggregate
static_assert(!HasAggregateSkipped<CompositeLogger<SnapshotlessLogger>>);
static_assert(!HasAggregateFlushDiagnostic<CompositeLogger<SnapshotlessLogger>>);
static_assert(!HasAggregateStartupDiagnostic<CompositeLogger<SnapshotlessLogger>>);
static_assert(requires(CompositeLogger<SnapshotlessLogger>& c) {
    c.set_level(core::LogLevel::Info);
    c.flush();
});

/// (g) aggregated dropped()/pending() (spec logging/composite-logger "Composite
/// exposes aggregated diagnostics").
void test_composite_diagnostics() {
    {
        static CompositeLogger<SnapshotProbe, SnapshotProbe> comp{};
        comp.get<0>().stats = DroppedStats{
            .rate_limited = 1U, .buffer_full = 2U, .slot_exhausted = 3U, .throttled = 4U};
        comp.get<0>().pending_count = 5U;
        comp.get<1>().stats = DroppedStats{
            .rate_limited = 10U, .buffer_full = 20U, .slot_exhausted = 30U, .throttled = 40U};
        comp.get<1>().pending_count = 7U;
        comp.get<0>().skipped_count = 3U;
        comp.get<1>().skipped_count = 4U;
        comp.get<0>().flush_text = "first";
        comp.get<1>().flush_text = "second";
        comp.get<0>().startup_text = "startup-first";
        comp.get<1>().startup_text = "startup-second";

        const DroppedStats total = comp.dropped();
        // @scenario logging/composite-logger#Drops sum across members
        NX_CHECK(total.rate_limited == 11U);
        NX_CHECK(total.buffer_full == 22U);
        NX_CHECK(total.slot_exhausted == 33U);
        NX_CHECK(total.throttled == 44U);
        NX_CHECK(total.total() == 110U);
        // @scenario logging/composite-logger#Pending records sum across members
        NX_CHECK(comp.pending() == 12U);
        // @scenario logging/composite-logger#Skip counts sum across members
        NX_CHECK(comp.skipped_records() == 7U);
        NX_CHECK(comp.flush_diagnostic() == "first");
        NX_CHECK(comp.startup_diagnostic() == "startup-first");
    }

    // First non-empty diagnostic wins when the first member is empty.
    {
        static CompositeLogger<SnapshotProbe, SnapshotProbe> comp{};
        comp.get<1>().flush_text = "second";
        comp.get<1>().startup_text = "startup-second";
        // @scenario logging/composite-logger#Diagnostics use the first non-empty member
        NX_CHECK(comp.flush_diagnostic() == "second");
        NX_CHECK(comp.startup_diagnostic() == "startup-second");
    }

    // Empty pack and NullLogger contribute zeros (not "unavailable").
    {
        static CompositeLogger<> empty{};
        // @scenario logging/composite-logger#Empty and Null composites report zero
        NX_CHECK(empty.dropped().total() == 0U);
        NX_CHECK(empty.pending() == 0U);
        // @scenario logging/composite-logger#Empty and Null composites report zero and empty
        NX_CHECK(empty.skipped_records() == 0U);
        NX_CHECK(empty.flush_diagnostic().empty());
        NX_CHECK(empty.startup_diagnostic().empty());

        static CompositeLogger<NullLogger> null{};
        // @scenario logging/null-logger#Null member contributes nothing to a composite
        NX_CHECK(null.dropped().total() == 0U);
        NX_CHECK(null.pending() == 0U);
        NX_CHECK(null.skipped_records() == 0U);
        NX_CHECK(null.flush_diagnostic().empty());
        NX_CHECK(null.startup_diagnostic().empty());
    }

    // NullLogger can sit next to a snapshot-carrying member.
    {
        static CompositeLogger<NullLogger, SnapshotProbe> mixed{};
        mixed.get<1>().stats = DroppedStats{.rate_limited = 2U, .throttled = 3U};
        mixed.get<1>().pending_count = 4U;
        mixed.get<1>().skipped_count = 4U;
        mixed.get<1>().flush_text = "mixed-flush";
        mixed.get<1>().startup_text = "mixed-startup";
        NX_CHECK(mixed.dropped().total() == 5U);
        NX_CHECK(mixed.pending() == 4U);
        NX_CHECK(mixed.skipped_records() == 4U);
        NX_CHECK(mixed.flush_diagnostic() == "mixed-flush");
        NX_CHECK(mixed.startup_diagnostic() == "mixed-startup");
    }

    std::printf("composite: aggregated dropped/pending folds and constrained "
                "availability verified\n");
}

/// Member double: a counter-free logger whose meter binding is observable and
/// can be made to reject, so "every member is visited" and "the first failure
/// wins" are checkable without a second meter implementation.
struct BindProbeLogger : NullLogger {
    static inline int bind_calls = 0;
    static inline int reject_call = -1;

    /// @brief Record the binding call and reject the configured one.
    /// @tparam Meter Meter type; ignored.
    /// @return OK, or `InvalidArgument` for the rejected call index.
    template <class Meter> [[nodiscard]] core::Status bind_meter(Meter*) noexcept {
        const int index = bind_calls++;
        if (index == reject_call) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        return {};
    }
};

static_assert(nexigen::logging::concepts::Logger<BindProbeLogger>);

/// The policy-facing meter hook, in the shape `TelemetryCorePolicy` checks.
template <class T>
concept MeterBindable = requires(T& logger) {
    {
        logger.bind_meter(static_cast<core::NullMeter*>(nullptr))
    } noexcept -> std::same_as<core::Status>;
};

static_assert(MeterBindable<NullLogger>);
static_assert(MeterBindable<ConsoleLogger<>>);
static_assert(MeterBindable<CompositeLogger<ConsoleLogger<>, NullLogger>>);

/// Emit from a thread that has not touched a producer yet.
///
/// The per-thread shard cache is bounded, and this suite already ran several
/// loggers on the main thread; emitting there would surface a `slot_exhausted`
/// drop instead of the accepted record this case counts.
template <class Logger> void emit_on_fresh_thread(Logger& logger) {
    std::thread producer([&logger] { logger.info("metered through the composite"); });
    producer.join();
}

/// Wait until a member's background writer published readiness.
template <class Logger> void wait_member_writer(Logger& logger) {
    for (int i = 0; i < 5000 && !logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(logger.writer_started());
}

/// Meter binding: one call reaches every member, counter-free members accept it,
/// the empty pack succeeds, and the first rejection is surfaced
/// (change add-composite-meter-binding, spec logging/composite-logger
/// "Meter binding fans out to every member" and "Meter binding keeps the first
/// member failure").
void test_composite_meter_binding() {
    using MeteredFile = FileLogger<64, 128, 32, CountingMeter>;
    const char* comp_base = composite_base();
    alignas(64) static char meter_dir[560];
    std::snprintf(meter_dir, sizeof meter_dir, "%.500s/metered", comp_base);
    static_cast<void>(::mkdir(meter_dir, 0755));

    // --- (a) one meter reaches every member: a single composite record bumps
    // the shared 'accepted' counter once per member.
    {
        static CompositeLogger<MeteredFile, MeteredFile> both{};
        FileLogDraft a{};
        a.app_name = "meter";
        a.base_dir = meter_dir;
        a.file_name = "a.jsonl";
        a.policy.initial_level = LogLevel::Verbose;
        a.file.rotation.kind = RotationSchedule::None;
        NX_CHECK(both.get<0>().initialize(a).has_value());
        FileLogDraft b = a;
        b.file_name = "b.jsonl";
        NX_CHECK(both.get<1>().initialize(b).has_value());
        wait_member_writer(both.get<0>());
        wait_member_writer(both.get<1>());

        CountingMeter meter{};
        NX_CHECK(both.bind_meter(&meter).has_value());
        emit_on_fresh_thread(both);
        NX_CHECK(both.flush().has_value());
        // @scenario logging/composite-logger#Every member receives the meter
        NX_CHECK(meter.accepted.value.load(std::memory_order_relaxed) == 2U);
        // @scenario logging/composite-logger#Diagnostics survive binding
        NX_CHECK(both.to_string().find("CompositeLogger(level=") == 0U);
        NX_CHECK(both.to_string().find("members=2") != std::string::npos);
        NX_CHECK(both.to_string().find("FileLogger(level=") != std::string::npos);
    }

    // --- (b) a counter-free member accepts the binding next to a metered one.
    {
        static CompositeLogger<NullLogger, MeteredFile> mixed{};
        FileLogDraft cfg{};
        cfg.app_name = "meter";
        cfg.base_dir = meter_dir;
        cfg.file_name = "mixed.jsonl";
        cfg.policy.initial_level = LogLevel::Verbose;
        cfg.file.rotation.kind = RotationSchedule::None;
        NX_CHECK(mixed.get<1>().initialize(cfg).has_value());
        wait_member_writer(mixed.get<1>());

        CountingMeter meter{};
        // @scenario logging/composite-logger#Counter-free members accept the binding
        NX_CHECK(mixed.bind_meter(&meter).has_value());
        emit_on_fresh_thread(mixed);
        NX_CHECK(mixed.flush().has_value());
        NX_CHECK(meter.accepted.value.load(std::memory_order_relaxed) == 1U);
    }

    // --- (c) the empty pack succeeds and stays silent.
    {
        static CompositeLogger<> empty{};
        // @scenario logging/composite-logger#Empty composite succeeds
        NX_CHECK(empty.bind_meter(static_cast<core::NullMeter*>(nullptr)).has_value());
        NX_CHECK(empty.flush().has_value());
    }

    // --- (d) every member is visited and the FIRST failure wins.
    {
        BindProbeLogger::bind_calls = 0;
        BindProbeLogger::reject_call = 0;
        static CompositeLogger<BindProbeLogger, BindProbeLogger> probe{};
        const Status bound = probe.bind_meter(static_cast<core::NullMeter*>(nullptr));
        // @scenario logging/composite-logger#First failure wins
        NX_CHECK(!bound.has_value());
        NX_CHECK(bound.error() == ErrorCode::InvalidArgument);
        NX_CHECK(BindProbeLogger::bind_calls == 2); // the later OK did not mask it
        NX_CHECK(probe.flush().has_value());
        NX_CHECK(probe.to_string().find("members=2") != std::string::npos);

        BindProbeLogger::bind_calls = 0;
        BindProbeLogger::reject_call = -1;
        NX_CHECK(probe.bind_meter(static_cast<core::NullMeter*>(nullptr)).has_value());
        NX_CHECK(BindProbeLogger::bind_calls == 2);
    }

    std::printf("composite: meter binding fans out, counter-free members accept, "
                "empty pack and first-failure semantics verified\n");
}

/// CompositeLogger: virtual-free fan-out, tree-wide thresholds, sub-config,
/// short-circuit, nested trees and fold-failure surfacing
/// (spec logging/composite-logger).
void test_composite() {
    test_composite_empty_and_propagation();
    test_composite_fanout();
    test_composite_nested();
    test_composite_failure_fold();
    test_composite_diagnostics();
    test_composite_meter_binding();
    std::printf("composite: fan-out identity, propagation, sub-config, short-circuit, "
                "empty pack, last-failure surfacing all verified\n");
}
} // namespace

void suite_composite() {
    run_suite("composite", test_composite);
}
