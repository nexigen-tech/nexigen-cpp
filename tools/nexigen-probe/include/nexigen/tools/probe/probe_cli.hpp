// nexigen::tools::probe — command-line modes for nexigen-probe.
#pragma once

#include <string_view>

namespace nexigen::tools::probe {

/// @brief Run nexigen-probe CLI with argv.
/// @param argc Argument count.
/// @param argv Argument vector.
/// @return Process exit code (0 success, non-zero failure).
int run_probe_cli(int argc, const char* const argv[]) noexcept;

/// @brief Static help text listing all supported modes/options.
/// @return Help text.
[[nodiscard]] std::string_view probe_cli_help() noexcept;

} // namespace nexigen::tools::probe
