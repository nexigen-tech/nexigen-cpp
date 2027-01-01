// Parser contract for the CAN tool options (change canmon-decode, task 2.1;
// change coverage-viewer-tiers, task 4.1): every option, monitor filter,
// virtual flag and config/EDS rejection branch is exercised without a bus.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/tools/can/can_tool_options.hpp>
#include <nexigen/tools/can/eds_binding.hpp>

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

std::filesystem::path repo_root() {
    return std::filesystem::absolute(std::filesystem::path(__FILE__))
        .parent_path()
        .parent_path()
        .parent_path();
}

std::string read_repo_file(const char* relative) {
    std::ifstream in(repo_root() / relative, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

bool text_contains(std::string_view text, std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
}

bool has_data_rows(std::string_view text) {
    std::istringstream in{std::string(text)};
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.front() != '#') {
            return true;
        }
    }
    return false;
}

// @scenario tools/can-support#New headers and namespace resolve
void test_new_headers_and_namespace() {
    const auto root = repo_root();
    NX_CHECK(std::filesystem::is_regular_file(
        root / "tools/can-support/include/nexigen/tools/can/can_tool_options.hpp"));
    NX_CHECK(std::filesystem::is_regular_file(
        root / "tools/can-support/include/nexigen/tools/can/can_client.hpp"));
    NX_CHECK(std::filesystem::is_regular_file(
        root / "tools/can-support/include/nexigen/tools/can/eds_binding.hpp"));
    NX_CHECK(!std::filesystem::exists(root / "include/nexigen/hw/can/can_tool_options.hpp"));
    NX_CHECK(!std::filesystem::exists(root / "include/nexigen/hw/can/eds_binding.hpp"));
    NX_CHECK(!std::filesystem::exists(root / "include/nexigen/hw/can/com/can_client.hpp"));
    const std::string cmake = read_repo_file("tools/can-support/CMakeLists.txt");
    NX_CHECK(text_contains(cmake, "$<BUILD_INTERFACE:"));
    NX_CHECK(!text_contains(cmake, "INSTALL_INTERFACE"));
    NX_CHECK(!text_contains(cmake, "install("));
    const can::CanToolOptions options{};
    can::EdsBinding binding{};
    binding.channel = "can0";
    binding.node = 5U;
    binding.path = "/tmp/node5.eds";
    NX_CHECK(options.channels.empty() && options.eds.empty());
    NX_CHECK(binding.channel == "can0" && binding.node == 5U && binding.path == "/tmp/node5.eds");
    NX_CHECK(!can::to_string(binding).empty() && can::to_string(binding) == binding.to_string());
}

// @scenario tools/can-support#Support target owns the tool-only sources
void test_support_target_sources() {
    const std::string cmake = read_repo_file("tools/can-support/CMakeLists.txt");
    NX_CHECK(text_contains(cmake, "add_library(nexigen_can_tool_support STATIC"));
    NX_CHECK(text_contains(cmake, "src/can_tool_options.cpp"));
    NX_CHECK(text_contains(cmake, "src/eds_binding.cpp"));
    NX_CHECK(text_contains(cmake, "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"));
    NX_CHECK(text_contains(cmake, "nexigen_core nexigen_hw_can nexigen_wire"));
    NX_CHECK(text_contains(cmake, "if(NEXIGEN_ENABLE_COM)"));
    NX_CHECK(text_contains(cmake, "nexigen_app nexigen_com nexigen_hw_can_com"));
}

// @scenario tools/can-support#Link graph and layering accept rank 3
void test_link_and_rank_metadata() {
    const std::string layering = read_repo_file("cmake/layering.tsv");
    NX_CHECK(text_contains(layering, "\nhw\t3\t"));
    NX_CHECK(!has_data_rows(read_repo_file("cmake/layering-baseline.tsv")));
    NX_CHECK(!has_data_rows(read_repo_file("cmake/link-graph-baseline.tsv")));
    const std::string com_cmake = read_repo_file("src/hw/can/com/CMakeLists.txt");
    NX_CHECK(text_contains(com_cmake, "nexigen_hw_can nexigen_com nexigen_chrono"));
    NX_CHECK(!text_contains(com_cmake, "nexigen_app"));
    NX_CHECK(text_contains(read_repo_file("cmake/link-targets.tsv"),
                           "nexigen_hw_can_com\thw\tsecondary"));
}

// @scenario tools/can-support#COM-free and COM configurations build the support layer
void test_com_free_and_com_build_wiring() {
    const std::string root_cmake = read_repo_file("CMakeLists.txt");
    const std::size_t support = root_cmake.find("add_subdirectory(tools/can-support)");
    const std::size_t tests = root_cmake.find("add_subdirectory(tests)");
    const std::size_t tools = root_cmake.find("add_subdirectory(tools)");
    NX_CHECK(support != std::string::npos && tests != std::string::npos &&
             tools != std::string::npos && support < tests && support < tools);
    const std::string tests_cmake = read_repo_file("tests/CMakeLists.txt");
    NX_CHECK(text_contains(
        tests_cmake,
        "add_executable(nexigen_can_tool_options_tests tools/can_tool_options_test.cpp)"));
    NX_CHECK(text_contains(
        tests_cmake,
        "target_link_libraries(nexigen_can_tool_options_tests PRIVATE nexigen_can_tool_support)"));
    NX_CHECK(text_contains(tests_cmake,
                           "add_executable(nexigen_can_client_tests tools/can_client_test.cpp)"));
    NX_CHECK(text_contains(
        tests_cmake,
        "target_link_libraries(nexigen_can_client_tests PRIVATE nexigen_can_tool_support "
        "nexigen_hw_can_com Threads::Threads)"));
    const std::string tools_cmake = read_repo_file("tools/CMakeLists.txt");
    for (const char* target : {"nexigen-canrx", "nexigen-cantx", "nexigen-canmon",
                               "nexigen-canvbus", "nexigen-canrx-hw", "nexigen-cantx-hw"}) {
        const std::string prefix =
            std::string{"target_link_libraries("} + target + " PRIVATE nexigen_can_tool_support";
        NX_CHECK(text_contains(tools_cmake, prefix));
    }
}

// @scenario tools/can-support#Moved tests and traceability stay green
void test_moved_tests_and_traceability() {
    const auto root = repo_root();
    NX_CHECK(std::filesystem::is_regular_file(root / "tests/tools/can_tool_options_test.cpp"));
    NX_CHECK(std::filesystem::is_regular_file(root / "tests/tools/can_client_test.cpp"));
    NX_CHECK(!std::filesystem::exists(root / "tests/hw/can/can_tool_options_test.cpp"));
    NX_CHECK(!std::filesystem::exists(root / "tests/hw/can/can_client_test.cpp"));
    const std::string tests_cmake = read_repo_file("tests/CMakeLists.txt");
    NX_CHECK(!text_contains(tests_cmake, "hw/can/can_tool_options_test.cpp"));
    NX_CHECK(!text_contains(tests_cmake, "hw/can/can_client_test.cpp"));
    NX_CHECK(text_contains(tests_cmake, "add_test(NAME nexigen_can_tool_options_tests "
                                        "COMMAND nexigen_can_tool_options_tests)"));
    NX_CHECK(text_contains(tests_cmake, "add_test(NAME nexigen_can_client_tests "
                                        "COMMAND nexigen_can_client_tests)"));
    const std::string traceability = read_repo_file("quality/traceability.tsv");
    std::string row{};
    std::istringstream lines{traceability};
    std::string line{};
    while (std::getline(lines, line)) {
        if (line.rfind("tools/can-support\t", 0) == 0) {
            row = line;
            break;
        }
    }
    NX_CHECK(!row.empty());
    for (const char* owner : {"nexigen_can_tool_options_tests", "nexigen_can_client_tests",
                              "nexigen_can_client_header_cost", "nexigen_can_tool_cli",
                              "nexigen_can_tool_common_tests", "can_virtual_e2e"}) {
        NX_CHECK(text_contains(row, owner));
    }
    NX_CHECK(!text_contains(traceability, "nexigen_hw_can_client_tests"));
}

// @scenario tools/can-support#Quality metadata matches the reduced surface
void test_quality_metadata_follow_move() {
    NX_CHECK(!text_contains(read_repo_file("cmake/header-closure-budget.tsv"),
                            "hw/can/com/can_client.hpp"));
    const std::string app_spec = read_repo_file("openspec/specs/app/compile-surface/spec.md");
    NX_CHECK(!text_contains(app_spec, "`hw/can/com/can_client.hpp` is at most 80"));
    NX_CHECK(!text_contains(app_spec, "#include <nexigen/hw/can/com/can_client.hpp>"));
    const std::string configure_com =
        read_repo_file("tests/quality/fixtures/configure-baseline-com.tsv");
    NX_CHECK(text_contains(configure_com, "src/can_tool_options.cpp,src/eds_binding.cpp"));
    NX_CHECK(text_contains(
        configure_com,
        "nexigen_core,nexigen_hw_can,nexigen_wire,nexigen_app,nexigen_com,nexigen_hw_can_com"));
    NX_CHECK(!text_contains(configure_com, "hw/can/com/can_client.hpp"));
    const std::string configure_nocom =
        read_repo_file("tests/quality/fixtures/configure-baseline-nocom.tsv");
    NX_CHECK(text_contains(configure_nocom, "src/can_tool_options.cpp,src/eds_binding.cpp"));
    NX_CHECK(text_contains(configure_nocom, "nexigen_core,nexigen_hw_can,nexigen_wire"));
    const std::string tidy = read_repo_file("cmake/tidy-baseline.tsv");
    NX_CHECK(text_contains(tidy, "tests/tools/can_client_test.cpp"));
    NX_CHECK(!text_contains(tidy, "tests/hw/can/can_client_test.cpp"));
}

// @scenario tools/can-support#Backlog and changelog close the follow-up
void test_backlog_and_changelog_close_followup() {
    NX_CHECK(text_contains(read_repo_file("TODO.md"), "- [x] `can-client-to-tools`"));
    const std::string issue = read_repo_file(
        ".scratch/wire-module-followups/issues/02-can-client-options-eds-to-tools.md");
    NX_CHECK(text_contains(issue, "Status: done"));
    NX_CHECK(text_contains(issue, "can-client-to-tools"));
    const std::string changelog = read_repo_file("CHANGELOG.md");
    NX_CHECK(text_contains(changelog, "can-client-to-tools"));
    NX_CHECK(text_contains(changelog, "CAN tool support moved to tool-only"));
    NX_CHECK(text_contains(changelog, "namespace `nexigen::tools::can`"));
    NX_CHECK(text_contains(changelog, "source-breaking include path and namespace move"));
    const std::string adr = read_repo_file("docs/adr/0044-can-tool-support.md");
    NX_CHECK(text_contains(adr, "nexigen::tools::can"));
    NX_CHECK(text_contains(adr, "source-breaking"));
    const std::string app_spec = read_repo_file("openspec/specs/app/compile-surface/spec.md");
    NX_CHECK(!text_contains(app_spec, "`hw/can/com/can_client.hpp` is at most 80"));
    NX_CHECK(!text_contains(app_spec, "#include <nexigen/hw/can/com/can_client.hpp>"));
}

std::string included_module(const std::string& line) {
    const std::size_t hash = line.find_first_not_of(" \t");
    if (hash == std::string::npos || line.compare(hash, 2U, "//") == 0) {
        return {};
    }
    const std::size_t include = line.find("#include <nexigen/");
    if (include == std::string::npos) {
        return {};
    }
    const std::size_t first = include + std::string("#include <nexigen/").size();
    const std::size_t slash = line.find('/', first);
    if (slash == std::string::npos) {
        return {};
    }
    return line.substr(first, slash - first);
}

std::set<std::string> repo_modules(const std::filesystem::path& include_root) {
    std::set<std::string> modules;
    for (const auto& entry : std::filesystem::directory_iterator(include_root)) {
        if (entry.is_directory()) {
            modules.insert(entry.path().filename().string());
        }
    }
    return modules;
}

std::set<std::pair<std::string, std::string>>
direct_module_edges(const std::filesystem::path& include_root,
                    const std::set<std::string>& modules) {
    std::set<std::pair<std::string, std::string>> edges;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(include_root)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".hpp") {
            continue;
        }
        const std::string relative = entry.path().lexically_relative(include_root).generic_string();
        const std::string owner = relative.substr(0U, relative.find('/'));
        std::ifstream input(entry.path(), std::ios::binary);
        std::string line;
        while (std::getline(input, line)) {
            const std::string target = included_module(line);
            if (target != owner && modules.count(target) != 0U) {
                edges.emplace(owner, target);
            }
        }
    }
    return edges;
}

std::set<std::string> dependencies_of(const std::set<std::pair<std::string, std::string>>& edges,
                                      const std::string& module) {
    std::set<std::string> dependencies;
    for (const auto& [from, to] : edges) {
        if (from == module) {
            dependencies.insert(to);
        }
    }
    return dependencies;
}

template <class Predicate>
std::size_t count_entries(const std::filesystem::path& directory, Predicate predicate) {
    std::size_t count = 0U;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(directory)) {
        if (predicate(entry)) {
            ++count;
        }
    }
    return count;
}

std::size_t count_immediate_directories(const std::filesystem::path& directory) {
    std::size_t count = 0U;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        if (entry.is_directory()) {
            ++count;
        }
    }
    return count;
}

std::size_t count_adrs(const std::filesystem::path& directory) {
    std::size_t count = 0U;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        const std::string name = entry.path().filename().string();
        if (entry.is_regular_file() && name.size() > 7U && name.ends_with(".md") &&
            name[0] >= '0' && name[0] <= '9' && name[1] >= '0' && name[1] <= '9' &&
            name[2] >= '0' && name[2] <= '9' && name[3] >= '0' && name[3] <= '9') {
            ++count;
        }
    }
    return count;
}

bool run_repo_gate(const std::filesystem::path& root, const char* script) {
    const std::string quote = "'";
    const std::string command = "python3 " + quote + root.string() + "/" + script + quote +
                                " --root " + quote + root.string() + quote + " >/dev/null 2>&1";
    return std::system(command.c_str()) == 0;
}

void test_public_surface_and_graph_facts() {
    const auto root = repo_root();
    const std::string budget = read_repo_file("quality/build-budget.tsv");
    const std::string architecture = read_repo_file("docs/architecture.md");
    const std::string tool_cmake = read_repo_file("tools/can-support/CMakeLists.txt");

    // @scenario tools/can-support#Tool support is not installed public surface
    NX_CHECK(text_contains(budget, "public_headers\t480\t480"));
    NX_CHECK(text_contains(architecture, "| `headers_total` | 534 |"));
    NX_CHECK(text_contains(architecture, "| `headers_public` | 480 |"));
    NX_CHECK(text_contains(architecture, "| `headers_detail` | 54 |"));
    NX_CHECK(
        text_contains(architecture, "| R3 | `nexigen::hw` | `nexigen_hw_can` | STATIC | 13 |"));
    NX_CHECK(!text_contains(tool_cmake, "install("));
    NX_CHECK(!std::filesystem::exists(root / "include/nexigen/tools/can"));

    const auto include_root = root / "include" / "nexigen";
    const auto modules = repo_modules(include_root);
    const auto edges = direct_module_edges(include_root, modules);
    const auto hw_dependencies = dependencies_of(edges, "hw");
    // @scenario tools/can-support#Include graph drops hw to app
    NX_CHECK(!edges.count({"hw", "app"}));
    NX_CHECK((hw_dependencies == std::set<std::string>{"core", "wire", "chrono", "com"}));
    NX_CHECK(edges.size() == 67U);

    // @scenario tools/can-support#Architecture diagram places hw by rank 3
    NX_CHECK(text_contains(architecture, "subgraph rank3[\"ранг 3 · телеметрия и оборудование\"]"));
    NX_CHECK(text_contains(architecture, "HW[\"hw<br/>CAN ISO-11898 · адаптеры\"]"));
    NX_CHECK(!text_contains(architecture, "HW --> APP"));
    NX_CHECK(text_contains(architecture, "HW --> CORE"));
    NX_CHECK(text_contains(architecture, "HW --> WIRE"));
    NX_CHECK(text_contains(architecture, "HW --> CHR"));
    NX_CHECK(text_contains(architecture, "HW --> COM"));

    const std::size_t capability_rows = count_entries(
        root / "openspec" / "specs", [](const std::filesystem::directory_entry& entry) {
            return entry.is_regular_file() && entry.path().filename() == "spec.md";
        });
    const std::size_t adr_rows = count_adrs(root / "docs" / "adr");
    const std::size_t archived_rows =
        count_immediate_directories(root / "openspec" / "changes" / "archive");
    // @scenario tools/can-support#Generated docs and traceability agree
    NX_CHECK(text_contains(architecture,
                           "| `capabilities` | " + std::to_string(capability_rows) + " |"));
    NX_CHECK(text_contains(architecture, "| `adrs` | " + std::to_string(adr_rows) + " |"));
    NX_CHECK(text_contains(architecture,
                           "| `archived_changes` | " + std::to_string(archived_rows) + " |"));
    for (const char* script : {"cmake/check_architecture_docs.py", "cmake/check_traceability.py",
                               "cmake/check_vocabulary.py"}) {
        NX_CHECK(run_repo_gate(root, script));
    }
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
        // @scenario tools/can-support#Options parser contract stays unchanged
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
    test_new_headers_and_namespace();
    test_support_target_sources();
    test_link_and_rank_metadata();
    test_com_free_and_com_build_wiring();
    test_moved_tests_and_traceability();
    test_quality_metadata_follow_move();
    test_backlog_and_changelog_close_followup();
    test_public_surface_and_graph_facts();

    std::printf("can_tool_options: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
