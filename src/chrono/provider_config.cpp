// nexigen::chrono — cold-path provider config serialization (change
// add-chrono-clock-service; spec chrono/chrono-provider; extended with `kind`
// by change add-clock-authority-core).
#include <chrono>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/chrono/provider_config.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

#include "chrono_config_validation.hpp"
#include "generated/json_schema_validation.hpp"

namespace nexigen::chrono {

core::Status ProviderConfig::validate() const noexcept {
    return config_validation::provider_config_status(*this);
}

core::Result<ValidatedProviderConfig>
make_validated_provider_config(const ProviderConfig& config,
                               std::string_view* failure_field) noexcept {
    if (const core::Status valid = config_validation::provider_config_status(config, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    ValidatedProviderConfig out;
    out.collect_interval_ = config.collect_interval;
    out.worker_thread_ = config.worker_thread;
    out.kind_ = config.kind;
    return out;
}

std::string ProviderConfig::to_string() const {
    return std::format("ProviderConfig(collect_interval_ns={}, worker_thread={}, kind={})",
                       collect_interval.count(), worker_thread.to_string(),
                       nexigen::chrono::to_string(kind));
}

std::string ValidatedProviderConfig::to_string() const {
    return std::format("ProviderConfig(collect_interval_ns={}, worker_thread={}, kind={})",
                       collect_interval_.count(), worker_thread_.to_string(),
                       nexigen::chrono::to_string(kind_));
}

std::string to_string(const ProviderConfig& config) {
    return config.to_string();
}

void to_json(nlohmann::json& j, const ProviderConfig& config) {
    j = nlohmann::json{
        {"collect_interval_ns", config.collect_interval.count()},
        {"worker_thread", config.worker_thread},
        {"kind", config.kind},
    };
}

void from_json(const nlohmann::json& j, ProviderConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_chrono_provider_config_partial(j, failure)) {
        static_cast<void>(failure.path);
        static_cast<void>(failure.keyword);
        return;
    }
    const auto interval_it = j.find("collect_interval_ns");
    if (interval_it != j.end() && interval_it->is_number_integer()) {
        out.collect_interval = std::chrono::nanoseconds{interval_it->get<std::int64_t>()};
    }
    const auto mask_it = j.find("core_mask");
    if (mask_it != j.end() && mask_it->is_number_unsigned()) {
        out.worker_thread.set_cpus(
            nexigen::runtime::CpuSet::from_core_mask(mask_it->get<std::uint64_t>()));
    }
    const auto worker_it = j.find("worker_thread");
    if (worker_it != j.end()) {
        static_cast<void>(nexigen::runtime::parse_thread_spec_json(*worker_it, out.worker_thread));
    }
    const auto kind_it = j.find("kind");
    if (kind_it != j.end() && kind_it->is_string()) {
        static_cast<void>(from_string(kind_it->get_ref<const std::string&>(), out.kind));
    }
}

} // namespace nexigen::chrono
