// nexigen::tools::probe — 384-byte preallocated sample ring event.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include <nexigen/tools/probe/protocol/probe_series_labels.hpp>

namespace nexigen::tools::probe {

/// @brief Sample event flags.
inline constexpr std::uint8_t probe_sample_flag_utc_valid = 1U;
inline constexpr std::uint8_t probe_sample_flag_gap = 2U;
inline constexpr std::uint8_t probe_sample_flag_scaled = 4U;
inline constexpr std::uint8_t probe_sample_flag_counter_reset = 8U;

/// @brief Fixed 384-byte slot payload shared by producer rings and dispatch.
struct ProbeSampleEvent {
    std::uint64_t sequence = 0;           ///< Per-source sequence number.
    std::int64_t t_mono_ns = 0;           ///< CLOCK_MONOTONIC_RAW timestamp.
    std::uint64_t t_utc_ns = 0;           ///< UTC timestamp (validity in flags).
    double value = 0.0;                   ///< Sample value or delta.
    protocol::ProbeSeriesLabels labels{}; ///< Complete series labels (328 bytes).
    std::uint8_t flags = 0;               ///< Bit flags.
    std::uint8_t metric_class = 0;        ///< Source-specific metric class.
    std::uint8_t reserved[22]{};          ///< Padding to exact 384 bytes.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeSampleEvent) == 384, "ProbeSampleEvent must stay exact 384 bytes");
static_assert(alignof(ProbeSampleEvent) == 8, "ProbeSampleEvent alignment stays 8");
static_assert(offsetof(ProbeSampleEvent, labels) == 32, "labels must sit at offset 32");
static_assert(offsetof(ProbeSampleEvent, flags) == 360, "flags must sit at offset 360");

/// @brief Free diagnostic mirror.
/// @param value Event to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeSampleEvent& value);

} // namespace nexigen::tools::probe
