// nexigen-videoview — stream inventory implementation (change video-streams).
#include "stream_registry.hpp"

#include <algorithm>

namespace nexigen::videoview {

namespace {

[[nodiscard]] bool same_name(const StreamEntry& entry, std::string_view name) noexcept {
    return entry.name == name;
}

[[nodiscard]] std::size_t live_count(const std::vector<StreamEntry>& entries) noexcept {
    return static_cast<std::size_t>(
        std::count_if(entries.begin(), entries.end(),
                      [](const StreamEntry& entry) { return entry.kind == StreamKind::Live; }));
}

} // namespace

bool StreamRegistry::add_live(const StreamEntry& entry) {
    const auto existing =
        std::find_if(entries_.begin(), entries_.end(),
                     [&](const StreamEntry& value) { return same_name(value, entry.name); });
    if (existing == entries_.end()) {
        if (max_live_entries_ != 0U && live_count(entries_) >= max_live_entries_) {
            return false;
        }
        StreamEntry stored = entry;
        stored.kind = StreamKind::Live;
        entries_.push_back(std::move(stored));
        return true;
    }
    const StreamEntry previous = *existing;
    *existing = entry;
    existing->kind = StreamKind::Live;
    existing->alias = previous.alias;
    existing->duplicate = true;
    return false;
}

void StreamRegistry::add_offline(const StreamEntry& entry) {
    StreamEntry stored = entry;
    stored.kind = StreamKind::Offline;
    const auto existing =
        std::find_if(entries_.begin(), entries_.end(),
                     [&](const StreamEntry& value) { return same_name(value, entry.name); });
    if (existing == entries_.end()) {
        entries_.push_back(std::move(stored));
        return;
    }
    *existing = std::move(stored);
}

std::size_t StreamRegistry::expire(std::uint64_t now_ns) noexcept {
    const auto first_removed =
        std::remove_if(entries_.begin(), entries_.end(), [&](const StreamEntry& entry) {
            if (entry.kind != StreamKind::Live) {
                return false;
            }
            return now_ns > entry.last_seen_ns && now_ns - entry.last_seen_ns > ttl_ns_;
        });
    const auto removed = static_cast<std::size_t>(std::distance(first_removed, entries_.end()));
    entries_.erase(first_removed, entries_.end());
    return removed;
}

void StreamRegistry::clear() noexcept {
    entries_.clear();
}

void StreamRegistry::clear_offline() noexcept {
    entries_.erase(
        std::remove_if(entries_.begin(), entries_.end(),
                       [](const StreamEntry& entry) { return entry.kind == StreamKind::Offline; }),
        entries_.end());
}

const StreamEntry* StreamRegistry::find(std::string_view name) const noexcept {
    for (const auto& entry : entries_) {
        if (entry.name == name) {
            return &entry;
        }
    }
    for (const auto& entry : entries_) {
        if (!entry.alias.empty() && entry.alias == name) {
            return &entry;
        }
    }
    return nullptr;
}

bool StreamRegistry::set_alias(std::string_view name, std::string_view alias) {
    for (auto& entry : entries_) {
        if (entry.name == name) {
            entry.alias = std::string(alias);
            return true;
        }
    }
    return false;
}

std::string StreamRegistry::to_string() const {
    return std::format("StreamRegistry(entries={}, live={}, offline={}, ttl_ns={}, max_live={})",
                       entries_.size(), live_count(entries_),
                       entries_.size() - live_count(entries_), ttl_ns_, max_live_entries_);
}

void to_json(nlohmann::json& j, const StreamRegistry& registry) {
    j = nlohmann::json{{"ttl_ns", registry.ttl_ns_},
                       {"max_live_entries", registry.max_live_entries_},
                       {"entries", registry.entries_}};
}

void from_json(const nlohmann::json& j, StreamRegistry& registry) noexcept {
    if (!j.is_object()) {
        return;
    }
    if (const auto it = j.find("ttl_ns"); it != j.end() && it->is_number_unsigned()) {
        registry.ttl_ns_ = it->get<std::uint64_t>();
    }
    if (const auto it = j.find("max_live_entries"); it != j.end() && it->is_number_unsigned()) {
        registry.max_live_entries_ = it->get<std::size_t>();
    }
    if (const auto it = j.find("entries"); it != j.end() && it->is_array()) {
        registry.entries_.clear();
        for (const auto& entry : *it) {
            if (entry.is_object()) {
                registry.entries_.push_back(entry.get<StreamEntry>());
            }
        }
    }
}

} // namespace nexigen::videoview
