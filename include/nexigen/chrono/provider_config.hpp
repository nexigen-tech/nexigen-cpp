// nexigen::chrono — provider configuration (change add-chrono-clock-service;
// spec chrono/chrono-provider; extended with `kind` by change
// add-clock-authority-core).
//
// Cold-path diagnostics only: to_string allocates; to_json/from_json bodies
// live in src/chrono/provider_config.cpp so consumer TUs stay lean.
#pragma once

#include <chrono>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/chrono/provider_kind.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::chrono {

/// @brief Configuration for constructing a `Provider`: period, thread spec, and mode.
///
/// `collect_interval` drives periodic snapshot delivery (zero disables the
/// background thread and leaves explicit `snapshot_now()` as the only trigger);
/// `worker_thread` carries the complete background-thread specification; and
/// `kind` selects daemon versus manual drive. The value is cold-path data only:
/// no provider hot path reads it.
///
/// @note Spec `chrono/provider`, requirement "Provider configuration
///       serialization"; spec `chrono/chrono-settings`, requirement "Merged
///       settings apply to provider configuration".
struct ProviderConfig {
    std::chrono::nanoseconds collect_interval{0}; ///< Snapshot period; zero disables the worker.
    nexigen::runtime::ThreadSpec worker_thread{}; ///< Background thread name/affinity/scheduler.
    ProviderKind kind{ProviderKind::daemon};      ///< Daemon worker or manual trigger mode.

    /// @brief Validate the fields before a provider consumes them.
    ///
    /// Rejects a negative collection interval, an invalid worker `ThreadSpec`
    /// and an unknown `ProviderKind` enumerator. Zero interval and an empty or
    /// CPU-only thread spec remain valid.
    ///
    /// @return Success when every field is usable, otherwise
    ///         `core::ErrorCode::InvalidArgument`.
    /// @note Spec `chrono/config-api`, requirement "Chrono invariants are
    ///       centralized without behavior drift".
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Render this configuration as a diagnostic string.
    ///
    /// The body lives in `src/chrono/provider_config.cpp`.
    ///
    /// @return The rendered text naming interval, thread spec, and kind.
    /// @note Spec `chrono/provider`, requirement "Provider configuration
    ///       serialization"; project mandate 9.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Immutable validated provider configuration.
///
/// Constructible only through `make_validated_provider_config()`; the raw
/// `ProviderConfig` remains an untrusted construction DTO. Every field is
/// stored privately and exposed through read-only accessors; a provider
/// initialized from this value uses the accessors without re-running config
/// invariants.
///
/// @note Spec `chrono/config-api`, requirement "Chrono construction configs
///       become immutable validated values".
class ValidatedProviderConfig {
public:
    ValidatedProviderConfig(const ValidatedProviderConfig&) = default;
    ValidatedProviderConfig& operator=(const ValidatedProviderConfig&) = default;
    ValidatedProviderConfig(ValidatedProviderConfig&&) noexcept = default;
    ValidatedProviderConfig& operator=(ValidatedProviderConfig&&) noexcept = default;

    /// @brief Validated collection interval; zero disables the background worker.
    [[nodiscard]] std::chrono::nanoseconds collect_interval() const noexcept {
        return collect_interval_;
    }
    /// @brief Validated background-worker thread specification.
    [[nodiscard]] const nexigen::runtime::ThreadSpec& worker_thread() const noexcept {
        return worker_thread_;
    }
    /// @brief Validated provider kind (daemon worker or manual trigger).
    [[nodiscard]] ProviderKind kind() const noexcept { return kind_; }

    /// @brief Cold-path diagnostic rendering of every validated field.
    ///
    /// @return The same field order and spelling as
    ///         `ProviderConfig::to_string()`.
    /// @note Project mandate 9; the body lives in `provider_config.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedProviderConfig() noexcept = default;

    std::chrono::nanoseconds collect_interval_{0};
    nexigen::runtime::ThreadSpec worker_thread_{};
    ProviderKind kind_{ProviderKind::daemon};

    friend core::Result<ValidatedProviderConfig>
    make_validated_provider_config(const ProviderConfig&, std::string_view*) noexcept;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedProviderConfig::to_string()`.
///
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedProviderConfig& config) {
    return config.to_string();
}

/// @brief Validate a raw provider config into an immutable value.
///
/// Applies the shared provider interval/thread/kind rules in their canonical
/// order. Failure leaves no partially validated value.
///
/// @param config Raw construction DTO to validate.
/// @param failure_field Optional sink receiving `"collect_interval"`,
///        `"worker_thread"` or `"kind"` on failure.
/// @return The immutable validated config, or
///         `ErrorCode::InvalidArgument`.
/// @note Cold path only.
[[nodiscard]] core::Result<ValidatedProviderConfig>
make_validated_provider_config(const ProviderConfig& config,
                               std::string_view* failure_field = nullptr) noexcept;

/// @brief Free-helper mirror of `ProviderConfig::to_string`.
///
/// @param config Configuration to render.
/// @return The same text as `config.to_string()`.
/// @note Spec `chrono/provider`, requirement "Provider configuration
///       serialization"; project mandate 9.
[[nodiscard]] std::string to_string(const ProviderConfig& config);

/// @brief Serialize the complete provider configuration as JSON (cold path).
///
/// Carries the interval in nanoseconds, every worker attribute, and the kind.
/// The definition lives in `src/chrono/provider_config.cpp`.
///
/// @param j Destination JSON value, replaced by the serialized configuration.
/// @param config Configuration to serialize.
/// @note Spec `chrono/provider`, requirement "Provider configuration
///       serialization"; project mandate 10.
void to_json(nlohmann::json& j, const ProviderConfig& config);
/// @brief Parse a provider configuration from JSON, strictly non-throwing.
///
/// Under `JSON_NOEXCEPTION=1` a non-object value leaves `out` unchanged, and a
/// missing or mistyped field is skipped so that field keeps its previous value.
/// The reader accepts the current `worker_thread` object, the legacy
/// `core_mask` affinity alias, `collect_interval_ns`, and `kind`. The
/// definition lives in `src/chrono/provider_config.cpp`.
///
/// @param j Source JSON value.
/// @param out Destination configuration; each recognized field is assigned in
///        place.
/// @note Spec `chrono/provider`, requirement "Provider configuration
///       serialization"; project mandate 10.
void from_json(const nlohmann::json& j, ProviderConfig& out) noexcept;

} // namespace nexigen::chrono

/// @brief `std::formatter` specialization rendering the configuration diagnostically.
///
/// @note Spec `chrono/provider`, requirement "Provider configuration
///       serialization"; project mandate 11.
template <>
struct std::formatter<nexigen::chrono::ProviderConfig> : std::formatter<std::string_view> {
    /// @brief Format a provider configuration as its diagnostic string.
    ///
    /// @tparam Ctx Format context type; the inherited string specifiers apply.
    /// @param config Configuration to format.
    /// @param ctx Format context receiving the output.
    /// @return Iterator past the last written character.
    /// @note Project mandate 11 (`std::formatter`).
    template <class Ctx>
    auto format(const nexigen::chrono::ProviderConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief `std::formatter` for `ValidatedProviderConfig`.
///
/// @note Project mandate 11 (`std::formatter`); formatting is cold path only.
template <>
struct std::formatter<nexigen::chrono::ValidatedProviderConfig> : std::formatter<std::string_view> {
    /// @brief Format the validated configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param config Configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::chrono::ValidatedProviderConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
