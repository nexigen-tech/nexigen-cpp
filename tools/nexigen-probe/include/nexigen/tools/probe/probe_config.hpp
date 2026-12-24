// nexigen::tools::probe — ProbeConfig (nexigen-probe JSON configuration root).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>
#include "probe_ipc_config.hpp"
#include "probe_offline_config.hpp"
#include "probe_placement_config.hpp"
#include "probe_resource_limits_config.hpp"
#include "probe_selectors.hpp"
#include "probe_source_config.hpp"
#include "nexigen/tools/probe/protocol/probe_source_kind.hpp"

namespace nexigen::tools::probe {

/// @brief nexigen-probe JSON configuration root.
struct ProbeConfig {
    std::uint32_t config_version = 1U;          ///< config_version.
    std::uint32_t sampling_interval_ms = 1000U; ///< sampling_interval_ms.
    ProbeSourceConfig sources[5]{};             ///< per-source config indexed by ProbeSourceKind.
    ProbeSelectors selectors{};                 ///< selectors.
    ProbeIpcConfig ipc{};                       ///< ipc.
    ProbeOfflineConfig offline{};               ///< offline.
    ProbePlacementConfig placement{};           ///< placement.
    ProbeResourceLimitsConfig resources{};      ///< resources.
    std::uint32_t run_as_uid = 0U;              ///< run_as_uid.
    std::uint32_t run_as_gid = 0U;              ///< run_as_gid.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value JSON diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeConfig& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeConfig& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeConfig& value) noexcept;

} // namespace nexigen::tools::probe
