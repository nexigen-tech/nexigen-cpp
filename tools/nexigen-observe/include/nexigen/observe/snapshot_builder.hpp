// nexigen::observe — headless snapshot JSON and offline artifact builder.
#pragma once

#include <string>

#include <nexigen/core/result.hpp>
#include <nexigen/observe/observe_config.hpp>

namespace nexigen::observe {

/// @brief Build one deterministic snapshot JSON document from live/offline sources.
[[nodiscard]] core::Status build_snapshot_json(const ObserveConfig& config, std::string& json_out,
                                               std::string& error);
/// @brief Reject snapshot output paths under monitored run/session directories.
[[nodiscard]] core::Status validate_snapshot_output_path(const ObserveConfig& config,
                                                         const std::string& path,
                                                         std::string& error);
/// @brief Write snapshot output to `--snapshot-out` (or return for stdout when empty).
[[nodiscard]] core::Status write_snapshot_output(const ObserveConfig& config,
                                                 const std::string& json_text, std::string& error);

} // namespace nexigen::observe
