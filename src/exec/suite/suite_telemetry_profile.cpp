// nexigen::exec — suite telemetry profile generation and recorder path helpers.
#include <nexigen/exec/detail/suite_telemetry_profile.hpp>

#include <filesystem>
#include <string>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/app/app_settings.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/suite/detail/run_scope_check.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

namespace nexigen::exec::detail {

core::Status write_suite_recorder_config(const SuiteManifest& manifest, std::string_view app_name,
                                         std::string_view instance_dir) noexcept {
    using detail::run_scoped_channel;
    using detail::run_scoped_service_in_scope;
    using detail::valid_run_scope_id;
    if (!valid_run_scope_id(manifest.run_id)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const std::string service_log = run_scoped_channel(manifest.run_id, "Log");
    const std::string service_metrics = run_scoped_channel(manifest.run_id, "Metrics");
    const std::string service_traces = run_scoped_channel(manifest.run_id, "Tracing");
    const std::string service_events = run_scoped_channel(manifest.run_id, "Events");
    if (service_log.empty() || service_metrics.empty() || service_traces.empty() ||
        service_events.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const RecorderConfig& recorder = manifest.recorder;
    for (const std::string& service : recorder.video_services) {
        if (!run_scoped_service_in_scope(manifest.run_id, service)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
    }
    for (const std::string& service : recorder.video_raw_services) {
        if (!run_scoped_service_in_scope(manifest.run_id, service)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
    }
    const std::string directory = std::string(instance_dir) + "/settings";
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    nlohmann::json document;
    document["session_root"] = suite_recorder_session_root(manifest);
    document["service_log"] = service_log;
    document["service_metrics"] = service_metrics;
    document["service_traces"] = service_traces;
    document["event_services"] = nlohmann::json::array({service_events});
    document["app_name"] = std::string(app_name);
    document["run_id"] = manifest.run_id;
    document["time_base_segment"] = std::string(suite_recorder_time_base_segment(manifest));
    document["logs"] = recorder.logs;
    document["metrics"] = recorder.metrics;
    document["traces"] = recorder.traces;
    document["events"] = recorder.events;
    document["video"] = recorder.video;
    document["video_services"] = recorder.video_services;
    document["video_raw_services"] = recorder.video_raw_services;
    document["video_frame_buffer_bytes"] = recorder.video_frame_buffer_bytes;
    document["max_segment_bytes"] = recorder.max_segment_bytes;
    document["retention_bytes"] = recorder.retention_bytes;
    return write_json_file(directory + "/recd.json", document);
}

namespace {

void load_profile_settings(const SuiteManifest& manifest, app::Settings& settings) noexcept {
    if (manifest.settings_path.empty()) {
        return;
    }
    app::AppSettingsPaths paths{};
    auto make_path = [&manifest](const char* name) {
        return core::SettingsPath{manifest.settings_path + "/" + name};
    };
    paths.logging = make_path("logging.json");
    paths.metrics = make_path("metrics.json");
    paths.tracing = make_path("tracing.json");
    paths.chrono = make_path("chrono.json");
    paths.supervision = make_path("supervision.json");
    // Invalid or unreadable settings are diagnosed by the consumers and keep
    // defaults; profile generation still writes the partial/default result.
    static_cast<void>(app::load_app_settings(paths, settings, false));
}

void strip_unused_file_sink(nlohmann::json& document, bool file_configured) noexcept {
    if (file_configured || !document.contains("sinks") || !document["sinks"].is_object()) {
        return;
    }
    document["sinks"].erase("file");
}

[[nodiscard]] core::Status write_profile_documents(const std::string& directory,
                                                   const app::Settings& settings) noexcept {
    nlohmann::json logging_json;
    to_json(logging_json, settings.logging);
    nlohmann::json metrics_json;
    to_json(metrics_json, settings.metrics);
    strip_unused_file_sink(metrics_json, !settings.metrics.sinks.file.path.empty());
    nlohmann::json tracing_json;
    to_json(tracing_json, settings.tracing());
    strip_unused_file_sink(tracing_json, !settings.tracing().sinks.file.path.empty());
    const std::pair<const char*, const nlohmann::json*> documents[] = {
        {"logging.json", &logging_json},
        {"metrics.json", &metrics_json},
        {"tracing.json", &tracing_json},
    };
    for (const auto& [name, document] : documents) {
        if (const core::Status written = write_json_file(directory + "/" + name, *document);
            !written) {
            return written;
        }
    }
    return {};
}

} // namespace

core::Status generate_suite_telemetry_profile(const SuiteManifest& manifest) noexcept {
    using detail::run_scoped_channel;
    using detail::run_scoped_service_in_scope;
    using detail::valid_run_scope_id;
    if (!valid_run_scope_id(manifest.run_id)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    app::Settings settings{};
    load_profile_settings(manifest, settings);
    const std::string service_log = run_scoped_channel(manifest.run_id, "Log");
    const std::string service_metrics = run_scoped_channel(manifest.run_id, "Metrics");
    const std::string service_traces = run_scoped_channel(manifest.run_id, "Tracing");
    if (service_log.empty() || service_metrics.empty() || service_traces.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const auto validate_or_default =
        [&manifest](std::string& configured, const std::string& derived) noexcept -> core::Status {
        if (configured.empty()) {
            configured = derived;
            return {};
        }
        if (!run_scoped_service_in_scope(manifest.run_id, configured)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        return {};
    };
    if (const core::Status valid =
            validate_or_default(settings.logging.sinks.iceoryx2.service_name, service_log);
        !valid) {
        return valid;
    }
    if (const core::Status valid =
            validate_or_default(settings.metrics.sinks.iceoryx2.service_name, service_metrics);
        !valid) {
        return valid;
    }
    tracing::Settings tracing = settings.tracing();
    if (const core::Status valid =
            validate_or_default(tracing.sinks.iceoryx2.service_name, service_traces);
        !valid) {
        return valid;
    }
    settings.set_tracing(std::move(tracing));
    const std::string directory = suite_telemetry_profile_dir(manifest);
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return write_profile_documents(directory, settings);
}

} // namespace nexigen::exec::detail
