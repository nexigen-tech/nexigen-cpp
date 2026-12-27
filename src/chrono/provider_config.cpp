// nexigen::chrono — provider config builder, diagnostics and validated JSON.
#include <chrono>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/chrono/provider_config.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

#include "chrono_config_validation.hpp"
#include "generated/json_schema_validation.hpp"

namespace nexigen::chrono {

namespace {
std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}
[[nodiscard]] bool read_provider_kind(const nlohmann::json& j,
                                      ValidatedProviderConfig::Builder& builder) noexcept {
    const auto kind_it = j.find("kind");
    if (kind_it == j.end() || !kind_it->is_string()) {
        return true;
    }
    ProviderKind parsed = ProviderKind::daemon;
    if (from_string(kind_it->get_ref<const std::string&>(), parsed)) {
        builder.set_kind(parsed);
    }
    return true;
}

[[nodiscard]] bool read_provider_fields(const nlohmann::json& j,
                                        ValidatedProviderConfig::Builder& builder,
                                        std::string_view* failure_field) noexcept {
    if (const auto interval_it = j.find("collect_interval_ns"); interval_it != j.end()) {
        if (interval_it->is_number_integer()) {
            builder.set_collect_interval(
                std::chrono::nanoseconds{interval_it->get<std::int64_t>()});
        }
    }
    nexigen::runtime::ThreadSpec worker{};
    bool has_worker = false;
    if (const auto mask_it = j.find("core_mask");
        mask_it != j.end() && mask_it->is_number_unsigned()) {
        worker.set_cpus(nexigen::runtime::CpuSet::from_core_mask(mask_it->get<std::uint64_t>()));
        has_worker = true;
    }
    if (const auto worker_it = j.find("worker_thread"); worker_it != j.end()) {
        if (!nexigen::runtime::parse_thread_spec_json(*worker_it, worker)) {
            if (failure_field != nullptr) {
                *failure_field = "worker_thread";
            }
            return false;
        }
        has_worker = true;
    }
    if (has_worker) {
        builder.set_worker_thread(std::move(worker));
    }
    return read_provider_kind(j, builder);
}
} // namespace

ValidatedProviderConfig::Builder&
ValidatedProviderConfig::Builder::set_collect_interval(std::chrono::nanoseconds value) noexcept {
    collect_interval_ = value;
    return *this;
}

ValidatedProviderConfig::Builder&
ValidatedProviderConfig::Builder::set_worker_thread(nexigen::runtime::ThreadSpec value) noexcept {
    worker_thread_ = std::move(value);
    return *this;
}

ValidatedProviderConfig::Builder&
ValidatedProviderConfig::Builder::set_kind(ProviderKind value) noexcept {
    kind_ = value;
    return *this;
}

core::Result<ValidatedProviderConfig>
ValidatedProviderConfig::Builder::build(std::string_view* failure_field) const noexcept {
    ValidatedProviderConfig out;
    out.collect_interval_ = collect_interval_;
    out.worker_thread_ = worker_thread_;
    out.kind_ = kind_;
    if (const core::Status valid = config_validation::provider_config_status(out, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    return out;
}

std::string ValidatedProviderConfig::to_string() const {
    return std::format("ProviderConfig(collect_interval_ns={}, worker_thread={}, kind={})",
                       collect_interval_.count(), worker_thread_.to_string(),
                       nexigen::chrono::to_string(kind_));
}

void to_json(nlohmann::json& j, const ValidatedProviderConfig& config) {
    j = nlohmann::json{
        {"collect_interval_ns", config.collect_interval().count()},
        {"worker_thread", config.worker_thread()},
        {"kind", config.kind()},
    };
}

core::Result<ValidatedProviderConfig>
ValidatedProviderConfig::from_json(const nlohmann::json& j,
                                   std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_chrono_provider_config_partial(j, failure)) {
        if (failure_field != nullptr) {
            static_cast<void>(failure.keyword);
            *failure_field = stable_failure_path(failure.path);
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    if (!read_provider_fields(j, builder, failure_field)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return builder.build(failure_field);
}

} // namespace nexigen::chrono
