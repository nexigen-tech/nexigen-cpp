// nexigen::tools::bridge — command-line surface for nexigen-metrics-bridge.
#pragma once

namespace nexigen::tools::bridge {

/// @brief Parse command-line options and run the metrics bridge.
/// @param argc Argument count.
/// @param argv Argument vector.
/// @return Process exit status.
int run_bridge_cli(int argc, char** argv);

} // namespace nexigen::tools::bridge
