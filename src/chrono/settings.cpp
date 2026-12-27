// nexigen::chrono — cold-path implementation of the chrono settings loader
// (change add-chrono-clock-service; spec chrono/chrono-settings; ADR 0121 adds
// module-private immutable staging).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>

#include <nexigen/chrono/settings.hpp>
#include <nexigen/core/settings_io.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/runtime/thread_spec_settings_json.hpp>
#pragma GCC diagnostic pop

#include "generated/json_schema_validation.hpp"
#include "settings_staging.hpp"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nexigen::chrono {
namespace {

namespace io = nexigen::core::settings_io;
using nexigen::core::settings_io::add_diagnostic;
using nexigen::core::settings_io::parse_u64;
using nexigen::core::settings_io::read_text_file;
using Staging = detail::ChronoSettingsStaging;

void read_collect_interval(const char* key, const nlohmann::json& document,
                           core::SettingsSource source,
                           std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_duration_ns(document, key, source, diagnostics, out.collect_interval);
}

void read_core_mask(const char* key, const nlohmann::json& document, core::SettingsSource source,
                    std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    nexigen::runtime::settings_io::read_core_mask_into(document, key, source, diagnostics,
                                                       out.worker_thread);
}

void read_worker_thread(const char* key, const nlohmann::json& document,
                        core::SettingsSource source,
                        std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    nexigen::runtime::settings_io::read_worker_spec(document, key, source, diagnostics,
                                                    out.worker_thread);
}

void read_kind(const char* key, const nlohmann::json& document, core::SettingsSource source,
               std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    const auto* const name = it->get_ptr<const nlohmann::json::string_t*>();
    if (name == nullptr) {
        add_diagnostic(diagnostics, source, key, "expected a string");
        return;
    }
    ProviderKind parsed = out.kind;
    if (!from_string(std::string_view(*name), parsed)) {
        add_diagnostic(diagnostics, source, key, "unknown kind");
        return;
    }
    out.kind = parsed;
}

void read_segment_name(const char* key, const nlohmann::json& document, core::SettingsSource source,
                       std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_sink_string(document, key, out.segment_name, diagnostics, source);
}

void read_required_domains(const char* key, const nlohmann::json& document,
                           core::SettingsSource source,
                           std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    if (!it->is_array()) {
        add_diagnostic(diagnostics, source, key, "expected an array of domain ids");
        return;
    }
    std::vector<std::uint16_t> parsed;
    for (const auto& item : *it) {
        if (!item.is_number_unsigned() || item.get<std::uint64_t>() > 0xFFFFULL) {
            add_diagnostic(diagnostics, source, key, "expected domain ids in 0..65535");
            return;
        }
        parsed.push_back(static_cast<std::uint16_t>(item.get<std::uint64_t>()));
    }
    out.required_domains = std::move(parsed);
}

void read_stale_after(const char* key, const nlohmann::json& document, core::SettingsSource source,
                      std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_duration_ns(document, key, source, diagnostics, out.stale_after);
}

void read_holdover(const char* key, const nlohmann::json& document, core::SettingsSource source,
                   std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_duration_ns(document, key, source, diagnostics, out.holdover);
}

constexpr io::ReadField<Staging> document_fields[] = {
    {"collect_interval_ns", &read_collect_interval},
    {"core_mask", &read_core_mask},
    {"worker_thread", &read_worker_thread},
    {"kind", &read_kind},
    {"segment_name", &read_segment_name},
    {"required_domains", &read_required_domains},
    {"stale_after_ns", &read_stale_after},
    {"holdover_ns", &read_holdover},
};

void write_loaded(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.loaded();
}

void write_collect_interval(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options().collect_interval().count();
}

void write_worker_thread(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options().worker_thread();
}

void write_kind(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.options().kind();
}

void write_segment_name(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.segment_name();
}

void write_required_domains(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.required_domains();
}

void write_stale_after(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.stale_after().count();
}

void write_holdover(nlohmann::json& object, const char* key, const Settings& settings) {
    object[key] = settings.holdover().count();
}

constexpr io::WriteField<Settings> json_fields[] = {
    {"loaded", &write_loaded},
    {"collect_interval_ns", &write_collect_interval},
    {"worker_thread", &write_worker_thread},
    {"kind", &write_kind},
    {"segment_name", &write_segment_name},
    {"required_domains", &write_required_domains},
    {"stale_after_ns", &write_stale_after},
    {"holdover_ns", &write_holdover},
};

void merge_document(const nlohmann::json& document, core::SettingsSource source, Staging& out) {
    if (!document.is_object()) {
        add_diagnostic(out.diagnostics, source, "", "document is not a JSON object");
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok = generated_json_schema::validate_chrono_config_partial(document, failure);
    io::read_fields(document, source, document_fields, out);
    if (!schema_ok) {
        const std::string field(failure.path);
        const std::string message = std::string("schema: ") + failure.keyword;
        bool duplicate = false;
        for (const core::SettingsDiagnostic& diag : out.diagnostics) {
            if (diag.source == source && diag.field == field) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            add_diagnostic(out.diagnostics, source, field, message);
        }
    }
}

void apply_env_interval(const char* env_name, const char* field,
                        std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    io::read_env_duration_ns(env_name, field, diagnostics, out.collect_interval);
}

void apply_env_mask(const char* env_name, const char* field,
                    std::vector<core::SettingsDiagnostic>& diagnostics, Staging& out) {
    nexigen::runtime::settings_io::read_env_core_mask(env_name, field, diagnostics,
                                                      out.worker_thread);
}

constexpr io::EnvField<Staging> env_fields[] = {
    {"NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "collect_interval_ns", &apply_env_interval},
    {"NEXIGEN_CHRONO_CORE_MASK", "core_mask", &apply_env_mask},
};

void apply_environment(Staging& out) {
    io::apply_env_fields(env_fields, out);
    if (out.kind == ProviderKind::manual &&
        (!out.worker_thread.cpus().empty() || !out.worker_thread.name().empty() ||
         out.worker_thread.scheduler_configured())) {
        add_diagnostic(out.diagnostics, core::SettingsSource::Computed, "kind",
                       "manual kind ignores configured worker attributes");
    }
}

} // namespace

Settings::Options::Builder::Builder(const Options& seed) noexcept
    : collect_interval_(seed.collect_interval_), worker_thread_(seed.worker_thread_),
      kind_(seed.kind_) {}

Settings::Options::Builder&
Settings::Options::Builder::set_collect_interval(std::chrono::nanoseconds value) noexcept {
    collect_interval_ = value;
    return *this;
}
Settings::Options::Builder&
Settings::Options::Builder::set_worker_thread(nexigen::runtime::ThreadSpec value) noexcept {
    worker_thread_ = std::move(value);
    return *this;
}
Settings::Options::Builder& Settings::Options::Builder::set_kind(ProviderKind value) noexcept {
    kind_ = value;
    return *this;
}
core::Result<Settings::Options>
Settings::Options::Builder::build(std::string_view* failure_field) const noexcept {
    static_cast<void>(failure_field);
    Options out;
    out.collect_interval_ = collect_interval_;
    out.worker_thread_ = worker_thread_;
    out.kind_ = kind_;
    return out;
}

std::string Settings::Options::to_string() const {
    return "ProviderConfig(collect_interval_ns=" + std::to_string(collect_interval_.count()) +
           ", worker_thread=" + worker_thread_.to_string() +
           ", kind=" + std::string(nexigen::chrono::to_string(kind_)) + ")";
}

Settings::Builder::Builder(const Settings& seed) noexcept
    : options_(seed.options_), segment_name_(seed.segment_name_),
      required_domains_(seed.required_domains_), stale_after_(seed.stale_after_),
      holdover_(seed.holdover_), loaded_(seed.loaded_), diagnostics_(seed.diagnostics_) {}

Settings::Builder& Settings::Builder::set_options(Options value) noexcept {
    options_ = std::move(value);
    return *this;
}
Settings::Builder& Settings::Builder::set_segment_name(std::string value) noexcept {
    segment_name_ = std::move(value);
    return *this;
}
Settings::Builder&
Settings::Builder::set_required_domains(std::vector<std::uint16_t> value) noexcept {
    required_domains_ = std::move(value);
    return *this;
}
Settings::Builder& Settings::Builder::set_stale_after(std::chrono::nanoseconds value) noexcept {
    stale_after_ = value;
    return *this;
}
Settings::Builder& Settings::Builder::set_holdover(std::chrono::nanoseconds value) noexcept {
    holdover_ = value;
    return *this;
}
Settings::Builder& Settings::Builder::set_loaded(bool value) noexcept {
    loaded_ = value;
    return *this;
}
Settings::Builder&
Settings::Builder::set_diagnostics(std::vector<core::SettingsDiagnostic> value) noexcept {
    diagnostics_ = std::move(value);
    return *this;
}
core::Result<Settings> Settings::Builder::build(std::string_view* failure_field) const noexcept {
    static_cast<void>(failure_field);
    Settings out;
    out.options_ = options_;
    out.segment_name_ = segment_name_;
    out.required_domains_ = required_domains_;
    out.stale_after_ = stale_after_;
    out.holdover_ = holdover_;
    out.loaded_ = loaded_;
    out.diagnostics_ = diagnostics_;
    return out;
}

std::string Settings::to_string() const {
    return nexigen::core::settings_io::format_settings_summary(loaded_, options_.to_string(),
                                                               "none", diagnostics_);
}

void to_json(nlohmann::json& j, const Settings& settings) {
    nlohmann::json object = nlohmann::json::object();
    io::write_fields(object, json_fields, settings);
    io::write_diagnostics(object, settings.diagnostics());
    j = std::move(object);
}

core::Status load_chrono_settings(const core::SettingsPath& path, Settings& out,
                                  bool apply_environment_flag) noexcept {
    Staging staging;
    const core::Status status = core::settings_io::load_settings_document(
        path, staging, &merge_document, &apply_environment, apply_environment_flag);
    out = staging.commit();
    return status;
}

core::Result<ValidatedProviderConfig>
make_validated_provider_config(const Settings& settings, std::string_view* failure_field) noexcept {
    ValidatedProviderConfig::Builder builder;
    builder.set_collect_interval(settings.options().collect_interval());
    builder.set_worker_thread(settings.options().worker_thread());
    builder.set_kind(settings.options().kind());
    return builder.build(failure_field);
}

} // namespace nexigen::chrono
