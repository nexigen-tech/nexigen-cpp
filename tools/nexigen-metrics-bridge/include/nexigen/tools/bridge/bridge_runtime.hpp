// nexigen::tools::bridge — metrics bridge runtime entry point
// (change nexigen-metrics-bridge; design D3/D4).
#pragma once

#include <string_view>

#include "nexigen/tools/bridge/bridge_config.hpp"

namespace nexigen::tools::bridge {

/// @brief Run the full bridge runtime with a validated configuration.
/// @param config Resolved generated configuration.
/// @param telemetry_settings_override Optional `--telemetry-settings` path.
/// @return Process exit status (0 clean shutdown, non-zero startup/runtime failure).
int run_bridge_process(const BridgeConfig& config, std::string_view telemetry_settings_override);

} // namespace nexigen::tools::bridge
