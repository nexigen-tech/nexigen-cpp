// nexigen::observe — full observer startup configuration.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/observe/observe_logging_config.hpp>
#include <nexigen/observe/observe_resource_limits_config.hpp>
#include <nexigen/observe/observe_run_mode.hpp>
#include <nexigen/observe/observe_threads_config.hpp>

namespace nexigen::observe {

/// @brief Complete immutable startup configuration (`CLI > config > defaults`).
struct ObserveConfig {
    std::string listen_host{"127.0.0.1"};      ///< Bind host.
    std::uint16_t listen_port{8090};           ///< Bind port.
    std::string auth_token{};                  ///< Optional bearer token (redacted in diagnostics).
    std::string auth_token_file{};             ///< Optional token file path.
    std::string tls_cert{};                    ///< Optional TLS certificate path.
    std::string tls_key{};                     ///< Optional TLS private key path.
    std::string run_dir{};                     ///< Monitored run directory (read-only).
    std::string session_path{};                ///< Monitored session path (read-only).
    std::string snapshot_out{};                ///< Optional explicit snapshot output path.
    bool snapshot_json{false};                 ///< Headless snapshot to stdout.
    bool help{false};                          ///< Print help and exit.
    ObserveRunMode mode{ObserveRunMode::Live}; ///< Selected run mode.
    std::uint32_t sample_interval_ms{1000U};   ///< Live sampling interval.
    std::uint32_t live_window_minutes{60U};    ///< Bounded live window.
    std::uint32_t max_series{128U};            ///< Bounded series budget.
    ObserveLoggingConfig logging{};            ///< Own logging configuration.
    ObserveThreadsConfig threads{};            ///< Per-role placement configuration.
    ObserveResourceLimitsConfig resources{};   ///< Limits and cgroup audit.

    /// @brief Validate all fields, including listen address and token pairing.
    [[nodiscard]] core::Status validate() const noexcept;
    /// @brief Detailed validation diagnostic (empty when valid).
    [[nodiscard]] std::string validation_error() const;
    /// @brief Cold-path diagnostic rendering with the token redacted.
    [[nodiscard]] std::string to_string() const;
    /// @brief Effective listen address `host:port`.
    [[nodiscard]] std::string listen_endpoint() const;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const ObserveConfig& config) {
    return config.to_string();
}

/// @brief Serialize the configuration for lossless round-trip; diagnostics/formatter redact the
/// token.
void to_json(nlohmann::json& j, const ObserveConfig& config);
/// @brief Parse strict configuration JSON without throwing.
[[nodiscard]] bool from_json_strict(const nlohmann::json& j, ObserveConfig& out) noexcept;
/// @brief Non-throwing JSON reader; leaves `out` unchanged on invalid input.
inline void from_json(const nlohmann::json& j, ObserveConfig& out) noexcept {
    ObserveConfig staged = out;
    if (from_json_strict(j, staged)) {
        out = std::move(staged);
    }
}
/// @brief Load strict JSON configuration from a file.
[[nodiscard]] core::Status load_config_file(std::string_view path, ObserveConfig& out,
                                            std::string& error) noexcept;
/// @brief Parse CLI arguments, applying precedence over an existing config.
[[nodiscard]] core::Status parse_cli(int argc, char** argv, ObserveConfig& config,
                                     std::string& error);
/// @brief Load the auth token from `--auth-token-file` (wins) or `NEXIGEN_OBSERVE_TOKEN`.
[[nodiscard]] core::Status load_auth_token(ObserveConfig& config, std::string& error) noexcept;

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::ObserveConfig> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::observe::ObserveConfig& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
