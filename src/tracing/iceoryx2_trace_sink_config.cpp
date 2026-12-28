// nexigen::tracing — validated Iceoryx2TraceSink configuration builder and JSON.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/core/json_field.hpp>
#include <nexigen/tracing/iceoryx2_trace_sink_config.hpp>

#include "generated/json_schema_validation.hpp"
#include "tracing_config_validation.hpp"

namespace nexigen::tracing {

namespace {
std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}
} // namespace

ValidatedIceoryx2TraceSinkConfig::Builder&
ValidatedIceoryx2TraceSinkConfig::Builder::set_service_name(std::string value) noexcept {
    service_name_ = std::move(value);
    return *this;
}

ValidatedIceoryx2TraceSinkConfig::Builder&
ValidatedIceoryx2TraceSinkConfig::Builder::set_app_id(core::AppId value) noexcept {
    app_id_ = value;
    return *this;
}

ValidatedIceoryx2TraceSinkConfig::Builder&
ValidatedIceoryx2TraceSinkConfig::Builder::set_subscriber_max_buffer_depth(
    std::uint64_t value) noexcept {
    subscriber_max_buffer_depth_ = value;
    return *this;
}

core::Result<ValidatedIceoryx2TraceSinkConfig>
ValidatedIceoryx2TraceSinkConfig::Builder::build(std::string_view* failure_field) const noexcept {
    ValidatedIceoryx2TraceSinkConfig out;
    out.service_name_ = service_name_;
    out.app_id_ = app_id_;
    out.subscriber_max_buffer_depth_ = subscriber_max_buffer_depth_;
    if (const core::Status valid =
            config_validation::iceoryx2_trace_sink_config_status(out, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    return out;
}

std::string ValidatedIceoryx2TraceSinkConfig::to_string() const {
    std::string out = "Iceoryx2TraceSinkConfig(service=" + service_name_;
    out += ", app=" + app_id_.to_string();
    out += ", subscriber_max_buffer_depth=" + std::to_string(subscriber_max_buffer_depth_) + ")";
    return out;
}

void to_json(nlohmann::json& j, const ValidatedIceoryx2TraceSinkConfig& config) {
    j = nlohmann::json{
        {"service_name", config.service_name()},
        {"app_id", config.app_id()},
        {"subscriber_max_buffer_depth", config.subscriber_max_buffer_depth()},
    };
}

core::Result<ValidatedIceoryx2TraceSinkConfig>
ValidatedIceoryx2TraceSinkConfig::from_json(const nlohmann::json& j,
                                            std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_iceoryx2_trace_sink_config_partial(j, failure)) {
        if (failure_field != nullptr) {
            static_cast<void>(failure.keyword);
            *failure_field = stable_failure_path(failure.path);
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    std::string service = com::run_scoped_service("Tracing", "Nexigen/Tracing/nexigen");
    core::json_field::read_string(j, "service_name", service);
    builder.set_service_name(std::move(service));
    if (const auto it = j.find("app_id"); it != j.end()) {
        if (!it->is_string()) {
            if (failure_field != nullptr) {
                *failure_field = "app_id";
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        auto id = core::AppId::create(it->get<std::string>());
        if (!id) {
            if (failure_field != nullptr) {
                *failure_field = "app_id";
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        builder.set_app_id(*id);
    }
    std::uint64_t depth = 1024;
    core::json_field::read_unsigned(j, "subscriber_max_buffer_depth", depth);
    builder.set_subscriber_max_buffer_depth(depth);
    return builder.build(failure_field);
}

} // namespace nexigen::tracing
