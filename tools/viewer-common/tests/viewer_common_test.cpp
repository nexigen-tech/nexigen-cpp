// nexigen_viewer_common — headless tests for the GUI-free layer (change
// viewer-common).
//
// Covers the pieces every viewer shares without a window: the ECO trigger
// vocabulary, the resource mode vocabulary, the CPU/rate guard state machine,
// the pane descriptor and process CPU-time sampling.
#include <cstdint>
#include <cstdio>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/viewer/eco_trigger.hpp>
#include <nexigen/viewer/pane_spec.hpp>
#include <nexigen/viewer/process_time.hpp>
#include <nexigen/viewer/resource_guard.hpp>
#include <nexigen/viewer/resource_mode.hpp>

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const char* expression, int line) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL line %d: %s\n", line, expression);
    }
}

#define NX_CHECK(condition) check((condition), #condition, __LINE__)

void test_trigger_vocabulary() {
    using nexigen::viewer::EcoTrigger;
    NX_CHECK(nexigen::viewer::to_string(EcoTrigger::None) == "none");
    NX_CHECK(nexigen::viewer::to_string(EcoTrigger::Cpu) == "cpu");
    NX_CHECK(nexigen::viewer::to_string(EcoTrigger::Storm) == "storm");
    NX_CHECK(nexigen::viewer::to_string(EcoTrigger::Both) == "both");

    EcoTrigger parsed = EcoTrigger::Both;
    NX_CHECK(nexigen::viewer::from_string("cpu", parsed));
    NX_CHECK(parsed == EcoTrigger::Cpu);
    NX_CHECK(!nexigen::viewer::from_string("Cpu", parsed));
    NX_CHECK(parsed == EcoTrigger::Cpu);

    const nlohmann::json encoded = EcoTrigger::Storm;
    NX_CHECK(encoded == "storm");
    EcoTrigger decoded = EcoTrigger::None;
    nexigen::viewer::from_json(encoded, decoded);
    NX_CHECK(decoded == EcoTrigger::Storm);
    // @scenario quality/viewer-common#Hostile enum JSON is ignored
    nexigen::viewer::from_json(nlohmann::json{7}, decoded);
    NX_CHECK(decoded == EcoTrigger::Storm);

    const nlohmann::json document{{"trigger", EcoTrigger::Both}};
    NX_CHECK(document.at("trigger") == "both");
}

void test_mode_vocabulary() {
    using nexigen::viewer::ResourceMode;
    NX_CHECK(nexigen::viewer::to_string(ResourceMode::Normal) == "normal");
    NX_CHECK(nexigen::viewer::to_string(ResourceMode::Eco) == "eco");

    ResourceMode parsed = ResourceMode::Eco;
    NX_CHECK(nexigen::viewer::from_string("normal", parsed));
    NX_CHECK(parsed == ResourceMode::Normal);
    NX_CHECK(!nexigen::viewer::from_string("turbo", parsed));
    NX_CHECK(parsed == ResourceMode::Normal);

    const nlohmann::json encoded = ResourceMode::Eco;
    NX_CHECK(encoded == "eco");
    ResourceMode decoded = ResourceMode::Normal;
    nexigen::viewer::from_json(encoded, decoded);
    NX_CHECK(decoded == ResourceMode::Eco);
    nexigen::viewer::from_json(nlohmann::json{false}, decoded);
    NX_CHECK(decoded == ResourceMode::Eco);
}

void test_cpu_entry_and_exit() {
    using nexigen::viewer::EcoTrigger;
    using nexigen::viewer::ResourceGuard;
    using nexigen::viewer::ResourceGuardConfig;
    using nexigen::viewer::ResourceMode;

    const ResourceGuardConfig config{};
    NX_CHECK(config.to_string().find("cpu_limit=50") != std::string::npos);
    ResourceGuard guard(config);
    NX_CHECK(guard.mode() == ResourceMode::Normal);
    NX_CHECK(guard.trigger() == EcoTrigger::None);
    NX_CHECK(guard.frame_interval_seconds() == 0.0);

    NX_CHECK(guard.observe(0U, 0U, 10U) == ResourceMode::Normal);
    NX_CHECK(guard.observe(1'000'000'000ULL, 800'000'000ULL, 10U) == ResourceMode::Normal);
    NX_CHECK(guard.observe(1'500'000'000ULL, 1'200'000'000ULL, 10U) == ResourceMode::Normal);
    NX_CHECK(guard.observe(2'000'000'000ULL, 1'600'000'000ULL, 10U) == ResourceMode::Normal);
    NX_CHECK(guard.observe(3'000'000'000ULL, 2'400'000'000ULL, 10U) == ResourceMode::Eco);
    NX_CHECK(guard.trigger() == EcoTrigger::Cpu);
    NX_CHECK(guard.cpu_percent() > 50.0);
    NX_CHECK(guard.rate_ewma() > 0.0);
    NX_CHECK(guard.frame_interval_seconds() > 0.05);

    NX_CHECK(guard.observe(4'000'000'000ULL, 2'600'000'000ULL, 10U) == ResourceMode::Eco);
    NX_CHECK(guard.observe(5'000'000'000ULL, 2'800'000'000ULL, 10U) == ResourceMode::Normal);
    NX_CHECK(guard.trigger() == EcoTrigger::None);
    NX_CHECK(guard.to_string().find("normal") != std::string::npos);
    NX_CHECK(nexigen::viewer::to_string(guard) == guard.to_string());
}

void test_storm_and_both() {
    using nexigen::viewer::EcoTrigger;
    using nexigen::viewer::ResourceGuard;
    using nexigen::viewer::ResourceGuardConfig;
    using nexigen::viewer::ResourceMode;

    ResourceGuard storm;
    NX_CHECK(storm.observe(0U, 0U, 0U) == ResourceMode::Normal);
    NX_CHECK(storm.observe(1'000'000'000ULL, 0U, 200'000U) == ResourceMode::Eco);
    NX_CHECK(storm.trigger() == EcoTrigger::Storm);

    ResourceGuardConfig config{};
    config.entry_windows = 1U;
    config.exit_windows = 1U;
    config.exit_ratio = 0.5;
    config.storm_rate = 1'000U;
    ResourceGuard both(config);
    NX_CHECK(both.observe(0U, 0U, 0U) == ResourceMode::Normal);
    NX_CHECK(both.observe(1'000'000'000ULL, 900'000'000ULL, 5'000U) == ResourceMode::Eco);
    NX_CHECK(both.trigger() == EcoTrigger::Both);
    // Still above the entry thresholds: the trigger is refreshed, not cleared.
    NX_CHECK(both.observe(2'000'000'000ULL, 1'900'000'000ULL, 5'000U) == ResourceMode::Eco);
    NX_CHECK(both.trigger() == EcoTrigger::Both);
}

void test_recompute_gate() {
    using nexigen::viewer::ResourceGuard;
    using nexigen::viewer::ResourceGuardConfig;
    using nexigen::viewer::ResourceMode;

    ResourceGuardConfig config{};
    config.entry_windows = 1U;
    config.exit_windows = 4U;
    config.exit_ratio = 0.1;
    ResourceGuard guard(config);
    NX_CHECK(guard.observe(0U, 0U, 0U) == ResourceMode::Normal);
    NX_CHECK(guard.observe(1'000'000'000ULL, 900'000'000ULL, 0U) == ResourceMode::Eco);

    const std::uint64_t eco = 2'000'000'000ULL;
    NX_CHECK(guard.recompute_due(eco));
    NX_CHECK(!guard.recompute_due(eco + 100'000'000ULL));
    guard.note_input();
    NX_CHECK(guard.recompute_due(eco + 110'000'000ULL));
    NX_CHECK(!guard.recompute_due(eco + 120'000'000ULL));
    NX_CHECK(guard.recompute_due(eco + 400'000'000ULL));

    guard.reset();
    NX_CHECK(guard.mode() == ResourceMode::Normal);
    NX_CHECK(guard.cpu_percent() == 0.0);
    NX_CHECK(guard.recompute_due(0U));
    NX_CHECK(guard.to_string().find("mode=") != std::string::npos);
}

void test_guard_edge_transitions() {
    using nexigen::viewer::EcoTrigger;
    using nexigen::viewer::ResourceGuard;
    using nexigen::viewer::ResourceGuardConfig;
    using nexigen::viewer::ResourceMode;

    ResourceGuardConfig config{};
    config.entry_windows = 1U;
    config.exit_windows = 2U;
    config.exit_ratio = 0.1;
    config.storm_rate = 1'000U;
    ResourceGuard guard(config);
    NX_CHECK(guard.observe(0U, 500'000'000ULL, 0U) == ResourceMode::Normal);
    // Lower CPU sample than the previous window clamps the CPU delta to zero.
    NX_CHECK(guard.observe(1'000'000'000ULL, 100'000'000ULL, 5'000U) == ResourceMode::Eco);
    NX_CHECK(guard.trigger() == EcoTrigger::Storm);
    NX_CHECK(guard.observe(2'000'000'000ULL, 900'000'000ULL, 10U) == ResourceMode::Eco);
    NX_CHECK(guard.trigger() == EcoTrigger::Cpu);
    NX_CHECK(guard.observe(3'000'000'000ULL, 900'000'000ULL, 5'000U) == ResourceMode::Eco);
    NX_CHECK(guard.trigger() == EcoTrigger::Storm);

    ResourceGuardConfig mid{};
    mid.window_ns = 1U;
    ResourceGuard middle(mid);
    NX_CHECK(middle.observe(0U, 0U, 0U) == ResourceMode::Normal);
    NX_CHECK(middle.observe(1'000'000ULL, 400'000ULL, 0U) == ResourceMode::Normal);
    NX_CHECK(middle.observe(2'000'000ULL, 900'000ULL, 0U) == ResourceMode::Normal);
}

// @scenario quality/viewer-common#Enum names round-trip through text, formatter and JSON
void test_enum_serialization_contract() {
    using nexigen::viewer::EcoTrigger;
    using nexigen::viewer::ResourceMode;
    constexpr EcoTrigger triggers[] = {EcoTrigger::None, EcoTrigger::Cpu, EcoTrigger::Storm,
                                       EcoTrigger::Both};
    for (const EcoTrigger value : triggers) {
        const auto name = nexigen::viewer::to_string(value);
        EcoTrigger parsed = EcoTrigger::None;
        NX_CHECK(nexigen::viewer::from_string(name, parsed));
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == name);
        const nlohmann::json encoded = value;
        NX_CHECK(encoded.get<std::string>() == name);
        EcoTrigger decoded = EcoTrigger::Both;
        nexigen::viewer::from_json(encoded, decoded);
        NX_CHECK(decoded == value);
    }
    constexpr ResourceMode modes[] = {ResourceMode::Normal, ResourceMode::Eco};
    for (const ResourceMode value : modes) {
        const auto name = nexigen::viewer::to_string(value);
        ResourceMode parsed = ResourceMode::Eco;
        NX_CHECK(nexigen::viewer::from_string(name, parsed));
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == name);
        const nlohmann::json encoded = value;
        NX_CHECK(encoded.get<std::string>() == name);
        ResourceMode decoded = ResourceMode::Normal;
        nexigen::viewer::from_json(encoded, decoded);
        NX_CHECK(decoded == value);
    }
}

// @scenario quality/viewer-common#Shared pane descriptor stays GUI-free
void test_pane_spec() {
    const nexigen::viewer::PaneSpec empty{};
    NX_CHECK(empty.label.empty());
    NX_CHECK(empty.id.empty());

    const nexigen::viewer::PaneSpec pane{"Video", "draw_video"};
    NX_CHECK(pane.label == "Video");
    NX_CHECK(pane.id == "draw_video");
}

void test_process_cpu_ns() {
    const std::uint64_t first = nexigen::viewer::process_cpu_ns();
    const std::uint64_t second = nexigen::viewer::process_cpu_ns();
    NX_CHECK(first > 0U);
    NX_CHECK(second > 0U);
    NX_CHECK(second >= first);
}

} // namespace

int main() {
    test_trigger_vocabulary();
    test_mode_vocabulary();
    test_cpu_entry_and_exit();
    test_storm_and_both();
    test_recompute_gate();
    test_guard_edge_transitions();
    test_enum_serialization_contract();
    test_pane_spec();
    test_process_cpu_ns();
    std::printf("viewer-common tests: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
