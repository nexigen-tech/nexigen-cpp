// nexigen latency benchmark — CLI and artifact rows.
//
// Emits the exact header from the spec and one row per scenario. A scenario
// failure aborts the run before the caller's atomic write, so a partial
// artifact is never published (change latency-baseline, design D6/D7).
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include <unistd.h>

#include "clock.hpp"
#include "scenarios.hpp"
#include "stats.hpp"

namespace nexigen::latency {

namespace {

constexpr std::string_view header =
    "# scenario\tmethod\tsamples\tp50_ns\tp99_ns\tp99_9_ns\tmax_ns\trepeats\thost\tcpu\tlast_run";

void print_usage(const char* program) {
    std::fprintf(stderr,
                 "usage: %s [--cpu N] [--samples N] [--repeats N] [--warmup-pct N] "
                 "[--file-dir DIR] [--output PATH]\n"
                 "  --cpu N        CPU to pin to (default: lowest allowed CPU)\n"
                 "  --samples N    measured samples per repeat (default 10000, min 10000)\n"
                 "  --repeats N    repeats per scenario (default 5, min 5)\n"
                 "  --warmup-pct N untimed warmup percent of samples (default 25)\n"
                 "  --file-dir DIR writable directory for file scenarios (default .)\n"
                 "  --output PATH  write the artifact rows to PATH (default stdout)\n",
                 program);
}

[[nodiscard]] bool parse_size(std::string_view text, std::size_t& value) noexcept {
    if (text.empty()) {
        return false;
    }
    std::size_t parsed = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
        return false;
    }
    value = parsed;
    return true;
}

[[nodiscard]] bool parse_percent(std::string_view text, double& fraction) noexcept {
    if (text.empty()) {
        return false;
    }
    double parsed = 0.0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || parsed < 0.0 ||
        parsed > 100.0) {
        return false;
    }
    fraction = parsed / 100.0;
    return true;
}

/// @brief Parse one option/value pair into the run configuration.
/// @return `false` for an unknown option or an invalid value.
[[nodiscard]] bool apply_option(std::string_view option, std::string_view value, RunConfig& config,
                                bool& help) {
    if (option == "--cpu") {
        int cpu = 0;
        if (!parse_cpu(value, cpu)) {
            return false;
        }
        config.cpu = cpu;
        return true;
    }
    if (option == "--samples") {
        return parse_size(value, config.samples);
    }
    if (option == "--repeats") {
        return parse_size(value, config.repeats);
    }
    if (option == "--warmup-pct") {
        return parse_percent(value, config.warmup_fraction);
    }
    if (option == "--file-dir") {
        if (value.empty()) {
            return false;
        }
        config.file_dir = std::string(value);
        return true;
    }
    if (option == "--output") {
        if (value.empty()) {
            return false;
        }
        config.output = std::string(value);
        return true;
    }
    if (option == "--help" || option == "-h") {
        help = true;
        return true;
    }
    return false;
}

[[nodiscard]] bool parse_arguments(int argc, char** argv, RunConfig& config, bool& help) {
    for (int index = 1; index < argc; ++index) {
        const std::string_view option{argv[index]};
        if (option == "--help" || option == "-h") {
            help = true;
            return true;
        }
        if (index + 1 >= argc) {
            return false;
        }
        if (!apply_option(option, std::string_view{argv[index + 1]}, config, help)) {
            return false;
        }
        ++index;
    }
    return config.samples >= 10'000U && config.repeats >= 5U;
}

[[nodiscard]] std::string host_name() {
    char buffer[256]{};
    if (::gethostname(buffer, sizeof(buffer) - 1U) != 0) {
        return "unknown";
    }
    std::string name{buffer};
    for (char& character : name) {
        if (character == '\t' || character == '\n' || character == '\r') {
            character = '_';
        }
    }
    return name;
}

[[nodiscard]] std::string utc_now() {
    const std::time_t now = std::time(nullptr);
    std::tm broken_down{};
    if (::gmtime_r(&now, &broken_down) == nullptr) {
        return "1970-01-01T00:00:00Z";
    }
    char text[32]{};
    if (std::strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%SZ", &broken_down) == 0) {
        return "1970-01-01T00:00:00Z";
    }
    return text;
}

void print_row(std::FILE* out, std::string_view scenario, const RunConfig& config,
               const std::string& host, const ScenarioStats& stats, const std::string& stamp) {
    const std::uint64_t p50 = median_of_repeats(stats.p50);
    const std::uint64_t p99 = median_of_repeats(stats.p99);
    const std::uint64_t p99_9 = median_of_repeats(stats.p99_9);
    const std::uint64_t maximum = median_of_repeats(stats.max);
    std::fprintf(out, "%s\t%s\t%zu\t%llu\t%llu\t%llu\t%llu\t%zu\t%s\t%d\t%s\n",
                 std::string(scenario).c_str(), std::string(method_revision).c_str(),
                 config.samples, static_cast<unsigned long long>(p50),
                 static_cast<unsigned long long>(p99), static_cast<unsigned long long>(p99_9),
                 static_cast<unsigned long long>(maximum), config.repeats, host.c_str(), config.cpu,
                 stamp.c_str());
}

/// @brief Emit the artifact header and one row per scenario.
///
/// @return 0 when every row was written; 2 when a scenario failed (the caller
///         removes the partial artifact).
[[nodiscard]] int emit_rows(const RunConfig& config, std::FILE* out) {
    const std::string host = host_name();
    std::fprintf(out, "%.*s\n", static_cast<int>(header.size()), header.data());
    for (const ScenarioEntry& entry : scenario_entries()) {
        ScenarioStats stats;
        const ScenarioOutcome outcome = entry.run(config, stats);
        if (!outcome.ok) {
            std::fprintf(stderr, "latency: %s: %s\n", std::string(entry.name).c_str(),
                         outcome.error.c_str());
            return 2;
        }
        if (stats.p50.empty()) {
            std::fprintf(stderr, "latency: %s: produced no repeats\n",
                         std::string(entry.name).c_str());
            return 2;
        }
        print_row(out, entry.name, config, host, stats, utc_now());
    }
    return 0;
}

/// @brief Pin the measuring thread; returns 0 on success, 3 on a refused pin.
[[nodiscard]] int pin_thread(RunConfig& config) {
    int pinned_cpu = -1;
    const std::optional<int> requested =
        config.cpu >= 0 ? std::optional<int>{config.cpu} : std::nullopt;
    const std::string error = pin_current_thread(requested, pinned_cpu);
    if (!error.empty()) {
        std::fprintf(stderr, "latency: affinity: %s\n", error.c_str());
        return 3;
    }
    config.cpu = pinned_cpu;
    return 0;
}

} // namespace

} // namespace nexigen::latency

int main(int argc, char** argv) {
    using namespace nexigen::latency;
    RunConfig config;
    config.file_dir = ".";
    bool help = false;
    if (!parse_arguments(argc, argv, config, help)) {
        print_usage(argv[0]);
        return 2;
    }
    if (help) {
        print_usage(argv[0]);
        return 0;
    }
    if (!verify_clock()) {
        std::fprintf(stderr, "latency: CLOCK_MONOTONIC_RAW is not readable\n");
        return 3;
    }
    if (const int pin = pin_thread(config); pin != 0) {
        return pin;
    }

    std::FILE* out = stdout;
    if (!config.output.empty()) {
        out = std::fopen(config.output.c_str(), "w");
        if (out == nullptr) {
            std::perror("latency: cannot open the artifact");
            return 2;
        }
    }
    const int result = emit_rows(config, out);
    if (out != stdout) {
        const bool closed = std::fclose(out) == 0;
        if (result != 0) {
            static_cast<void>(std::remove(config.output.c_str()));
            return result;
        }
        if (!closed) {
            std::perror("latency: cannot close the artifact");
            return 2;
        }
    }
    return result;
}
