// nexigen-recd — one configured video topic subscription (change
// video-as-com-stream; spec recorder/video-storage "Run-scoped video capture").
#pragma once

#include <format>
#include <string>

namespace nexigen::recorder {

/// @brief One configured video topic subscription.
struct VideoSubscription {
    std::string service{}; ///< iceoryx2 service name of the video topic.
    bool raw{false};       ///< Informational: source carries raw frames.

    /// @brief Render the cold-path diagnostic string.
    /// @return Human-readable subscription summary.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    [[nodiscard]] std::string to_string() const {
        return std::format("VideoSubscription(service={}, raw={})", service, raw);
    }
};

/// @brief Free helper mirroring `VideoSubscription::to_string`.
/// @param subscription Subscription to render.
/// @return The diagnostic string.
[[nodiscard]] inline std::string to_string(const VideoSubscription& subscription) {
    return subscription.to_string();
}

} // namespace nexigen::recorder
