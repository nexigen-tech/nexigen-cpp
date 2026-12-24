// nexigen::tools::probe — ProbeSnapshotSummary (validated offline snapshot summary).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace nexigen::tools::probe {

/// @brief validated offline snapshot summary.
struct ProbeSnapshotSummary {
    std::uint32_t format_version = 1U;   ///< format_version.
    std::uint32_t schema_version = 1U;   ///< schema_version.
    std::uint32_t flags = 0U;            ///< flags.
    std::int64_t created_mono_ns = 0;    ///< created_mono_ns.
    std::uint64_t created_utc_ns = 0ULL; ///< created_utc_ns.
    std::uint64_t record_count = 0ULL;   ///< record_count.
    std::uint64_t payload_bytes = 0ULL;  ///< payload_bytes.
    std::uint64_t max_bytes = 0ULL;      ///< max_bytes.
    std::uint64_t batch_records = 0ULL;  ///< batch_records.
    std::uint64_t gap_records = 0ULL;    ///< gap_records.
    std::uint64_t health_records = 0ULL; ///< health_records.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value JSON diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeSnapshotSummary& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeSnapshotSummary& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeSnapshotSummary& value) noexcept;

} // namespace nexigen::tools::probe
