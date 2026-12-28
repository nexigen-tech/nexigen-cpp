// nexigen::logging — cold-path JSON for the dropped-record snapshot
// (mandate 10; change fix-logging-arg-pack-and-drop-accounting).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <nexigen/core/json_field.hpp>
#include <nexigen/logging/dropped_stats.hpp>

namespace nexigen::logging {

void to_json(nlohmann::json& j, const DroppedStats& stats) {
    j = nlohmann::json{
        {"rate_limited", stats.rate_limited},
        {"buffer_full", stats.buffer_full},
        {"slot_exhausted", stats.slot_exhausted},
        {"throttled", stats.throttled},
        {"total", stats.total()},
    };
}

void from_json(const nlohmann::json& j, DroppedStats& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    static_cast<void>(core::json_field::read_unsigned(j, "rate_limited", out.rate_limited));
    static_cast<void>(core::json_field::read_unsigned(j, "buffer_full", out.buffer_full));
    static_cast<void>(core::json_field::read_unsigned(j, "slot_exhausted", out.slot_exhausted));
    static_cast<void>(core::json_field::read_unsigned(j, "throttled", out.throttled));
}

} // namespace nexigen::logging
