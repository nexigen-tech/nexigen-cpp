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
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <nexigen/app/app_settings.hpp>

#include <nexigen/core/settings_io.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

#include "generated/json_schema_validation.hpp"

#include <memory>
#include <utility>

namespace nexigen::app {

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

} // namespace nexigen::app
