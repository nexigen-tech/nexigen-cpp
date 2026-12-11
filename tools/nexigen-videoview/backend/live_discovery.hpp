// nexigen-videoview — live schema discovery (change video-streams).
#pragma once

#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>

#include "stream_registry.hpp"

namespace nexigen::videoview {

/// @brief Subscribes to the run's schema channel and feeds the live registry.
///
/// Each `nexigen.recorder.VideoStreamConfig` announcement adds or refreshes one
/// named stream entry; `poll()` also expires entries whose TTL elapsed. The
/// discovery path reads metadata only and never decodes frames.
class LiveDiscovery {
public:
    /// @brief Bind discovery to a registry and run id.
    /// @param registry Live registry to update.
    /// @param run_id Run identity used for `Nexigen/<run_id>/Schema`.
    LiveDiscovery(StreamRegistry& registry, std::string run_id);

    LiveDiscovery(const LiveDiscovery&) = delete;
    LiveDiscovery& operator=(const LiveDiscovery&) = delete;

    /// @brief Open the schema subscriber.
    /// @return `true` when the channel is available.
    bool start();

    /// @brief Drain announcements and expire stale live entries.
    /// @param now_ns Current monotonic time.
    void poll(std::uint64_t now_ns) noexcept;

    /// @brief Close the subscriber.
    void stop() noexcept;

    /// @brief Whether discovery is running.
    /// @return `true` after a successful `start()`.
    [[nodiscard]] bool active() const noexcept { return subscriber_.has_value(); }

    /// @brief Run identity bound to this discovery instance.
    /// @return Run id.
    [[nodiscard]] std::string_view run_id() const noexcept { return run_id_; }

    /// @brief Announcements that failed validation.
    /// @return Malformed-config counter.
    [[nodiscard]] std::uint64_t malformed() const noexcept { return malformed_; }

    /// @brief Receive failures.
    /// @return Transport-error counter.
    [[nodiscard]] std::uint64_t errors() const noexcept { return errors_; }

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable discovery summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("LiveDiscovery(run={}, active={}, malformed={}, errors={})", run_id_,
                           active() ? "true" : "false", malformed_, errors_);
    }

private:
    using SchemaSubscriber = nexigen::com::Subscriber<nexigen::com::SchemaDescriptor>;

    StreamRegistry& registry_;                     ///< Destination registry.
    std::string run_id_;                           ///< Run identity.
    std::optional<nexigen::com::Node> node_{};     ///< Transport node.
    std::optional<SchemaSubscriber> subscriber_{}; ///< Schema channel subscription.
    std::uint64_t malformed_{0U};                  ///< Rejected descriptors.
    std::uint64_t errors_{0U};                     ///< Receive failures.
};

/// @brief Free diagnostic mirror of `LiveDiscovery::to_string`.
/// @param discovery Discovery to render.
/// @return The same text.
[[nodiscard]] inline std::string to_string(const LiveDiscovery& discovery) {
    return discovery.to_string();
}

/// @brief ADL JSON writer for a discovery snapshot.
/// @param j Destination object.
/// @param discovery Discovery to serialize.
inline void to_json(nlohmann::json& j, const LiveDiscovery& discovery) {
    j = nlohmann::json{{"run_id", discovery.run_id()},
                       {"active", discovery.active()},
                       {"malformed", discovery.malformed()},
                       {"errors", discovery.errors()}};
}

} // namespace nexigen::videoview

/// @brief `std::formatter` for `LiveDiscovery`.
template <>
struct std::formatter<nexigen::videoview::LiveDiscovery> : std::formatter<std::string_view> {
    /// @brief Format the diagnostic text.
    template <class Ctx>
    auto format(const nexigen::videoview::LiveDiscovery& discovery, Ctx& ctx) const {
        const std::string text = discovery.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
