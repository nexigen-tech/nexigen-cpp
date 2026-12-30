// nexigen::tracing — construction-time configuration for ComTraceSink
// (change add-com-trace-sink; spec tracing/com-trace-sink "Sink
// configuration and diagnostics"; design D7).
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

namespace nexigen::tracing {

/// @brief Immutable validated COM trace-sink configuration.
///
/// Constructible through the nested `Builder` or validated `from_json` (the
/// former raw `ComTraceSinkConfig` DTO is removed, ADR 0120). Every field
/// is stored privately and exposed through read-only accessors; the sink
/// initialized from this value skips config revalidation.
///
/// @note Spec `tracing/config-api`, requirement "Tracing construction configs
///       become immutable validated values".
class ValidatedComTraceSinkConfig {
public:
    /// @brief Fluent staged construction of an immutable sink configuration.
    class Builder {
    public:
        Builder() = default;

        Builder& set_service_name(std::string value) noexcept;
        Builder& set_app_id(core::AppId value) noexcept;
        Builder& set_subscriber_max_buffer_depth(std::uint64_t value) noexcept;
        [[nodiscard]] core::Result<ValidatedComTraceSinkConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        std::string service_name_{com::run_scoped_service("Tracing", "Nexigen/Tracing/nexigen")};
        core::AppId app_id_{core::AppId::from_literal("TRCE")};
        std::uint64_t subscriber_max_buffer_depth_{1024};

        friend class ValidatedComTraceSinkConfig;
    };

    ValidatedComTraceSinkConfig(const ValidatedComTraceSinkConfig&) = default;
    ValidatedComTraceSinkConfig& operator=(const ValidatedComTraceSinkConfig&) = default;
    ValidatedComTraceSinkConfig(ValidatedComTraceSinkConfig&&) noexcept = default;
    ValidatedComTraceSinkConfig& operator=(ValidatedComTraceSinkConfig&&) noexcept = default;

    /// @brief Parse and validate a sink configuration from JSON (cold path).
    [[nodiscard]] static core::Result<ValidatedComTraceSinkConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Validated pub-sub service name.
    [[nodiscard]] const std::string& service_name() const noexcept { return service_name_; }
    /// @brief Validated 16-byte application identifier.
    [[nodiscard]] const core::AppId& app_id() const noexcept { return app_id_; }
    /// @brief Validated subscriber buffer depth (`0` = service default).
    [[nodiscard]] std::uint64_t subscriber_max_buffer_depth() const noexcept {
        return subscriber_max_buffer_depth_;
    }

    /// @brief Cold-path diagnostic rendering of every validated field.
    ///
    /// @return The same field order and spelling as
    ///         the historical sink config.
    /// @note Project mandate 9; the body lives in
    ///       `com_trace_sink_config.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedComTraceSinkConfig() noexcept = default;

    std::string service_name_;
    core::AppId app_id_{};
    std::uint64_t subscriber_max_buffer_depth_{1024};

    friend class Builder;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedComTraceSinkConfig::to_string()`.
///
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedComTraceSinkConfig& config) {
    return config.to_string();
}

/// @brief Serialize the validated configuration as JSON (cold path).
void to_json(nlohmann::json& j, const ValidatedComTraceSinkConfig& config);

} // namespace nexigen::tracing

/// @brief `std::formatter` for `ValidatedComTraceSinkConfig`.
///
/// @note Project mandate 11 (`std::formatter`); formatting is cold path only.
template <>
struct std::formatter<nexigen::tracing::ValidatedComTraceSinkConfig>
    : std::formatter<std::string_view> {
    /// @brief Format the validated configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param config Configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::tracing::ValidatedComTraceSinkConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
