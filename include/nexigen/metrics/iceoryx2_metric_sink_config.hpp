// nexigen::metrics — Iceoryx2MetricSink construction-time configuration
// (change add-metrics-daemon; spec metrics/iceoryx2-metric-sink "Iceoryx2
// metric sink configuration").
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/result.hpp>

namespace nexigen::metrics {

/// @brief Immutable validated Iceoryx2 metric sink configuration.
///
/// Constructible through the nested `Builder` or validated `from_json` (the
/// former raw `Iceoryx2MetricSinkConfig` DTO is removed, ADR 0120).
class ValidatedIceoryx2MetricSinkConfig {
public:
    /// @brief Fluent staged construction of an immutable sink configuration.
    class Builder {
    public:
        Builder() = default;

        Builder& set_app_id(core::AppId value) noexcept;
        Builder& set_service_name(std::string value) noexcept;
        Builder& set_subscriber_max_buffer_size(std::uint64_t value) noexcept;
        [[nodiscard]] core::Result<ValidatedIceoryx2MetricSinkConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        core::AppId app_id_{core::AppId::from_literal("NEXG")};
        std::string service_name_{com::run_scoped_service("Metrics", "Nexigen/Metrics/nexigen")};
        std::uint64_t subscriber_max_buffer_size_{256};

        friend class ValidatedIceoryx2MetricSinkConfig;
    };

    ValidatedIceoryx2MetricSinkConfig(const ValidatedIceoryx2MetricSinkConfig&) = default;
    ValidatedIceoryx2MetricSinkConfig&
    operator=(const ValidatedIceoryx2MetricSinkConfig&) = default;
    ValidatedIceoryx2MetricSinkConfig(ValidatedIceoryx2MetricSinkConfig&&) noexcept = default;
    ValidatedIceoryx2MetricSinkConfig&
    operator=(ValidatedIceoryx2MetricSinkConfig&&) noexcept = default;

    /// @brief Parse and validate a sink configuration from JSON (cold path).
    [[nodiscard]] static core::Result<ValidatedIceoryx2MetricSinkConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Validated 16-byte application identifier.
    [[nodiscard]] const core::AppId& app_id() const noexcept { return app_id_; }
    /// @brief Validated run-scoped pub-sub service name.
    [[nodiscard]] const std::string& service_name() const noexcept { return service_name_; }
    /// @brief Validated subscriber burst depth (`0` = service default 2).
    [[nodiscard]] std::uint64_t subscriber_max_buffer_size() const noexcept {
        return subscriber_max_buffer_size_;
    }

    /// @brief Cold-path diagnostic rendering of every validated field.
    ///
    /// @return The same field order and spelling as
    ///         the historical config diagnostic.
    /// @note Project mandate 9; the body lives in
    ///       `iceoryx2_metric_sink_config.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedIceoryx2MetricSinkConfig() noexcept = default;

    core::AppId app_id_{};
    std::string service_name_;
    std::uint64_t subscriber_max_buffer_size_{0};

    friend class Builder;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedIceoryx2MetricSinkConfig::to_string()`.
///
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedIceoryx2MetricSinkConfig& config) {
    return config.to_string();
}

/// @brief Write the validated sink configuration as JSON (cold path).
void to_json(nlohmann::json& j, const ValidatedIceoryx2MetricSinkConfig& config);

} // namespace nexigen::metrics

/// @brief `std::formatter` for `ValidatedIceoryx2MetricSinkConfig`.
///
/// @note Project mandate 11; formatting is cold path only.
template <>
struct std::formatter<nexigen::metrics::ValidatedIceoryx2MetricSinkConfig>
    : std::formatter<std::string_view> {
    /// @brief Format the validated configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param config Validated configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::metrics::ValidatedIceoryx2MetricSinkConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
