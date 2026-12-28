// nexigen::phm — compiled diagnostics and JSON for PHM status snapshot PODs.
#include <nexigen/phm/phm_process_status.hpp>
#include <nexigen/phm/phm_status_snapshot.hpp>

#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/contracts/recovery_action.hpp>
#include <nexigen/core/json_field.hpp>

namespace nexigen::phm {

namespace {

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

[[nodiscard]] bool read_optional_bool_byte(const nlohmann::json& j, const char* key,
                                           std::uint8_t& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (it->is_boolean()) {
        out = it->get<bool>() ? 1U : 0U;
        return true;
    }
    if (it->is_number_unsigned()) {
        std::uint64_t value = 0;
        if (!core::json_field::to_unsigned(*it, value) || value > 1U) {
            return false;
        }
        out = static_cast<std::uint8_t>(value);
        return true;
    }
    if (it->is_number_integer()) {
        std::int64_t value = 0;
        if (!core::json_field::to_signed(*it, value) || value < 0 || value > 1) {
            return false;
        }
        out = static_cast<std::uint8_t>(value);
        return true;
    }
    return false;
}

[[nodiscard]] bool read_process_health_fields(const nlohmann::json& j, PhmProcessStatus& parsed,
                                              std::string& name, std::uint64_t& flags) noexcept {
    return read_bounded(j, "name", sizeof(parsed.name), name) &&
           read_optional_enum_field(j, "supervision", parsed.supervision) &&
           read_optional_enum_field(j, "health", parsed.health) &&
           read_optional_bool_byte(j, "health_reported", parsed.health_reported) &&
           read_optional_bool_byte(j, "claim_required", parsed.claim_required) &&
           read_optional_bool_byte(j, "claim_verified", parsed.claim_verified) &&
           read_optional_bool_byte(j, "suspended", parsed.suspended) &&
           read_optional_bool_byte(j, "has_checkpoint", parsed.has_checkpoint) &&
           read_optional_unsigned(j, "flags", flags);
}

[[nodiscard]] bool read_process_freshness_fields(const nlohmann::json& j,
                                                 PhmProcessStatus& parsed) noexcept {
    return read_optional_unsigned(j, "last_checkpoint_id", parsed.last_checkpoint_id) &&
           read_optional_unsigned(j, "checkpoints_accepted_total",
                                  parsed.checkpoints_accepted_total) &&
           read_optional_unsigned(j, "last_checkpoint_mono_ns", parsed.last_checkpoint_mono_ns) &&
           read_optional_unsigned(j, "last_fault_mono_ns", parsed.last_fault_mono_ns) &&
           read_optional_unsigned(j, "last_recovery_mono_ns", parsed.last_recovery_mono_ns) &&
           read_optional_enum_field(j, "last_fault", parsed.last_fault) &&
           read_optional_enum_field(j, "last_recovery", parsed.last_recovery) &&
           read_optional_unsigned(j, "last_watchdog_mono_ns", parsed.last_watchdog_mono_ns);
}

[[nodiscard]] bool apply_process_flag(const nlohmann::json& j, const char* key, std::uint8_t bit,
                                      std::uint8_t& flags) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_boolean()) {
        return false;
    }
    if (it->get<bool>()) {
        flags |= bit;
    } else {
        flags &= static_cast<std::uint8_t>(~bit);
    }
    return true;
}

[[nodiscard]] bool parse_process(const nlohmann::json& j, PhmProcessStatus& process) noexcept {
    if (!j.is_object()) {
        return false;
    }
    PhmProcessStatus parsed = process;
    std::string name{parsed.name_text()};
    std::uint64_t flags = parsed.flags;
    if (!read_process_health_fields(j, parsed, name, flags) ||
        !read_process_freshness_fields(j, parsed) || flags > 0xFFU) {
        return false;
    }
    parsed.flags = static_cast<std::uint8_t>(flags);
    if (!apply_process_flag(j, "has_fault", kPhmProcessFlagHasFault, parsed.flags) ||
        !apply_process_flag(j, "has_recovery", kPhmProcessFlagHasRecovery, parsed.flags)) {
        return false;
    }
    parsed.set_name(name);
    process = parsed;
    return true;
}

[[nodiscard]] bool read_process_array(const nlohmann::json& j, PhmStatusSnapshot& parsed,
                                      std::uint64_t& process_count) noexcept {
    const auto processes_it = j.find("processes");
    if (processes_it == j.end()) {
        return true;
    }
    if (!processes_it->is_array() || processes_it->size() > kPhmStatusMaxProcesses) {
        return false;
    }
    for (std::size_t i = 0; i < processes_it->size(); ++i) {
        PhmProcessStatus entry{};
        if (!parse_process((*processes_it)[i], entry)) {
            return false;
        }
        parsed.processes[i] = entry;
    }
    for (std::size_t i = processes_it->size(); i < kPhmStatusMaxProcesses; ++i) {
        parsed.processes[i] = PhmProcessStatus{};
    }
    if (j.find("process_count") == j.end()) {
        process_count = processes_it->size();
    }
    return true;
}

[[nodiscard]] bool read_snapshot_counters(const nlohmann::json& j, PhmStatusSnapshot& parsed,
                                          std::uint64_t& version, std::uint64_t& process_count,
                                          std::uint64_t& flags) noexcept {
    return read_optional_unsigned(j, "version", version) &&
           read_optional_unsigned(j, "process_count", process_count) &&
           read_optional_unsigned(j, "flags", flags) &&
           read_optional_unsigned(j, "heartbeat_seq", parsed.heartbeat_seq) &&
           read_optional_unsigned(j, "mono_ns", parsed.mono_ns) &&
           read_optional_unsigned(j, "watchdog_feeds_total", parsed.watchdog_feeds_total) &&
           read_optional_unsigned(j, "last_watchdog_mono_ns", parsed.last_watchdog_mono_ns);
}

[[nodiscard]] bool read_snapshot_owner(const nlohmann::json& j,
                                       PhmStatusSnapshot& parsed) noexcept {
    const auto id_it = j.find("owner");
    if (id_it == j.end()) {
        return true;
    }
    if (!id_it->is_string()) {
        return false;
    }
    const auto* const text = id_it->get_ptr<const nlohmann::json::string_t*>();
    if (text == nullptr) {
        return false;
    }
    auto id = core::AppId::create(std::string_view(*text));
    if (!id) {
        return false;
    }
    parsed.owner = *id;
    return true;
}

[[nodiscard]] bool read_snapshot_truncated(const nlohmann::json& j, std::uint64_t& flags) noexcept {
    const auto it = j.find("truncated");
    if (it == j.end()) {
        return true;
    }
    if (!it->is_boolean()) {
        return false;
    }
    if (it->get<bool>()) {
        flags |= kPhmStatusFlagTruncated;
    } else {
        flags &= static_cast<std::uint8_t>(~kPhmStatusFlagTruncated);
    }
    return true;
}

} // namespace

std::string PhmProcessStatus::to_string() const {
    return std::format(
        "PhmProcessStatus(name={}, supervision={}, health={}, health_reported={}, "
        "claim_required={}, claim_verified={}, suspended={}, has_checkpoint={}, "
        "checkpoints_accepted_total={}, last_checkpoint_id={}, last_checkpoint_mono_ns={}, "
        "has_fault={}, last_fault={}, last_fault_mono_ns={}, has_recovery={}, last_recovery={}, "
        "last_recovery_mono_ns={}, last_watchdog_mono_ns={})",
        name_text(), nexigen::phm::to_string(supervision), nexigen::phm::to_string(health),
        health_reported, claim_required, claim_verified, suspended, has_checkpoint,
        checkpoints_accepted_total, last_checkpoint_id, last_checkpoint_mono_ns, has_fault(),
        nexigen::phm::to_string(last_fault), last_fault_mono_ns, has_recovery(),
        nexigen::contracts::to_string(last_recovery), last_recovery_mono_ns, last_watchdog_mono_ns);
}

void to_json(nlohmann::json& j, const PhmProcessStatus& process) {
    j = nlohmann::json{{"name", std::string(process.name_text())},
                       {"supervision", process.supervision},
                       {"health", process.health},
                       {"health_reported", process.health_reported != 0U},
                       {"claim_required", process.claim_required != 0U},
                       {"claim_verified", process.claim_verified != 0U},
                       {"suspended", process.suspended != 0U},
                       {"has_checkpoint", process.has_checkpoint != 0U},
                       {"flags", process.flags},
                       {"has_fault", process.has_fault()},
                       {"has_recovery", process.has_recovery()},
                       {"last_checkpoint_id", process.last_checkpoint_id},
                       {"checkpoints_accepted_total", process.checkpoints_accepted_total},
                       {"last_checkpoint_mono_ns", process.last_checkpoint_mono_ns},
                       {"last_fault_mono_ns", process.last_fault_mono_ns},
                       {"last_recovery_mono_ns", process.last_recovery_mono_ns},
                       {"last_fault", process.last_fault},
                       {"last_recovery", process.last_recovery},
                       {"last_watchdog_mono_ns", process.last_watchdog_mono_ns}};
}

void from_json(const nlohmann::json& j, PhmProcessStatus& process) noexcept {
    PhmProcessStatus parsed = process;
    if (!j.is_object()) {
        return;
    }
    if (!parse_process(j, parsed)) {
        return;
    }
    process = parsed;
}

std::string PhmStatusSnapshot::to_string() const {
    std::string out = std::format(
        "PhmStatusSnapshot(version={}, owner={}, watchdog_state={}, truncated={}, "
        "heartbeat_seq={}, mono_ns={}, watchdog_feeds_total={}, last_watchdog_mono_ns={}, "
        "process_count={}, processes=[",
        version, owner.to_string(), nexigen::phm::to_string(watchdog_state), truncated(),
        heartbeat_seq, mono_ns, watchdog_feeds_total, last_watchdog_mono_ns,
        static_cast<unsigned>(process_count));
    const std::size_t count = process_count < kPhmStatusMaxProcesses
                                  ? static_cast<std::size_t>(process_count)
                                  : kPhmStatusMaxProcesses;
    for (std::size_t i = 0; i < count; ++i) {
        if (i != 0U) {
            out += ", ";
        }
        out += processes[i].to_string();
    }
    out += "])";
    return out;
}

void to_json(nlohmann::json& j, const PhmStatusSnapshot& snapshot) {
    nlohmann::json list = nlohmann::json::array();
    const std::size_t count = snapshot.process_count < kPhmStatusMaxProcesses
                                  ? static_cast<std::size_t>(snapshot.process_count)
                                  : kPhmStatusMaxProcesses;
    for (std::size_t i = 0; i < count; ++i) {
        list.push_back(snapshot.processes[i]);
    }
    j = nlohmann::json{{"version", snapshot.version},
                       {"owner", snapshot.owner},
                       {"watchdog_state", snapshot.watchdog_state},
                       {"truncated", snapshot.truncated()},
                       {"flags", snapshot.flags},
                       {"heartbeat_seq", snapshot.heartbeat_seq},
                       {"mono_ns", snapshot.mono_ns},
                       {"watchdog_feeds_total", snapshot.watchdog_feeds_total},
                       {"last_watchdog_mono_ns", snapshot.last_watchdog_mono_ns},
                       {"process_count", snapshot.process_count},
                       {"processes", std::move(list)}};
}

void from_json(const nlohmann::json& j, PhmStatusSnapshot& snapshot) noexcept {
    if (!j.is_object()) {
        return;
    }
    PhmStatusSnapshot parsed = snapshot;
    std::uint64_t version = parsed.version;
    std::uint64_t process_count = parsed.process_count;
    std::uint64_t flags = parsed.flags;
    if (!read_snapshot_counters(j, parsed, version, process_count, flags) ||
        !read_optional_enum_field(j, "watchdog_state", parsed.watchdog_state) ||
        version > 0xFFFFU || process_count > kPhmStatusMaxProcesses || flags > 0xFFU ||
        !read_snapshot_owner(j, parsed) || !read_snapshot_truncated(j, flags) ||
        !read_process_array(j, parsed, process_count)) {
        return;
    }
    parsed.version = static_cast<std::uint16_t>(version);
    parsed.process_count = static_cast<std::uint16_t>(process_count);
    parsed.flags = static_cast<std::uint8_t>(flags);
    snapshot = parsed;
}

} // namespace nexigen::phm
