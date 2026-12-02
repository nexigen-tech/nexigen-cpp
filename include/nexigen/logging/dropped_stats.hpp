// nexigen::logging — snapshot of dropped-record accounting (spec
// logging/multi-producer: the four drop causes are counted separately;
// third threads may read the cumulative totals anytime).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::logging {

/// @brief Snapshot of dropped-record accounting returned by `dropped()`.
///
/// The four drop causes are counted independently by the engine, and a
/// snapshot aggregates every shard. Reading it from any thread is safe, but the
/// result is a best-effort snapshot rather than a linearized total: concurrent
/// owners may commit further drops while the aggregate is assembled. The values
/// are cumulative: summary resets affect only the internal pending cells, never
/// these totals.
///
/// @note Spec `logging/multi-producer`, requirement "Sharded drop accounting without contention".
struct DroppedStats {
    /// @brief Rejected by the per-shard throttle window (design D9).
    std::uint64_t rate_limited{};
    /// @brief Rejected by a full shard ring.
    std::uint64_t buffer_full{};
    /// @brief Dropped because the thread had no free shard slot (design D6).
    std::uint64_t slot_exhausted{};
    /// @brief Rejected by the per-shard token-bucket rate limiter.
    std::uint64_t throttled{};

    /// @brief Sum of the four per-cause counters.
    ///
    /// @return `rate_limited + buffer_full + slot_exhausted + throttled`.
    /// @note `constexpr` and `noexcept`, so it is usable in constant expressions
    ///       and on log-free code paths.
    [[nodiscard]] constexpr std::uint64_t total() const noexcept {
        return rate_limited + buffer_full + slot_exhausted + throttled;
    }

    /// @brief Accumulate another snapshot into this one, field by field.
    ///
    /// Used by composite loggers to fold every member's cumulative snapshot into
    /// one total without reaching `get<>()` individually.
    ///
    /// @param other Snapshot to add; unchanged by the call.
    /// @return `*this`, so folds can chain.
    /// @note `constexpr` and `noexcept`: accumulation stays usable on cold-path
    ///       diagnostic code without exceptions or allocation.
    constexpr DroppedStats& operator+=(const DroppedStats& other) noexcept {
        rate_limited += other.rate_limited;
        buffer_full += other.buffer_full;
        slot_exhausted += other.slot_exhausted;
        throttled += other.throttled;
        return *this;
    }

    /// @brief Cold-path diagnostic rendering of the per-cause counts and their total.
    ///
    /// @return Text of the form `DroppedStats(rate_limited=<n>, buffer_full=<n>,
    ///         slot_exhausted=<n>, throttled=<n>, total=<n>)`.
    /// @note Project mandate 9 (`to_string` on every public value type).
    [[nodiscard]] std::string to_string() const {
        return "DroppedStats(rate_limited=" + std::to_string(rate_limited) +
               ", buffer_full=" + std::to_string(buffer_full) +
               ", slot_exhausted=" + std::to_string(slot_exhausted) +
               ", throttled=" + std::to_string(throttled) + ", total=" + std::to_string(total()) +
               ")";
    }
};

/// @brief Free `to_string` entry point for a drop snapshot (mandate 9).
///
/// @param stats Snapshot to render.
/// @return Exactly `stats.to_string()`.
/// @note Project mandate 9; ADL-friendly mirror of the member function.
[[nodiscard]] inline std::string to_string(const DroppedStats& stats) {
    return stats.to_string();
}

/// @brief ADL JSON writer for a drop snapshot (mandate 10).
///
/// @param j Destination JSON object; overwritten with the four cause counts and
///        their derived total.
/// @param stats Snapshot to serialize.
/// @note Cold path only; definition lives in `src/logging/dropped_stats.cpp`.
void to_json(nlohmann::json& j, const DroppedStats& stats);

/// @brief ADL JSON reader for a drop snapshot (mandate 10).
///
/// Hostile input (wrong types, missing fields) leaves the target unchanged
/// instead of throwing. The derived `total` field is ignored on input.
///
/// @param j Source JSON object.
/// @param out Destination snapshot, updated field by field.
/// @note Non-throwing under `JSON_NOEXCEPTION=1`; cold path only.
void from_json(const nlohmann::json& j, DroppedStats& out) noexcept;

} // namespace nexigen::logging


