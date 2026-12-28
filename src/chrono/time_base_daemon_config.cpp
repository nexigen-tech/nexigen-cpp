// nexigen::chrono — time-base daemon config builder, serialization and loader.
#include <chrono>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/core/json_field.hpp>
#include <nexigen/core/settings_io.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/chrono/time_base_daemon_config.hpp>

#include "chrono_config_validation.hpp"
#include "generated/json_schema_validation.hpp"

namespace nexigen::chrono {

namespace {
std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}
} // namespace
namespace {

struct DomainFields {
    std::string name{};
    std::string uuid{};
    std::string access{};
    DeviceAccessMode mode{DeviceAccessMode::RegisterPair};
    bool simulate{false};
    std::uint64_t nominal_hz{0};
};

[[nodiscard]] bool read_domain_text_fields(const nlohmann::json& j, DomainFields& fields,
                                           std::string_view* failure_field) noexcept {
    if (!core::json_field::read_optional_string(j, "name", fields.name)) {
        if (failure_field != nullptr) {
            *failure_field = "name";
        }
        return false;
    }
    if (!core::json_field::read_optional_string(j, "uuid", fields.uuid)) {
        if (failure_field != nullptr) {
            *failure_field = "uuid";
        }
        return false;
    }
    if (!core::json_field::read_optional_string(j, "access", fields.access)) {
        if (failure_field != nullptr) {
            *failure_field = "access";
        }
        return false;
    }
    return true;
}

[[nodiscard]] bool read_domain_tail_fields(const nlohmann::json& j, DomainFields& fields,
                                           std::string_view* failure_field) noexcept {
    if (const auto mode_it = j.find("mode"); mode_it != j.end()) {
        if (!mode_it->is_string()) {
            if (failure_field != nullptr) {
                *failure_field = "mode";
            }
            return false;
        }
        // Preserve legacy lenient enum parsing: an unknown mode string keeps
        // the documented RegisterPair default instead of rejecting the object.
        static_cast<void>(from_string(mode_it->get<std::string>(), fields.mode));
    }
    if (!core::json_field::read_optional_bool(j, "simulate", fields.simulate)) {
        if (failure_field != nullptr) {
            *failure_field = "simulate";
        }
        return false;
    }
    if (const auto hz_it = j.find("nominal_hz"); hz_it != j.end()) {
        if (!core::json_field::read_counter(j, "nominal_hz", fields.nominal_hz)) {
            if (failure_field != nullptr) {
                *failure_field = "nominal_hz";
            }
            return false;
        }
    }
    return true;
}

void read_time_sync_policy(const nlohmann::json& j, TimeSyncPolicy& policy) noexcept {
    const auto policy_it = j.find("time_sync");
    if (policy_it == j.end() || !policy_it->is_object()) {
        return;
    }
    const auto read_int = [&policy_it](const char* key, std::int64_t& out) {
        const auto it = policy_it->find(key);
        if (it != policy_it->end() && it->is_number_integer()) {
            out = it->get<std::int64_t>();
        }
    };
    read_int("max_step_ns", policy.max_step_ns);
    read_int("max_rate_ppm", policy.max_rate_ppm);
    read_int("min_window_ns", policy.min_window_ns);
}

void read_spool_budget(const nlohmann::json& j, std::uint64_t& out) noexcept {
    const auto budget_it = j.find("telemetry_spool_max_bytes");
    if (budget_it->is_number_unsigned() && budget_it->get<std::uint64_t>() > 0U) {
        out = budget_it->get<std::uint64_t>();
    } else if (budget_it->is_number_integer() && budget_it->get<std::int64_t>() > 0) {
        out = static_cast<std::uint64_t>(budget_it->get<std::int64_t>());
    }
}

void read_domains(const nlohmann::json& j, std::vector<HardwareDomainConfig>& out) {
    const auto domains_it = j.find("domains");
    out.clear();
    for (const auto& item : *domains_it) {
        auto domain = HardwareDomainConfig::from_json(item);
        if (domain) {
            out.push_back(std::move(*domain));
        } else {
            out.push_back(HardwareDomainConfig{});
        }
    }
}

[[nodiscard]] bool read_daemon_scalar_fields(const nlohmann::json& j,
                                             ValidatedTimeBaseDaemonConfig::Builder& builder,
                                             std::string_view* failure_field) noexcept {
    (void)failure_field;
    if (j.contains("segment_name")) {
        std::string value = "/nexigen-timebase";
        core::json_field::read_string(j, "segment_name", value);
        builder.set_segment_name(std::move(value));
    }
    if (const auto it = j.find("publish_interval_ns"); it != j.end()) {
        if (it->is_number_integer()) {
            builder.set_publish_interval(std::chrono::nanoseconds{it->get<std::int64_t>()});
        }
    }
    if (j.contains("max_residual_ns")) {
        std::uint64_t value = 50000;
        core::json_field::read_counter(j, "max_residual_ns", value);
        builder.set_max_residual_ns(value);
    }
    if (j.contains("publish_tsc")) {
        bool value = true;
        core::json_field::read_bool(j, "publish_tsc", value);
        builder.set_publish_tsc(value);
    }
    return true;
}

void read_daemon_path_fields(const nlohmann::json& j,
                             ValidatedTimeBaseDaemonConfig::Builder& builder) noexcept {
    if (j.contains("record_session_path")) {
        std::string value;
        core::json_field::read_string(j, "record_session_path", value);
        builder.set_record_session_path(std::move(value));
    }
    if (j.contains("history_path")) {
        std::string value;
        core::json_field::read_string(j, "history_path", value);
        builder.set_history_path(std::move(value));
    }
    if (j.contains("telemetry_spool_path")) {
        std::string value;
        core::json_field::read_string(j, "telemetry_spool_path", value);
        builder.set_telemetry_spool_path(std::move(value));
    }
}

bool read_daemon_sync_fields(const nlohmann::json& j,
                             ValidatedTimeBaseDaemonConfig::Builder& builder,
                             std::string_view* failure_field) noexcept {
    (void)failure_field;
    if (j.contains("sync_mode")) {
        SyncMode value = SyncMode::Standalone;
        nexigen::chrono::from_json(j.at("sync_mode"), value);
        builder.set_sync_mode(value);
    }
    TimeSyncPolicy sync{};
    read_time_sync_policy(j, sync);
    builder.set_time_sync(sync);
    if (const auto it = j.find("holdover_window_ns"); it != j.end()) {
        if (it->is_number_integer()) {
            builder.set_holdover_window(std::chrono::nanoseconds{it->get<std::int64_t>()});
        }
    }
    read_daemon_path_fields(j, builder);
    if (j.contains("telemetry_spool_max_bytes")) {
        std::uint64_t value = 16ULL * 1024ULL * 1024ULL;
        read_spool_budget(j, value);
        builder.set_telemetry_spool_max_bytes(value);
    }
    return true;
}

[[nodiscard]] bool read_daemon_topology_fields(const nlohmann::json& j,
                                               ValidatedTimeBaseDaemonConfig::Builder& builder,
                                               std::string_view* failure_field) noexcept {
    if (const auto it = j.find("domains"); it != j.end() && it->is_array()) {
        std::vector<HardwareDomainConfig> domains;
        read_domains(j, domains);
        builder.set_domains(std::move(domains));
    }
    if (const auto it = j.find("main_thread"); it != j.end()) {
        nexigen::runtime::ThreadSpec spec{};
        if (!nexigen::runtime::parse_thread_spec_json(*it, spec)) {
            if (failure_field != nullptr) {
                *failure_field = "main_thread";
            }
            return false;
        }
        builder.set_main_thread(std::move(spec));
    }
    if (const auto it = j.find("bg_thread"); it != j.end()) {
        nexigen::runtime::ThreadSpec spec{};
        if (!nexigen::runtime::parse_thread_spec_json(*it, spec)) {
            if (failure_field != nullptr) {
                *failure_field = "bg_thread";
            }
            return false;
        }
        builder.set_bg_thread(std::move(spec));
    }
    if (j.contains("lock_memory")) {
        bool value = true;
        core::json_field::read_bool(j, "lock_memory", value);
        builder.set_lock_memory(value);
    }
    return true;
}

} // namespace

HardwareDomainConfig::Builder::Builder(const HardwareDomainConfig& seed) noexcept
    : name_(seed.name_), uuid_(seed.uuid_), access_(seed.access_), nominal_hz_(seed.nominal_hz_),
      mode_(seed.mode_), simulate_(seed.simulate_) {}

HardwareDomainConfig::Builder& HardwareDomainConfig::Builder::set_name(std::string value) noexcept {
    name_ = std::move(value);
    return *this;
}
HardwareDomainConfig::Builder& HardwareDomainConfig::Builder::set_uuid(std::string value) noexcept {
    uuid_ = std::move(value);
    return *this;
}
HardwareDomainConfig::Builder&
HardwareDomainConfig::Builder::set_access(std::string value) noexcept {
    access_ = std::move(value);
    return *this;
}
HardwareDomainConfig::Builder&
HardwareDomainConfig::Builder::set_nominal_hz(std::uint64_t value) noexcept {
    nominal_hz_ = value;
    return *this;
}
HardwareDomainConfig::Builder&
HardwareDomainConfig::Builder::set_mode(DeviceAccessMode value) noexcept {
    mode_ = value;
    return *this;
}
HardwareDomainConfig::Builder& HardwareDomainConfig::Builder::set_simulate(bool value) noexcept {
    simulate_ = value;
    return *this;
}
core::Result<HardwareDomainConfig>
HardwareDomainConfig::Builder::build(std::string_view* failure_field) const noexcept {
    if (name_.empty()) {
        if (failure_field != nullptr) {
            *failure_field = "domains";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    HardwareDomainConfig out;
    out.name_ = name_;
    out.uuid_ = uuid_;
    out.access_ = access_;
    out.nominal_hz_ = nominal_hz_;
    out.mode_ = mode_;
    out.simulate_ = simulate_;
    return out;
}

core::Result<HardwareDomainConfig>
HardwareDomainConfig::from_json(const nlohmann::json& j, std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    DomainFields fields{};
    if (!read_domain_text_fields(j, fields, failure_field) ||
        !read_domain_tail_fields(j, fields, failure_field)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    builder.set_name(std::move(fields.name))
        .set_uuid(std::move(fields.uuid))
        .set_access(std::move(fields.access))
        .set_mode(fields.mode)
        .set_simulate(fields.simulate)
        .set_nominal_hz(fields.nominal_hz);
    return builder.build(failure_field);
}

std::string HardwareDomainConfig::to_string() const {
    return std::format(
        "HardwareDomainConfig(name={}, uuid={}, access={}, mode={}, simulate={}, nominal_hz={})",
        name_, uuid_, access_, mode_, simulate_, nominal_hz_);
}

void to_json(nlohmann::json& j, const HardwareDomainConfig& domain) {
    j = nlohmann::json{
        {"name", domain.name()},         {"uuid", domain.uuid()},
        {"access", domain.access()},     {"mode", domain.mode()},
        {"simulate", domain.simulate()}, {"nominal_hz", domain.nominal_hz()},
    };
}

ValidatedTimeBaseDaemonConfig::Builder&
ValidatedTimeBaseDaemonConfig::Builder::set_segment_name(std::string value) noexcept {
    segment_name_ = std::move(value);
    return *this;
}
ValidatedTimeBaseDaemonConfig::Builder&
ValidatedTimeBaseDaemonConfig::Builder::set_publish_interval(
    std::chrono::nanoseconds value) noexcept {
    publish_interval_ = value;
    return *this;
}
ValidatedTimeBaseDaemonConfig::Builder&
ValidatedTimeBaseDaemonConfig::Builder::set_max_residual_ns(std::uint64_t value) noexcept {
    max_residual_ns_ = value;
    return *this;
}
ValidatedTimeBaseDaemonConfig::Builder&
ValidatedTimeBaseDaemonConfig::Builder::set_publish_tsc(bool value) noexcept {
    publish_tsc_ = value;
    return *this;
}
ValidatedTimeBaseDaemonConfig::Builder&
ValidatedTimeBaseDaemonConfig::Builder::set_sync_mode(SyncMode value) noexcept {
    sync_mode_ = value;
    return *this;
}
ValidatedTimeBaseDaemonConfig::Builder&
ValidatedTimeBaseDaemonConfig::Builder::set_time_sync(TimeSyncPolicy value) noexcept {
    time_sync_ = value;
    return *this;
}
ValidatedTimeBaseDaemonConfig::Builder& ValidatedTimeBaseDaemonConfig::Builder::set_holdover_window(
    std::chrono::nanoseconds value) noexcept {
    holdover_window_ = value;
    return *this;
}
ValidatedTimeBaseDaemonConfig::Builder&
ValidatedTimeBaseDaemonConfig::Builder::set_record_session_path(std::string value) noexcept {
    record_session_path_ = std::move(value);
    return *this;
}
ValidatedTimeBaseDaemonConfig::Builder&
ValidatedTimeBaseDaemonConfig::Builder::set_history_path(std::string value) noexcept {
    history_path_ = std::move(value);
    return *this;
}
ValidatedTimeBaseDaemonConfig::Builder&
ValidatedTimeBaseDaemonConfig::Builder::set_telemetry_spool_path(std::string value) noexcept {
    telemetry_spool_path_ = std::move(value);
    return *this;
}
ValidatedTimeBaseDaemonConfig::Builder&
ValidatedTimeBaseDaemonConfig::Builder::set_telemetry_spool_max_bytes(
    std::uint64_t value) noexcept {
    telemetry_spool_max_bytes_ = value;
    return *this;
}
ValidatedTimeBaseDaemonConfig::Builder& ValidatedTimeBaseDaemonConfig::Builder::set_domains(
    std::vector<HardwareDomainConfig> value) noexcept {
    domains_ = std::move(value);
    return *this;
}
ValidatedTimeBaseDaemonConfig::Builder& ValidatedTimeBaseDaemonConfig::Builder::set_main_thread(
    nexigen::runtime::ThreadSpec value) noexcept {
    main_thread_ = std::move(value);
    return *this;
}
ValidatedTimeBaseDaemonConfig::Builder&
ValidatedTimeBaseDaemonConfig::Builder::set_bg_thread(nexigen::runtime::ThreadSpec value) noexcept {
    bg_thread_ = std::move(value);
    return *this;
}
ValidatedTimeBaseDaemonConfig::Builder&
ValidatedTimeBaseDaemonConfig::Builder::set_lock_memory(bool value) noexcept {
    lock_memory_ = value;
    return *this;
}

core::Result<ValidatedTimeBaseDaemonConfig>
ValidatedTimeBaseDaemonConfig::Builder::build(std::string_view* failure_field) const noexcept {
    ValidatedTimeBaseDaemonConfig out;
    out.segment_name_ = segment_name_;
    out.publish_interval_ = publish_interval_;
    out.max_residual_ns_ = max_residual_ns_;
    out.publish_tsc_ = publish_tsc_;
    out.sync_mode_ = sync_mode_;
    out.time_sync_ = time_sync_;
    out.holdover_window_ = holdover_window_;
    out.record_session_path_ = record_session_path_;
    out.history_path_ = history_path_;
    out.telemetry_spool_path_ = telemetry_spool_path_;
    out.telemetry_spool_max_bytes_ = telemetry_spool_max_bytes_;
    out.domains_ = domains_;
    out.main_thread_ = main_thread_;
    out.bg_thread_ = bg_thread_;
    out.lock_memory_ = lock_memory_;
    if (const core::Status valid =
            config_validation::time_base_daemon_config_status(out, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    return out;
}

std::string ValidatedTimeBaseDaemonConfig::to_string() const {
    return std::format("TimeBaseDaemonConfig(segment_name={}, publish_interval_ns={}, "
                       "max_residual_ns={}, publish_tsc={}, sync_mode={}, holdover_window_ns={}, "
                       "history_path={}, record_session_path={}, telemetry_spool_path={}, "
                       "telemetry_spool_max_bytes={}, domains={}, main_thread={}, bg_thread={}, "
                       "lock_memory={})",
                       segment_name_, publish_interval_.count(), max_residual_ns_, publish_tsc_,
                       sync_mode_, holdover_window_.count(), history_path_, record_session_path_,
                       telemetry_spool_path_, telemetry_spool_max_bytes_, domains_.size(),
                       main_thread_.to_string(), bg_thread_.to_string(), lock_memory_);
}

void to_json(nlohmann::json& j, const ValidatedTimeBaseDaemonConfig& config) {
    j = nlohmann::json{
        {"segment_name", config.segment_name()},
        {"publish_interval_ns", config.publish_interval().count()},
        {"max_residual_ns", config.max_residual_ns()},
        {"publish_tsc", config.publish_tsc()},
        {"sync_mode", config.sync_mode()},
        {"time_sync",
         {{"max_step_ns", config.time_sync().max_step_ns},
          {"max_rate_ppm", config.time_sync().max_rate_ppm},
          {"min_window_ns", config.time_sync().min_window_ns}}},
        {"holdover_window_ns", config.holdover_window().count()},
        {"history_path", config.history_path()},
        {"record_session_path", config.record_session_path()},
        {"telemetry_spool_path", config.telemetry_spool_path()},
        {"telemetry_spool_max_bytes", config.telemetry_spool_max_bytes()},
        {"domains", config.domains()},
        {"main_thread", config.main_thread()},
        {"bg_thread", config.bg_thread()},
        {"lock_memory", config.lock_memory()},
    };
}

core::Result<ValidatedTimeBaseDaemonConfig>
ValidatedTimeBaseDaemonConfig::from_json(const nlohmann::json& j,
                                         std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_time_base_daemon_config_partial(j, failure)) {
        if (failure_field != nullptr) {
            static_cast<void>(failure.keyword);
            *failure_field = stable_failure_path(failure.path);
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    if (!read_daemon_scalar_fields(j, builder, failure_field) ||
        !read_daemon_sync_fields(j, builder, failure_field) ||
        !read_daemon_topology_fields(j, builder, failure_field)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return builder.build(failure_field);
}

core::Result<ValidatedTimeBaseDaemonConfig>
load_validated_time_base_daemon_config(std::string_view path) noexcept {
    if (path.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    std::string text;
    const core::settings_io::FileRead read = core::settings_io::read_text_file(path, text);
    if (read == core::settings_io::FileRead::Absent) {
        return std::unexpected(core::ErrorCode::NotFound);
    }
    if (read == core::settings_io::FileRead::Failed) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    const nlohmann::json document = nlohmann::json::parse(text, nullptr, false);
    if (document.is_discarded() || !document.is_object()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_time_base_daemon_config_partial(document, failure)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    for (const char* key : {"main_thread", "bg_thread"}) {
        if (const auto thread_it = document.find(key); thread_it != document.end()) {
            nexigen::runtime::ThreadSpec staging{};
            if (!nexigen::runtime::parse_thread_spec_json(*thread_it, staging)) {
                return std::unexpected(core::ErrorCode::InvalidArgument);
            }
        }
    }
    auto validated = ValidatedTimeBaseDaemonConfig::from_json(document);
    if (!validated) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return validated;
}

} // namespace nexigen::chrono
