// nexigen::observe — SSE event type vocabulary.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::observe {

/// @brief Named SSE event types emitted by `/api/v1/stream`.
enum class SseEventType : std::uint8_t {
    EntityDelta,
    MetricBatch,
    LogBatch,
    Event,
    AppPhase,
    ObserveLog,
    Gap,
    ResyncRequired,
};

/// @brief Canonical snake_case SSE event name.
[[nodiscard]] constexpr std::string_view to_string(SseEventType type) noexcept {
    switch (type) {
        case SseEventType::EntityDelta:    return "entity_delta";
        case SseEventType::MetricBatch:    return "metric_batch";
        case SseEventType::LogBatch:       return "log_batch";
        case SseEventType::Event:          return "event";
        case SseEventType::AppPhase:       return "app_phase";
        case SseEventType::ObserveLog:     return "observe_log";
        case SseEventType::Gap:            return "gap";
        case SseEventType::ResyncRequired: return "resync_required";
    }
    return "event";
}

/// @brief Parse a canonical SSE event name.
[[nodiscard]] constexpr bool from_string(std::string_view name, SseEventType& out) noexcept {
    for (const SseEventType value :
         {SseEventType::EntityDelta, SseEventType::MetricBatch, SseEventType::LogBatch,
          SseEventType::Event, SseEventType::AppPhase, SseEventType::ObserveLog, SseEventType::Gap,
          SseEventType::ResyncRequired}) {
        if (to_string(value) == name) {
            out = value;
            return true;
        }
    }
    return false;
}

/// @brief Serialize an SSE event type as its canonical name.
void to_json(nlohmann::json& j, SseEventType type);
/// @brief Parse an SSE event type without throwing.
void from_json(const nlohmann::json& j, SseEventType& out) noexcept;

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::SseEventType> : std::formatter<std::string_view> {
    template <class Ctx> auto format(nexigen::observe::SseEventType value, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::observe::to_string(value), ctx);
    }
};
