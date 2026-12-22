// nexigen::exec — execution_manager-owned logging and CPU affinity
// (change nexigen-exec-logging; spec execution_manager/logging).
#include <cstdint>
#include <cstdio>
#include <format>
#include <memory>
#include <string>
#include <string_view>

#include <sched.h>
#include <unistd.h>

#include <nexigen/core/result.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/exec/resource/detail/cpu_validation.hpp>
#include <nexigen/exec/detail/sys_helpers.hpp>
#include <nexigen/exec/instance/instance_lifecycle.hpp>
#include <nexigen/exec/control/execution_manager_logging.hpp>

namespace nexigen::exec {

namespace {

using detail::sleep_ms;

using ExecutionManagerFileLogger = logging::FileLogger<64, 256, 4>;

struct LoggingState {
    std::unique_ptr<ExecutionManagerFileLogger> logger{};
    std::string base_dir{};
    std::string execution_manager_name{"nexigen-exec"};
    logging::Settings settings{};
    core::LogLevel level{core::LogLevel::Info};
    nexigen::runtime::CpuSet background_cpus{};
    bool configured{false};
};

LoggingState& state() {
    static LoggingState instance{};
    return instance;
}

void warn_stderr(std::string_view message) noexcept {
    std::fprintf(stderr, "nexigen-exec: %.*s\n", static_cast<int>(message.size()), message.data());
}

[[nodiscard]] std::string fallback_directory() {
    char buffer[4096]{};
    if (::getcwd(buffer, sizeof(buffer)) == nullptr) {
        return "/tmp/.nexigen-exec";
    }
    return std::string(buffer) + "/.nexigen-exec";
}

[[nodiscard]] bool has_thread_request(const nexigen::runtime::ThreadSpec& spec) noexcept {
    return !spec.cpus().empty() || !spec.name().empty() || spec.scheduler_configured() ||
           spec.apply_mode() == nexigen::runtime::ThreadApplyMode::Required;
}

/// @brief Validate the shared background pool before the writer starts.
///
/// An offline CPU disables placement with a warning instead of failing logging:
/// background placement is best-effort and never blocks suite supervision.
///
/// @param cpus Pool resolved from the manifest.
/// @return The accepted pool; empty when it names an offline CPU.
[[nodiscard]] nexigen::runtime::CpuSet
resolve_background_cpus(const nexigen::runtime::CpuSet& cpus) noexcept {
    if (cpus.empty()) {
        return {};
    }
    if (!detail::cpus_within_online(cpus)) {
        warn_stderr("logger background CPU set is invalid; affinity disabled");
        return {};
    }
    return cpus;
}

void stop_logger(LoggingState& current) noexcept {
    if (current.logger) {
        static_cast<void>(current.logger->flush());
        current.logger.reset();
    }
}

[[nodiscard]] core::Status start_logger(LoggingState& current, std::string_view base_dir) noexcept {
    const core::Status created = create_artifact_dir(base_dir);
    if (!created) {
        return created;
    }
    if (::access(std::string(base_dir).c_str(), W_OK | X_OK) != 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    auto logger = std::make_unique<ExecutionManagerFileLogger>();
    logging::FileLoggerConfig config{};
    const core::Status mapped = make_execution_manager_logger_config(
        current.settings, base_dir, current.execution_manager_name, current.level,
        current.background_cpus, config);
    if (!mapped) {
        return mapped;
    }

    const core::Status initialized = logger->initialize(config);
    if (!initialized) {
        return initialized;
    }
    for (int attempt = 0; attempt < 100 && !logger->writer_started(); ++attempt) {
        sleep_ms(10);
    }
    if (!logger->writer_started() || logger->writer_start_code() != core::ErrorCode::Ok) {
        return std::unexpected(core::ErrorCode::SystemError);
    }

    current.logger = std::move(logger);
    current.base_dir = std::string(base_dir);
    return {};
}

} // namespace

core::Status load_execution_manager_logging_settings(std::string_view settings_path,
                                                     logging::Settings& out) noexcept {
    // An empty path disables the file source only; the environment overlay
    // still applies. `load_logging_settings` resets `out` itself.
    const core::SettingsPath path{
        settings_path.empty() ? std::string{} : std::string(settings_path) + "/logging.json"};
    return logging::load_logging_settings(path, out);
}

core::Status make_execution_manager_logger_config(const logging::Settings& settings,
                                                  std::string_view primary_dir,
                                                  std::string_view execution_manager_name,
                                                  core::LogLevel level,
                                                  const nexigen::runtime::CpuSet& background_cpus,
                                                  logging::FileLoggerConfig& out) noexcept {
    logging::Settings normalized = settings;
    const bool has_file_sink = settings.sinks.file.has_value();
    const std::uint64_t configured_size =
        has_file_sink ? settings.sinks.file->max_file_size_bytes : 0ULL;
    logging::FileSinkSettings file{};
    file.log_root_directory = std::string(primary_dir);
    if (has_file_sink) {
        file.max_file_size_bytes = configured_size;
    }
    normalized.sinks.file = std::move(file);

    const core::Status mapped = logging::apply_to(normalized, out);
    if (!mapped) {
        return mapped;
    }

    out.app_name = execution_manager_name.empty() ? std::string("nexigen-exec")
                                                  : std::string(execution_manager_name);
    out.base_dir = std::string(primary_dir);
    out.file_name = "execution_manager.jsonl";
    out.rotation.kind = logging::RotationSchedule::None;
    out.initial_level = level;
    out.background_cpus = background_cpus;
    if (!settings.max_file_size_set) {
        out.max_file_size_bytes = 0; // execution_manager keeps its unlimited default
    }
    return {};
}

core::Status init_execution_manager_logging(std::string_view primary_dir,
                                            const logging::Settings& settings, core::LogLevel level,
                                            const nexigen::runtime::CpuSet& background_cpus,
                                            std::string_view execution_manager_name) noexcept {
    shutdown_execution_manager_logging();

    LoggingState& current = state();
    current.settings = settings;
    current.level = level;
    current.execution_manager_name = execution_manager_name.empty()
                                         ? std::string("nexigen-exec")
                                         : std::string(execution_manager_name);
    current.background_cpus = resolve_background_cpus(background_cpus);

    core::Status primary = start_logger(current, primary_dir);
    if (primary) {
        current.configured = true;
        return {};
    }

    warn_stderr("primary log path is unavailable; using " + fallback_directory());
    const std::string fallback = fallback_directory();
    const core::Status secondary = start_logger(current, fallback);
    if (secondary) {
        current.configured = true;
        return {};
    }

    warn_stderr("execution_manager file logging is unavailable; continuing with stderr");
    stop_logger(current);
    current.base_dir.clear();
    current.configured = true;
    return secondary;
}

void suspend_execution_manager_logging() noexcept {
    LoggingState& current = state();
    stop_logger(current);
}

core::Status resume_execution_manager_logging() noexcept {
    LoggingState& current = state();
    if (!current.configured || current.base_dir.empty()) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    return start_logger(current, current.base_dir);
}

core::Status flush_execution_manager_logging() noexcept {
    LoggingState& current = state();
    if (!current.logger) {
        return {};
    }
    return current.logger->flush();
}

void log_execution_manager(core::LogLevel level, std::string_view message) noexcept {
    LoggingState& current = state();
    if (!current.logger) {
        return;
    }
    current.logger->log(level, "{}", message);
}

void warn_execution_manager(std::string_view message) noexcept {
    LoggingState& current = state();
    if (current.logger) {
        current.logger->log(core::LogLevel::Warning, "{}", message);
    } else {
        warn_stderr(message);
    }
}

void warn_logging_settings_diagnostics(const logging::Settings& settings,
                                       const core::Status& status) noexcept {
    if (status) {
        return;
    }
    if (settings.diagnostics.empty()) {
        warn_execution_manager("event=logging_settings_invalid detail=using best-effort settings");
        return;
    }
    for (const core::SettingsDiagnostic& diagnostic : settings.diagnostics) {
        warn_execution_manager(
            std::format("event=logging_settings_invalid source={} field={} detail={}",
                        core::to_string(diagnostic.source), diagnostic.field, diagnostic.message));
    }
}

bool execution_manager_logging_active() noexcept {
    return state().logger != nullptr;
}

std::string execution_manager_logging_path() {
    const LoggingState& current = state();
    if (!current.logger) {
        return {};
    }
    return current.base_dir + "/execution_manager.jsonl";
}

std::uint64_t execution_manager_logging_writer_mask() noexcept {
    const LoggingState& current = state();
    return current.logger ? current.logger->writer_mask() : 0;
}

void shutdown_execution_manager_logging() noexcept {
    LoggingState& current = state();
    stop_logger(current);
    current.configured = false;
    current.base_dir.clear();
    current.execution_manager_name = "nexigen-exec";
    current.settings = logging::Settings{};
    current.background_cpus = nexigen::runtime::CpuSet{};
}

core::Status apply_execution_manager_thread_spec(const nexigen::runtime::ThreadSpec& spec,
                                                 nexigen::runtime::ThreadApplyReport& report,
                                                 std::string_view context) noexcept {
    static_cast<void>(context);
    report = nexigen::runtime::ThreadApplyReport{};
    if (!has_thread_request(spec)) {
        return {};
    }
    nexigen::runtime::ThreadSpec effective = spec;
    if (!detail::cpus_within_online(effective.cpus())) {
        if (effective.apply_mode() == nexigen::runtime::ThreadApplyMode::Required) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        warn_stderr("execution_manager control CPU set is invalid; affinity disabled");
        effective.set_cpus(nexigen::runtime::CpuSet{});
    }
    const core::Status applied = nexigen::runtime::apply_thread_spec_self(effective, report);
    if (!applied) {
        return applied;
    }
    if (report.first_error() != core::ErrorCode::Ok) {
        return std::unexpected(report.first_error());
    }
    return {};
}

core::Status apply_execution_manager_thread_spec(const nexigen::runtime::ThreadSpec& spec,
                                                 std::string_view context) noexcept {
    nexigen::runtime::ThreadApplyReport report{};
    return apply_execution_manager_thread_spec(spec, report, context);
}

std::string describe_thread_apply_report(const nexigen::runtime::ThreadApplyReport& report) {
    const auto joined = [](std::uint32_t mask) {
        std::string out;
        const auto add = [&out](std::string_view label) {
            if (!out.empty()) {
                out += ',';
            }
            out += label;
        };
        if ((mask & nexigen::runtime::ThreadApplyReport::name_mask) != 0U) {
            add("name");
        }
        if ((mask & nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U) {
            add("affinity");
        }
        if ((mask & nexigen::runtime::ThreadApplyReport::scheduler_mask) != 0U) {
            add("scheduler");
        }
        return out.empty() ? std::string("none") : out;
    };
    return std::format("requested={} applied={} failed={} rollback_failed={} "
                       "first_error={}",
                       joined(report.requested()), joined(report.applied()),
                       joined(report.failed()), joined(report.rollback_failed()),
                       core::to_string(report.first_error()));
}

core::Status apply_execution_manager_affinity(std::span<const std::uint32_t> cpus,
                                              std::string_view context) noexcept {
    if (cpus.empty()) {
        return {};
    }
    const core::Result<nexigen::runtime::CpuSet> converted =
        nexigen::runtime::CpuSet::from_cpus(cpus);
    if (!converted) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    nexigen::runtime::ThreadSpec spec{};
    spec.set_cpus(*converted);
    return apply_execution_manager_thread_spec(spec, context);
}

core::Status reset_execution_manager_affinity() noexcept {
    cpu_set_t mask;
    CPU_ZERO(&mask);
    const long online = detail::online_cpu_count();
    const long limit =
        online < static_cast<long>(CPU_SETSIZE) ? online : static_cast<long>(CPU_SETSIZE);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-conversion"
    for (long cpu = 0; cpu < limit; ++cpu) {
        CPU_SET(cpu, &mask);
    }
#pragma GCC diagnostic pop
    if (::sched_setaffinity(0, sizeof(mask), &mask) != 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

} // namespace nexigen::exec
