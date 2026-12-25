// nexigen::com — configuration for the raw-frame telemetry spool.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::com {

/// @brief Default maximum spool file budget (16 MiB).
inline constexpr std::uint64_t kDefaultTelemetrySpoolMaxBytes = 16ULL * 1024ULL * 1024ULL;

/// @brief Cold-path configuration of one `TelemetrySpool` file.
///
/// @note Spec `com/telemetry-spool`, requirement "Spool diagnostics and
///       serialization".
struct TelemetrySpoolConfig {
    /// @brief Spool file path; parent directory must exist.
    std::string path{};
    /// @brief Maximum file budget in bytes (default 16 MiB).
    std::uint64_t max_bytes{kDefaultTelemetrySpoolMaxBytes};
    /// @brief Optional background-writer thread specification.
    ///
    /// An empty spec inherits the caller's affinity and scheduling; a spec
    /// with name/CPU/scheduler fields is applied by the writer before its drain
    /// and replay loop. `Required` application failure fails `open()` before
    /// the worker starts; `BestEffort` failure is reported and the spool keeps
    /// running.
    nexigen::runtime::ThreadSpec worker_thread{};

    /// @brief Validate the path, byte budget, and worker specification.
    /// @return OK, or `InvalidArgument` for an empty path, invalid budget, or
    ///         invalid worker `ThreadSpec`.
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable configuration summary.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free `to_string` helper mirroring the member.
/// @param config Configuration to render.
/// @return Same text as `config.to_string()`.
[[nodiscard]] inline std::string to_string(const TelemetrySpoolConfig& config) {
    return config.to_string();
}

/// @brief ADL JSON writer for the spool configuration.
void to_json(nlohmann::json& j, const TelemetrySpoolConfig& config);

/// @brief Hostile-input-safe JSON reader; wrong-typed fields leave the target unchanged.
void from_json(const nlohmann::json& j, TelemetrySpoolConfig& config) noexcept;

} // namespace nexigen::com

/// @brief `std::formatter` for `TelemetrySpoolConfig`.
template <>
struct std::formatter<nexigen::com::TelemetrySpoolConfig> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::com::TelemetrySpoolConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
