// nexigen::exec — compiled diagnostics and JSON for the EM status snapshot PODs.
#include <nexigen/exec/suite/suite_status_app.hpp>
#include <nexigen/exec/suite/suite_status_snapshot.hpp>

#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/contracts/app_state.hpp>
#include <nexigen/core/json_field.hpp>

namespace nexigen::exec {

namespace {

using core::json_field::read_optional_bool;
using core::json_field::read_optional_string;
using core::json_field::read_optional_unsigned;

[[nodiscard]] bool read_bounded(const nlohmann::json& j, const char* key, std::size_t capacity,
                                std::string& out) noexcept {
    std::string text = out;
    if (!read_optional_string(j, key, text) || text.size() > capacity) {
        return false;
    }
    out = std::move(text);
    return true;
}

template <class Enum>
[[nodiscard]] bool read_optional_enum_field(const nlohmann::json& j, const char* key,
                                            Enum& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
    if (text == nullptr) {
        return false;
    }
    Enum parsed = out;
    if (!from_string(std::string_view(*text), parsed)) {
        return false;
    }
    out = parsed;
    return true;
}

[[nodiscard]] bool read_app_id_field(const nlohmann::json& j, const char* key,
                                     core::AppId& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
    if (text == nullptr) {
        return false;
    }
    auto parsed = core::AppId::create(std::string_view(*text));
    if (!parsed) {
        return false;
    }
    out = *parsed;
    return true;
}

[[nodiscard]] bool read_app_identity_fields(const nlohmann::json& j, SuiteStatusApp& parsed,
                                            std::string& name, std::string& instance) noexcept {
    return read_bounded(j, "app", sizeof(parsed.app), name) &&
           read_bounded(j, "instance", sizeof(parsed.instance), instance) &&
           read_app_id_field(j, "app_id", parsed.app_id) &&
           read_optional_unsigned(j, "pid", parsed.pid) &&
           read_optional_unsigned(j, "attempt", parsed.attempt) &&
           read_optional_unsigned(j, "restarts_used", parsed.restarts_used);
}

[[nodiscard]] bool read_app_state_fields(const nlohmann::json& j, SuiteStatusApp& parsed,
                                         std::uint64_t& flags, std::uint64_t& start_ticks,
                                         std::uint64_t& last_change,
                                         std::uint64_t& last_phase) noexcept {
    return read_optional_enum_field(j, "lifecycle", parsed.lifecycle) &&
           read_optional_enum_field(j, "state", parsed.state) &&
           read_optional_enum_field(j, "phase", parsed.phase) &&
           read_optional_unsigned(j, "flags", flags) &&
           read_optional_unsigned(j, "start_ticks", start_ticks) &&
           read_optional_unsigned(j, "last_change_mono_ns", last_change) &&
           read_optional_unsigned(j, "last_phase_mono_ns", last_phase);
}

[[nodiscard]] bool apply_reported_flag(const nlohmann::json& j, std::uint64_t& flags) noexcept {
    const auto reported = j.find("phase_reported");
    if (reported == j.end()) {
        return true;
    }
    if (!reported->is_boolean()) {
        return false;
    }
    if (reported->get<bool>()) {
        flags |= kSuiteStatusFlagPhaseReported;
    } else {
        flags &= static_cast<std::uint8_t>(~kSuiteStatusFlagPhaseReported);
    }
    return true;
}

[[nodiscard]] bool parse_app(const nlohmann::json& j, SuiteStatusApp& app) noexcept {
    if (!j.is_object()) {
        return false;
    }
    SuiteStatusApp parsed = app;
    std::string name{parsed.app_text()};
    std::string instance{parsed.instance_text()};
    std::uint64_t flags = parsed.flags;
    std::uint64_t start_ticks = parsed.start_ticks;
    std::uint64_t last_change = parsed.last_change_mono_ns;
    std::uint64_t last_phase = parsed.last_phase_mono_ns;
    if (!read_app_identity_fields(j, parsed, name, instance) ||
        !read_app_state_fields(j, parsed, flags, start_ticks, last_change, last_phase) ||
        !apply_reported_flag(j, flags) || flags > 0xFFU) {
        return false;
    }
    parsed.flags = static_cast<std::uint8_t>(flags);
    parsed.start_ticks = start_ticks;
    parsed.last_change_mono_ns = last_change;
    parsed.last_phase_mono_ns = last_phase;
    parsed.set_app(name);
    parsed.set_instance(instance);
    app = parsed;
    return true;
}

} // namespace

std::string SuiteStatusApp::to_string() const {
    return std::format(
        "SuiteStatusApp(app={}, instance={}, app_id={}, pid={}, attempt={}, restarts_used={}, "
        "lifecycle={}, state={}, phase={}, phase_reported={}, start_ticks={}, "
        "last_change_mono_ns={}, last_phase_mono_ns={})",
        app_text(), instance_text(), app_id.to_string(), pid, attempt, restarts_used,
        nexigen::exec::to_string(lifecycle), nexigen::contracts::to_string(state),
        nexigen::contracts::to_string(phase), phase_reported(), start_ticks, last_change_mono_ns,
        last_phase_mono_ns);
}

void to_json(nlohmann::json& j, const SuiteStatusApp& app) {
    j = nlohmann::json{{"app", std::string(app.app_text())},
                       {"instance", std::string(app.instance_text())},
                       {"app_id", app.app_id},
                       {"pid", app.pid},
                       {"attempt", app.attempt},
                       {"restarts_used", app.restarts_used},
                       {"lifecycle", app.lifecycle},
                       {"state", app.state},
                       {"phase", app.phase},
                       {"flags", app.flags},
                       {"phase_reported", app.phase_reported()},
                       {"start_ticks", app.start_ticks},
                       {"last_change_mono_ns", app.last_change_mono_ns},
                       {"last_phase_mono_ns", app.last_phase_mono_ns}};
}

void from_json(const nlohmann::json& j, SuiteStatusApp& app) noexcept {
    SuiteStatusApp parsed = app;
    if (parse_app(j, parsed)) {
        app = parsed;
    }
}

std::string SuiteStatusSnapshot::to_string() const {
    std::string out = std::format(
        "SuiteStatusSnapshot(version={}, owner={}, run_id={}, pid={}, suite_state={}, "
        "start_ticks={}, heartbeat_seq={}, mono_ns={}, app_count={}, apps=[",
        version, owner.to_string(), run_id_text(), pid, nexigen::exec::to_string(suite_state),
        start_ticks, heartbeat_seq, mono_ns, static_cast<unsigned>(app_count));
    const std::size_t count =
        app_count < kMaxSuiteStatusApps ? static_cast<std::size_t>(app_count) : kMaxSuiteStatusApps;
    for (std::size_t i = 0; i < count; ++i) {
        if (i != 0U) {
            out += ", ";
        }
        out += apps[i].to_string();
    }
    out += "])";
    return out;
}

void to_json(nlohmann::json& j, const SuiteStatusSnapshot& snapshot) {
    nlohmann::json list = nlohmann::json::array();
    const std::size_t count = snapshot.app_count < kMaxSuiteStatusApps
                                  ? static_cast<std::size_t>(snapshot.app_count)
                                  : kMaxSuiteStatusApps;
    for (std::size_t i = 0; i < count; ++i) {
        list.push_back(snapshot.apps[i]);
    }
    j = nlohmann::json{{"version", snapshot.version},
                       {"app_count", snapshot.app_count},
                       {"owner", snapshot.owner},
                       {"run_id", std::string(snapshot.run_id_text())},
                       {"pid", snapshot.pid},
                       {"suite_state", snapshot.suite_state},
                       {"start_ticks", snapshot.start_ticks},
                       {"heartbeat_seq", snapshot.heartbeat_seq},
                       {"mono_ns", snapshot.mono_ns},
                       {"apps", std::move(list)}};
}

namespace {

[[nodiscard]] bool read_snapshot_identity(const nlohmann::json& j, SuiteStatusSnapshot& parsed,
                                          std::string& run_id, std::uint64_t& version,
                                          std::uint64_t& app_count, std::uint32_t& pid) noexcept {
    return read_bounded(j, "run_id", sizeof(parsed.run_id), run_id) &&
           read_app_id_field(j, "owner", parsed.owner) &&
           read_optional_unsigned(j, "version", version) &&
           read_optional_unsigned(j, "app_count", app_count) &&
           read_optional_unsigned(j, "pid", pid);
}

[[nodiscard]] bool read_snapshot_state(const nlohmann::json& j, SuiteStatusSnapshot& parsed,
                                       std::uint64_t& start_ticks, std::uint64_t& heartbeat_seq,
                                       std::uint64_t& mono_ns) noexcept {
    return read_optional_enum_field(j, "suite_state", parsed.suite_state) &&
           read_optional_unsigned(j, "start_ticks", start_ticks) &&
           read_optional_unsigned(j, "heartbeat_seq", heartbeat_seq) &&
           read_optional_unsigned(j, "mono_ns", mono_ns);
}

[[nodiscard]] bool read_snapshot_apps(const nlohmann::json& j, SuiteStatusSnapshot& parsed,
                                      std::uint64_t& app_count) noexcept {
    const auto apps_it = j.find("apps");
    if (apps_it == j.end()) {
        return true;
    }
    if (!apps_it->is_array() || apps_it->size() > kMaxSuiteStatusApps) {
        return false;
    }
    for (std::size_t i = 0; i < apps_it->size(); ++i) {
        SuiteStatusApp entry{};
        if (!parse_app((*apps_it)[i], entry)) {
            return false;
        }
        parsed.apps[i] = entry;
    }
    for (std::size_t i = apps_it->size(); i < kMaxSuiteStatusApps; ++i) {
        parsed.apps[i] = SuiteStatusApp{};
    }
    if (j.find("app_count") == j.end()) {
        app_count = apps_it->size();
    }
    return true;
}

} // namespace

void from_json(const nlohmann::json& j, SuiteStatusSnapshot& snapshot) noexcept {
    if (!j.is_object()) {
        return;
    }
    SuiteStatusSnapshot parsed = snapshot;
    std::string run_id{parsed.run_id_text()};
    std::uint64_t version = parsed.version;
    std::uint64_t app_count = parsed.app_count;
    std::uint32_t pid = parsed.pid;
    std::uint64_t start_ticks = parsed.start_ticks;
    std::uint64_t heartbeat_seq = parsed.heartbeat_seq;
    std::uint64_t mono_ns = parsed.mono_ns;
    if (!read_snapshot_identity(j, parsed, run_id, version, app_count, pid) ||
        !read_snapshot_state(j, parsed, start_ticks, heartbeat_seq, mono_ns) || version > 0xFFFFU ||
        app_count > kMaxSuiteStatusApps || !read_snapshot_apps(j, parsed, app_count)) {
        return;
    }
    parsed.version = static_cast<std::uint16_t>(version);
    parsed.app_count = static_cast<std::uint16_t>(app_count);
    parsed.pid = pid;
    parsed.start_ticks = start_ticks;
    parsed.heartbeat_seq = heartbeat_seq;
    parsed.mono_ns = mono_ns;
    parsed.set_run_id(run_id);
    snapshot = parsed;
}

} // namespace nexigen::exec
