// nexigen::metrics — validated Iceoryx2MetricSink config builder and JSON.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/core/app_id.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>

#include "generated/json_schema_validation.hpp"
#include "metric_config_validation.hpp"

namespace nexigen::metrics {

namespace {
std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}
[[nodiscard]] bool read_metric_sink_fields(const nlohmann::json& j,
                                           ValidatedIceoryx2MetricSinkConfig::Builder& builder,
                                           std::string_view* failure_field) noexcept {
    if (const auto it = j.find("app_id"); it != j.end()) {
        auto id = core::AppId::create(it->get<std::string>());
        if (!id) {
            if (failure_field != nullptr) {
                *failure_field = "app_id";
            }
            return false;
        }
        builder.set_app_id(*id);
    }
    if (const auto it = j.find("service_name"); it != j.end()) {
        builder.set_service_name(it->get<std::string>());
    }
    if (const auto it = j.find("subscriber_max_buffer_size"); it != j.end()) {
        builder.set_subscriber_max_buffer_size(it->get<std::uint64_t>());
    }
    return true;
}
} // namespace

ValidatedIceoryx2MetricSinkConfig::Builder&
ValidatedIceoryx2MetricSinkConfig::Builder::set_app_id(core::AppId value) noexcept {
    app_id_ = value;
    return *this;
}

ValidatedIceoryx2MetricSinkConfig::Builder&
ValidatedIceoryx2MetricSinkConfig::Builder::set_service_name(std::string value) noexcept {
    service_name_ = std::move(value);
    return *this;
}

ValidatedIceoryx2MetricSinkConfig::Builder&
ValidatedIceoryx2MetricSinkConfig::Builder::set_subscriber_max_buffer_size(
    std::uint64_t value) noexcept {
    subscriber_max_buffer_size_ = value;
    return *this;
}

core::Result<ValidatedIceoryx2MetricSinkConfig>
ValidatedIceoryx2MetricSinkConfig::Builder::build(std::string_view* failure_field) const noexcept {
    ValidatedIceoryx2MetricSinkConfig out;
    out.app_id_ = app_id_;
    out.service_name_ = service_name_;
    out.subscriber_max_buffer_size_ = subscriber_max_buffer_size_;
    if (const core::Status valid = config_validation::metric_sink_config_status(out, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    return out;
}

std::string ValidatedIceoryx2MetricSinkConfig::to_string() const {
    return "Iceoryx2MetricSinkConfig(app=" + app_id_.to_string() + ", service=" + service_name_ +
           ", buffer=" + std::to_string(subscriber_max_buffer_size_) + ")";
}

void to_json(nlohmann::json& j, const ValidatedIceoryx2MetricSinkConfig& config) {
    j = nlohmann::json{
        {"app_id", config.app_id()},
        {"service_name", config.service_name()},
        {"subscriber_max_buffer_size", config.subscriber_max_buffer_size()},
    };
}

core::Result<ValidatedIceoryx2MetricSinkConfig>
ValidatedIceoryx2MetricSinkConfig::from_json(const nlohmann::json& j,
                                             std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_iceoryx2_metric_sink_config_partial(j, failure)) {
        if (failure_field != nullptr) {
            static_cast<void>(failure.keyword);
            *failure_field = stable_failure_path(failure.path);
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    if (!read_metric_sink_fields(j, builder, failure_field)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return builder.build(failure_field);
}

} // namespace nexigen::metrics
