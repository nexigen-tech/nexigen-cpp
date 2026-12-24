// nexigen::tools::probe — ProbeConfig loading, strict bounds and validation.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include "nexigen/tools/probe/probe_config.hpp"

namespace nexigen::tools::probe {

/// @brief Strict atomic parse into `ProbeConfig` (wrong-typed fields reject).
/// @param document Parsed JSON document.
/// @param out Destination replaced only on complete success.
/// @return `true` when every present field parsed.
[[nodiscard]] bool parse_probe_config_strict(const nlohmann::json& document,
                                             ProbeConfig& out) noexcept;

/// @brief Parse and validate `ProbeConfig` from JSON text.
/// @param text JSON document bytes.
/// @return Validated config or diagnostic naming the rejected field.
[[nodiscard]] nexigen::core::Result<ProbeConfig, std::string>
parse_probe_config_text(std::string_view text);

/// @brief Parse and validate `ProbeConfig` from a JSON value.
/// @param document Parsed JSON document.
/// @return Validated config or diagnostic naming the rejected field.
[[nodiscard]] nexigen::core::Result<ProbeConfig, std::string>
parse_probe_config_json(const nlohmann::json& document);

/// @brief Read a bounded config file and parse it.
/// @param path Config file path.
/// @return Validated config or diagnostic.
[[nodiscard]] nexigen::core::Result<ProbeConfig, std::string>
load_probe_config_file(const std::string& path);

/// @brief Validate semantic bounds, defaults and live-mode requirements.
/// @param config Configuration to validate.
/// @param require_live When `true`, require live IPC peers/token when a source is enabled.
/// @return `Status` or diagnostic naming the rejected field.
[[nodiscard]] nexigen::core::Result<void, std::string>
validate_probe_config(const ProbeConfig& config, bool require_live);

/// @brief Bitmask of enabled sources indexed by `ProbeSourceKind`.
/// @param config Configuration to inspect.
/// @return Bit `0..4` per source.
[[nodiscard]] std::uint16_t probe_enabled_source_mask(const ProbeConfig& config) noexcept;

/// @brief Whether at least one source is enabled.
/// @param config Configuration to inspect.
/// @return `true` when any source is enabled.
[[nodiscard]] bool probe_any_source_enabled(const ProbeConfig& config) noexcept;

} // namespace nexigen::tools::probe
