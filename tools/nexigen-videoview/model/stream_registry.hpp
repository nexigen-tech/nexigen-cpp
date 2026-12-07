// nexigen-videoview — live and offline stream inventory (change video-streams).
#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "stream_entry.hpp"

namespace nexigen::videoview {

/// @brief Ordered stream inventory with live TTL expiry and display aliases.
///
/// Live entries are refreshed by schema announcements and expire when a
/// producer stops announcing for longer than `ttl_ns`. Offline entries belong
/// to the opened session and persist until the registry is cleared.
class StreamRegistry {
public:
    /// @brief Default live-entry TTL: five seconds without an announcement.
    ///
    /// Pinned here (design open question) so the list drops a stopped producer
    /// quickly while tolerating a normal schema re-announcement interval.
    static constexpr std::uint64_t kDefaultTtlNs = 5'000'000'000ULL;

    /// @brief Construct a registry.
    /// @param ttl_ns Live-entry TTL in nanoseconds.
    /// @param max_live_entries Live-entry cap; zero means unbounded.
    explicit StreamRegistry(std::uint64_t ttl_ns = kDefaultTtlNs,
                            std::size_t max_live_entries = 0U) noexcept
        : ttl_ns_(ttl_ns), max_live_entries_(max_live_entries) {}

    /// @brief Insert or refresh a live entry.
    ///
    /// A second producer announcing the same name does not merge frames: the
    /// entry is flagged `duplicate` and the newest metadata wins.
    ///
    /// @param entry Entry metadata; `last_seen_ns` should be set to the
    ///        announcement time.
    /// @return `true` when the entry was new, `false` when it was refreshed.
    bool add_live(const StreamEntry& entry);

    /// @brief Insert an offline entry for the opened session.
    /// @param entry Entry metadata with `kind == Offline`.
    void add_offline(const StreamEntry& entry);

    /// @brief Drop live entries whose last announcement is older than the TTL.
    /// @param now_ns Current monotonic time.
    /// @return Number of entries removed.
    std::size_t expire(std::uint64_t now_ns) noexcept;

    /// @brief Remove every entry, live and offline.
    void clear() noexcept;

    /// @brief Remove only the offline entries.
    void clear_offline() noexcept;

    /// @brief Find an entry by wire name or alias.
    /// @param name Stream name or display alias.
    /// @return The entry, or `nullptr` when absent.
    [[nodiscard]] const StreamEntry* find(std::string_view name) const noexcept;

    /// @brief Assign a display alias to a named stream.
    /// @param name Wire stream name.
    /// @param alias Human label; empty clears the alias.
    /// @return `true` when the stream exists.
    bool set_alias(std::string_view name, std::string_view alias);

    /// @brief All entries in list order.
    /// @return Live and offline entries.
    [[nodiscard]] const std::vector<StreamEntry>& entries() const noexcept { return entries_; }

    /// @brief Number of entries.
    /// @return Live plus offline count.
    [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }

    /// @brief Configured TTL.
    /// @return TTL in nanoseconds.
    [[nodiscard]] std::uint64_t ttl_ns() const noexcept { return ttl_ns_; }

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable registry summary.
    [[nodiscard]] std::string to_string() const;

private:
    std::vector<StreamEntry> entries_{};  ///< List order.
    std::uint64_t ttl_ns_{kDefaultTtlNs}; ///< Live-entry TTL.
    std::size_t max_live_entries_{0U};    ///< Live-entry cap; zero unbounded.

    friend void to_json(nlohmann::json& j, const StreamRegistry& registry);
    friend void from_json(const nlohmann::json& j, StreamRegistry& registry) noexcept;
};

/// @brief Free diagnostic mirror of `StreamRegistry::to_string`.
/// @param registry Registry to render.
/// @return The same text.
[[nodiscard]] inline std::string to_string(const StreamRegistry& registry) {
    return registry.to_string();
}

/// @brief ADL JSON writer for a registry snapshot.
/// @param j Destination object.
/// @param registry Registry to serialize.
void to_json(nlohmann::json& j, const StreamRegistry& registry);

/// @brief Non-throwing ADL JSON reader for a registry snapshot.
/// @param j Source object.
/// @param registry Destination; ill-typed fields remain unchanged.
void from_json(const nlohmann::json& j, StreamRegistry& registry) noexcept;

} // namespace nexigen::videoview

/// @brief `std::formatter` for `StreamRegistry`.
template <>
struct std::formatter<nexigen::videoview::StreamRegistry> : std::formatter<std::string_view> {
    /// @brief Format the diagnostic text.
    template <class Ctx>
    auto format(const nexigen::videoview::StreamRegistry& registry, Ctx& ctx) const {
        const std::string text = registry.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
