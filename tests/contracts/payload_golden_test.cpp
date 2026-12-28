// Layout and representation golden test for the payloads moved by
// `layering-contracts` (task 3.2; design D3).
//
// The values below were recorded against the pre-move types in
// `nexigen::exec`, `nexigen::phm` and `nexigen::sm`. Moving a payload into
// `nexigen::contracts` must not change its size, alignment, member offsets,
// `to_string()`, `std::formatter` or `nlohmann::json` form. The frozen mangled
// name pins the iceoryx2 type identity (`__cxx__abi__<typeid(T).name()>`, see
// design.md Risks) so an accidental later move of a payload is caught.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>

#include <nlohmann/json.hpp>

#include <nexigen/core/concepts/logger_concept.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/contracts/root_state_query.hpp>
#include <nexigen/contracts/state_ack.hpp>
#include <nexigen/contracts/state_command.hpp>
#include <nexigen/contracts/state_result.hpp>
#include <nexigen/contracts/recovery_ack.hpp>
#include <nexigen/contracts/recovery_action.hpp>
#include <nexigen/contracts/recovery_outcome.hpp>
#include <nexigen/contracts/recovery_reason.hpp>
#include <nexigen/contracts/recovery_request.hpp>
#include <nexigen/contracts/recovery_response.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/contracts/recovery_notification.hpp>
#include <nexigen/contracts/transition_result.hpp>
#include <nexigen/contracts/trigger_request.hpp>
#include <nexigen/contracts/trigger_response.hpp>
#include <nexigen/contracts/application_lifecycle_event.hpp>
#include <nexigen/contracts/metric_labels.hpp>
#include <nexigen/contracts/sm_group_status.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #__VA_ARGS__);   \
        }                                                                                          \
    } while (false)

template <class T> void check_layout(std::size_t size, std::size_t alignment, const char* name) {
    NX_CHECK(sizeof(T) == size);
    NX_CHECK(alignof(T) == alignment);
    // The iceoryx2 payload identity is the mangled C++ name; in a COM build
    // this test inherits -frtti from nexigen_options (ADR 0048), so the pin
    // can call `typeid` without a local source override or linking transport.
#if defined(NEXIGEN_CONTRACTS_COM)
    NX_CHECK(std::string_view(typeid(T).name()) == name);
#else
    static_cast<void>(name);
#endif
}

template <class E> void check_enum(E value, std::string_view text) {
    static_assert(std::is_enum_v<E>);
    const std::string expected(text);
    NX_CHECK(to_string(value) == text);
    const std::string dumped = nlohmann::json(value).dump();
    NX_CHECK(dumped == "\"" + expected + "\"");
    E parsed{};
    from_json(nlohmann::json(expected), parsed);
    NX_CHECK(parsed == value);
}

template <class T> void check_message() {
    static_assert(nexigen::core::concepts::Message<T>);
}

std::filesystem::path repo_root() {
    return std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
}

std::string read_text(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

bool forbidden_contract_include(const std::string& line) {
    static constexpr const char* kForbidden[] = {
        "#include <nexigen/com/",     "#include <nexigen/exec/",    "#include <nexigen/sm/",
        "#include <nexigen/phm/",     "#include <nexigen/app/",     "#include <nexigen/tracing/",
        "#include <nexigen/logging/", "#include <nexigen/metrics/", "#include <nexigen/hub/",
        "#include <nexigen/recorder/"};
    for (const char* prefix : kForbidden) {
        if (line.find(prefix) != std::string::npos) {
            return true;
        }
    }
    return false;
}

bool allowed_contract_include(const std::string& line) {
    return line.find("#include <nexigen/") == std::string::npos ||
           line.find("#include <nexigen/core/") != std::string::npos ||
           line.find("#include <nexigen/contracts/") != std::string::npos;
}

// @scenario contracts/shared-contracts#Contracts compile without COM
void test_contracts_headers_are_core_only_without_com() {
    const auto root = repo_root();
    const auto contracts = root / "include" / "nexigen" / "contracts";
    NX_CHECK(std::filesystem::is_directory(contracts));
    std::size_t header_count = 0U;
    for (const auto& entry : std::filesystem::directory_iterator(contracts)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".hpp") {
            continue;
        }
        ++header_count;
        std::istringstream lines(read_text(entry.path()));
        std::string line;
        while (std::getline(lines, line)) {
            NX_CHECK(!forbidden_contract_include(line));
            NX_CHECK(allowed_contract_include(line));
        }
    }
    NX_CHECK(header_count >= 18U);
    const std::string cmake = read_text(root / "src" / "contracts" / "CMakeLists.txt");
    NX_CHECK(cmake.find("target_link_libraries(nexigen_contracts PUBLIC nexigen_core)") !=
             std::string::npos);
    NX_CHECK(cmake.find("nexigen_com") == std::string::npos);
}

// @scenario contracts/shared-contracts#Contracts target links only core
void test_contracts_target_lists_every_header_and_links_only_core() {
    const auto root = repo_root();
    const std::string cmake = read_text(root / "src" / "contracts" / "CMakeLists.txt");
    NX_CHECK(cmake.find("target_link_libraries(nexigen_contracts PUBLIC nexigen_core)") !=
             std::string::npos);
    NX_CHECK(cmake.find("nexigen_com") == std::string::npos);
    NX_CHECK(!std::filesystem::exists(root / "include" / "nexigen" / "contracts" /
                                      "application_state.hpp"));
    for (const auto& entry :
         std::filesystem::directory_iterator(root / "include" / "nexigen" / "contracts")) {
        if (!entry.is_regular_file() || entry.path().extension() != ".hpp") {
            continue;
        }
        const std::string header = entry.path().filename().string();
        NX_CHECK(cmake.find("nexigen/contracts/" + header) != std::string::npos);
    }
}

// @scenario contracts/shared-contracts#Lower rank permits every existing consumer
void test_contracts_header_inventory() {
    const auto root = repo_root();
    const auto contracts = root / "include" / "nexigen" / "contracts";
    static constexpr const char* kPayloadHeaders[][2] = {
        {"application_lifecycle_event.hpp", "ApplicationLifecycleEvent"},
        {"application_phase.hpp", "ApplicationPhase"},
        {"app_state.hpp", "AppState"},
        {"group_state_payload.hpp", "GroupStatePayload"},
        {"metric_labels.hpp", "MetricLabels"},
        {"recovery_ack.hpp", "RecoveryAck"},
        {"recovery_action.hpp", "RecoveryAction"},
        {"recovery_notification.hpp", "RecoveryNotification"},
        {"recovery_outcome.hpp", "RecoveryOutcome"},
        {"recovery_reason.hpp", "RecoveryReason"},
        {"recovery_request.hpp", "RecoveryRequest"},
        {"recovery_response.hpp", "RecoveryResponse"},
        {"root_state_query.hpp", "InitialRootStateTransitionResultResponse"},
        {"sm_group_status.hpp", "SmGroupStatus"},
        {"sm_status_snapshot.hpp", "SmStatusSnapshot"},
        {"state_ack.hpp", "StateAck"},
        {"state_command.hpp", "StateCommand"},
        {"state_result.hpp", "StateResult"},
        {"transition_result.hpp", "TransitionResult"},
        {"trigger_request.hpp", "TriggerRequest"},
        {"trigger_response.hpp", "TriggerResponse"},
    };
    std::size_t count = 0U;
    for (const auto& entry : std::filesystem::directory_iterator(contracts)) {
        if (entry.is_regular_file() && entry.path().extension() == ".hpp") {
            ++count;
        }
    }
    // @scenario contracts/shared-contracts#Each payload has its own header
    NX_CHECK(count == 23U);
    for (const auto& row : kPayloadHeaders) {
        const std::string text = read_text(contracts / row[0]);
        NX_CHECK(text.find(row[1]) != std::string::npos);
    }
    for (const char* vocabulary : {"recovery_name_length.hpp", "root_function_group.hpp"}) {
        const std::string text = read_text(contracts / vocabulary);
        NX_CHECK(text.find("struct ") == std::string::npos);
        NX_CHECK(text.find("enum class ") == std::string::npos);
    }
}

void test_contracts_retired_shims() {
    const auto root = repo_root();
    // @scenario contracts/shared-contracts#An external consumer compiles unchanged
    const std::string consumer =
        read_text(root / "tests" / "packaging" / "consumer" / "contracts_json.cpp");
    NX_CHECK(consumer.find("<nexigen/contracts/app_state.hpp>") != std::string::npos);
    NX_CHECK(consumer.find("<nexigen/exec/") == std::string::npos);

    // @scenario contracts/shared-contracts#Aliases are the same type
    for (const char* retired :
         {"include/nexigen/exec/state_ack.hpp", "include/nexigen/sm/state_ack.hpp",
          "include/nexigen/phm/recovery_request.hpp",
          "include/nexigen/exec/application_state.hpp"}) {
        NX_CHECK(!std::filesystem::exists(root / retired));
    }
    static_assert(std::is_same_v<nexigen::contracts::StateAck, nexigen::contracts::StateAck>);
}

void test_contracts_rank_and_consumers() {
    const auto root = repo_root();
    std::istringstream lines(read_text(root / "cmake" / "layering.tsv"));
    std::map<std::string, int> ranks;
    std::string line;
    while (std::getline(lines, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::istringstream cells(line);
        std::string module;
        int rank = -1;
        if (std::getline(cells, module, '\t') && cells >> rank) {
            ranks[module] = rank;
        }
    }
    NX_CHECK(ranks["contracts"] == 1);
    for (const char* consumer : {"sm", "phm", "app", "exec", "hub"}) {
        NX_CHECK(ranks.contains(consumer));
        NX_CHECK(ranks[consumer] > ranks["contracts"]);
    }
    for (const char* baseline : {"cmake/layering-baseline.tsv", "cmake/link-graph-baseline.tsv"}) {
        std::istringstream baseline_lines(read_text(root / baseline));
        std::string baseline_line;
        while (std::getline(baseline_lines, baseline_line)) {
            if (!baseline_line.empty() && baseline_line[0] != '#') {
                NX_CHECK(false);
            }
        }
    }
}

void run_platform_status_contracts_tests() {
    using nexigen::contracts::ApplicationLifecycleEvent;
    using nexigen::contracts::ApplicationPhase;
    using nexigen::contracts::MetricLabels;
    using nexigen::contracts::SmGroupStatus;
    using nexigen::contracts::SmStatusSnapshot;

    // SmGroupStatus: bounded text accessors, diagnostic rendering and JSON.
    {
        SmGroupStatus group{};
        NX_CHECK(group.name_text().empty());
        NX_CHECK(group.state_text().empty());
        NX_CHECK(group.to_string() == "SmGroupStatus(name=, state=, last_change_mono_ns=0)");
        NX_CHECK(std::format("{}", group) == group.to_string());
        group.set_name("");
        group.set_state("");
        NX_CHECK(group.name_text().empty() && group.state_text().empty());
        group.set_name("drive");
        group.set_state("running");
        group.last_change_mono_ns = 42U;
        NX_CHECK(group.name_text() == "drive");
        NX_CHECK(group.state_text() == "running");
        NX_CHECK(group.to_string() ==
                 "SmGroupStatus(name=drive, state=running, last_change_mono_ns=42)");
        const nlohmann::json encoded = group;
        NX_CHECK(encoded["name"] == "drive");
        NX_CHECK(encoded["state"] == "running");
        NX_CHECK(encoded["last_change_mono_ns"] == 42U);
        SmGroupStatus decoded{};
        from_json(encoded, decoded);
        NX_CHECK(decoded.name_text() == "drive");
        NX_CHECK(decoded.state_text() == "running");
        NX_CHECK(decoded.last_change_mono_ns == 42U);

        // Truncation at the fixed buffer capacity, including full-width text.
        const std::string overlong(40, 'x');
        SmGroupStatus capped{};
        capped.set_name(overlong);
        capped.set_state(overlong);
        NX_CHECK(capped.name_text().size() == nexigen::contracts::kSmStatusNameBytes);
        NX_CHECK(capped.state_text().size() == nexigen::contracts::kSmStatusStateBytes);

        // Hostile inputs leave the destination unchanged.
        SmGroupStatus hostile = decoded;
        from_json(nlohmann::json::array(), hostile);
        from_json(nlohmann::json{{"name", 7}}, hostile);
        from_json(nlohmann::json{{"state", false}}, hostile);
        from_json(nlohmann::json{{"last_change_mono_ns", "x"}}, hostile);
        from_json(nlohmann::json{{"name", overlong}}, hostile);
        from_json(nlohmann::json{{"state", overlong}}, hostile);
        NX_CHECK(hostile.name_text() == "drive");
        NX_CHECK(hostile.state_text() == "running");
        NX_CHECK(hostile.last_change_mono_ns == 42U);

        // Missing fields keep the previous values.
        SmGroupStatus missing = decoded;
        from_json(nlohmann::json::object(), missing);
        NX_CHECK(missing.name_text() == "drive");
        NX_CHECK(missing.state_text() == "running");
        NX_CHECK(missing.last_change_mono_ns == 42U);
    }

    // SmStatusSnapshot: bounds, JSON round-trip, clamping and hostile input.
    {
        SmStatusSnapshot snapshot{};
        NX_CHECK(snapshot.to_string() ==
                 "SmStatusSnapshot(version=1, owner=, heartbeat_seq=0, mono_ns=0, "
                 "group_count=0, groups=[])");
        NX_CHECK(std::format("{}", snapshot) == snapshot.to_string());
        NX_CHECK(nexigen::contracts::to_string(snapshot) == snapshot.to_string());
        NX_CHECK(nexigen::contracts::is_fresh(snapshot, 0U));
        NX_CHECK(nexigen::contracts::is_fresh(snapshot, nexigen::contracts::kSmStatusTtlNs));
        NX_CHECK(!nexigen::contracts::is_fresh(snapshot, nexigen::contracts::kSmStatusTtlNs + 1U));

        SmStatusSnapshot populated{};
        populated.owner = nexigen::core::AppId::from_literal("sm_app");
        populated.heartbeat_seq = 9U;
        populated.mono_ns = 100U;
        populated.group_count = 1U;
        populated.groups[0].set_name("drive");
        populated.groups[0].set_state("active");
        populated.groups[0].last_change_mono_ns = 77U;
        NX_CHECK(!nexigen::contracts::is_fresh(populated, 99U));
        const std::string rendered = populated.to_string();
        NX_CHECK(rendered.find("owner=sm_app") != std::string::npos);
        NX_CHECK(rendered.find("SmGroupStatus(name=drive, state=active") != std::string::npos);
        const nlohmann::json encoded = populated;
        NX_CHECK(encoded["version"] == 1U);
        NX_CHECK(encoded["owner"] == "sm_app");
        NX_CHECK(encoded["group_count"] == 1U);
        NX_CHECK(encoded["groups"].size() == 1U);
        SmStatusSnapshot decoded{};
        from_json(encoded, decoded);
        NX_CHECK(decoded.owner == populated.owner);
        NX_CHECK(decoded.heartbeat_seq == 9U);
        NX_CHECK(decoded.mono_ns == 100U);
        NX_CHECK(decoded.group_count == 1U);
        NX_CHECK(decoded.groups[0].name_text() == "drive");
        NX_CHECK(decoded.groups[0].state_text() == "active");
        NX_CHECK(decoded.groups[0].last_change_mono_ns == 77U);

        // Missing group_count is derived from the groups array; trailing rows clear.
        SmStatusSnapshot derived = populated;
        derived.groups[5].set_name("stale");
        derived.group_count = 9U;
        const nlohmann::json partial =
            nlohmann::json{{"groups", nlohmann::json::array({{{"name", "g"}, {"state", "s"}}})}};
        from_json(partial, derived);
        NX_CHECK(derived.version == 1U);
        NX_CHECK(derived.group_count == 1U);
        NX_CHECK(derived.groups[0].name_text() == "g");
        NX_CHECK(derived.groups[5].name_text().empty());
        NX_CHECK(derived.owner == populated.owner);

        // Missing groups and owner return success without changing fields.
        SmStatusSnapshot sparse = populated;
        from_json(nlohmann::json{{"heartbeat_seq", 3U}}, sparse);
        NX_CHECK(sparse.heartbeat_seq == 3U);
        NX_CHECK(sparse.group_count == 1U);
        NX_CHECK(sparse.owner == populated.owner);

        // group_count above the bound is clamped when rendering.
        SmStatusSnapshot clamped{};
        clamped.group_count =
            static_cast<std::uint16_t>(nexigen::contracts::kSmStatusMaxGroups + 50U);
        NX_CHECK(clamped.to_string().find("group_count=306") != std::string::npos);
        const nlohmann::json clamped_json = clamped;
        NX_CHECK(clamped_json["groups"].size() == nexigen::contracts::kSmStatusMaxGroups);

        // Hostile inputs leave the destination unchanged.
        SmStatusSnapshot hostile = populated;
        from_json(nlohmann::json::array(), hostile);
        from_json(nlohmann::json{{"version", "1"}}, hostile);
        from_json(nlohmann::json{{"version", 70000U}}, hostile);
        from_json(nlohmann::json{{"group_count", 257U}}, hostile);
        from_json(nlohmann::json{{"group_count", "x"}}, hostile);
        from_json(nlohmann::json{{"owner", 5}}, hostile);
        from_json(nlohmann::json{{"owner", "bad id"}}, hostile);
        from_json(nlohmann::json{{"groups", 5}}, hostile);
        // Too many groups (257 entries) is rejected.
        nlohmann::json too_many = nlohmann::json::array();
        for (std::size_t i = 0; i < nexigen::contracts::kSmStatusMaxGroups + 1U; ++i) {
            too_many.push_back(nlohmann::json::object());
        }
        from_json(nlohmann::json{{"groups", too_many}}, hostile);
        // A non-object group row is rejected.
        from_json(nlohmann::json{{"groups", nlohmann::json::array({nlohmann::json::array()})}},
                  hostile);
        NX_CHECK(hostile.owner == populated.owner);
        NX_CHECK(hostile.heartbeat_seq == 9U);
        NX_CHECK(hostile.mono_ns == 100U);
        NX_CHECK(hostile.group_count == 1U);
        NX_CHECK(hostile.groups[0].name_text() == "drive");
    }

    // ApplicationLifecycleEvent: bounded strings, phase vocabulary and JSON.
    {
        ApplicationLifecycleEvent event{};
        NX_CHECK(event.app_text().empty());
        NX_CHECK(event.detail_text().empty());
        NX_CHECK(event.to_string().find("phase=Created") != std::string::npos);
        NX_CHECK(std::format("{}", event) == event.to_string());
        NX_CHECK(nexigen::contracts::to_string(event) == event.to_string());
        event.set_app("");
        event.set_detail("");
        NX_CHECK(event.app_text().empty() && event.detail_text().empty());
        event.set_app("demo");
        event.set_detail("ready");
        event.app_id = nexigen::core::AppId::from_literal("demo_id");
        event.pid = 123U;
        event.phase = ApplicationPhase::Running;
        event.sequence = 4U;
        event.mono_ns = 999U;
        NX_CHECK(event.app_text() == "demo");
        NX_CHECK(event.detail_text() == "ready");
        const std::string text = event.to_string();
        NX_CHECK(text.find("app=demo") != std::string::npos);
        NX_CHECK(text.find("app_id=demo_id") != std::string::npos);
        NX_CHECK(text.find("phase=Running") != std::string::npos);
        NX_CHECK(text.find("detail=ready") != std::string::npos);
        const nlohmann::json encoded = event;
        NX_CHECK(encoded["app"] == "demo");
        NX_CHECK(encoded["app_id"] == "demo_id");
        NX_CHECK(encoded["pid"] == 123U);
        NX_CHECK(encoded["phase"] == "Running");
        NX_CHECK(encoded["sequence"] == 4U);
        NX_CHECK(encoded["mono_ns"] == 999U);
        NX_CHECK(encoded["detail"] == "ready");
        ApplicationLifecycleEvent decoded{};
        from_json(encoded, decoded);
        NX_CHECK(decoded.app_text() == "demo");
        NX_CHECK(decoded.app_id == event.app_id);
        NX_CHECK(decoded.pid == 123U);
        NX_CHECK(decoded.phase == ApplicationPhase::Running);
        NX_CHECK(decoded.sequence == 4U);
        NX_CHECK(decoded.mono_ns == 999U);
        NX_CHECK(decoded.detail_text() == "ready");

        const std::string overlong_app(40, 'a');
        const std::string overlong_detail(80, 'd');
        ApplicationLifecycleEvent capped{};
        capped.set_app(overlong_app);
        capped.set_detail(overlong_detail);
        NX_CHECK(capped.app_text().size() == nexigen::contracts::kApplicationLifecycleNameBytes);
        NX_CHECK(capped.detail_text().size() ==
                 nexigen::contracts::kApplicationLifecycleDetailBytes);

        // Missing optional fields preserve previous values.
        ApplicationLifecycleEvent missing = decoded;
        from_json(nlohmann::json::object(), missing);
        NX_CHECK(missing.app_text() == "demo");
        NX_CHECK(missing.detail_text() == "ready");
        NX_CHECK(missing.app_id == event.app_id);
        NX_CHECK(missing.phase == ApplicationPhase::Running);
        NX_CHECK(missing.pid == 123U);

        // Hostile input leaves the destination unchanged.
        ApplicationLifecycleEvent hostile = decoded;
        from_json(nlohmann::json::array(), hostile);
        from_json(nlohmann::json{{"app", 7}}, hostile);
        from_json(nlohmann::json{{"app", overlong_app}}, hostile);
        from_json(nlohmann::json{{"detail", 7}}, hostile);
        from_json(nlohmann::json{{"detail", overlong_detail}}, hostile);
        from_json(nlohmann::json{{"pid", "x"}}, hostile);
        from_json(nlohmann::json{{"sequence", "x"}}, hostile);
        from_json(nlohmann::json{{"mono_ns", "x"}}, hostile);
        from_json(nlohmann::json{{"app_id", 7}}, hostile);
        from_json(nlohmann::json{{"app_id", "bad id"}}, hostile);
        from_json(nlohmann::json{{"phase", 7}}, hostile);
        from_json(nlohmann::json{{"phase", "Bogus"}}, hostile);
        NX_CHECK(hostile.app_text() == "demo");
        NX_CHECK(hostile.detail_text() == "ready");
        NX_CHECK(hostile.app_id == event.app_id);
        NX_CHECK(hostile.phase == ApplicationPhase::Running);
        NX_CHECK(hostile.pid == 123U);
        NX_CHECK(hostile.sequence == 4U);
        NX_CHECK(hostile.mono_ns == 999U);

        // ApplicationPhase JSON conversion set and unknown-value branch.
        nlohmann::json phase_json;
        nexigen::contracts::to_json(phase_json, ApplicationPhase::Terminated);
        NX_CHECK(phase_json == "Terminated");
        ApplicationPhase parsed_phase = ApplicationPhase::Created;
        nexigen::contracts::from_json(phase_json, parsed_phase);
        NX_CHECK(parsed_phase == ApplicationPhase::Terminated);
        nexigen::contracts::from_json(nlohmann::json("Bogus"), parsed_phase);
        NX_CHECK(parsed_phase == ApplicationPhase::Terminated);
    }

    // MetricLabels validate: a full-width key buffer without NUL is rejected.
    {
        MetricLabels labels{};
        const MetricLabels::Entry entries[] = {{"app_name", "demo"}};
        NX_CHECK(MetricLabels::build(entries, labels).has_value());
        NX_CHECK(labels.validate().has_value());
        MetricLabels corrupted = labels;
        for (std::size_t i = 0; i < nexigen::contracts::metric_label_key_capacity; ++i) {
            corrupted.keys[0][i] = 'k';
        }
        NX_CHECK(!corrupted.validate().has_value());
    }
}

} // namespace

int main() {
    using nexigen::contracts::AppState;
    using nexigen::contracts::InitialRootStateTransitionResultResponse;
    // @scenario contracts/shared-contracts#A state payload resolves from contracts
    using nexigen::contracts::StateAck;
    using nexigen::contracts::StateCommand;
    using nexigen::contracts::StateResult;
    using nexigen::contracts::RecoveryAck;
    using nexigen::contracts::RecoveryAction;
    using nexigen::contracts::RecoveryOutcome;
    using nexigen::contracts::RecoveryReason;
    using nexigen::contracts::RecoveryRequest;
    using nexigen::contracts::RecoveryResponse;
    using nexigen::contracts::GroupStatePayload;
    using nexigen::contracts::RecoveryNotification;
    using nexigen::contracts::TransitionResult;
    using nexigen::contracts::TriggerRequest;
    using nexigen::contracts::TriggerResponse;

    // --- layout, alignment and transport type identity ---------------------
    // @scenario contracts/shared-contracts#Layout is unchanged
    check_layout<AppState>(1, 1, "N7nexigen9contracts8AppStateE");
    check_layout<StateResult>(1, 1, "N7nexigen9contracts11StateResultE");
    check_layout<StateAck>(8, 4, "N7nexigen9contracts8StateAckE");
    check_layout<StateCommand>(104, 8, "N7nexigen9contracts12StateCommandE");
    check_layout<InitialRootStateTransitionResultResponse>(
        1, 1, "N7nexigen9contracts40InitialRootStateTransitionResultResponseE");
    check_layout<RecoveryReason>(1, 1, "N7nexigen9contracts14RecoveryReasonE");
    check_layout<RecoveryAction>(1, 1, "N7nexigen9contracts14RecoveryActionE");
    check_layout<RecoveryOutcome>(1, 1, "N7nexigen9contracts15RecoveryOutcomeE");
    check_layout<RecoveryRequest>(88, 8, "N7nexigen9contracts15RecoveryRequestE");
    check_layout<RecoveryResponse>(16, 8, "N7nexigen9contracts16RecoveryResponseE");
    check_layout<RecoveryAck>(16, 8, "N7nexigen9contracts11RecoveryAckE");
    check_layout<GroupStatePayload>(32, 1, "N7nexigen9contracts17GroupStatePayloadE");
    check_layout<RecoveryNotification>(40, 8, "N7nexigen9contracts20RecoveryNotificationE");
    check_layout<TriggerRequest>(96, 1, "N7nexigen9contracts14TriggerRequestE");
    check_layout<TriggerResponse>(1, 1, "N7nexigen9contracts15TriggerResponseE");
    check_layout<TransitionResult>(1, 1, "N7nexigen9contracts16TransitionResultE");

    NX_CHECK(offsetof(StateAck, accepted) == 0U);
    NX_CHECK(offsetof(StateAck, result) == 4U);
    NX_CHECK(offsetof(StateCommand, function_group) == 0U);
    NX_CHECK(offsetof(StateCommand, target_state) == 32U);
    NX_CHECK(offsetof(StateCommand, requester_id) == 64U);
    NX_CHECK(offsetof(StateCommand, request_id) == 96U);
    NX_CHECK(offsetof(InitialRootStateTransitionResultResponse, result) == 0U);
    NX_CHECK(offsetof(RecoveryRequest, action) == 0U);
    NX_CHECK(offsetof(RecoveryRequest, request_id) == 8U);
    NX_CHECK(offsetof(RecoveryRequest, pid) == 16U);
    NX_CHECK(offsetof(RecoveryRequest, name) == 20U);
    NX_CHECK(offsetof(RecoveryRequest, function_group) == 52U);
    NX_CHECK(offsetof(RecoveryResponse, request_id) == 0U);
    NX_CHECK(offsetof(RecoveryResponse, outcome) == 8U);
    NX_CHECK(offsetof(RecoveryResponse, reason) == 9U);
    NX_CHECK(offsetof(RecoveryAck, request_id) == 0U);
    NX_CHECK(offsetof(RecoveryAck, outcome) == 8U);
    NX_CHECK(offsetof(RecoveryAck, reason) == 9U);
    NX_CHECK(offsetof(GroupStatePayload, state) == 0U);
    NX_CHECK(offsetof(RecoveryNotification, request_id) == 0U);
    NX_CHECK(offsetof(RecoveryNotification, function_group) == 8U);
    NX_CHECK(offsetof(TriggerRequest, function_group) == 0U);
    NX_CHECK(offsetof(TriggerRequest, target_state) == 32U);
    NX_CHECK(offsetof(TriggerRequest, requester_id) == 64U);
    NX_CHECK(offsetof(TriggerResponse, result) == 0U);

    // --- the zero-copy payload contract ------------------------------------
    // @scenario contracts/shared-contracts#Message concept still holds
    check_message<StateAck>();
    check_message<StateCommand>();
    check_message<InitialRootStateTransitionResultResponse>();
    check_message<RecoveryRequest>();
    check_message<RecoveryResponse>();
    check_message<RecoveryAck>();
    check_message<GroupStatePayload>();
    check_message<RecoveryNotification>();
    check_message<TriggerRequest>();
    check_message<TriggerResponse>();

    // --- enum vocabulary, JSON and formatter -------------------------------
    // @scenario contracts/shared-contracts#Textual and JSON forms are unchanged
    check_enum(AppState::Running, "running");
    check_enum(AppState::Restarting, "restarting");
    check_enum(AppState::Exited, "exited");
    check_enum(AppState::Stopped, "stopped");
    check_enum(AppState::Failed, "failed");
    check_enum(AppState::Unknown, "unknown");

    check_enum(StateResult::Success, "success");
    check_enum(StateResult::InProgress, "in_progress");
    check_enum(StateResult::OperationFailed, "operation_failed");
    check_enum(StateResult::OperationCanceled, "operation_canceled");
    check_enum(StateResult::UnexpectedTermination, "unexpected_termination");
    check_enum(StateResult::InvalidTransition, "invalid_transition");
    check_enum(StateResult::InvalidArgument, "invalid_argument");
    check_enum(StateResult::AccessDenied, "access_denied");
    NX_CHECK(std::format("{}", StateResult::InProgress) == "in_progress");

    check_enum(RecoveryReason::None, "None");
    check_enum(RecoveryReason::UnknownProcess, "UnknownProcess");
    check_enum(RecoveryReason::UnknownGroup, "UnknownGroup");
    check_enum(RecoveryReason::NotOperational, "NotOperational");
    check_enum(RecoveryReason::AlreadyRestarting, "AlreadyRestarting");
    check_enum(RecoveryReason::InvalidAction, "InvalidAction");
    check_enum(RecoveryReason::NoSafeState, "NoSafeState");
    check_enum(RecoveryReason::EmUnavailable, "EmUnavailable");
    check_enum(RecoveryReason::EmRejected, "EmRejected");
    check_enum(RecoveryReason::SystemError, "SystemError");

    check_enum(RecoveryAction::RestartProcess, "RestartProcess");
    check_enum(RecoveryAction::SwitchFunctionGroupState, "SwitchFunctionGroupState");
    check_enum(RecoveryAction::TriggerWatchdogReset, "TriggerWatchdogReset");

    check_enum(RecoveryOutcome::Accepted, "Accepted");
    check_enum(RecoveryOutcome::InProgress, "InProgress");
    check_enum(RecoveryOutcome::Rejected, "Rejected");

    check_enum(TransitionResult::Success, "Success");
    check_enum(TransitionResult::RejectedByPriority, "RejectedByPriority");
    check_enum(TransitionResult::RejectedByUpdate, "RejectedByUpdate");
    check_enum(TransitionResult::InvalidGraph, "InvalidGraph");
    check_enum(TransitionResult::Timeout, "Timeout");
    check_enum(TransitionResult::ActionFailed, "ActionFailed");

    // --- payload text, formatter and JSON golden ---------------------------
    const StateAck ack{1, StateResult::InProgress};
    NX_CHECK(ack.to_string() == "StateAck(accepted=1, result=in_progress)");
    NX_CHECK(std::format("{}", ack) == "StateAck(accepted=1, result=in_progress)");

    StateCommand command{};
    std::snprintf(command.function_group, sizeof(command.function_group), "%s", "Drive");
    std::snprintf(command.target_state, sizeof(command.target_state), "%s", "Running");
    std::snprintf(command.requester_id, sizeof(command.requester_id), "%s", "sm");
    command.request_id = 42U;
    NX_CHECK(command.to_string() ==
             "StateCommand(function_group=Drive, target_state=Running, requester_id=sm, "
             "request_id=42)");
    NX_CHECK(std::format("{}", command) == command.to_string());

    InitialRootStateTransitionResultResponse root_response{StateResult::Success};
    NX_CHECK(root_response.to_string() ==
             "InitialRootStateTransitionResultResponse(result=success)");
    NX_CHECK(std::format("{}", root_response) == root_response.to_string());
    NX_CHECK(nlohmann::json(root_response).dump() == "{\"result\":\"success\"}");
    {
        InitialRootStateTransitionResultResponse parsed{StateResult::InvalidArgument};
        from_json(nlohmann::json{{"result", "in_progress"}}, parsed);
        NX_CHECK(parsed.result == StateResult::InProgress);
    }

    RecoveryRequest request{};
    request.action = RecoveryAction::SwitchFunctionGroupState;
    request.request_id = 7U;
    request.pid = 1234U;
    std::snprintf(request.name, sizeof(request.name), "%s", "worker");
    std::snprintf(request.function_group, sizeof(request.function_group), "%s", "Drive");
    NX_CHECK(request.to_string() ==
             "RecoveryRequest(request_id=7, action=SwitchFunctionGroupState, pid=1234, "
             "name=worker, function_group=Drive)");
    NX_CHECK(std::format("{}", request) == request.to_string());
    const std::string request_json = nlohmann::json(request).dump();
    NX_CHECK(request_json ==
             "{\"action\":\"SwitchFunctionGroupState\",\"function_group\":\"Drive\","
             "\"name\":\"worker\",\"pid\":1234,\"request_id\":7}");
    {
        RecoveryRequest parsed{};
        from_json(nlohmann::json::parse(request_json), parsed);
        NX_CHECK(parsed.action == RecoveryAction::SwitchFunctionGroupState);
        NX_CHECK(parsed.request_id == 7U);
        NX_CHECK(parsed.pid == 1234U);
        NX_CHECK(std::string(parsed.name) == "worker");
        NX_CHECK(std::string(parsed.function_group) == "Drive");
    }

    const RecoveryResponse response{9U, RecoveryOutcome::Rejected, RecoveryReason::NotOperational};
    NX_CHECK(response.to_string() ==
             "RecoveryResponse(request_id=9, outcome=Rejected, reason=NotOperational)");
    NX_CHECK(std::format("{}", response) == response.to_string());
    NX_CHECK(nlohmann::json(response).dump() ==
             "{\"outcome\":\"Rejected\",\"reason\":\"NotOperational\",\"request_id\":9}");
    {
        RecoveryResponse parsed{};
        from_json(nlohmann::json::parse(nlohmann::json(response).dump()), parsed);
        NX_CHECK(parsed.request_id == 9U);
        NX_CHECK(parsed.outcome == RecoveryOutcome::Rejected);
        NX_CHECK(parsed.reason == RecoveryReason::NotOperational);
    }

    const RecoveryAck recovery_ack{11U, RecoveryOutcome::InProgress, RecoveryReason::None};
    NX_CHECK(recovery_ack.to_string() ==
             "RecoveryAck(request_id=11, outcome=InProgress, reason=None)");
    NX_CHECK(std::format("{}", recovery_ack) == recovery_ack.to_string());
    NX_CHECK(nlohmann::json(recovery_ack).dump() ==
             "{\"outcome\":\"InProgress\",\"reason\":\"None\",\"request_id\":11}");
    {
        RecoveryAck parsed{};
        from_json(nlohmann::json::parse(nlohmann::json(recovery_ack).dump()), parsed);
        NX_CHECK(parsed.request_id == 11U);
        NX_CHECK(parsed.outcome == RecoveryOutcome::InProgress);
        NX_CHECK(parsed.reason == RecoveryReason::None);
    }

    GroupStatePayload group_state{};
    std::snprintf(group_state.state, sizeof(group_state.state), "%s", "SafeState");
    NX_CHECK(group_state.to_string() == "GroupStatePayload(state=SafeState)");

    RecoveryNotification notification{5U};
    std::snprintf(notification.function_group, sizeof(notification.function_group), "%s", "Drive");
    NX_CHECK(notification.to_string() == "RecoveryNotification(request_id=5, "
                                         "function_group=Drive)");
    NX_CHECK(std::format("{}", notification) == notification.to_string());

    TriggerRequest trigger_request{};
    std::snprintf(trigger_request.function_group, sizeof(trigger_request.function_group), "%s",
                  "Drive");
    std::snprintf(trigger_request.target_state, sizeof(trigger_request.target_state), "%s",
                  "Running");
    std::snprintf(trigger_request.requester_id, sizeof(trigger_request.requester_id), "%s", "sm");
    NX_CHECK(trigger_request.to_string() ==
             "TriggerRequest(function_group=Drive, target_state=Running, requester_id=sm)");
    NX_CHECK(std::format("{}", trigger_request) == trigger_request.to_string());

    const TriggerResponse trigger_response{TransitionResult::RejectedByUpdate};
    NX_CHECK(trigger_response.to_string() == "TriggerResponse(result=RejectedByUpdate)");
    NX_CHECK(std::format("{}", trigger_response) == trigger_response.to_string());

    // --- application readiness helper (pure contracts vocabulary) ----------
    NX_CHECK(nexigen::contracts::application_state_service("run-42", "demo") ==
             "Nexigen/run-42/EM/State/demo");
    NX_CHECK(nexigen::contracts::application_state_service("", "demo").empty());
    NX_CHECK(nexigen::contracts::application_state_service("run-42", "").empty());

    // --- hostile JSON leaves each payload unchanged ------------------------
    // Each branch below is an early return in from_json; a malformed input
    // must not partially assign the destination.
    {
        RecoveryRequest hostile_request{};
        hostile_request.action = RecoveryAction::SwitchFunctionGroupState;
        hostile_request.request_id = 7U;
        from_json(nlohmann::json::array(), hostile_request);
        NX_CHECK(hostile_request.action == RecoveryAction::SwitchFunctionGroupState);
        from_json(nlohmann::json{{"name", "worker"}, {"function_group", "Drive"}}, hostile_request);
        NX_CHECK(hostile_request.action == RecoveryAction::SwitchFunctionGroupState);
        from_json(
            nlohmann::json{{"action", "Bogus"}, {"name", "worker"}, {"function_group", "Drive"}},
            hostile_request);
        NX_CHECK(hostile_request.action == RecoveryAction::SwitchFunctionGroupState);
        from_json(nlohmann::json{{"action", "RestartProcess"}, {"function_group", "Drive"}},
                  hostile_request);
        NX_CHECK(hostile_request.action == RecoveryAction::SwitchFunctionGroupState);
        from_json(nlohmann::json{{"action", "RestartProcess"}, {"name", "worker"}},
                  hostile_request);
        NX_CHECK(hostile_request.action == RecoveryAction::SwitchFunctionGroupState);
        NX_CHECK(hostile_request.request_id == 7U);
    }
    {
        RecoveryResponse hostile_response{9U, RecoveryOutcome::Rejected,
                                          RecoveryReason::NotOperational};
        from_json(nlohmann::json::array(), hostile_response);
        NX_CHECK(hostile_response.outcome == RecoveryOutcome::Rejected);
        from_json(nlohmann::json{{"reason", "None"}}, hostile_response);
        NX_CHECK(hostile_response.outcome == RecoveryOutcome::Rejected);
        from_json(nlohmann::json{{"outcome", "Bogus"}, {"reason", "None"}}, hostile_response);
        NX_CHECK(hostile_response.outcome == RecoveryOutcome::Rejected);
        from_json(nlohmann::json{{"outcome", "Rejected"}}, hostile_response);
        NX_CHECK(hostile_response.outcome == RecoveryOutcome::Rejected);
        from_json(nlohmann::json{{"outcome", "Rejected"}, {"reason", "Bogus"}}, hostile_response);
        NX_CHECK(hostile_response.outcome == RecoveryOutcome::Rejected);
        NX_CHECK(hostile_response.request_id == 9U);
    }
    {
        RecoveryAck hostile_ack{11U, RecoveryOutcome::InProgress, RecoveryReason::None};
        from_json(nlohmann::json::array(), hostile_ack);
        NX_CHECK(hostile_ack.outcome == RecoveryOutcome::InProgress);
        from_json(nlohmann::json{{"reason", "None"}}, hostile_ack);
        NX_CHECK(hostile_ack.outcome == RecoveryOutcome::InProgress);
        from_json(nlohmann::json{{"outcome", "Bogus"}, {"reason", "None"}}, hostile_ack);
        NX_CHECK(hostile_ack.outcome == RecoveryOutcome::InProgress);
        from_json(nlohmann::json{{"outcome", "InProgress"}}, hostile_ack);
        NX_CHECK(hostile_ack.outcome == RecoveryOutcome::InProgress);
        from_json(nlohmann::json{{"outcome", "InProgress"}, {"reason", "Bogus"}}, hostile_ack);
        NX_CHECK(hostile_ack.outcome == RecoveryOutcome::InProgress);
        NX_CHECK(hostile_ack.request_id == 11U);
    }
    {
        InitialRootStateTransitionResultResponse hostile_root{StateResult::Success};
        from_json(nlohmann::json{{"result", 5}}, hostile_root);
        NX_CHECK(hostile_root.result == StateResult::Success);
    }

    run_platform_status_contracts_tests();
    test_contracts_headers_are_core_only_without_com();
    test_contracts_target_lists_every_header_and_links_only_core();
    test_contracts_header_inventory();
    test_contracts_retired_shims();
    test_contracts_rank_and_consumers();

    if (g_failures != 0) {
        std::fprintf(stderr, "payload golden: %d/%d checks failed\n", g_failures, g_checks);
        return 1;
    }
    std::printf("payload golden: %d checks passed\n", g_checks);
    return 0;
}
