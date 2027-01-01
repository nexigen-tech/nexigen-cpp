// Split from logging_test.cpp: nexigen::logging log-level concepts and ordering.

#include "logging_test_support.hpp"

namespace {

// --- concept fixtures (task 2.2 / design D3): one complete surface plus one
// deliberately-broken variant per required member. Each negative proves the
// concept *rejects* the defect — absence/signature errors are compile law.

// --- concept fixtures (change add-serialization-and-wait-free-logging, task
// 6.1): one complete variadic surface plus one deliberately-broken variant
// per required member/shape. Each negative proves the concept *rejects* the
// defect — absence/signature errors are compile law.

// The five conveniences below `fatal` are boilerplate in every fixture.
#define NX_CONV_5()                                                                                \
    template <class... A> void verbose(detail::format_param_t<A...> f, A&&... a) noexcept {        \
        log(LogLevel::Verbose, f, std::forward<A>(a)...);                                          \
    }                                                                                              \
    template <class... A> void debug(detail::format_param_t<A...> f, A&&... a) noexcept {          \
        log(LogLevel::Debug, f, std::forward<A>(a)...);                                            \
    }                                                                                              \
    template <class... A> void info(detail::format_param_t<A...> f, A&&... a) noexcept {           \
        log(LogLevel::Info, f, std::forward<A>(a)...);                                             \
    }                                                                                              \
    template <class... A> void warning(detail::format_param_t<A...> f, A&&... a) noexcept {        \
        log(LogLevel::Warning, f, std::forward<A>(a)...);                                          \
    }                                                                                              \
    template <class... A> void error(detail::format_param_t<A...> f, A&&... a) noexcept {          \
        log(LogLevel::Error, f, std::forward<A>(a)...);                                            \
    }

/// Complete conforming surface: the positive reference for the concept.
struct FullLoggerModel {
    detail::LevelControl levels_{};
    LogLevel last_level{LogLevel::Verbose};
    std::source_location last_location{};
    int calls{0};

    void set_level(LogLevel lv) noexcept { levels_.set_level(lv); }
    [[nodiscard]] LogLevel level() const noexcept { return levels_.level(); }
    template <class... A> void log(LogLevel lv, detail::format_param_t<A...> f, A&&...) noexcept {
        last_level = lv;
        last_location = f.loc;
        ++calls;
    }
    NX_CONV_5()
    template <class... A> void fatal(detail::format_param_t<A...> f, A&&... a) noexcept {
        log(LogLevel::Fatal, f, std::forward<A>(a)...);
    }
    [[nodiscard]] Status flush() noexcept { return {}; }
};
// @scenario logging/logger-concept#Conforming type satisfies the concept
static_assert(nexigen::logging::concepts::Logger<FullLoggerModel>);

// @scenario logging/logger-concept#Argument packs are accepted
static_assert(requires(FullLoggerModel m) {
    { m.verbose("count {}", 1) } noexcept -> std::same_as<void>;
    { m.debug("count {}", 1) } noexcept -> std::same_as<void>;
    { m.info("count {}", 1) } noexcept -> std::same_as<void>;
    { m.warning("count {}", 1) } noexcept -> std::same_as<void>;
    { m.error("count {}", 1) } noexcept -> std::same_as<void>;
    { m.fatal("count {}", 1) } noexcept -> std::same_as<void>;
});

/// Failing member for the composite flush parity test (analysis #21 /
/// change fix-p2-observability-and-writers): carries its own error code so
/// the composite's FIRST-error selection is observable.
struct FailFlushLogger {
    core::ErrorCode code{core::ErrorCode::InvalidArgument};
    void set_level(LogLevel) noexcept {}
    [[nodiscard]] LogLevel level() const noexcept { return LogLevel::Info; }
    template <class... A> void log(LogLevel, detail::format_param_t<A...>, A&&...) noexcept {}
    NX_CONV_5()
    template <class... A> void fatal(detail::format_param_t<A...> f, A&&... a) noexcept {
        log(LogLevel::Fatal, f, std::forward<A>(a)...);
    }
    [[nodiscard]] Status flush() noexcept { return std::unexpected(code); }
};

struct NoFatalModel { // fatal omitted entirely
    void set_level(LogLevel) noexcept {}
    [[nodiscard]] LogLevel level() const noexcept { return LogLevel::Info; }
    template <class... A> void log(LogLevel, detail::format_param_t<A...>, A&&...) noexcept {}
    NX_CONV_5()
    [[nodiscard]] Status flush() noexcept { return {}; }
};
// @scenario logging/logger-concept#Convenience set is part of the contract
static_assert(!nexigen::logging::concepts::Logger<NoFatalModel>);

struct NoFlushModel { // flush omitted entirely
    void set_level(LogLevel) noexcept {}
    [[nodiscard]] LogLevel level() const noexcept { return LogLevel::Info; }
    template <class... A> void log(LogLevel, detail::format_param_t<A...>, A&&...) noexcept {}
    NX_CONV_5()
    template <class... A> void fatal(detail::format_param_t<A...> f, A&&... a) noexcept {
        log(LogLevel::Fatal, f, std::forward<A>(a)...);
    }
};
// @scenario logging/logger-concept#Missing member rejects the concept
static_assert(!nexigen::logging::concepts::Logger<NoFlushModel>);

struct LevelNonconstModel { // level() loses const
    void set_level(LogLevel) noexcept {}
    [[nodiscard]] LogLevel level() noexcept { return LogLevel::Info; }
    template <class... A> void log(LogLevel, detail::format_param_t<A...>, A&&...) noexcept {}
    NX_CONV_5()
    template <class... A> void fatal(detail::format_param_t<A...> f, A&&... a) noexcept {
        log(LogLevel::Fatal, f, std::forward<A>(a)...);
    }
    [[nodiscard]] Status flush() noexcept { return {}; }
};
static_assert(!nexigen::logging::concepts::Logger<LevelNonconstModel>);

struct LogNotNoexceptModel { // log() loses noexcept
    void set_level(LogLevel) noexcept {}
    [[nodiscard]] LogLevel level() const noexcept { return LogLevel::Info; }
    template <class... A> void log(LogLevel, detail::format_param_t<A...>, A&&...) { ++calls; }
    int calls{0};
    NX_CONV_5()
    template <class... A> void fatal(detail::format_param_t<A...>, A&&...) noexcept {}
    [[nodiscard]] Status flush() noexcept { return {}; }
};
static_assert(!nexigen::logging::concepts::Logger<LogNotNoexceptModel>);

struct LogReturnsStatusModel { // old surface: log() returns Status, not void
    void set_level(LogLevel) noexcept {}
    [[nodiscard]] LogLevel level() const noexcept { return LogLevel::Info; }
    [[nodiscard]] Status log(LogLevel, FormatWithLocation<>) noexcept { return {}; }
    template <class... A> void verbose(detail::format_param_t<A...>, A&&...) noexcept {}
    template <class... A> void debug(detail::format_param_t<A...>, A&&...) noexcept {}
    template <class... A> void info(detail::format_param_t<A...>, A&&...) noexcept {}
    template <class... A> void warning(detail::format_param_t<A...>, A&&...) noexcept {}
    template <class... A> void error(detail::format_param_t<A...>, A&&...) noexcept {}
    template <class... A> void fatal(detail::format_param_t<A...>, A&&...) noexcept {}
    [[nodiscard]] Status flush() noexcept { return {}; }
};
// @scenario logging/logger-concept#Wrong signature rejects the concept
static_assert(!nexigen::logging::concepts::Logger<LogReturnsStatusModel>);

struct InfoNeedsLocationModel { // info() demands an explicit location arg
    void set_level(LogLevel) noexcept {}
    [[nodiscard]] LogLevel level() const noexcept { return LogLevel::Info; }
    template <class... A> void log(LogLevel, detail::format_param_t<A...>, A&&...) noexcept {}
    template <class... A> void verbose(detail::format_param_t<A...>, A&&...) noexcept {}
    template <class... A> void debug(detail::format_param_t<A...>, A&&...) noexcept {}
    template <class... A> void warning(detail::format_param_t<A...>, A&&...) noexcept {}
    template <class... A> void error(detail::format_param_t<A...>, A&&...) noexcept {}
    template <class... A>
    void info(detail::format_param_t<A...> f, std::source_location, A&&... a) noexcept {
        log(LogLevel::Info, f, std::forward<A>(a)...);
    }
    template <class... A> void fatal(detail::format_param_t<A...>, A&&...) noexcept {}
    [[nodiscard]] Status flush() noexcept { return {}; }
};
static_assert(!nexigen::logging::concepts::Logger<InfoNeedsLocationModel>);

#undef NX_CONV_5

/// Call site whose location must be captured through the convenience method.
void drive_location_probe(FullLoggerModel& model, int& line_out) {
    const int call_line = __LINE__ + 2;
    line_out = call_line;
    model.warning("disk low at {}", 7);
}

// --- levels suite (task 2.3 / spec logging/log-level, logging/logger-concept).
void test_levels() {
    detail::LevelControl ctl{};
    NX_CHECK(ctl.level() == LogLevel::Info); // declared default threshold
    ctl.set_level(LogLevel::Warning);
    NX_CHECK(ctl.level() == LogLevel::Warning);
    ctl.set_level(LogLevel::Off);
    NX_CHECK(ctl.level() == LogLevel::Off);
    detail::LevelControl tuned{LogLevel::Debug}; // explicit initial level
    NX_CHECK(tuned.level() == LogLevel::Debug);

    // Runtime naming mirrors the constexpr table (pinned above at compile time).
    NX_CHECK(to_string(LogLevel::Warning) == "warning");
    NX_CHECK(to_string(LogLevel::Off) == "off");

    // Positive fixture exercises the concept surface, incl. literal convenience
    // calls with implicit caller-site capture (spec logger-concept).
    FullLoggerModel model{};
    model.info("hello");
    NX_CHECK(model.last_level == LogLevel::Info);
    NX_CHECK(model.calls == 1);
    model.debug("value {}", 42); // argument pack shape
    NX_CHECK(model.last_level == LogLevel::Debug);
    NX_CHECK(model.calls == 2);
    model.fatal("boom");
    NX_CHECK(model.last_level == LogLevel::Fatal);
    NX_CHECK(model.flush().has_value());
    NX_CHECK(model.level() == LogLevel::Info);
    model.set_level(LogLevel::Error);
    NX_CHECK(model.level() == LogLevel::Error);

    // Convenience location capture: the defaulted source_location resolves at
    // the caller statement, not inside the convenience mixin.
    FullLoggerModel location_model{};
    int warning_line = 0;
    drive_location_probe(location_model, warning_line);
    // @scenario logging/logger-concept#Location comes from the caller
    NX_CHECK(location_model.last_level == LogLevel::Warning);
    NX_CHECK(std::string_view(location_model.last_location.file_name()) ==
             std::string_view(__FILE__));
    NX_CHECK(location_model.last_location.line() == static_cast<std::uint_least32_t>(warning_line));
    NX_CHECK(std::string_view(location_model.last_location.function_name())
                 .find("drive_location_probe") != std::string_view::npos);

    // Explicit log() path still carries the supplied level and call-site location.
    const int explicit_line = __LINE__ + 1;
    location_model.log(LogLevel::Error, "text");
    // @scenario logging/logger-concept#Explicit log path still available
    NX_CHECK(location_model.last_level == LogLevel::Error);
    NX_CHECK(location_model.last_location.line() ==
             static_cast<std::uint_least32_t>(explicit_line));
    NX_CHECK(std::string_view(location_model.last_location.file_name()) ==
             std::string_view(__FILE__));
    NX_CHECK(std::string_view(location_model.last_location.function_name()).find("test_levels") !=
             std::string_view::npos);

    // Relaxed runtime-control smoke (spec: "Reads and writes need no
    // synchronization primitives"): setter alternates two thresholds, reader
    // must only ever observe one of them. TSan must call this race-free.
    // Initial level is one of the two alternates so the reader can never see
    // the untouched default (Info) before the setter's first store.
    detail::LevelControl live{LogLevel::Debug};
    int bad = 0;
    std::jthread setter([&live] {
        for (int i = 0; i < 200'000; ++i) {
            live.set_level((i & 1) == 0 ? LogLevel::Debug : LogLevel::Off);
        }
    });
    std::jthread reader([&live, &bad] {
        for (int i = 0; i < 200'000; ++i) {
            const LogLevel seen = live.level();
            if (seen != LogLevel::Debug && seen != LogLevel::Off) {
                ++bad;
            }
        }
    });
    // @scenario logging/log-level#Reads and writes need no synchronization primitives
    NX_CHECK(bad == 0); // jthread destructors join both threads
    std::printf("levels: relaxed control smoke clean (bad=%d)\n", bad);

    // Composite flush parity (analysis #21): the FIRST member error wins,
    // every member still flushed. Members: OK, InvalidArgument (first),
    // SystemError (second, suppressed in the return) — configured through
    // the by-index accessors (spec logging/composite-logger).
    {
        CompositeLogger<NullLogger, FailFlushLogger, FailFlushLogger> composite{};
        composite.get<1>().code = core::ErrorCode::InvalidArgument;
        composite.get<2>().code = core::ErrorCode::SystemError;
        const core::Status flushed = composite.flush();
        NX_CHECK(!flushed.has_value());
        NX_CHECK(flushed.error() == core::ErrorCode::InvalidArgument);
    }

    // A mismatched replacement type fails to compile; a matching call compiles.
    {
        const std::filesystem::path root =
            std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
        const std::string base = unique_path("format_api_probe");
        const std::string good_source = base + "_good.cpp";
        const std::string bad_source = base + "_bad.cpp";
        const std::string good_log = base + "_good.log";
        const std::string bad_log = base + "_bad.log";
        {
            std::ofstream out(good_source, std::ios::binary | std::ios::trunc);
            out << "#include <nexigen/logging/null_logger.hpp>\n"
                   "void good() {\n"
                   "    nexigen::logging::NullLogger logger{};\n"
                   "    logger.info(\"value {:d}\", 42);\n"
                   "}\n";
        }
        {
            std::ofstream out(bad_source, std::ios::binary | std::ios::trunc);
            out << "#include <nexigen/logging/null_logger.hpp>\n"
                   "#include <string>\n"
                   "void bad() {\n"
                   "    nexigen::logging::NullLogger logger{};\n"
                   "    const std::string value{\"s\"};\n"
                   "    logger.info(\"value {:d}\", value);\n"
                   "}\n";
        }
        const std::string common =
            "c++ -std=c++23 -fno-exceptions -fno-rtti -I'" + (root / "include").string() + "' ";
        NX_CHECK(
            std::system((common + "-fsyntax-only '" + good_source + "' >'" + good_log + "' 2>&1")
                            .c_str()) == 0);
        const int bad_status = std::system(
            (common + "-fsyntax-only '" + bad_source + "' >'" + bad_log + "' 2>&1").c_str());
        // @scenario logging/format-api#Mismatched replacement type is a build error
        NX_CHECK(bad_status != 0);
        std::ifstream in(bad_log, std::ios::binary);
        const std::string error{std::istreambuf_iterator<char>(in),
                                std::istreambuf_iterator<char>()};
        NX_CHECK(error.find("value {:d}") != std::string::npos ||
                 error.find("format") != std::string::npos ||
                 error.find("consteval") != std::string::npos ||
                 error.find("constant expression") != std::string::npos);
        for (const std::string& path : {good_source, bad_source, good_log, bad_log}) {
            static_cast<void>(std::remove(path.c_str()));
        }
    }
}

} // namespace

void suite_levels() {
    run_suite("levels", test_levels);
}
