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

/// @brief Immutable validated provider configuration.
///
/// Constructible through the nested `Builder`, validated `from_json` or the
/// `make_validated_provider_config()` settings factory (the former raw
/// `ProviderConfig` DTO is removed, ADR 0120). Every field is stored privately
/// and exposed through read-only accessors; a provider initialized from this
/// value uses the accessors without re-running config invariants.
///
/// @note Spec `chrono/config-api`, requirement "Chrono construction configs
///       become immutable validated values".
class ValidatedProviderConfig {
public:
    /// @brief Fluent staged construction of an immutable provider configuration.
    class Builder {
    public:
        Builder() = default;

        /// @brief Set the snapshot collection interval.
        Builder& set_collect_interval(std::chrono::nanoseconds value) noexcept;
        /// @brief Set the background worker thread specification.
        Builder& set_worker_thread(nexigen::runtime::ThreadSpec value) noexcept;
        /// @brief Set the provider kind.
        Builder& set_kind(ProviderKind value) noexcept;
        /// @brief Validate the staged values and produce the immutable config.
        [[nodiscard]] core::Result<ValidatedProviderConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        std::chrono::nanoseconds collect_interval_{0};
        nexigen::runtime::ThreadSpec worker_thread_{};
        ProviderKind kind_{ProviderKind::daemon};

        friend class ValidatedProviderConfig;
    };

    ValidatedProviderConfig(const ValidatedProviderConfig&) = default;
    ValidatedProviderConfig& operator=(const ValidatedProviderConfig&) = default;
    ValidatedProviderConfig(ValidatedProviderConfig&&) noexcept = default;
    ValidatedProviderConfig& operator=(ValidatedProviderConfig&&) noexcept = default;

    /// @brief Parse and validate a provider configuration from JSON (cold path).
    ///
    /// Preserves the registered dialect including the legacy `core_mask`
    /// placement alias and returns `InvalidArgument` atomically on malformed
    /// or semantically invalid input.
    [[nodiscard]] static core::Result<ValidatedProviderConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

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
    ///         the historical provider config.
    /// @note Project mandate 9; the body lives in `provider_config.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedProviderConfig() noexcept = default;

    std::chrono::nanoseconds collect_interval_{0};
    nexigen::runtime::ThreadSpec worker_thread_{};
    ProviderKind kind_{ProviderKind::daemon};

    friend class Builder;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedProviderConfig::to_string()`.
///
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedProviderConfig& config) {
    return config.to_string();
}

/// @brief Write the validated provider configuration as JSON (cold path).
///
/// Carries the interval in nanoseconds, every worker attribute, and the kind.
///
/// @param j Destination JSON value, replaced by the serialized configuration.
/// @param config Configuration to serialize.
/// @note Spec `chrono/provider`, requirement "Provider configuration
///       serialization"; project mandate 10.
void to_json(nlohmann::json& j, const ValidatedProviderConfig& config);

} // namespace nexigen::chrono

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
