// nexigen::exec — process supervisor implementation
// (change nexigen-exec; spec execution_manager/process-supervision).
//
// COLD PATH ONLY. The execution_manager forks a detached supervisor, which forks and
// reaps the application child. `start` returns as soon as the child PID is
// recorded; `stop` and `status` derive everything from the instance directory.
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <fcntl.h>
#include <grp.h>
#include <linux/capability.h>
#include <sched.h>
#include <signal.h>
#include <sys/prctl.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/app/telemetry_layout.hpp>
#include <nexigen/app/app_settings.hpp>
#include <nexigen/core/fault_injection.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/logging/logger_options.hpp>
#include <nexigen/tracing/tracing_settings.hpp>
#include <nexigen/exec/process/detail/child_setup.hpp>
#include <nexigen/exec/resource/detail/cpu_validation.hpp>
#include <nexigen/exec/instance/detail/instance_stop.hpp>
#include <nexigen/exec/process/detail/path_utils.hpp>
#include <nexigen/exec/detail/sys_helpers.hpp>
#include <nexigen/core/integrity/sha256.hpp>
#include <nexigen/exec/process/exit_metadata.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/instance/instance_settings.hpp>
#include <nexigen/exec/resource/resource_metadata.hpp>
#include <nexigen/exec/control/execution_manager.hpp>
#include <nexigen/exec/control/execution_manager_logging.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/resource/cgroup_budget.hpp>
#include <nexigen/exec/suite/detail/run_scope_check.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>

#include "../coverage_flush.hpp"

namespace nexigen::exec {

using detail::absolute_path;
using detail::attribution;
using detail::child_exit;
using detail::cpus_within_online;
using detail::file_exists;
using detail::group_alive;
using detail::finalize_stop;
using detail::identity_matches;
using detail::max_path_bytes;
using detail::monotonic_now_ns;
using detail::nanoseconds_per_second;
using detail::process_alive;
using detail::proc_start_ticks;
using detail::read_all;
using detail::read_start_report;
using detail::redirect_to_null;
using detail::rewrite_terminated_by;
using detail::send_group_signal;
using detail::wait_for_exit_or_settle;
using detail::write_fallback_exit;
using detail::sleep_ms;
using detail::StartReport;
using detail::validate_env_entries;
using detail::write_start_report;

namespace detail {

/// @brief Run the forked supervisor process: child setup, fork/exec
///        handshake and supervision finalization (defined in
///        `execution_manager_launch.cpp`).
[[noreturn]] void run_supervisor_process(int report_fd, int stdout_fd, int stderr_fd, int null_fd,
                                         const StartOptions& options,
                                         const app::RunIdentity& resolved,
                                         const std::string& instance_dir,
                                         const std::vector<const char*>& argv,
                                         std::uint64_t timeout_s, std::string app_name,
                                         ResourceMetadata metadata) noexcept;

} // namespace detail

namespace {

constexpr std::uint64_t stop_settle_seconds = 5;
constexpr std::uint64_t poll_interval_ms = 20;

/// Create (or truncate) then reopen a log file in append mode. The truncation
/// happens on every start, as required by the spec.
[[nodiscard]] int open_truncated_log(const std::string& path) noexcept {
    const int truncate_fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (truncate_fd < 0) {
        return -1;
    }
    static_cast<void>(::close(truncate_fd));
    return ::open(path.c_str(), O_WRONLY | O_APPEND | O_CLOEXEC, 0644);
}

[[nodiscard]] core::Status validate_artifact_dir(std::string_view artifact_dir) noexcept {
    if (!artifact_dir.empty() &&
        (!absolute_path(artifact_dir) || artifact_dir.size() > max_path_bytes)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

[[nodiscard]] core::Status validate_settings_dir(std::string_view settings_dir) noexcept {
    if (!settings_dir.empty() && !absolute_path(settings_dir)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

[[nodiscard]] core::Status validate_cpu_set(const nexigen::runtime::CpuSet& cpus) noexcept {
    return cpus_within_online(cpus) ? core::Status{}
                                    : std::unexpected(core::ErrorCode::InvalidArgument);
}

[[nodiscard]] core::Status validate_start_options(const StartOptions& options) noexcept {
    if (const core::Status status = validate_artifact_dir(options.artifact_dir); !status) {
        return status;
    }
    if (const core::Status status = validate_settings_dir(options.settings_dir); !status) {
        return status;
    }
    if (const core::Status status = validate_env_entries(options.env); !status) {
        return status;
    }
    if (options.uid.has_value() && *options.uid == 0U) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (options.gid.has_value() && *options.gid == 0U) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (options.gid.has_value() && !options.uid.has_value()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return validate_cpu_set(options.cpus);
}

void apply_snapshot_sink_paths(app::Settings& settings, std::string_view stream_root) noexcept {
    app::Settings::Builder app_builder(settings);
    if (settings.logging().sinks().file().has_value()) {
        logging::FileSinkSettings file = *settings.logging().sinks().file();
        file.log_root_directory = std::string(stream_root);
        logging::Sinks::Builder sinks_builder(settings.logging().sinks());
        sinks_builder.set_file(std::move(file));
        auto sinks = sinks_builder.build();
        if (sinks) {
            logging::Settings::Builder logging_builder(settings.logging());
            logging_builder.set_sinks(std::move(*sinks));
            auto updated = logging_builder.build();
            if (updated) {
                app_builder.set_logging(std::move(*updated));
            }
        }
    }
    if (!settings.metrics().sinks().file().path.empty()) {
        metrics::JsonFileMetricSinkConfig file = settings.metrics().sinks().file();
        file.path = instance_file_path(stream_root, "metrics.jsonl");
        metrics::Sinks::Builder sinks_builder(settings.metrics().sinks());
        sinks_builder.set_file(std::move(file));
        auto sinks = sinks_builder.build();
        if (sinks) {
            metrics::Settings::Builder metrics_builder(settings.metrics());
            metrics_builder.set_sinks(std::move(*sinks));
            auto updated = metrics_builder.build();
            if (updated) {
                app_builder.set_metrics(std::move(*updated));
            }
        }
    }
    tracing::Settings tracing = settings.tracing();
    if (!tracing.sinks().file().path.empty()) {
        tracing::JsonFileTraceSinkConfig file = tracing.sinks().file();
        file.path = instance_file_path(stream_root, "traces.jsonl");
        tracing::Sinks::Builder sinks_builder(tracing.sinks());
        sinks_builder.set_file(std::move(file));
        auto sinks = sinks_builder.build();
        if (sinks) {
            tracing::Settings::Builder tracing_builder(tracing);
            tracing_builder.set_sinks(std::move(*sinks));
            auto updated = tracing_builder.build();
            if (updated) {
                app_builder.set_tracing(std::move(*updated));
            }
        }
    }
    auto updated = app_builder.build();
    if (updated) {
        settings = std::move(*updated);
    }
}

void erase_unconfigured_file_sink(nlohmann::json& document, bool configured) noexcept {
    if (!configured && document.contains("sinks") && document["sinks"].is_object()) {
        document["sinks"].erase("file");
    }
}

[[nodiscard]] core::Status write_snapshot_documents(std::string_view settings_dir,
                                                    const app::Settings& settings,
                                                    const StartOptions& options) noexcept {
    nlohmann::json logging_json;
    to_json(logging_json, settings.logging());
    nlohmann::json metrics_json;
    to_json(metrics_json, settings.metrics());
    erase_unconfigured_file_sink(metrics_json, !settings.metrics().sinks().file().path.empty());
    nlohmann::json tracing_json;
    to_json(tracing_json, settings.tracing());
    erase_unconfigured_file_sink(tracing_json, !settings.tracing().sinks().file().path.empty());
    nlohmann::json chrono_json;
    to_json(chrono_json, settings.chrono());
    nlohmann::json supervision_json;
    to_json(supervision_json, settings.supervision());
    nlohmann::json application_json{{"background_cpus", options.background_cpus}};
    const std::pair<const char*, const nlohmann::json*> documents[] = {
        {"logging.json", &logging_json},         {"metrics.json", &metrics_json},
        {"tracing.json", &tracing_json},         {"chrono.json", &chrono_json},
        {"supervision.json", &supervision_json}, {"application.json", &application_json},
    };
    for (const auto& [name, document] : documents) {
        const core::Status status =
            write_json_file(instance_file_path(settings_dir, name), *document);
        if (!status) {
            return status;
        }
    }
    return {};
}

[[nodiscard]] core::Status validate_suite_service_overrides(const app::Settings& settings,
                                                            std::string_view run_id) noexcept {
    using detail::run_scoped_service_in_scope;
    if (run_id.empty()) {
        return {};
    }
    if (!detail::valid_run_scope_id(run_id)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const app::SupervisionSettings& supervision = settings.supervision();
    const std::string_view overrides[] = {
        settings.logging().sinks().iceoryx2().service_name,
        settings.metrics().sinks().iceoryx2().service_name,
        settings.tracing().sinks().iceoryx2().service_name,
        supervision.checkpoint_service(),
        supervision.health_service(),
        supervision.trigger_service(),
        supervision.claim().channel(),
        supervision.claim().event(),
    };
    for (const std::string_view service : overrides) {
        if (!service.empty() && !run_scoped_service_in_scope(run_id, service)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
    }
    return {};
}

[[nodiscard]] core::Status write_suite_settings(std::string_view instance_dir,
                                                std::string_view stream_root,
                                                const StartOptions& options,
                                                std::string_view run_id) noexcept {
    app::Settings settings{};
    if (!options.settings_dir.empty()) {
        app::AppSettingsPaths paths{};
        auto make_path = [dir = std::string_view(options.settings_dir)](const char* name) {
            return core::SettingsPath{std::string(dir) + "/" + name};
        };
        paths.logging = make_path("logging.json");
        paths.metrics = make_path("metrics.json");
        paths.tracing = make_path("tracing.json");
        paths.chrono = make_path("chrono.json");
        paths.supervision = make_path("supervision.json");
        // The snapshot must be isolated from the EM process environment: only
        // defaults and the selected settings files contribute.
        const core::Status loaded = app::load_app_settings(paths, settings, false);
        if (!loaded) {
            return loaded;
        }
    }
    if (const core::Status overrides = validate_suite_service_overrides(settings, run_id);
        !overrides) {
        return overrides;
    }
    {
        app::Settings::Builder app_builder(settings);
        bool changed = false;
        if (options.log_level.has_value()) {
            logging::LoggerOptions::Builder options_builder(settings.logging().options());
            options_builder.set_initial_log_level(*options.log_level);
            auto options_built = options_builder.build();
            if (options_built) {
                logging::Settings::Builder logging_builder(settings.logging());
                logging_builder.set_options(std::move(*options_built));
                auto updated = logging_builder.build();
                if (updated) {
                    app_builder.set_logging(std::move(*updated));
                    changed = true;
                }
            }
        }
        if (!options.time_base_segment.empty()) {
            chrono::Settings::Builder chrono_builder(settings.chrono());
            chrono_builder.set_segment_name(options.time_base_segment);
            auto updated = chrono_builder.build();
            if (updated) {
                app_builder.set_chrono(std::move(*updated));
                changed = true;
            }
        }
        if (!options.function_group.empty()) {
            app::SupervisionSettings::Builder supervision_builder(settings.supervision());
            supervision_builder.set_function_group(options.function_group);
            auto updated = supervision_builder.build();
            if (updated) {
                app_builder.set_supervision(std::move(*updated));
                changed = true;
            }
        }
        if (changed) {
            auto updated = app_builder.build();
            if (updated) {
                settings = std::move(*updated);
            }
        }
    }
    // File sinks are emitted only when explicitly configured by the selected
    // settings source. The typical iceoryx2 profile has no file sink and the
    // snapshot preserves only its nested iceoryx2 section.
    apply_snapshot_sink_paths(settings, stream_root);
    if (const core::Status valid = app::validate_app_settings(settings); !valid) {
        return valid;
    }
    return write_snapshot_documents(instance_file_path(instance_dir, "settings"), settings,
                                    options);
}

struct StartLayout {
    app::RunIdentity resolved{};
    std::string instance_dir{};
    std::string stream_root{};
    std::string exit_path{};
};

/// @brief Resolve and validate the instance directory.
[[nodiscard]] core::Status resolve_instance_identity(const app::RunIdentity& identity,
                                                     std::string_view app_name,
                                                     app::RunIdentity& resolved) noexcept {
    resolved = identity;
    if (resolved.instance_dir.empty()) {
        if (resolved.run_dir.empty() || app_name.empty() || resolved.instance_id.empty()) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        resolved.instance_dir =
            resolved.run_dir + "/" + std::string(app_name) + "/" + resolved.instance_id;
    }
    while (resolved.instance_dir.size() > 1 && resolved.instance_dir.back() == '/') {
        resolved.instance_dir.pop_back();
    }
    if (resolved.instance_dir.empty() || resolved.instance_dir.size() > max_path_bytes) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return app::validate_run_identity(resolved);
}

/// @brief Fill the layout paths and reject a live, unfinished instance.
[[nodiscard]] core::Status resolve_instance_paths(app::RunIdentity resolved,
                                                  const StartOptions& options,
                                                  StartLayout& out) noexcept {
    out.instance_dir = resolved.instance_dir;
    out.stream_root = options.artifact_dir.empty() ? out.instance_dir : options.artifact_dir;
    if (out.stream_root.size() > max_path_bytes) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }

    // One live instance per directory: refuse to clobber an unfinished run.
    const std::string resource_path = instance_file_path(out.instance_dir, "resource.json");
    out.exit_path = instance_file_path(out.instance_dir, "exit.json");
    if (file_exists(resource_path) && !file_exists(out.exit_path)) {
        return std::unexpected(core::ErrorCode::Conflict);
    }
    out.resolved = std::move(resolved);
    return {};
}

[[nodiscard]] core::Status resolve_start_layout(const app::RunIdentity& identity,
                                                std::string_view app_name,
                                                const StartOptions& options,
                                                StartLayout& out) noexcept {
    app::RunIdentity resolved;
    if (const core::Status status = resolve_instance_identity(identity, app_name, resolved);
        !status) {
        return status;
    }
    return resolve_instance_paths(std::move(resolved), options, out);
}

[[nodiscard]] core::Status create_layout_directories(const StartLayout& layout) noexcept {
    const core::Status created = create_instance_dir(layout.instance_dir);
    if (!created) {
        return created;
    }
    if (layout.stream_root == layout.instance_dir) {
        return {};
    }
    return create_artifact_dir(layout.stream_root);
}

[[nodiscard]] bool configured_file_sink(std::string_view instance_dir, const char* settings_name,
                                        bool suite_settings) noexcept {
    if (!suite_settings) {
        return true;
    }
    const core::Result<nlohmann::json> document = read_json_file(
        instance_file_path(instance_file_path(instance_dir, "settings"), settings_name));
    if (!document || !document->is_object()) {
        return false;
    }
    const auto sinks = document->find("sinks");
    return sinks != document->end() && sinks->is_object() && sinks->contains("file");
}

[[nodiscard]] core::Status create_configured_file_streams(const StartLayout& layout, bool enabled,
                                                          bool suite_settings) noexcept {
    if (!enabled) {
        return {};
    }
    const std::pair<const char*, const char*> streams[] = {
        {"logging.json", "app.jsonl"},
        {"metrics.json", "metrics.jsonl"},
        {"tracing.json", "traces.jsonl"},
    };
    for (const auto& [settings_name, stream_name] : streams) {
        if (!configured_file_sink(layout.instance_dir, settings_name, suite_settings)) {
            continue;
        }
        const std::string stream_file = instance_file_path(layout.stream_root, stream_name);
        const int stream_fd = ::open(stream_file.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
        if (stream_fd < 0) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        static_cast<void>(::close(stream_fd));
    }
    return {};
}

[[nodiscard]] core::Status prepare_start_layout(const StartLayout& layout,
                                                const StartOptions& options) noexcept {
    if (const core::Status created = create_layout_directories(layout); !created) {
        return created;
    }
    app::TelemetryPaths resolved_paths{};
    if (const core::Status paths_status =
            app::resolve_telemetry_paths(layout.resolved, "", "", resolved_paths);
        !paths_status) {
        return paths_status;
    }
    const bool root_foundation = is_root_function_group(options.function_group);
    const bool suite_settings = !options.artifact_dir.empty() || !options.settings_dir.empty() ||
                                options.log_level.has_value();
    if (!root_foundation) {
        const core::Status settings_status =
            suite_settings ? write_suite_settings(layout.instance_dir, layout.stream_root, options,
                                                  layout.resolved.run_id)
                           : generate_settings(layout.instance_dir, resolved_paths);
        if (!settings_status) {
            return settings_status;
        }
    }
    if (const core::Status streams =
            create_configured_file_streams(layout, !root_foundation, suite_settings);
        !streams) {
        return streams;
    }
    // A new run supersedes any previous completion record.
    static_cast<void>(::unlink(layout.exit_path.c_str()));
    return {};
}

[[nodiscard]] core::Status open_start_logs(std::string_view stream_root, int& stdout_fd,
                                           int& stderr_fd, int& null_fd) noexcept {
    stdout_fd = open_truncated_log(instance_file_path(stream_root, "stdout.log"));
    if (stdout_fd < 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    stderr_fd = open_truncated_log(instance_file_path(stream_root, "stderr.log"));
    if (stderr_fd < 0) {
        static_cast<void>(::close(stdout_fd));
        stdout_fd = -1;
        return std::unexpected(core::ErrorCode::SystemError);
    }
    if (core::fault_injection::fault(
            core::fault_injection::FaultPoint::ExecutionManager_open_null)) {
        static_cast<void>(::close(stdout_fd));
        static_cast<void>(::close(stderr_fd));
        stdout_fd = -1;
        stderr_fd = -1;
        return std::unexpected(core::ErrorCode::SystemError);
    }
    null_fd = ::open("/dev/null", O_RDWR | O_CLOEXEC);
    if (null_fd < 0) {
        static_cast<void>(::close(stdout_fd));
        static_cast<void>(::close(stderr_fd));
        stdout_fd = -1;
        stderr_fd = -1;
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

struct StopSignalTarget {
    ResourceMetadata resource{};
    std::int32_t pid{0};
};

/// @brief Finalize the idempotent stop path when exit.json already exists.
void resolve_completed_stop(const std::string& resource_path, core::Status& early_status) noexcept {
    // Idempotent path: nothing to signal, but success still requires the
    // whole group to be gone, as the stop contract promises. A recycled
    // PID (identity-gate mismatch) says nothing about THIS instance —
    // foreign group liveness implies a foreign process, not a stop
    // failure (spec process-supervision "Identity is verified before
    // signals are sent").
    ResourceMetadata completed_metadata{};
    if (!read_json_into(resource_path, completed_metadata)) {
        return;
    }
    if (completed_metadata.pid > 0 &&
        identity_matches(completed_metadata.pid, completed_metadata.proc_start_ticks) &&
        group_alive(completed_metadata.pid)) {
        early_status = std::unexpected(core::ErrorCode::SystemError);
    }
}

/// @brief Wait out a supervisor that is finishing its own exit.json write.
[[nodiscard]] bool wait_for_supervisor_exit(const std::string& exit_path) noexcept {
    const std::uint64_t wait_end = monotonic_now_ns() + nanoseconds_per_second;
    while (monotonic_now_ns() < wait_end && !file_exists(exit_path)) {
        sleep_ms(poll_interval_ms);
    }
    return file_exists(exit_path);
}

[[nodiscard]] std::optional<StopSignalTarget>
resolve_stop_state(const std::string& resource_path, const std::string& exit_path,
                   core::Status& early_status) noexcept {
    if (file_exists(exit_path)) {
        resolve_completed_stop(resource_path, early_status);
        return std::nullopt;
    }

    core::Result<nlohmann::json> resource_document = read_json_file(resource_path);
    if (!resource_document) {
        early_status = std::unexpected(resource_document.error());
        return std::nullopt;
    }
    ResourceMetadata resource{};
    from_json(*resource_document, resource);
    if (resource.pid <= 0) {
        early_status = std::unexpected(core::ErrorCode::InvalidArgument);
        return std::nullopt;
    }
    const std::int32_t pid = resource.pid;

    // Identity gate before the first signal (spec process-supervision
    // "Identity is verified before signals are sent"; analysis #5): a live
    // process whose start-ticks differ from resource.json is a recycled PID
    // — no signal mandate. It follows the dead-instance fallback so stop
    // still finalizes the instance (terminated_by "unknown") and reports
    // success without ever touching a foreign process group.
    if (!identity_matches(pid, resource.proc_start_ticks)) {
        write_fallback_exit(exit_path, resource, std::nullopt, TerminatedBy::Unknown);
        return std::nullopt;
    }

    if (!process_alive(pid) && !group_alive(pid)) {
        // The supervisor may be in the middle of writing exit.json.
        if (!wait_for_supervisor_exit(exit_path)) {
            write_fallback_exit(exit_path, resource, std::nullopt, TerminatedBy::Unknown);
        }
        return std::nullopt;
    }

    return StopSignalTarget{resource, pid};
}

[[nodiscard]] core::Status validate_start_inputs(const std::vector<std::string>& command,
                                                 const StartOptions& options) noexcept {
    if (command.empty() || command.front().empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return validate_start_options(options);
}

[[nodiscard]] core::Status prepare_instance_layout(const app::RunIdentity& identity,
                                                   std::string_view app_name,
                                                   const StartOptions& options,
                                                   StartLayout& layout) noexcept {
    const core::Status resolved = resolve_start_layout(identity, app_name, options, layout);
    if (!resolved) {
        return resolved;
    }
    return prepare_start_layout(layout, options);
}

[[nodiscard]] std::vector<const char*> build_argv(const std::vector<std::string>& command,
                                                  const std::string& app_name_arg,
                                                  const std::string& app_id_arg,
                                                  const std::string& settings_dir_arg) {
    std::vector<const char*> argv;
    argv.reserve(command.size() + 7);
    for (const std::string& argument : command) {
        argv.push_back(argument.c_str());
    }
    if (!app_name_arg.empty()) {
        argv.push_back("--app-name");
        argv.push_back(app_name_arg.c_str());
    }
    if (!app_id_arg.empty()) {
        argv.push_back("--app-id");
        argv.push_back(app_id_arg.c_str());
    }
    if (!settings_dir_arg.empty()) {
        argv.push_back("--settings");
        argv.push_back(settings_dir_arg.c_str());
    }
    argv.push_back(nullptr);
    return argv;
}

/// @brief Validate the start request before touching the filesystem.
[[nodiscard]] core::Status validate_start_request(const std::vector<std::string>& command,
                                                  const StartOptions& options) {
    if (const core::Status valid = validate_start_inputs(command, options); !valid) {
        return valid;
    }
    if (const core::Status trust = detail::verify_executable_trust(command, options); !trust) {
        return trust;
    }
    if (options.require_non_root && ::geteuid() == 0 && !options.uid.has_value()) {
        return std::unexpected(core::ErrorCode::SecurityError);
    }
    return {};
}

/// @brief Close the start log descriptors after a failed launch.
void close_start_fds(int stdout_fd, int stderr_fd, int null_fd) noexcept {
    static_cast<void>(::close(stdout_fd));
    static_cast<void>(::close(stderr_fd));
    static_cast<void>(::close(null_fd));
}

/// @brief Create the close-on-exec report pipe, cleaning up logs on failure.
[[nodiscard]] core::Status open_report_pipe(int pipe_fds[2], int stdout_fd, int stderr_fd,
                                            int null_fd) {
    if (core::fault_injection::fault(core::fault_injection::FaultPoint::ExecutionManager_pipe2) ||
        ::pipe2(pipe_fds, O_CLOEXEC) != 0) {
        close_start_fds(stdout_fd, stderr_fd, null_fd);
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

} // namespace

std::string StartOptions::to_string() const {
    return std::format("StartOptions(app_id={}, artifact_dir={}, settings_dir={}, "
                       "log_level={}, env={}, cpus={}, background_cpus={}, memory_limit_bytes={}, "
                       "working_dir={}, digest={}, uid={}, gid={}, require_non_root={}, cgroup={}, "
                       "settings_snapshot_dir={}, function_group={}, time_base_segment={})",
                       app_id.text(), artifact_dir, settings_dir,
                       log_level.has_value() ? std::string(core::to_string(*log_level))
                                             : std::string("inherit"),
                       env.size(), cpus.count(), background_cpus.count(), memory_limit_bytes,
                       working_dir, expected_executable_digest.empty() ? "none" : "set",
                       uid.has_value() ? std::to_string(*uid) : std::string("inherit"),
                       gid.has_value() ? std::to_string(*gid) : std::string("inherit"),
                       require_non_root, cgroup_path.empty() ? std::string("none") : cgroup_path,
                       settings_snapshot_dir, function_group, time_base_segment);
}

core::Status ExecutionManager::start(const app::RunIdentity& identity, std::string_view app_name,
                                     const std::vector<std::string>& command,
                                     std::uint64_t timeout_s) {
    return start(identity, app_name, command, timeout_s, StartOptions{});
}

core::Status ExecutionManager::start(const app::RunIdentity& identity, std::string_view app_name,
                                     const std::vector<std::string>& command,
                                     std::uint64_t timeout_s, const StartOptions& options) {
    if (const core::Status valid = validate_start_request(command, options); !valid) {
        return valid;
    }
    if (const core::Status working = detail::prepare_working_directory(options); !working) {
        return working;
    }

    StartLayout layout;
    if (const core::Status prepared = prepare_instance_layout(identity, app_name, options, layout);
        !prepared) {
        return prepared;
    }

    int stdout_fd = -1;
    int stderr_fd = -1;
    int null_fd = -1;
    if (const core::Status logs =
            open_start_logs(layout.stream_root, stdout_fd, stderr_fd, null_fd);
        !logs) {
        return logs;
    }

    const std::string app_name_arg{app_name};
    const std::string app_id_arg{options.app_id.text()};
    std::vector<const char*> argv;
    if (is_root_function_group(options.function_group)) {
        // RootFG foundation processes use explicit manifest args/env and the
        // reserved NEXIGEN_* identity environment only; no application flags.
        argv.reserve(command.size() + 1U);
        for (const std::string& argument : command) {
            argv.push_back(argument.c_str());
        }
        argv.push_back(nullptr);
    } else {
        argv = build_argv(command, app_name_arg, app_id_arg, options.settings_snapshot_dir);
    }
    ResourceMetadata metadata = ResourceMetadata::from_identity(layout.resolved, app_name, 0, 0);

    int pipe_fds[2]{-1, -1};
    if (const core::Status pipe = open_report_pipe(pipe_fds, stdout_fd, stderr_fd, null_fd);
        !pipe) {
        return pipe;
    }

    const pid_t supervisor =
        core::fault_injection::fault(core::fault_injection::FaultPoint::ExecutionManager_fork)
            ? -1
            : ::fork();
    if (supervisor < 0) {
        static_cast<void>(::close(pipe_fds[0]));
        static_cast<void>(::close(pipe_fds[1]));
        close_start_fds(stdout_fd, stderr_fd, null_fd);
        return std::unexpected(core::ErrorCode::SystemError);
    }

    if (supervisor == 0) {
        static_cast<void>(::close(pipe_fds[0]));
        detail::run_supervisor_process(pipe_fds[1], stdout_fd, stderr_fd, null_fd, options,
                                       layout.resolved, layout.instance_dir, argv, timeout_s,
                                       app_name_arg, metadata);
    }

    // --- Start caller ---
    static_cast<void>(::close(pipe_fds[1]));
    close_start_fds(stdout_fd, stderr_fd, null_fd);

    std::uint32_t report_flags = 0U;
    const core::Status started = read_start_report(pipe_fds[0], supervisor, &report_flags);
    if (!started) {
        return started;
    }
    if ((report_flags & detail::kStartReportFlagAccountingDegraded) != 0U) {
        record_cgroup_accounting_failure();
        warn_execution_manager("event=cgroup_accounting_degraded detail=child_join_failed");
    }
    return started;
}

core::Status ExecutionManager::start_suite(const SuiteManifest& manifest,
                                           std::string& suite_dir_out,
                                           const HostCapacity& capacity) {
    return ::nexigen::exec::start_suite(manifest, suite_dir_out, capacity);
}

core::Status ExecutionManager::stop(std::string_view instance_dir, std::uint64_t grace_s) {
    if (instance_dir.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const std::string directory(instance_dir);
    const std::string resource_path = instance_file_path(directory, "resource.json");
    const std::string exit_path = instance_file_path(directory, "exit.json");

    core::Status early_status{};
    const std::optional<StopSignalTarget> target =
        resolve_stop_state(resource_path, exit_path, early_status);
    if (!target.has_value()) {
        return early_status;
    }

    bool sent_signal = false;
    std::optional<std::int32_t> last_signal;
    if (const core::Status sig_status =
            send_group_signal(target->pid, SIGTERM, sent_signal, last_signal);
        !sig_status) {
        return sig_status;
    }

    const std::uint64_t grace_end = monotonic_now_ns() + grace_s * nanoseconds_per_second;
    static_cast<void>(wait_for_exit_or_settle(grace_end, exit_path, target->pid));

    if (group_alive(target->pid) || !file_exists(exit_path)) {
        if (const core::Status sig_status =
                send_group_signal(target->pid, SIGKILL, sent_signal, last_signal);
            !sig_status) {
            return sig_status;
        }
    }

    const std::uint64_t settle_end =
        monotonic_now_ns() + stop_settle_seconds * nanoseconds_per_second;
    static_cast<void>(wait_for_exit_or_settle(settle_end, exit_path, target->pid));

    return finalize_stop(exit_path, target->pid, target->resource, sent_signal, last_signal);
}

core::Status ExecutionManager::status(std::string_view instance_dir, std::string& state) noexcept {
    state = "unknown";
    if (instance_dir.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const std::string directory(instance_dir);
    ResourceMetadata resource{};
    if (!read_json_into(instance_file_path(directory, "resource.json"), resource)) {
        return {};
    }
    if (resource.pid <= 0) {
        return {};
    }

    // Identity gate (spec process-supervision "Status reports lifecycle
    // state"; analysis #5): a live pid whose /proc start-ticks differ from
    // resource.json is a recycled PID of an unrelated process — not this
    // instance running. Legacy anchors (0) keep the plain pid check.
    if (process_alive(resource.pid) && identity_matches(resource.pid, resource.proc_start_ticks)) {
        state = "running";
        return {};
    }

    ExitMetadata exit_metadata{};
    if (!read_json_into(instance_file_path(directory, "exit.json"), exit_metadata)) {
        // The process is gone and no completion record exists; a supervisor
        // may still be about to publish one, but the state is already final.
        state = "exited";
        return {};
    }
    state = exit_metadata.terminated_by == TerminatedBy::ExecutionManager ? "stopped" : "exited";
    return {};
}

} // namespace nexigen::exec
