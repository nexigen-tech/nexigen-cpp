// nexigen::contracts — compiled diagnostics and JSON for SM status snapshot PODs.
#include <nexigen/contracts/sm_group_status.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>

#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/core/json_field.hpp>

namespace nexigen::contracts {

namespace {

[[nodiscard]] bool read_bounded(const nlohmann::json& j, const char* key, std::size_t capacity,
                                std::string& out) noexcept {
    std::string text = out;
    if (!core::detail::read_optional_string(j, key, text) || text.size() > capacity) {
        return false;
    }
    out = std::move(text);
    return true;
}

[[nodiscard]] bool parse_group(const nlohmann::json& j, SmGroupStatus& group) noexcept {
    if (!j.is_object()) {
        return false;
    }
    SmGroupStatus parsed = group;
    std::string name{parsed.name_text()};
    std::string state{parsed.state_text()};
    if (!read_bounded(j, "name", sizeof(parsed.name), name) ||
        !read_bounded(j, "state", sizeof(parsed.state), state) ||
        !core::detail::read_optional_unsigned(j, "last_change_mono_ns",
                                              parsed.last_change_mono_ns)) {
        return false;
    }
    parsed.set_name(name);
    parsed.set_state(state);
    group = parsed;
    return true;
}

[[nodiscard]] bool read_sm_snapshot_fields(const nlohmann::json& j, SmStatusSnapshot& parsed,
                                           std::uint64_t& version,
                                           std::uint64_t& group_count) noexcept {
    return core::detail::read_optional_unsigned(j, "version", version) &&
           core::detail::read_optional_unsigned(j, "group_count", group_count) &&
           core::detail::read_optional_unsigned(j, "heartbeat_seq", parsed.heartbeat_seq) &&
           core::detail::read_optional_unsigned(j, "mono_ns", parsed.mono_ns);
}

[[nodiscard]] bool read_sm_snapshot_owner(const nlohmann::json& j,
                                          SmStatusSnapshot& parsed) noexcept {
    const auto owner_it = j.find("owner");
    if (owner_it == j.end()) {
        return true;
    }
    if (!owner_it->is_string()) {
        return false;
    }
    const auto* const text = owner_it->get_ptr<const nlohmann::json::string_t*>();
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

[[nodiscard]] bool read_sm_snapshot_groups(const nlohmann::json& j, SmStatusSnapshot& parsed,
                                           std::uint64_t& group_count) noexcept {
    const auto groups_it = j.find("groups");
    if (groups_it == j.end()) {
        return true;
    }
    if (!groups_it->is_array() || groups_it->size() > kSmStatusMaxGroups) {
        return false;
    }
    for (std::size_t i = 0; i < groups_it->size(); ++i) {
        SmGroupStatus entry{};
        if (!parse_group((*groups_it)[i], entry)) {
            return false;
        }
        parsed.groups[i] = entry;
    }
    for (std::size_t i = groups_it->size(); i < kSmStatusMaxGroups; ++i) {
        parsed.groups[i] = SmGroupStatus{};
    }
    if (j.find("group_count") == j.end()) {
        group_count = groups_it->size();
    }
    return true;
}

} // namespace

std::string SmGroupStatus::to_string() const {
    return std::format("SmGroupStatus(name={}, state={}, last_change_mono_ns={})", name_text(),
                       state_text(), last_change_mono_ns);
}

void to_json(nlohmann::json& j, const SmGroupStatus& group) {
    j = nlohmann::json{{"name", std::string(group.name_text())},
                       {"state", std::string(group.state_text())},
                       {"last_change_mono_ns", group.last_change_mono_ns}};
}

void from_json(const nlohmann::json& j, SmGroupStatus& group) noexcept {
    SmGroupStatus parsed = group;
    if (parse_group(j, parsed)) {
        group = parsed;
    }
}

std::string SmStatusSnapshot::to_string() const {
    std::string out = std::format(
        "SmStatusSnapshot(version={}, owner={}, heartbeat_seq={}, mono_ns={}, group_count={}, "
        "groups=[",
        version, owner.to_string(), heartbeat_seq, mono_ns, static_cast<unsigned>(group_count));
    const std::size_t count = group_count < kSmStatusMaxGroups
                                  ? static_cast<std::size_t>(group_count)
                                  : kSmStatusMaxGroups;
    for (std::size_t i = 0; i < count; ++i) {
        if (i != 0U) {
            out += ", ";
        }
        out += groups[i].to_string();
    }
    out += "])";
    return out;
}

void to_json(nlohmann::json& j, const SmStatusSnapshot& snapshot) {
    nlohmann::json list = nlohmann::json::array();
    const std::size_t count = snapshot.group_count < kSmStatusMaxGroups
                                  ? static_cast<std::size_t>(snapshot.group_count)
                                  : kSmStatusMaxGroups;
    for (std::size_t i = 0; i < count; ++i) {
        list.push_back(snapshot.groups[i]);
    }
    j = nlohmann::json{{"version", snapshot.version},
                       {"owner", snapshot.owner},
                       {"heartbeat_seq", snapshot.heartbeat_seq},
                       {"mono_ns", snapshot.mono_ns},
                       {"group_count", snapshot.group_count},
                       {"groups", std::move(list)}};
}

void from_json(const nlohmann::json& j, SmStatusSnapshot& snapshot) noexcept {
    if (!j.is_object()) {
        return;
    }
    SmStatusSnapshot parsed = snapshot;
    std::uint64_t version = parsed.version;
    std::uint64_t group_count = parsed.group_count;
    if (!read_sm_snapshot_fields(j, parsed, version, group_count) || version > 0xFFFFU ||
        group_count > kSmStatusMaxGroups || !read_sm_snapshot_owner(j, parsed) ||
        !read_sm_snapshot_groups(j, parsed, group_count)) {
        return;
    }
    parsed.version = static_cast<std::uint16_t>(version);
    parsed.group_count = static_cast<std::uint16_t>(group_count);
    snapshot = parsed;
}

} // namespace nexigen::contracts
