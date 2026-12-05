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

namespace nexigen::app {

std::string AppSettingsPaths::to_string() const {
    return "AppSettingsPaths(logging=" + logging.to_string() + ", metrics=" + metrics.to_string() +
           ", tracing=" + tracing.to_string() + ", chrono=" + chrono.to_string() +
           ", supervision=" + supervision.to_string() + ")";
}

std::string Settings::to_string() const {
    return "Settings(app_name=\"" + app_name + "\", app_id=\"" + app_id.to_string() +
           "\", signal_thread=" + signal_thread.to_string() + ", logging=" + logging.to_string() +
           ", metrics=" + metrics.to_string() + ", tracing=" + tracing.to_string() +
           ", chrono=" + chrono.to_string() + ", supervision=" + supervision.to_string() + ")";
}

void to_json(nlohmann::json& j, const AppSettingsPaths& paths) {
    j = nlohmann::json{{"logging", paths.logging},
                       {"metrics", paths.metrics},
                       {"tracing", paths.tracing},
                       {"chrono", paths.chrono},
                       {"supervision", paths.supervision}};
}

void to_json(nlohmann::json& j, const Settings& settings) {
    nlohmann::json logging_json;
    to_json(logging_json, settings.logging);
    nlohmann::json metrics_json;
    to_json(metrics_json, settings.metrics);
    nlohmann::json tracing_json;
    to_json(tracing_json, settings.tracing);
    nlohmann::json chrono_json;
    to_json(chrono_json, settings.chrono);
    nlohmann::json supervision_json;
    to_json(supervision_json, settings.supervision);
    j = nlohmann::json{
        {"app_name", settings.app_name},           {"app_id", settings.app_id},
        {"signal_thread", settings.signal_thread}, {"logging", std::move(logging_json)},
        {"metrics", std::move(metrics_json)},      {"tracing", std::move(tracing_json)},
        {"chrono", std::move(chrono_json)},        {"supervision", std::move(supervision_json)}};
}

namespace {

/// @brief Combine the five subsystem loader statuses into one aggregate.
///
/// @param statuses One status per subsystem loader.
/// @return `SystemError` when any loader could not read a supplied file,
///         otherwise `InvalidArgument` when any loader recorded a diagnostic,
///         otherwise OK.
[[nodiscard]] core::Status aggregate_loader_status(const core::Status (&statuses)[5]) noexcept {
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

core::Status load_app_settings(const AppSettingsPaths& paths, Settings& out) noexcept {
    out = Settings{};
    const core::Status statuses[5] = {
        logging::load_logging_settings(paths.logging, out.logging),
        metrics::load_metrics_settings(paths.metrics, out.metrics),
        tracing::load_tracing_settings(paths.tracing, out.tracing),
        chrono::load_chrono_settings(paths.chrono, out.chrono),
        load_supervision_settings(paths.supervision, out.supervision)};
    return aggregate_loader_status(statuses);
}

} // namespace nexigen::app
