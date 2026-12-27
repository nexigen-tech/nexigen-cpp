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

/// @brief Immutable validated spool configuration.
///
/// Constructible only through `make_validated_telemetry_spool_config()`; the
/// raw `TelemetrySpoolConfig` remains an untrusted construction DTO. Every
/// field is stored privately and exposed through read-only accessors;
/// `TelemetrySpool::open` consumes this value without re-running config
/// invariants.
///
/// @note Spec `com/spool-config-api`, requirement "TelemetrySpoolConfig gets an
///       immutable validated value".
class ValidatedTelemetrySpoolConfig {
public:
    ValidatedTelemetrySpoolConfig(const ValidatedTelemetrySpoolConfig&) = default;
    ValidatedTelemetrySpoolConfig& operator=(const ValidatedTelemetrySpoolConfig&) = default;
    ValidatedTelemetrySpoolConfig(ValidatedTelemetrySpoolConfig&&) noexcept = default;
    ValidatedTelemetrySpoolConfig& operator=(ValidatedTelemetrySpoolConfig&&) noexcept = default;

    /// @brief Validated spool file path.
    [[nodiscard]] std::string_view path() const noexcept { return path_; }
    /// @brief Validated maximum file budget in bytes.
    [[nodiscard]] std::uint64_t max_bytes() const noexcept { return max_bytes_; }
    /// @brief Validated background-writer thread specification.
    [[nodiscard]] const nexigen::runtime::ThreadSpec& worker_thread() const noexcept {
        return worker_thread_;
    }

    /// @brief Cold-path diagnostic rendering of every validated field.
    /// @return The same field order and spelling as
    ///         `TelemetrySpoolConfig::to_string()`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedTelemetrySpoolConfig() noexcept = default;

    std::string path_{};
    std::uint64_t max_bytes_{kDefaultTelemetrySpoolMaxBytes};
    nexigen::runtime::ThreadSpec worker_thread_{};

    friend core::Result<ValidatedTelemetrySpoolConfig>
    make_validated_telemetry_spool_config(const TelemetrySpoolConfig&, std::string_view*) noexcept;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedTelemetrySpoolConfig::to_string()`.
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedTelemetrySpoolConfig& config) {
    return config.to_string();
}

/// @brief Validate a raw spool config into an immutable value.
///
/// Applies the shared path/max_bytes/worker_thread rules in their canonical
/// order. Failure leaves no partially validated value.
///
/// @param config Raw construction DTO to validate.
/// @param failure_field Optional sink receiving `"path"`, `"max_bytes"` or
///        `"worker_thread"` on failure.
/// @return The immutable validated config, or
///         `ErrorCode::InvalidArgument`.
/// @note Cold path only.
[[nodiscard]] core::Result<ValidatedTelemetrySpoolConfig>
make_validated_telemetry_spool_config(const TelemetrySpoolConfig& config,
                                      std::string_view* failure_field = nullptr) noexcept;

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

/// @brief `std::formatter` for `ValidatedTelemetrySpoolConfig`.
template <>
struct std::formatter<nexigen::com::ValidatedTelemetrySpoolConfig>
    : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::com::ValidatedTelemetrySpoolConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
