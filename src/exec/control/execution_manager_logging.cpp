// nexigen::exec — execution_manager-owned logging and CPU affinity
// (change nexigen-exec-logging; spec execution_manager/logging).
#include <cstdint>
#include <cstdio>
#include <format>
#include <memory>
#include <string>
#include <string_view>

#include <unistd.h>

#include <nexigen/core/result.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/exec/resource/detail/cpu_validation.hpp>
#include <nexigen/exec/detail/sys_helpers.hpp>
#include <nexigen/exec/process/exit_metadata.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/instance/instance_settings.hpp>
#include <nexigen/exec/resource/resource_metadata.hpp>
#include <nexigen/exec/control/execution_manager_logging.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#if defined(NEXIGEN_ENABLE_COM)
#include <atomic>
#include <chrono>
#include <cstring>
#include <fstream>
#include <optional>
#include <vector>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/logging/iceoryx2_logger.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/logging/log_service_options.hpp>
#include <nexigen/recorder/recorder_status.hpp>
#include <nexigen/exec/suite/detail/run_scope_check.hpp>
#endif

namespace nexigen::exec {

namespace {

using detail::sleep_ms;

using ExecutionManagerFileLogger = logging::FileLogger<64, 256, 4>;

#if defined(NEXIGEN_ENABLE_COM)
using ExecutionManagerLiveLogger = logging::Iceoryx2Logger<64, 256, 4>;

/// @brief Runtime state for the execution manager log replay/live mirror.
struct MirrorRuntime {
    bool configured{false};
    std::string run_id{};
    std::string exec_manager_id{};
    logging::Settings settings{};
    nexigen::runtime::CpuSet background_cpus{};
    std::optional<com::Node> node{};
    std::optional<com::Subscriber<recorder::RecorderStatus>> status_subscriber{};
    std::optional<com::Publisher<logging::LogFrame, com::TransportHeader>> replay_publisher{};
    std::optional<com::EventNotifier> replay_notifier{};
    std::vector<logging::LogFrame> replay_frames{};
    std::size_t replay_offset{0};
    bool replay_active{false};
    bool live_active{false};
    bool live_suspended{false};
    std::unique_ptr<ExecutionManagerLiveLogger> live_logger{};
    std::chrono::steady_clock::time_point last_heartbeat{};
    bool have_heartbeat{false};
};
#endif

struct LoggingState {
    std::unique_ptr<ExecutionManagerFileLogger> logger{};
    std::string base_dir{};
    std::string execution_manager_name{"nexigen-exec"};
    logging::Settings settings{};
    core::LogLevel level{core::LogLevel::Info};
    nexigen::runtime::CpuSet background_cpus{};
    bool configured{false};
#if defined(NEXIGEN_ENABLE_COM)
    std::unique_ptr<MirrorRuntime> mirror{};
#endif
};

LoggingState& state() {
    static LoggingState instance{};
    return instance;
}

#if defined(NEXIGEN_ENABLE_COM)
namespace {

std::atomic<std::uint64_t> g_execution_manager_mirror_failures{0};

[[nodiscard]] std::string run_scoped_log_service(std::string_view run_id) {
    return "Nexigen/" + std::string(run_id) + "/Log";
}

[[nodiscard]] std::string run_scoped_status_service(std::string_view run_id) {
    return "Nexigen/" + std::string(run_id) + "/RecorderStatus";
}

void ensure_mirror_transport(MirrorRuntime& runtime) noexcept {
    if (runtime.node.has_value()) {
        return;
    }
    auto node = com::Node::create();
    if (!node.has_value()) {
        g_execution_manager_mirror_failures.fetch_add(1U, std::memory_order_relaxed);
        return;
    }
    runtime.node.emplace(std::move(*node));
    const std::string service = run_scoped_status_service(runtime.run_id);
    const auto name = com::ServiceName::create(service.c_str());
    if (!name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions options{};
    options.max_subscribers = 16U;
    options.history_size = 1U;
    auto subscriber =
        com::Subscriber<recorder::RecorderStatus>::create(*runtime.node, *name, options);
    if (subscriber.has_value()) {
        runtime.status_subscriber.emplace(std::move(*subscriber));
    }
}

void ensure_replay_endpoints(MirrorRuntime& runtime) noexcept {
    ensure_mirror_transport(runtime);
    if (!runtime.node.has_value() || runtime.replay_publisher.has_value()) {
        return;
    }
    const std::string service = run_scoped_log_service(runtime.run_id);
    const auto name = com::ServiceName::create(service.c_str());
    if (!name.has_value()) {
        g_execution_manager_mirror_failures.fetch_add(1U, std::memory_order_relaxed);
        return;
    }
    auto publisher = com::Publisher<logging::LogFrame, com::TransportHeader>::create(
        *runtime.node, *name, logging::log_service_options());
    if (!publisher.has_value()) {
        g_execution_manager_mirror_failures.fetch_add(1U, std::memory_order_relaxed);
        return;
    }
    runtime.replay_publisher.emplace(std::move(*publisher));
    const std::string event_service = service + "Event";
    const auto event_name = com::ServiceName::create(event_service.c_str());
    if (event_name.has_value()) {
        auto notifier = com::EventNotifier::create(*runtime.node, *event_name);
        if (notifier.has_value()) {
            runtime.replay_notifier.emplace(std::move(*notifier));
        }
    }
}

[[nodiscard]] bool parse_replay_line(MirrorRuntime& runtime, std::string_view line) noexcept {
    const auto document = nlohmann::json::parse(line.begin(), line.end(), nullptr, false);
    if (document.is_discarded() || !document.is_object()) {
        return false;
    }
    const auto mono = document.find("mono_ns");
    const auto level = document.find("level");
    const auto thread = document.find("thread_id");
    const auto message = document.find("message");
    const bool fields_valid = mono != document.end() && mono->is_number_unsigned() &&
                              level != document.end() && level->is_string() &&
                              thread != document.end() && thread->is_number_unsigned() &&
                              message != document.end() && message->is_string();
    if (!fields_valid) {
        return false;
    }
    core::LogLevel parsed_level = core::LogLevel::Info;
    if (!core::from_string(level->get<std::string>(), parsed_level)) {
        parsed_level = core::LogLevel::Info;
    }
    logging::LogFrame frame{};
    frame.timestamp_ns = mono->get<std::uint64_t>();
    std::memset(frame.app_id, 0, sizeof(frame.app_id));
    const std::size_t app_len = runtime.exec_manager_id.size() < sizeof(frame.app_id)
                                    ? runtime.exec_manager_id.size()
                                    : sizeof(frame.app_id);
    std::memcpy(frame.app_id, runtime.exec_manager_id.data(), app_len);
    frame.context_id = 0U;
    frame.thread_id = thread->get<std::uint32_t>();
    frame.pid = static_cast<std::uint32_t>(::getpid());
    frame.dropped_counter = 0U;
    const std::string text_message = message->get<std::string>();
    const std::size_t take =
        text_message.size() < sizeof(frame.payload) ? text_message.size() : sizeof(frame.payload);
    std::memcpy(frame.payload, text_message.data(), take);
    frame.payload_size = static_cast<std::uint16_t>(take);
    frame.version = logging::LogFrame::format_version;
    frame.log_level = parsed_level;
    runtime.replay_frames.push_back(frame);
    return true;
}

void parse_replay_frames(MirrorRuntime& runtime, const std::string& path) noexcept {
    runtime.replay_frames.clear();
    runtime.replay_offset = 0U;
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return;
    }
    std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    const std::size_t cut = text.find_last_of('\n');
    if (cut == std::string::npos) {
        return;
    }
    const std::string_view complete(text.data(), cut + 1U);
    std::size_t start = 0U;
    while (start < complete.size()) {
        const std::size_t end = complete.find('\n', start);
        if (end == std::string_view::npos) {
            break;
        }
        const std::string_view line = complete.substr(start, end - start);
        start = end + 1U;
        if (!line.empty()) {
            static_cast<void>(parse_replay_line(runtime, line));
        }
    }
}

[[nodiscard]] bool start_live_mirror(LoggingState& current, MirrorRuntime& runtime) noexcept {
    if (runtime.live_active && runtime.live_logger != nullptr) {
        return true;
    }
    logging::LoggerPolicyConfig::Builder policy_builder;
    policy_builder.set_initial_level(current.level)
        .set_worker_poll_interval_us(runtime.settings.options().worker_poll_interval_us())
        .set_spam_protection(runtime.settings.options().spam_protection());
    auto policy = policy_builder.build();
    if (!policy) {
        return false;
    }
    logging::ValidatedIceoryx2LoggerConfig::Builder builder;
    builder.set_service_name(run_scoped_log_service(runtime.run_id));
    if (auto parsed = core::AppId::create(runtime.exec_manager_id); parsed.has_value()) {
        builder.set_app_id(*parsed);
    }
    builder.set_policy(std::move(*policy));
    builder.set_throttle(runtime.settings.sinks().iceoryx2().throttle);
    nexigen::runtime::ThreadSpec thread{};
    thread.set_cpus(runtime.background_cpus);
    builder.set_worker_thread(thread);
    auto logger = std::make_unique<ExecutionManagerLiveLogger>();
    const auto validated = builder.build();
    const core::Status started = validated ? logger->initialize(*validated)
                                           : core::Status{std::unexpected(validated.error())};
    if (!started.has_value()) {
        g_execution_manager_mirror_failures.fetch_add(1U, std::memory_order_relaxed);
        if (current.logger) {
            current.logger->log(core::LogLevel::Warning,
                                "event=telemetry_mirror_degraded detail=logger_initialize");
        }
        return false;
    }
    runtime.live_logger = std::move(logger);
    runtime.live_active = true;
    runtime.live_suspended = false;
    log_execution_manager(core::LogLevel::Info,
                          "event=telemetry_replay_completed detail=live_mirror_enabled");
    return true;
}

[[nodiscard]] bool poll_recorder_heartbeat(MirrorRuntime& runtime) noexcept {
    if (!runtime.status_subscriber.has_value()) {
        return false;
    }
    while (true) {
        const auto got = runtime.status_subscriber->receive();
        if (!got.has_value() || !got->has_value()) {
            break;
        }
        const recorder::RecorderStatus& status = (*got)->payload();
        if (status.version == recorder::kRecorderStatusVersion &&
            status.state == recorder::RecorderState::Recording) {
            runtime.last_heartbeat = std::chrono::steady_clock::now();
            runtime.have_heartbeat = true;
        }
    }
    return runtime.have_heartbeat &&
           std::chrono::steady_clock::now() - runtime.last_heartbeat <= std::chrono::seconds(2);
}

void begin_replay(LoggingState& current, MirrorRuntime& runtime) noexcept {
    if (current.logger) {
        static_cast<void>(current.logger->flush());
    }
    parse_replay_frames(runtime, current.base_dir + "/execution_manager.jsonl");
    runtime.replay_active = true;
    if (!runtime.replay_frames.empty()) {
        ensure_replay_endpoints(runtime);
        return;
    }
    runtime.replay_active = false;
    static_cast<void>(start_live_mirror(current, runtime));
}

void publish_replay_chunk(LoggingState& current, MirrorRuntime& runtime) noexcept {
    if (!runtime.replay_publisher.has_value()) {
        ensure_replay_endpoints(runtime);
    }
    std::size_t published = 0U;
    if (runtime.replay_publisher.has_value()) {
        while (runtime.replay_offset < runtime.replay_frames.size() && published < 16U) {
            const std::size_t line_number = runtime.replay_offset + 1U;
            com::TransportHeader header{};
            std::memcpy(header.app_id, runtime.exec_manager_id.data(),
                        runtime.exec_manager_id.size() < sizeof(header.app_id)
                            ? runtime.exec_manager_id.size()
                            : sizeof(header.app_id));
            header.pid = static_cast<std::uint32_t>(::getpid());
            header.publisher_id = 0x45584D5245504C59ULL;
            header.sequence = line_number;
            if (!runtime.replay_publisher
                     ->send_copy(runtime.replay_frames[runtime.replay_offset], header)
                     .has_value()) {
                break;
            }
            ++runtime.replay_offset;
            ++published;
        }
    }
    if (published > 0U && runtime.replay_notifier.has_value()) {
        static_cast<void>(runtime.replay_notifier->notify());
    }
    if (runtime.replay_offset >= runtime.replay_frames.size()) {
        runtime.replay_active = false;
        runtime.replay_frames.clear();
        static_cast<void>(start_live_mirror(current, runtime));
    }
}

void pump_mirror(LoggingState& current, MirrorRuntime& runtime) noexcept {
    if (!runtime.configured) {
        return;
    }
    ensure_mirror_transport(runtime);
    const bool fresh = poll_recorder_heartbeat(runtime);
    if (!runtime.replay_active && !runtime.live_active && fresh) {
        begin_replay(current, runtime);
    }
    if (runtime.replay_active) {
        publish_replay_chunk(current, runtime);
    }
}

} // namespace
#endif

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
    const auto validated = make_execution_manager_logger_config(
        current.settings, base_dir, current.execution_manager_name, current.level,
        current.background_cpus);
    if (!validated) {
        return std::unexpected(validated.error());
    }
    const core::Status initialized = logger->initialize(*validated);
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

core::Result<logging::ValidatedFileLoggerConfig>
make_execution_manager_logger_config(const logging::Settings& settings,
                                     std::string_view primary_dir,
                                     std::string_view execution_manager_name, core::LogLevel level,
                                     const nexigen::runtime::CpuSet& background_cpus) noexcept {
    logging::LoggerPolicyConfig::Builder policy_builder;
    policy_builder.set_initial_level(level)
        .set_worker_poll_interval_us(settings.options().worker_poll_interval_us())
        .set_spam_protection(settings.options().spam_protection());
    auto policy = policy_builder.build();
    if (!policy) {
        return std::unexpected(policy.error());
    }
    auto rotation =
        logging::RotationConfig::Builder{}.set_kind(logging::RotationSchedule::None).build();
    if (!rotation) {
        return std::unexpected(rotation.error());
    }
    logging::FileLogPolicy::Builder file_builder;
    file_builder.set_rotation(std::move(*rotation))
        .set_max_file_size_bytes(settings.max_file_size_set()
                                     ? (settings.sinks().file().has_value()
                                            ? settings.sinks().file()->max_file_size_bytes
                                            : logging::FileSinkSettings{}.max_file_size_bytes)
                                     : 0ULL);
    auto file_policy = file_builder.build();
    if (!file_policy) {
        return std::unexpected(file_policy.error());
    }
    nexigen::runtime::ThreadSpec thread{};
    thread.set_cpus(background_cpus);
    logging::ValidatedFileLoggerConfig::Builder builder;
    builder.set_app_name(execution_manager_name.empty() ? std::string("nexigen-exec")
                                                        : std::string(execution_manager_name));
    builder.set_base_dir(std::string(primary_dir));
    builder.set_file_name("execution_manager.jsonl");
    builder.set_policy(std::move(*policy));
    builder.set_file(std::move(*file_policy));
    builder.set_worker_thread(std::move(thread));
    return builder.build();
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
#if defined(NEXIGEN_ENABLE_COM)
    if (current.mirror) {
        MirrorRuntime& mirror = *current.mirror;
        if (mirror.live_logger) {
            static_cast<void>(mirror.live_logger->suspend());
            mirror.live_suspended = true;
        }
        mirror.replay_publisher.reset();
        mirror.replay_notifier.reset();
        mirror.status_subscriber.reset();
        mirror.node.reset();
    }
#endif
}

core::Status resume_execution_manager_logging() noexcept {
    LoggingState& current = state();
    if (!current.configured || current.base_dir.empty()) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    const core::Status restarted = start_logger(current, current.base_dir);
#if defined(NEXIGEN_ENABLE_COM)
    if (restarted && current.mirror && current.mirror->live_suspended &&
        current.mirror->live_logger) {
        const core::Status resumed = current.mirror->live_logger->resume();
        if (resumed.has_value()) {
            current.mirror->live_suspended = false;
        }
    }
#endif
    return restarted;
}

core::Status flush_execution_manager_logging() noexcept {
    LoggingState& current = state();
    core::Status result{};
    if (current.logger) {
        result = current.logger->flush();
    }
#if defined(NEXIGEN_ENABLE_COM)
    if (current.mirror && current.mirror->live_logger && current.mirror->live_active &&
        !current.mirror->live_suspended) {
        const core::Status mirror_status = current.mirror->live_logger->flush();
        if (result.has_value() && !mirror_status.has_value()) {
            result = mirror_status;
        }
    }
#endif
    return result;
}

void log_execution_manager(core::LogLevel level, std::string_view message) noexcept {
    LoggingState& current = state();
    if (!current.logger) {
        return;
    }
    current.logger->log(level, "{}", message);
#if defined(NEXIGEN_ENABLE_COM)
    if (current.mirror && current.mirror->live_active && current.mirror->live_logger != nullptr &&
        !current.mirror->live_suspended) {
        current.mirror->live_logger->log(level, "{}", message);
    }
#endif
}

void configure_execution_manager_mirror(const SuiteManifest& manifest) noexcept {
#if defined(NEXIGEN_ENABLE_COM)
    LoggingState& current = state();
    if (!detail::valid_run_scope_id(manifest.run_id)) {
        current.mirror.reset();
        return;
    }
    auto runtime = std::make_unique<MirrorRuntime>();
    runtime->configured = true;
    runtime->run_id = manifest.run_id;
    runtime->exec_manager_id =
        manifest.exec_manager.empty() ? std::string("exec_manager") : manifest.exec_manager;
    runtime->settings = current.settings;
    runtime->background_cpus = current.background_cpus;
    current.mirror = std::move(runtime);
#else
    static_cast<void>(manifest);
#endif
}

void pump_execution_manager_logging_mirror() noexcept {
#if defined(NEXIGEN_ENABLE_COM)
    LoggingState& current = state();
    if (current.mirror) {
        pump_mirror(current, *current.mirror);
    }
#endif
}

std::uint64_t take_execution_manager_mirror_failures() noexcept {
#if defined(NEXIGEN_ENABLE_COM)
    return g_execution_manager_mirror_failures.exchange(0U, std::memory_order_acq_rel);
#else
    return 0U;
#endif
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
    if (settings.diagnostics().empty()) {
        warn_execution_manager("event=logging_settings_invalid detail=using best-effort settings");
        return;
    }
    for (const core::SettingsDiagnostic& diagnostic : settings.diagnostics()) {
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
#if defined(NEXIGEN_ENABLE_COM)
    current.mirror.reset();
#endif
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
    const long online = detail::online_cpu_count();
    const long limit = online < static_cast<long>(nexigen::runtime::CpuSet::max_cpu_id + 1U)
                           ? online
                           : static_cast<long>(nexigen::runtime::CpuSet::max_cpu_id + 1U);
    if (limit <= 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    nexigen::runtime::CpuSet cpus{};
    for (long cpu = 0; cpu < limit; ++cpu) {
        if (!cpus.add(static_cast<std::int64_t>(cpu))) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
    }
    nexigen::runtime::ThreadSpec spec{};
    spec.set_cpus(cpus);
    return apply_execution_manager_thread_spec(spec, "reset_execution_manager_affinity");
}

} // namespace nexigen::exec
