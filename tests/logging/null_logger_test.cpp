// Split from logging_test.cpp: nexigen::logging NullLogger compile-away contract.

#include "logging_test_support.hpp"

namespace {

// --- concept pins (task 6.1/6.2 / spec logging/logger-concept: published
// loggers are compile-time conformant on the variadic void surface).
// @scenario logging/logger-concept#Published loggers are pinned
// @scenario logging/null-logger#NullLogger satisfies the concept
static_assert(nexigen::logging::concepts::Logger<NullLogger>);
static_assert(nexigen::logging::concepts::Logger<ConsoleLogger<>>);
static_assert(nexigen::logging::concepts::Logger<ConsoleLogger<32, 128>>);
static_assert(nexigen::logging::concepts::Logger<FileLogger<>>);
static_assert(nexigen::logging::concepts::Logger<FileLogger<64, 128>>);
static_assert(ConsoleLogger<>::capacity() == 128); // per-shard default (design D6)
static_assert(FileLogger<>::capacity() == 128);
static_assert(ConsoleLogger<>::max_threads() == 32);
static_assert(FileLogger<64, 128, 4>::max_threads() == 4);

// Literal call shapes compile on real loggers too (spec format-api): the
// requires-expression proves conversion from a literal via the consteval
// constructor WITHOUT evaluating the call itself.
// @scenario logging/format-api#Implicit construction from a literal with arguments
static_assert(requires(ConsoleLogger<32, 64> cl) {
    { cl.info("plain") } noexcept -> std::same_as<void>;
    {
        cl.debug("Прямой вызов метода debug. Давление: {:.4f}", 0.0025)
    } noexcept -> std::same_as<void>;
    { cl.log(LogLevel::Error, "Level is {}", LogLevel::Warning) } noexcept -> std::same_as<void>;
});

// --- composite pins (task 7.1 / spec logging/composite-logger): the fan-out
// satisfies the contract — including the empty pack and nested composites.
static_assert(nexigen::logging::concepts::Logger<CompositeLogger<>>);
static_assert(nexigen::logging::concepts::Logger<CompositeLogger<NullLogger>>);
static_assert(nexigen::logging::concepts::Logger<CompositeLogger<ConsoleLogger<>, FileLogger<>>>);
static_assert(
    nexigen::logging::concepts::Logger<
        CompositeLogger<CompositeLogger<NullLogger, ConsoleLogger<64, 128>>, FileLogger<64, 128>>>);

// --- null logger suite (task 6.2 / spec logging/null-logger).
void test_null_logger() {
    NullLogger logger{};
    // Every call completes silently at every level, including Fatal with
    // argument packs, and flush is trivially complete.
    logger.verbose("v");
    logger.debug("d");
    logger.info("i");
    logger.warning("w");
    logger.error("e");
    logger.fatal("f");
    logger.info("packed {}", 42);
    logger.log(LogLevel::Fatal, "explicit");
    NX_CHECK(logger.flush().has_value());
    // @scenario logging/null-logger#All null diagnostics are empty
    NX_CHECK(logger.skipped_records() == 0U);
    NX_CHECK(logger.flush_diagnostic().empty());
    NX_CHECK(logger.startup_diagnostic().empty());

    // Level control still honored (stored/reported; behavior is uniform no-op).
    NX_CHECK(logger.level() == LogLevel::Info);
    logger.set_level(LogLevel::Warning);
    // @scenario logging/null-logger#Level control is still honored
    NX_CHECK(logger.level() == LogLevel::Warning);
    // @scenario logging/null-logger#Dump names the threshold
    NX_CHECK(logger.to_string().find("warning") != std::string::npos);
    logger.set_level(LogLevel::Off);
    NX_CHECK(logger.level() == LogLevel::Off);
    logger.info("no output anywhere either way");

    // Diagnostic dump names the stored threshold (spec null-logger to_string).
    NX_CHECK(logger.to_string().find("off") != std::string::npos);
    NX_CHECK(to_string(logger) == logger.to_string());
    logger.set_level(LogLevel::Info);

    // Arithmetic identity for the objdump check (loop ran, nothing else).
    NX_CHECK(null_loop(1000) == 499'500);

    // The generated code at -O2 has no surviving call or NullLogger symbol.
    {
        const std::filesystem::path root =
            std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
        const std::string base = unique_path("null_logger_probe");
        const std::string source = base + ".cpp";
        const std::string assembly = base + ".s";
        {
            std::ofstream out(source, std::ios::binary | std::ios::trunc);
            out << "#include <nexigen/logging/null_logger.hpp>\n"
                   "int null_probe(int iterations) noexcept {\n"
                   "    nexigen::logging::NullLogger logger{};\n"
                   "    int acc = 0;\n"
                   "    for (int i = 0; i < iterations; ++i) {\n"
                   "        acc += i;\n"
                   "        logger.info(\"tick {}\", i);\n"
                   "    }\n"
                   "    return acc;\n"
                   "}\n";
        }
        const std::string command = "c++ -std=c++23 -O2 -fno-exceptions -fno-rtti -S -I'" +
                                    (root / "include").string() + "' '" + source + "' -o '" +
                                    assembly + "' >/dev/null 2>&1";
        NX_CHECK(std::system(command.c_str()) == 0);
        std::ifstream in(assembly, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in),
                               std::istreambuf_iterator<char>()};
        // @scenario logging/null-logger#Optimized loop leaves no logging residue
        NX_CHECK(text.find("null_probe") != std::string::npos);
        NX_CHECK(text.find("\tcall") == std::string::npos);
        NX_CHECK(text.find("NullLogger") == std::string::npos);
        static_cast<void>(std::remove(source.c_str()));
        static_cast<void>(std::remove(assembly.c_str()));
    }

    // No stream output is observable for any level, including Fatal with
    // argument packs, and flush still succeeds.
    {
        int pipe_fds[2]{};
        NX_CHECK(::pipe(pipe_fds) == 0);
        const int saved_out = ::dup(STDOUT_FILENO);
        const int saved_err = ::dup(STDERR_FILENO);
        NX_CHECK(saved_out >= 0 && saved_err >= 0);
        NX_CHECK(::dup2(pipe_fds[1], STDOUT_FILENO) == STDOUT_FILENO);
        NX_CHECK(::dup2(pipe_fds[1], STDERR_FILENO) == STDERR_FILENO);
        ::close(pipe_fds[1]);
        NullLogger silent{};
        silent.verbose("v {}", 1);
        silent.debug("d {}", 2);
        silent.info("i {}", 3);
        silent.warning("w {}", 4);
        silent.error("e {}", 5);
        silent.fatal("f {}", 6);
        silent.log(LogLevel::Fatal, "explicit {}", 7);
        NX_CHECK(silent.flush().has_value());
        NX_CHECK(::dup2(saved_out, STDOUT_FILENO) == STDOUT_FILENO);
        NX_CHECK(::dup2(saved_err, STDERR_FILENO) == STDERR_FILENO);
        ::close(saved_out);
        ::close(saved_err);
        char bytes[16]{};
        const ssize_t n = ::read(pipe_fds[0], bytes, sizeof bytes);
        ::close(pipe_fds[0]);
        // @scenario logging/null-logger#Every call succeeds silently
        NX_CHECK(n == 0);
    }
}

} // namespace

// Compile-away proof helper (declared in logging_test_support.hpp): plain
// sum-of-ints loop plus NullLogger::info calls WITH an argument pack — at -O3
// only the accumulation survives (spec logging/null-logger "Optimized loop
// leaves no logging residue").
int null_loop(int iterations) noexcept {
    NullLogger n{};
    int acc = 0;
    for (int i = 0; i < iterations; ++i) {
        acc += i;
        n.info("tick {}", i);
    }
    return acc;
}

void suite_null_logger() {
    run_suite("null_logger", test_null_logger);
}
