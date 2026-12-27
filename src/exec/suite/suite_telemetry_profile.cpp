// nexigen::exec — suite telemetry profile generation and recorder path helpers.
#include <nexigen/exec/detail/suite_telemetry_profile.hpp>

#include <filesystem>
#include <string>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/app/app_settings.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/suite/detail/run_scope_check.hpp>
#include <nexigen/exec/control/platform_controls.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

namespace nexigen::exec::detail {

namespace {

[[nodiscard]] const AppSpec* find_bridge_app(const SuiteManifest& manifest,
                                             std::string_view app_name) noexcept {
    for (const AppSpec& app : manifest.apps) {
        if (app.app == app_name) {
            return &app;
        }
    }
    return nullptr;
}

[[nodiscard]] const ResourceGroupConfig* find_resource_group(const SuiteManifest& manifest,
                                                             std::string_view name) noexcept {
    if (name.empty()) {
        return nullptr;
    }
    for (const ResourceGroupConfig& group : manifest.resource_groups) {
        if (group.name == name) {
            return &group;
        }
    }
    return nullptr;
}

[[nodiscard]] runtime::ThreadSpec resolve_role_thread(const runtime::ThreadSpec& requested,
                                                      const runtime::CpuSet& background_cpus,
                                                      bool background_fallback) noexcept {
    runtime::ThreadSpec resolved = requested;
    if (background_fallback && resolved.cpus().empty() && !background_cpus.empty()) {
        resolved.set_cpus(background_cpus);
    }
    return resolved;
}

/// @brief Serialize one resolved role spec into the generated threads object.
[[nodiscard]] nlohmann::json role_json(const runtime::ThreadSpec& spec) {
    nlohmann::json out;
    to_json(out, spec);
    return out;
}

} // namespace

namespace {

struct BridgeServices {
    std::string metrics;
    std::string log;
    std::string em_state;
    std::string phm_checkpoint;
    std::string phm_health;
};

[[nodiscard]] const AppSpec* resolve_bridge_app(const SuiteManifest& manifest,
                                                std::string_view app_name,
                                                std::string& app_id_text) noexcept {
    if (manifest.metrics_bridge->process != app_name) {
        return nullptr;
    }
    const AppSpec* const app = find_bridge_app(manifest, app_name);
    if (app == nullptr) {
        return nullptr;
    }
    app_id_text = app->app_id.empty() ? app->app : app->app_id;
    if (!core::AppId::create(app_id_text).has_value()) {
        return nullptr;
    }
    return app;
}

[[nodiscard]] bool derive_bridge_services(const SuiteManifest& manifest, std::string_view app_name,
                                          std::string_view app_id_text,
                                          BridgeServices& services) noexcept {
    using detail::run_scoped_channel;
    using detail::run_scoped_service_in_scope;
    services.metrics = run_scoped_channel(manifest.run_id, "Metrics");
    services.log = run_scoped_channel(manifest.run_id, "Log");
    services.em_state = run_scoped_channel(manifest.run_id, "EM/State/" + std::string(app_name));
    services.phm_checkpoint =
        run_scoped_channel(manifest.run_id, "PHM/" + std::string(app_id_text));
    services.phm_health =
        run_scoped_channel(manifest.run_id, "PHM/" + std::string(app_id_text) + "/health");
    for (const std::string& service : {services.metrics, services.log, services.em_state,
                                       services.phm_checkpoint, services.phm_health}) {
        if (service.empty() || !run_scoped_service_in_scope(manifest.run_id, service)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] nlohmann::json
bridge_document(const SuiteManifest& manifest, std::string_view app_name,
                std::string_view app_id_text, const AppSpec& app, const MetricsBridgeConfig& bridge,
                const BridgeServices& services, const runtime::CpuSet& background,
                const runtime::CpuSet& process_cpus, const runtime::ThreadSpec& threads_main,
                const runtime::ThreadSpec& threads_collector,
                const runtime::ThreadSpec& threads_logger, const runtime::ThreadSpec& threads_spool,
                const ResourceGroupConfig* const group, std::string_view instance_dir) {
    nlohmann::json document;
    document["version"] = 1;
    document["process"] = bridge.process;
    document["run_id"] = manifest.run_id;
    document["app_name"] = std::string(app_name);
    document["app_id"] = app_id_text;
    document["metrics_service"] = services.metrics;
    document["log_service"] = services.log;
    document["em_state_service"] = services.em_state;
    document["phm_checkpoint_service"] = services.phm_checkpoint;
    document["phm_health_service"] = services.phm_health;
    document["probe_socket"] = bridge.probe_socket;
    document["probe_token_file"] = bridge.probe_token_file;
    document["max_series"] = bridge.max_series;
    document["sample_interval_ms"] = bridge.sample_interval_ms;
    document["publish_interval_ms"] = bridge.publish_interval_ms;
    document["detail"] = bridge.detail;
    document["lifetime_stats"] = bridge.lifetime_stats;
    document["base_families"] =
        nlohmann::json::array({"cpu", "memory", "disk", "net", "thermal", "power"});
    document["spool_path"] = std::string(instance_dir) + "/telemetry-spool";
    document["spool_max_bytes"] = std::uint64_t{16ULL * 1024ULL * 1024ULL};
    document["bridge_meter"] = "bridge";
    document["bridge_meter_version"] = "1";
    document["bridge_self_series_prefix"] = "bridge.";
    document["logger_counters"] = true;
    document["threads"] = nlohmann::json{
        {"main", role_json(threads_main)},
        {"collector", role_json(threads_collector)},
        {"logger", role_json(threads_logger)},
        {"spool", role_json(threads_spool)},
    };
    document["background_cpus"] = background;
    document["cpus"] = process_cpus;
    document["resource_group"] = app.resource_group;
    document["allow_rt_priority"] = app.allow_rt_priority;
    document["cpu_quota_us"] = group == nullptr ? std::uint64_t{0} : group->cpu_quota_us;
    document["cpu_period_us"] = group == nullptr ? std::uint64_t{0} : group->cpu_period_us;
    document["memory_limit_mb"] = group == nullptr ? std::uint64_t{0} : group->memory_limit_mb;
    document["memory_max_mb"] = group == nullptr ? std::uint64_t{0} : group->memory_max_mb;
    document["working_dir"] = group == nullptr ? std::string{} : group->working_dir;
    document["time_base_segment"] =
        manifest.time_base_process.empty() ? std::string{} : manifest.time_base_segment;
    document["telemetry_settings_path"] = suite_telemetry_profile_dir(manifest);
    return document;
}

} // namespace

core::Status write_metrics_bridge_config(const SuiteManifest& manifest, std::string_view app_name,
                                         std::string_view instance_dir) noexcept {
    using detail::valid_run_scope_id;
    if (!manifest.metrics_bridge.has_value() || !valid_run_scope_id(manifest.run_id)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const MetricsBridgeConfig& bridge = *manifest.metrics_bridge;
    if (const core::Status valid = bridge.validate(); !valid) {
        return valid;
    }
    std::string app_id_text;
    const AppSpec* const app = resolve_bridge_app(manifest, app_name, app_id_text);
    if (app == nullptr) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    BridgeServices services{};
    if (!derive_bridge_services(manifest, app_name, app_id_text, services)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const runtime::CpuSet background = resolved_background_cpus(manifest, *app);
    const runtime::CpuSet process_cpus = effective_app_cpus(manifest, *app);
    const runtime::ThreadSpec threads_main =
        resolve_role_thread(bridge.threads.main, background, false);
    const runtime::ThreadSpec threads_collector =
        resolve_role_thread(bridge.threads.collector, background, false);
    const runtime::ThreadSpec threads_logger =
        resolve_role_thread(bridge.threads.logger, background, true);
    const runtime::ThreadSpec threads_spool =
        resolve_role_thread(bridge.threads.spool, background, true);
    const ResourceGroupConfig* const group = find_resource_group(manifest, app->resource_group);
    const std::string directory = std::string(instance_dir) + "/settings";
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    const nlohmann::json document = bridge_document(
        manifest, app_name, app_id_text, *app, bridge, services, background, process_cpus,
        threads_main, threads_collector, threads_logger, threads_spool, group, instance_dir);
    return write_json_file(directory + "/metrics_bridge.json", document);
}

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
    // This is the documented best-effort exception (ADR 0119): strict
    // validation is intentionally not used here so an invalid or unreadable
    // settings file still produces a partial/default telemetry profile while
    // the consumers diagnose the malformed snapshot on their own startup.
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
    to_json(logging_json, settings.logging());
    nlohmann::json metrics_json;
    to_json(metrics_json, settings.metrics());
    strip_unused_file_sink(metrics_json, !settings.metrics().sinks().file().path.empty());
    nlohmann::json tracing_json;
    to_json(tracing_json, settings.tracing());
    strip_unused_file_sink(tracing_json, !settings.tracing().sinks().file().path.empty());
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

[[nodiscard]] core::Status override_profile_service(std::string& configured,
                                                    std::string_view derived,
                                                    std::string_view run_id) noexcept {
    using detail::run_scoped_service_in_scope;
    if (configured.empty()) {
        configured = std::string(derived);
        return {};
    }
    if (!run_scoped_service_in_scope(run_id, configured)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

struct ProfileServices {
    std::string logging;
    std::string metrics;
    std::string tracing;
};

[[nodiscard]] core::Result<ProfileServices>
resolve_profile_services(const SuiteManifest& manifest, const app::Settings& settings) noexcept {
    using detail::run_scoped_channel;
    const std::string service_log = run_scoped_channel(manifest.run_id, "Log");
    const std::string service_metrics = run_scoped_channel(manifest.run_id, "Metrics");
    const std::string service_traces = run_scoped_channel(manifest.run_id, "Tracing");
    ProfileServices services{settings.logging().sinks().iceoryx2().service_name,
                             settings.metrics().sinks().iceoryx2().service_name,
                             settings.tracing().sinks().iceoryx2().service_name};
    if (const core::Status status =
            override_profile_service(services.logging, service_log, manifest.run_id);
        !status) {
        return std::unexpected(status.error());
    }
    if (const core::Status status =
            override_profile_service(services.metrics, service_metrics, manifest.run_id);
        !status) {
        return std::unexpected(status.error());
    }
    if (const core::Status status =
            override_profile_service(services.tracing, service_traces, manifest.run_id);
        !status) {
        return std::unexpected(status.error());
    }
    return services;
}

void apply_logging_profile_service(app::Settings::Builder& app_builder,
                                   const logging::Settings& current, std::string service) noexcept {
    logging::Iceoryx2SinkSettings ice = current.sinks().iceoryx2();
    ice.service_name = std::move(service);
    logging::Sinks::Builder sinks_builder(current.sinks());
    sinks_builder.set_iceoryx2(std::move(ice));
    logging::Settings::Builder logging_builder(current);
    logging_builder.set_sinks(std::move(*sinks_builder.build()));
    app_builder.set_logging(std::move(*logging_builder.build()));
}

void apply_metrics_profile_service(app::Settings::Builder& app_builder,
                                   const metrics::Settings& current, std::string service) noexcept {
    metrics::Iceoryx2MetricSinkSettings ice = current.sinks().iceoryx2();
    ice.service_name = std::move(service);
    metrics::Sinks::Builder sinks_builder(current.sinks());
    sinks_builder.set_iceoryx2(std::move(ice));
    metrics::Settings::Builder metrics_builder(current);
    metrics_builder.set_sinks(std::move(*sinks_builder.build()));
    app_builder.set_metrics(std::move(*metrics_builder.build()));
}

void apply_tracing_profile_service(app::Settings::Builder& app_builder,
                                   const tracing::Settings& current, std::string service) noexcept {
    tracing::Iceoryx2TraceSinkSettings ice = current.sinks().iceoryx2();
    ice.service_name = std::move(service);
    tracing::Sinks::Builder sinks_builder(current.sinks());
    sinks_builder.set_iceoryx2(std::move(ice));
    tracing::Settings::Builder tracing_builder(current);
    tracing_builder.set_sinks(std::move(*sinks_builder.build()));
    app_builder.set_tracing(std::move(*tracing_builder.build()));
}

[[nodiscard]] app::Settings apply_profile_services(const app::Settings& settings,
                                                   ProfileServices services) noexcept {
    app::Settings::Builder app_builder(settings);
    apply_logging_profile_service(app_builder, settings.logging(), std::move(services.logging));
    apply_metrics_profile_service(app_builder, settings.metrics(), std::move(services.metrics));
    apply_tracing_profile_service(app_builder, settings.tracing(), std::move(services.tracing));
    return std::move(*app_builder.build());
}

} // namespace

core::Status generate_suite_telemetry_profile(const SuiteManifest& manifest) noexcept {
    using detail::valid_run_scope_id;
    if (!valid_run_scope_id(manifest.run_id)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    app::Settings settings{};
    load_profile_settings(manifest, settings);
    auto services = resolve_profile_services(manifest, settings);
    if (!services) {
        return std::unexpected(services.error());
    }
    const app::Settings updated = apply_profile_services(settings, std::move(*services));
    const std::string directory = suite_telemetry_profile_dir(manifest);
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return write_profile_documents(directory, updated);
}

} // namespace nexigen::exec::detail
