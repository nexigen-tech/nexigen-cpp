// nexigen-recd — private CLI options, config/env resolution and usage.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

#include <nexigen/recorder/recorder_daemon_config.hpp>

namespace nexigen::tools::recd {

using Options = recorder::RecorderDaemonConfig;

extern int g_parse_error_exit;

/// @brief Whether a run id is a safe iceoryx2 service-name segment.
[[nodiscard]] bool safe_run_id(std::string_view id) noexcept;
/// @brief Effective service name: `Nexigen/<run_id>/<stream>` when run-scoped,
///        otherwise the standalone no-run_id fallback.
[[nodiscard]] std::string scoped_service(const Options& options, std::string_view stream,
                                         const std::string& fallback);
[[nodiscard]] bool parse_options(int argc, char** argv, Options& out);
void usage(std::FILE* out);

} // namespace nexigen::tools::recd
