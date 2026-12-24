// nexigen::tools::probe::protocol — ProbeSeriesLabels (series labels shared by IPC and offline
// snapshots).
#pragma once

#include "probe_source_kind.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief series labels shared by IPC and offline snapshots.
struct ProbeSeriesLabels {
    ProbeSourceKind source = ProbeSourceKind::Pmu; ///< source.
    std::uint8_t reserved[7]{};                    ///< reserved.
    char entity[64]{};                             ///< entity.
    char cgroup[128]{};                            ///< cgroup.
    char device[64]{};                             ///< device.
    char metric[48]{};                             ///< metric.
    char unit[16]{};                               ///< unit.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeSeriesLabels) == 328,
              "ProbeSeriesLabels layout size must stay 328 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeSeriesLabels& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeSeriesLabels& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeSeriesLabels& value) noexcept;

} // namespace nexigen::tools::probe::protocol
