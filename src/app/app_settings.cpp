// nexigen::app — cold-path settings aggregation (change
// refactor-settings-into-subsystem-modules; design D4).
//
// The app layer no longer owns any subsystem's configuration semantics: it
// aggregates the five module `Settings` values and delegates each load to the
// owning module's loader. Everything here runs during initialization:
// std::string and nlohmann::json are allowed; no producer or tick path calls
// into this unit. nlohmann/json headers trigger -Wnull-dereference under -O3
// (pre-existing upstream issue), so the pragma guards this cold unit only.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <string>
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <nexigen/app/app_settings.hpp>

#include <nexigen/core/settings_io.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

#include "generated/json_schema_validation.hpp"

#include <memory>
#include <utility>
#include <vector>

namespace nexigen::app {

namespace {
std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}
} // namespace

const tracing::Settings& Settings::tracing() const noexcept {
    static const tracing::Settings defaults{};
    return tracing_storage == nullptr ? defaults : *tracing_storage;
}

void Settings::set_tracing(tracing::Settings value) {
    tracing_storage = std::make_shared<const tracing::Settings>(std::move(value));
}

std::string AppSettingsPaths::to_string() const {
    return "AppSettingsPaths(logging=" + logging.to_string() + ", metrics=" + metrics.to_string() +
           ", tracing=" + tracing.to_string() + ", chrono=" + chrono.to_string() +
           ", supervision=" + supervision.to_string() + ", application=" + application.to_string() +
           ")";
}

std::string Settings::to_string() const {
    return "Settings(app_name=\"" + app_name + "\", app_id=\"" + app_id.to_string() +
           "\", background_cpus=" + background_cpus.to_string() +
           ", logging=" + logging.to_string() + ", metrics=" + metrics.to_string() +
           ", tracing=" + tracing().to_string() + ", chrono=" + chrono.to_string() +
           ", supervision=" + supervision.to_string() + ")";
}

void to_json(nlohmann::json& j, const AppSettingsPaths& paths) {
    j = nlohmann::json{{"logging", paths.logging},         {"metrics", paths.metrics},
                       {"tracing", paths.tracing},         {"chrono", paths.chrono},
                       {"supervision", paths.supervision}, {"application", paths.application}};
}

void from_json(const nlohmann::json& j, AppSettingsPaths& paths) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto read = [&j](const char* key, core::SettingsPath& target) noexcept {
        const auto it = j.find(key);
        if (it != j.end()) {
            core::from_json(*it, target);
        }
    };
    read("logging", paths.logging);
    read("metrics", paths.metrics);
    read("tracing", paths.tracing);
    read("chrono", paths.chrono);
    read("supervision", paths.supervision);
    read("application", paths.application);
}

void to_json(nlohmann::json& j, const Settings& settings) {
    nlohmann::json logging_json;
    to_json(logging_json, settings.logging);
    nlohmann::json metrics_json;
    to_json(metrics_json, settings.metrics);
    nlohmann::json tracing_json;
    to_json(tracing_json, settings.tracing());
    nlohmann::json chrono_json;
    to_json(chrono_json, settings.chrono);
    nlohmann::json supervision_json;
    to_json(supervision_json, settings.supervision);
    j = nlohmann::json{{"app_name", settings.app_name},
                       {"app_id", settings.app_id},
                       {"background_cpus", settings.background_cpus},
                       {"logging", std::move(logging_json)},
                       {"metrics", std::move(metrics_json)},
                       {"tracing", std::move(tracing_json)},
                       {"chrono", std::move(chrono_json)},
                       {"supervision", std::move(supervision_json)}};
}

namespace {

/// @brief Combine the six subsystem loader statuses into one aggregate.
///
/// @param statuses One status per subsystem loader.
/// @return `SystemError` when any loader could not read a supplied file,
///         otherwise `InvalidArgument` when any loader recorded a diagnostic,
///         otherwise OK.
[[nodiscard]] core::Status aggregate_loader_status(const core::Status (&statuses)[6]) noexcept {
    bool failed = false;
    bool system_error = false;
    for (const core::Status& status : statuses) {
        if (!status) {
            failed = true;
            system_error = system_error || status.error() == core::ErrorCode::SystemError;
        }
    }
    if (system_error) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    if (failed) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

} // namespace

core::Status load_application_settings(const core::SettingsPath& path, Settings& out) noexcept {
    std::string text;
    switch (core::settings_io::read_text_file(path.file, text)) {
        case core::settings_io::FileRead::Absent: return {};
        case core::settings_io::FileRead::Failed:
            return std::unexpected(core::ErrorCode::SystemError);
        case core::settings_io::FileRead::Ok: break;
    }
    const nlohmann::json document = nlohmann::json::parse(text, nullptr, false);
    if (document.is_discarded() || !document.is_object()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_application_config(document, failure)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const auto it = document.find("background_cpus");
    if (it == document.end()) {
        out.background_cpus = nexigen::runtime::CpuSet{};
        return {};
    }
    nexigen::runtime::CpuSet parsed = out.background_cpus;
    if (!nexigen::runtime::parse_cpu_set_json(*it, parsed)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    out.background_cpus = parsed;
    return {};
}

core::Status load_app_settings(const AppSettingsPaths& paths, Settings& out,
                               bool apply_environment) noexcept {
    out = Settings{};
    nexigen::tracing::Settings loaded_tracing{};
    const core::Status statuses[6] = {
        logging::load_logging_settings(paths.logging, out.logging, apply_environment),
        metrics::load_metrics_settings(paths.metrics, out.metrics, apply_environment),
        tracing::load_tracing_settings(paths.tracing, loaded_tracing, apply_environment),
        chrono::load_chrono_settings(paths.chrono, out.chrono, apply_environment),
        load_supervision_settings(paths.supervision, out.supervision),
        load_application_settings(paths.application, out)};
    out.set_tracing(std::move(loaded_tracing));
    return aggregate_loader_status(statuses);
}

std::string ValidatedAppSettings::to_string() const {
    return "Settings(app_name=\"" + app_name_ + "\", app_id=\"" + app_id_.to_string() +
           "\", background_cpus=" + background_cpus_.to_string() +
           ", logging=" + logging_.to_string() + ", metrics=" + metrics_.to_string() +
           ", tracing=" + tracing().to_string() + ", chrono=" + chrono_.to_string() +
           ", supervision=" + supervision_.to_string() + ")";
}

const tracing::Settings& ValidatedAppSettings::tracing() const noexcept {
    static const tracing::Settings defaults{};
    return tracing_storage_ == nullptr ? defaults : *tracing_storage_;
}

void to_json(nlohmann::json& j, const ValidatedAppSettings& settings) {
    nlohmann::json logging_json;
    to_json(logging_json, settings.logging());
    nlohmann::json metrics_json;
    to_json(metrics_json, settings.metrics());
    nlohmann::json tracing_json;
    to_json(tracing_json, settings.tracing());
    nlohmann::json chrono_json;
    to_json(chrono_json, settings.chrono());
    nlohmann::json supervision_json;
    to_json(supervision_json, settings.supervision());
    j = nlohmann::json{{"app_name", settings.app_name()},
                       {"app_id", settings.app_id()},
                       {"background_cpus", settings.background_cpus()},
                       {"logging", std::move(logging_json)},
                       {"metrics", std::move(metrics_json)},
                       {"tracing", std::move(tracing_json)},
                       {"chrono", std::move(chrono_json)},
                       {"supervision", std::move(supervision_json)}};
}

namespace {

[[nodiscard]] core::Result<ValidatedAppSettings>
reject_diagnosed(const std::vector<core::SettingsDiagnostic>& diagnostics,
                 std::string_view subsystem, std::string_view* failure_field) {
    if (failure_field != nullptr) {
        const std::string& field = diagnostics.front().field;
        *failure_field = field.empty() ? subsystem : std::string_view{field};
    }
    return std::unexpected(core::ErrorCode::InvalidArgument);
}

} // namespace

ValidatedAppSettings::Builder&
ValidatedAppSettings::Builder::set_app_name(std::string value) noexcept {
    app_name_ = std::move(value);
    return *this;
}

ValidatedAppSettings::Builder&
ValidatedAppSettings::Builder::set_logging(logging::Settings value) noexcept {
    logging_ = std::move(value);
    return *this;
}

ValidatedAppSettings::Builder&
ValidatedAppSettings::Builder::set_metrics(metrics::Settings value) noexcept {
    metrics_ = std::move(value);
    return *this;
}

ValidatedAppSettings::Builder&
ValidatedAppSettings::Builder::set_tracing(tracing::Settings value) noexcept {
    tracing_storage_ = std::make_shared<const tracing::Settings>(std::move(value));
    return *this;
}

ValidatedAppSettings::Builder&
ValidatedAppSettings::Builder::set_chrono(chrono::Settings value) noexcept {
    chrono_ = std::move(value);
    return *this;
}

ValidatedAppSettings::Builder&
ValidatedAppSettings::Builder::set_background_cpus(nexigen::runtime::CpuSet value) noexcept {
    background_cpus_ = std::move(value);
    return *this;
}

ValidatedAppSettings::Builder&
ValidatedAppSettings::Builder::set_app_id(core::AppId value) noexcept {
    app_id_ = value;
    return *this;
}

ValidatedAppSettings::Builder&
ValidatedAppSettings::Builder::set_supervision(SupervisionSettings value) noexcept {
    supervision_ = std::move(value);
    return *this;
}

core::Result<ValidatedAppSettings>
ValidatedAppSettings::Builder::build(std::string_view* failure_field) const noexcept {
    Settings raw{};
    raw.app_name = app_name_;
    raw.logging = logging_;
    raw.metrics = metrics_;
    raw.tracing_storage = tracing_storage_;
    raw.chrono = chrono_;
    raw.background_cpus = background_cpus_;
    raw.app_id = app_id_;
    raw.supervision = supervision_;
    return make_validated_app_settings(raw, failure_field);
}

core::Result<ValidatedAppSettings>
ValidatedAppSettings::from_json(const nlohmann::json& j, std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_application_config_partial(j, failure)) {
        if (failure_field != nullptr) {
            static_cast<void>(failure.keyword);
            *failure_field = stable_failure_path(failure.path);
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    if (const auto it = j.find("app_name"); it != j.end()) {
        if (!it->is_string()) {
            if (failure_field != nullptr) {
                *failure_field = "app_name";
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        builder.set_app_name(it->get<std::string>());
    }
    if (const auto it = j.find("background_cpus"); it != j.end()) {
        nexigen::runtime::CpuSet cpus{};
        if (!nexigen::runtime::parse_cpu_set_json(*it, cpus)) {
            if (failure_field != nullptr) {
                *failure_field = "background_cpus";
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        builder.set_background_cpus(std::move(cpus));
    }
    return builder.build(failure_field);
}

core::Result<ValidatedAppSettings>
make_validated_app_settings(const Settings& settings, std::string_view* failure_field) noexcept {
    if (!settings.logging.diagnostics.empty()) {
        return reject_diagnosed(settings.logging.diagnostics, "logging", failure_field);
    }
    if (!settings.metrics.diagnostics.empty()) {
        return reject_diagnosed(settings.metrics.diagnostics, "metrics", failure_field);
    }
    const tracing::Settings& tracing_settings = settings.tracing();
    if (!tracing_settings.diagnostics.empty()) {
        return reject_diagnosed(tracing_settings.diagnostics, "tracing", failure_field);
    }
    if (!settings.chrono.diagnostics.empty()) {
        return reject_diagnosed(settings.chrono.diagnostics, "chrono", failure_field);
    }
    if (!settings.supervision.diagnostics.empty()) {
        return reject_diagnosed(settings.supervision.diagnostics, "supervision", failure_field);
    }
    auto validated_supervision =
        make_validated_supervision_settings(settings.supervision, failure_field);
    if (!validated_supervision) {
        return std::unexpected(validated_supervision.error());
    }
    ValidatedAppSettings out;
    out.app_name_ = settings.app_name;
    out.logging_ = settings.logging;
    out.metrics_ = settings.metrics;
    out.tracing_storage_ = settings.tracing_storage;
    out.chrono_ = settings.chrono;
    out.background_cpus_ = settings.background_cpus;
    out.app_id_ = settings.app_id;
    out.supervision_ = std::move(*validated_supervision);
    return out;
}

core::Status validate_app_settings(const Settings& settings) noexcept {
    std::string_view failure_field{};
    const auto validated = make_validated_app_settings(settings, &failure_field);
    if (!validated) {
        return std::unexpected(validated.error());
    }
    return {};
}

core::Result<ValidatedAppSettings> load_validated_app_settings(const AppSettingsPaths& paths,
                                                               bool apply_environment) noexcept {
    Settings raw{};
    const core::Status loaded = load_app_settings(paths, raw, apply_environment);
    if (!loaded) {
        return std::unexpected(loaded.error());
    }
    return make_validated_app_settings(raw);
}

} // namespace nexigen::app
