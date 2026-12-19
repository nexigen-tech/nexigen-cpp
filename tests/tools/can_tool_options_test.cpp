// Parser contract for the CAN tool options (change canmon-decode, task 2.1;
// change coverage-viewer-tiers, task 4.1): every option, monitor filter,
// virtual flag and config/EDS rejection branch is exercised without a bus.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/tools/can/can_tool_options.hpp>

namespace can = nexigen::tools::can;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

can::CanToolOptions parse(const std::vector<const char*>& args, bool allow_decode) {
    auto parsed = can::parse_tool_options(static_cast<int>(args.size()), args.data(), allow_decode);
    NX_CHECK(parsed.has_value());
    return parsed.has_value() ? *parsed : can::CanToolOptions{};
}

void expect_error(const std::vector<const char*>& args, bool allow_decode = false) {
    NX_CHECK(!can::parse_tool_options(static_cast<int>(args.size()), args.data(), allow_decode)
                  .has_value());
}

void expect_error_with_null_value(bool allow_decode = false) {
    const char* args[] = {"can-test", "--app-id", nullptr};
    NX_CHECK(!can::parse_tool_options(3, args, allow_decode).has_value());
}

std::vector<const char*> base_args() {
    return {"canmon-test", "--app-id", "X", "--channel", "can0=vcan0"};
}

std::string temp_path(std::string_view tag) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    return (std::filesystem::temp_directory_path() /
            ("nexigen-can-tool-options-" + std::to_string(stamp) + "-" + std::string(tag) +
             ".json"))
        .string();
}

std::string write_temp(std::string_view tag, std::string_view text) {
    const std::string path = temp_path(tag);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    return path;
}

void test_alias_and_identity_options() {
    const auto args = [] {
        std::vector<const char*> value{"can-test",   "-ai",    "APP",       "-an",       "name",
                                       "--embedded", "--json", "--channel", "can0=vcan0"};
        return value;
    }();
    const auto options = parse(args, false);
    NX_CHECK(options.app_id == "APP");
    NX_CHECK(options.app_name == "name");
    NX_CHECK(options.embedded);
    NX_CHECK(options.json);
    NX_CHECK(!can::can_tool_usage().empty());
}

void test_backend_validation() {
    {
        auto args = base_args();
        args.push_back("--backend");
        args.push_back("virtual");
        const auto options = parse(args, false);
        NX_CHECK(options.backend == "virtual");
    }
    {
        auto args = base_args();
        args.push_back("--backend");
        args.push_back("hardware");
        const auto options = parse(args, false);
        NX_CHECK(options.backend == "hardware");
    }
    {
        auto args = base_args();
        args.push_back("--backend");
        args.push_back("bogus");
        expect_error(args);
    }
}

void test_channel_syntax_and_validation() {
    {
        auto args = base_args();
        args.push_back("--channel");
        args.push_back("missing_equals");
        expect_error(args);
    }
    {
        auto args = base_args();
        args.push_back("--channel");
        args.push_back("=driver");
        expect_error(args);
    }
    {
        auto args = base_args();
        args.push_back("--channel");
        args.push_back("can1=");
        expect_error(args);
    }
    {
        auto args = base_args();
        args.push_back("--channel");
        args.push_back("BadName=vcan1");
        expect_error(args);
    }
}

void test_missing_values_and_unknown_options() {
    {
        const char* args[] = {"can-test", "--app-id"};
        expect_error(std::vector<const char*>{args, args + 2});
    }
    expect_error_with_null_value();
    {
        auto args = base_args();
        args.push_back("--unknown-flag");
        expect_error(args);
    }
    {
        auto args = base_args();
        args.push_back("--help");
        const auto options = parse(args, false);
        NX_CHECK(options.help);
    }
    {
        const char* args[] = {"can-test", "-h"};
        const auto options = parse(std::vector<const char*>{args, args + 2}, false);
        NX_CHECK(options.help);
    }
    {
        auto args = base_args();
        args.push_back("--eds");
        args.push_back("can0:5:a.eds");
        expect_error(args, false);
    }
    {
        auto args = base_args();
        args.push_back("--decode");
        expect_error(args, false);
    }
}

void test_monitor_options() {
    auto args = base_args();
    args.push_back("--filter-channel");
    args.push_back("can0");
    args.push_back("--filter-kind");
    args.push_back("2");
    args.push_back("--filter-origin");
    args.push_back("rx");
    args.push_back("--filter-id");
    args.push_back("0x123");
    args.push_back("--errors-only");
    args.push_back("--decode");
    const auto options = parse(args, true);
    NX_CHECK(options.filter_channel == "can0");
    NX_CHECK(options.filter_kind == "2");
    NX_CHECK(options.filter_origin == "rx");
    NX_CHECK(options.has_filter_id);
    NX_CHECK(options.filter_id == 0x123U);
    NX_CHECK(options.errors_only);
    NX_CHECK(options.decode);
}

void test_virtual_flags() {
    auto args = base_args();
    for (const char* flag :
         {"--external", "--inject-errors", "--inject-overload", "--inject-bus-off",
          "--inject-warning", "--inject-passive", "--inject-drop", "--inject-duplicate",
          "--inject-reorder", "--inject-burst"}) {
        args.push_back(flag);
    }
    args.push_back("--seed");
    args.push_back("42");
    args.push_back("--duration-ms");
    args.push_back("100");
    args.push_back("--latency-ns");
    args.push_back("50");
    args.push_back("--jitter-ns");
    args.push_back("10");
    const auto options = parse(args, false);
    NX_CHECK(options.external);
    NX_CHECK(options.inject_errors);
    NX_CHECK(options.inject_overload);
    NX_CHECK(options.inject_bus_off);
    NX_CHECK(options.inject_warning);
    NX_CHECK(options.inject_passive);
    NX_CHECK(options.inject_drop);
    NX_CHECK(options.inject_duplicate);
    NX_CHECK(options.inject_reorder);
    NX_CHECK(options.inject_burst);
    NX_CHECK(options.has_seed);
    NX_CHECK(options.seed == 42U);
    NX_CHECK(options.duration_ms == 100U);
    NX_CHECK(options.latency_ns == 50U);
    NX_CHECK(options.jitter_ns == 10U);
}

void test_config_errors() {
    {
        const std::string missing = temp_path("missing");
        auto args = base_args();
        args.push_back("--config");
        args.push_back(missing.c_str());
        expect_error(args);
    }
    const std::string malformed = write_temp("malformed", "{not json");
    const std::string array = write_temp("array", "[1,2]");
    const std::string no_channels = write_temp("no_channels", "{\"channels\": 1}");
    const std::string invalid_channel = write_temp("invalid_channel", "{\"channels\": [{}]}");
    const std::string valid =
        write_temp("valid", "{\"channels\":[{\"name\":\"can2\",\"driver_channel\":\"vcan2\","
                            "\"channel_id\":2,\"bit_rate\":500000}]}");
    {
        auto args = base_args();
        args.push_back("--config");
        args.push_back(malformed.c_str());
        expect_error(args);
    }
    {
        auto args = base_args();
        args.push_back("--config");
        args.push_back(array.c_str());
        expect_error(args);
    }
    {
        auto args = base_args();
        args.push_back("--config");
        args.push_back(no_channels.c_str());
        expect_error(args);
    }
    {
        auto args = base_args();
        args.push_back("--config");
        args.push_back(invalid_channel.c_str());
        expect_error(args);
    }
    {
        const std::vector<const char*> args{"can-test", "--app-id", "X", "--config", valid.c_str()};
        const auto options = parse(args, false);
        NX_CHECK(options.channels.size() == 1U);
        if (!options.channels.empty()) {
            NX_CHECK(options.channels[0].name == "can2");
        }
    }
    std::remove(malformed.c_str());
    std::remove(array.c_str());
    std::remove(no_channels.c_str());
    std::remove(invalid_channel.c_str());
    std::remove(valid.c_str());
}

void test_required_and_duplicate_checks() {
    {
        const char* args[] = {"can-test", "--channel", "can0=vcan0"};
        expect_error(std::vector<const char*>{args, args + 3});
    }
    {
        const char* args[] = {"can-test", "--app-id", "X"};
        expect_error(std::vector<const char*>{args, args + 3});
    }
    {
        auto args = base_args();
        args.push_back("--channel");
        args.push_back("can0=vcan1");
        expect_error(args);
    }
    {
        auto args = base_args();
        std::vector<std::string> specs;
        specs.reserve(16);
        for (int index = 1; index <= 16; ++index) {
            specs.push_back("can" + std::to_string(index) + "=vcan" + std::to_string(index));
        }
        for (const auto& spec : specs) {
            args.push_back("--channel");
            args.push_back(spec.c_str());
        }
        expect_error(args);
    }
}

} // namespace

int main() {
    {
        auto args = base_args();
        args.push_back("--decode");
        args.push_back("--eds");
        args.push_back("can0:5:/tmp/node5.eds");
        const auto options = parse(args, true);
        NX_CHECK(options.decode);
        NX_CHECK(options.eds.size() == 1U);
        if (!options.eds.empty()) {
            NX_CHECK(options.eds[0].channel == "can0");
            NX_CHECK(options.eds[0].node == 5U);
            NX_CHECK(options.eds[0].path == "/tmp/node5.eds");
            NX_CHECK(!options.eds[0].to_string().empty());
        }
    }
    {
        auto args = base_args();
        args.push_back("--eds");
        args.push_back("can0:5:a.eds");
        args.push_back("--eds");
        args.push_back("can1:7:b.eds");
        const auto options = parse(args, true);
        NX_CHECK(!options.decode);
        NX_CHECK(options.eds.size() == 2U);
    }
    {
        auto args = base_args();
        const auto options = parse(args, true);
        NX_CHECK(!options.decode);
        NX_CHECK(options.eds.empty());
    }
    {
        auto args = base_args();
        args.push_back("--decode");
        NX_CHECK(!can::parse_tool_options(static_cast<int>(args.size()), args.data(), false)
                      .has_value());
    }
    {
        auto args = base_args();
        args.push_back("--eds");
        args.push_back("can0:5:a.eds");
        NX_CHECK(!can::parse_tool_options(static_cast<int>(args.size()), args.data(), false)
                      .has_value());
    }
    for (const char* malformed : {"can0", "can0:5", ":5:a.eds", "can0::a.eds", "can0:x:a.eds"}) {
        auto args = base_args();
        args.push_back("--eds");
        args.push_back(malformed);
        NX_CHECK(
            !can::parse_tool_options(static_cast<int>(args.size()), args.data(), true).has_value());
    }
    {
        // Range validation is the monitor's startup job, not the parser's.
        auto args = base_args();
        args.push_back("--eds");
        args.push_back("can0:0:zero.eds");
        args.push_back("--eds");
        args.push_back("can0:200:big.eds");
        const auto options = parse(args, true);
        NX_CHECK(options.eds.size() == 2U);
        if (options.eds.size() == 2U) {
            NX_CHECK(options.eds[0].node == 0U);
            NX_CHECK(options.eds[1].node == 200U);
        }
    }
    test_alias_and_identity_options();
    test_backend_validation();
    test_channel_syntax_and_validation();
    test_missing_values_and_unknown_options();
    test_monitor_options();
    test_virtual_flags();
    test_config_errors();
    test_required_and_duplicate_checks();

    std::printf("can_tool_options: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
