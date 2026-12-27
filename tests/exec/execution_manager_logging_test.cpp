// nexigen::exec logging tests — facade, settings, fallback, and affinity.
#include <chrono>
#include "../support/exec_logging_draft.hpp"
#include "../support/logging_config_drafts.hpp"
#include <array>
#include <span>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>

#include <sched.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include "../support/test_temp.hpp"

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/exec/process/exit_metadata.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/instance/instance_settings.hpp>
#include <nexigen/exec/resource/resource_metadata.hpp>
#include <nexigen/exec/control/execution_manager_logging.hpp>
#include <nexigen/exec/suite/suite_metadata.hpp>
#include <nexigen/core/fault_injection.hpp>

namespace core = nexigen::core;
namespace logging = nexigen::logging;
namespace exec = nexigen::exec;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void run_suite(const char* name, void (*body)()) {
    const int before_checks = g_checks;
    const int before_failures = g_failures;
    body();
    std::printf("[%-24s] %d checks, %d failed\n", name, g_checks - before_checks,
                g_failures - before_failures);
}

std::string unique_dir(std::string_view tag) {
    static int counter = 0;
    ++counter;
    return "/tmp/opencode/nexigen_log_" + std::string(tag) + "_" +
           std::to_string(static_cast<long long>(::getpid())) + "_" + std::to_string(counter);
}

void remove_tree(const std::string& path) {
    std::error_code error;
    static_cast<void>(std::filesystem::remove_all(path, error));
}

std::string read_text(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input.is_open()) {
        return {};
    }
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

bool contains(std::string_view text, std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
}

struct EnvGuard {
    std::string name;
    bool had{false};
    std::string saved;

    explicit EnvGuard(const char* variable_name) : name(variable_name) {
        const char* const value = std::getenv(variable_name);
        had = value != nullptr;
        if (had) {
            saved = value;
        }
    }
    ~EnvGuard() {
        if (had) {
            static_cast<void>(::setenv(name.c_str(), saved.c_str(), 1));
        } else {
            static_cast<void>(::unsetenv(name.c_str()));
        }
    }
    void set(const char* value) { static_cast<void>(::setenv(name.c_str(), value, 1)); }
    void clear() { static_cast<void>(::unsetenv(name.c_str())); }
};

bool cpu_is_set(int cpu, const cpu_set_t& mask) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-conversion"
    const bool set = CPU_ISSET(cpu, &mask) != 0;
#pragma GCC diagnostic pop
    return set;
}

int first_allowed_cpu() {
    cpu_set_t mask;
    CPU_ZERO(&mask);
    if (::sched_getaffinity(0, sizeof(mask), &mask) != 0) {
        return -1;
    }
    for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
        if (cpu_is_set(cpu, mask)) {
            return cpu;
        }
    }
    return -1;
}

std::uint64_t self_affinity_mask() {
    cpu_set_t mask;
    CPU_ZERO(&mask);
    if (::sched_getaffinity(0, sizeof(mask), &mask) != 0) {
        return 0;
    }
    std::uint64_t bits = 0;
    for (int cpu = 0; cpu < 64; ++cpu) {
        if (cpu_is_set(cpu, mask)) {
            bits |= (1ULL << static_cast<unsigned>(cpu));
        }
    }
    return bits;
}

template <class Fn> std::string capture_stderr(Fn&& fn) {
    int pipe_fds[2]{};
    if (::pipe(pipe_fds) != 0) {
        return {};
    }
    const int saved = ::dup(STDERR_FILENO);
    if (saved < 0) {
        ::close(pipe_fds[0]);
        ::close(pipe_fds[1]);
        return {};
    }
    static_cast<void>(::dup2(pipe_fds[1], STDERR_FILENO));
    ::close(pipe_fds[1]);
    fn();
    static_cast<void>(::dup2(saved, STDERR_FILENO));
    ::close(saved);
    std::string out;
    char buffer[1024];
    ssize_t count = 0;
    while ((count = ::read(pipe_fds[0], buffer, sizeof buffer)) > 0) {
        out.append(buffer, static_cast<std::size_t>(count));
    }
    ::close(pipe_fds[0]);
    return out;
}

void test_init_level_and_file() {
    // @scenario logging/validated-config#In-repo callers migrate to validated configs
    exec::shutdown_execution_manager_logging();
    const std::string directory = unique_dir("basic");
    const logging::Settings settings{};
    NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info)
                 .has_value());
    NX_CHECK(exec::execution_manager_logging_active());
    NX_CHECK(exec::execution_manager_logging_path() == directory + "/execution_manager.jsonl");
    exec::log_execution_manager(core::LogLevel::Info, "info-event");
    exec::log_execution_manager(core::LogLevel::Debug, "debug-event");
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    const std::string text = read_text(directory + "/execution_manager.jsonl");
    NX_CHECK(contains(text, "\"app\":\"nexigen-exec\""));
    NX_CHECK(contains(text, "info-event"));
    NX_CHECK(!contains(text, "debug-event"));
    exec::shutdown_execution_manager_logging();
    NX_CHECK(!exec::execution_manager_logging_active());
    NX_CHECK(!read_text(directory + "/execution_manager.jsonl").empty());
    remove_tree(directory);

    // A valid file root with an overlong application name is rejected by the
    // validated-config factory before any worker starts.
    const std::string long_directory = unique_dir("long-name");
    const std::string long_name(64U, 'e');
    const core::Status long_status = exec::init_execution_manager_logging(
        long_directory, settings, core::LogLevel::Info, {}, long_name);
    NX_CHECK(!long_status.has_value());
    if (!long_status.has_value()) {
        NX_CHECK(long_status.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(!exec::execution_manager_logging_active());
    remove_tree(long_directory);
}

void test_append_only_reinit_impl() {
    exec::shutdown_execution_manager_logging();
    const std::string directory = unique_dir("append");
    const logging::Settings settings{};
    NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info)
                 .has_value());
    exec::log_execution_manager(core::LogLevel::Info, "first-record");
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    exec::shutdown_execution_manager_logging();
    const std::string first_text = read_text(directory + "/execution_manager.jsonl");
    NX_CHECK(!first_text.empty());
    NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info)
                 .has_value());
    exec::log_execution_manager(core::LogLevel::Info, "second-record");
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    exec::shutdown_execution_manager_logging();
    const std::string all = read_text(directory + "/execution_manager.jsonl");
    // @scenario exec/logging#Records are append-only
    NX_CHECK(all.size() > first_text.size() && all.rfind(first_text, 0) == 0);
    NX_CHECK(contains(all, "first-record"));
    NX_CHECK(contains(all, "second-record"));
    remove_tree(directory);
}

void test_application_logs_stay_separate_impl() {
    exec::shutdown_execution_manager_logging();
    const std::string directory = unique_dir("separate");
    const logging::Settings settings{};
    NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info)
                 .has_value());
    exec::log_execution_manager(core::LogLevel::Info, "execution-manager-only");
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    {
        std::ofstream application(directory + "/app.jsonl", std::ios::binary | std::ios::trunc);
        application << R"({"app":"app","message":"application-only"})" << '\n';
    }
    exec::log_execution_manager(core::LogLevel::Info, "second-execution-manager");
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    exec::shutdown_execution_manager_logging();
    const std::string app_text = read_text(directory + "/app.jsonl");
    const std::string em_text = read_text(directory + "/execution_manager.jsonl");
    // @scenario exec/logging#Application logs stay separate
    NX_CHECK(contains(app_text, "application-only"));
    NX_CHECK(!contains(app_text, "execution-manager-only"));
    NX_CHECK(!contains(app_text, "second-execution-manager"));
    NX_CHECK(contains(em_text, "execution-manager-only"));
    NX_CHECK(contains(em_text, "second-execution-manager"));
    NX_CHECK(!contains(em_text, "application-only"));
    remove_tree(directory);
}

void test_reinit() {
    exec::shutdown_execution_manager_logging();
    const std::string first = unique_dir("reinit1");
    const std::string second = unique_dir("reinit2");
    const logging::Settings settings{};
    NX_CHECK(
        exec::init_execution_manager_logging(first, settings, core::LogLevel::Info).has_value());
    exec::log_execution_manager(core::LogLevel::Info, "first-event");
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    exec::shutdown_execution_manager_logging();
    NX_CHECK(
        exec::init_execution_manager_logging(second, settings, core::LogLevel::Info).has_value());
    exec::log_execution_manager(core::LogLevel::Info, "second-event");
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    NX_CHECK(contains(read_text(second + "/execution_manager.jsonl"), "second-event"));
    exec::shutdown_execution_manager_logging();
    remove_tree(first);
    remove_tree(second);
}

void test_settings_loader() {
    const std::string directory = unique_dir("settings");
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    {
        std::ofstream file(directory + "/logging.json", std::ios::binary | std::ios::trunc);
        file
            << R"({"initial_log_level":"debug","flush_cpu_affinity":[0],)"
               R"("sinks":{"file":{"max_file_size_bytes":4096}},)"
               R"("worker_poll_interval_us":2500,"spam_protection":{"enable_repeat_suppression":true,)"
               R"("max_messages_per_sec_per_shard":25,"bypass_min_level":"error"}})";
    }
    logging::Settings settings{};
    NX_CHECK(exec::load_execution_manager_logging_settings(directory, settings).has_value());
    NX_CHECK(settings.loaded());
    NX_CHECK(settings.options().initial_log_level() == core::LogLevel::Debug);
    NX_CHECK(settings.diagnostics().empty()); // legacy affinity ignored
    NX_CHECK(settings.sinks().file().has_value());
    NX_CHECK(settings.sinks().file()->max_file_size_bytes == 4096ULL);
    NX_CHECK(settings.options().worker_poll_interval_us() == 2500U);
    NX_CHECK(settings.options().spam_protection().max_messages_per_sec_per_shard() == 25U);
    NX_CHECK(settings.options().spam_protection().enable_repeat_suppression());
    NX_CHECK(settings.options().spam_protection().bypass_min_level() == core::LogLevel::Error);

    logging::FileLogDraft mapped{};
    // @scenario exec/logging#Operational fields are applied
    NX_CHECK(exec::make_execution_manager_logger_config(settings, directory, "suite-em",
                                                        settings.options().initial_log_level(),
                                                        nexigen::runtime::CpuSet{}, mapped)
                 .has_value());
    NX_CHECK(mapped.base_dir == directory);
    NX_CHECK(mapped.file_name == "execution_manager.jsonl");
    NX_CHECK(mapped.file.rotation.kind == logging::RotationSchedule::None);
    NX_CHECK(mapped.policy.initial_level == core::LogLevel::Debug);
    NX_CHECK(mapped.policy.worker_poll_interval_us == 2500U);
    NX_CHECK(mapped.file.max_file_size_bytes == 4096ULL);
    NX_CHECK(mapped.policy.spam_protection.max_messages_per_sec_per_shard == 25U);
    NX_CHECK(mapped.policy.spam_protection.enable_repeat_suppression);
    NX_CHECK(mapped.policy.spam_protection.bypass_min_level == core::LogLevel::Error);
    NX_CHECK(!mapped.throttle.enabled);

    {
        std::ofstream file(directory + "/logging.json", std::ios::binary | std::ios::trunc);
        file << R"({"flush_cpu_affinity":[0]})";
    }
    logging::Settings legacy{};
    NX_CHECK(exec::load_execution_manager_logging_settings(directory, legacy).has_value());
    NX_CHECK(legacy.diagnostics().empty());
    logging::FileLogDraft legacy_config{};
    NX_CHECK(exec::make_execution_manager_logger_config(legacy, directory, "suite-em",
                                                        core::LogLevel::Info,
                                                        nexigen::runtime::CpuSet{}, legacy_config)
                 .has_value());
    // @scenario exec/logging#Legacy affinity remains readable
    NX_CHECK(!legacy_config.worker_thread.has_requests());
    NX_CHECK(legacy_config.file_name == "execution_manager.jsonl");

    {
        std::ofstream file(directory + "/logging.json", std::ios::binary | std::ios::trunc);
        file << "{bad json";
    }
    logging::Settings invalid{};
    NX_CHECK(!exec::load_execution_manager_logging_settings(directory, invalid).has_value());

    logging::Settings absent{};
    NX_CHECK(exec::load_execution_manager_logging_settings("", absent).has_value());
    NX_CHECK(!absent.loaded());
    remove_tree(directory);
}

void test_environment_only_settings() {
    EnvGuard level_env{"NEXIGEN_LOG_LEVEL"};
    EnvGuard size_env{"NEXIGEN_LOG_MAX_FILE_SIZE_BYTES"};
    EnvGuard affinity_env{"NEXIGEN_LOG_CPU_AFFINITY"};
    level_env.clear();
    size_env.clear();
    affinity_env.clear();

    const int cpu = first_allowed_cpu();
    NX_CHECK(cpu >= 0);
    if (cpu < 0) {
        return;
    }
    const std::string affinity = std::to_string(cpu);
    level_env.set("debug");
    size_env.set("8192");
    affinity_env.set(affinity.c_str());

    logging::Settings settings{};
    NX_CHECK(exec::load_execution_manager_logging_settings("", settings).has_value());
    NX_CHECK(!settings.loaded());
    NX_CHECK(settings.options().initial_log_level() == core::LogLevel::Debug);
    NX_CHECK(settings.sinks().file().has_value());
    NX_CHECK(settings.sinks().file()->max_file_size_bytes == 8192ULL);
    NX_CHECK(settings.max_file_size_set());
    NX_CHECK(settings.diagnostics().empty()); // legacy affinity ignored

    const nexigen::runtime::CpuSet pool =
        nexigen::runtime::CpuSet::from_core_mask(1ULL << static_cast<std::uint32_t>(cpu));
    logging::FileLogDraft env_config{};
    NX_CHECK(exec::make_execution_manager_logger_config(
                 settings, "/tmp/opencode/env-em", "nexigen-exec",
                 settings.options().initial_log_level(), pool, env_config)
                 .has_value());
    // @scenario exec/logging#Environment-only operational fields apply
    NX_CHECK(env_config.policy.initial_level == core::LogLevel::Debug);
    NX_CHECK(env_config.file.max_file_size_bytes == 8192ULL);
    NX_CHECK(env_config.base_dir == "/tmp/opencode/env-em");
    NX_CHECK(env_config.file_name == "execution_manager.jsonl");
    NX_CHECK(env_config.file.rotation.kind == logging::RotationSchedule::None);
    NX_CHECK(env_config.worker_thread.cpus() == pool);

    const std::string env_directory = unique_dir("env_level");
    NX_CHECK(exec::init_execution_manager_logging(env_directory, settings,
                                                  settings.options().initial_log_level())
                 .has_value());
    exec::log_execution_manager(core::LogLevel::Debug, "env-debug");
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    const std::string env_log = read_text(env_directory + "/execution_manager.jsonl");
    // @scenario exec/logging#Environment level applies without a settings file
    NX_CHECK(contains(env_log, "env-debug"));
    exec::shutdown_execution_manager_logging();
    remove_tree(env_directory);

    level_env.clear();
    size_env.clear();
    affinity_env.clear();

    logging::Settings defaults{};
    NX_CHECK(exec::load_execution_manager_logging_settings("", defaults).has_value());
    NX_CHECK(!defaults.loaded());
    NX_CHECK(defaults.options().initial_log_level() == core::LogLevel::Info);
    NX_CHECK(!defaults.max_file_size_set());
    NX_CHECK(defaults.diagnostics().empty());
    logging::FileLogDraft default_config{};
    NX_CHECK(exec::make_execution_manager_logger_config(defaults, "/tmp/opencode/default-em", "",
                                                        defaults.options().initial_log_level(),
                                                        pool, default_config)
                 .has_value());
    // @scenario exec/logging#Missing settings file keeps execution_manager defaults
    NX_CHECK(default_config.file.max_file_size_bytes == 0ULL);
    NX_CHECK(!default_config.throttle.enabled);
    NX_CHECK(default_config.policy.spam_protection.max_messages_per_sec_per_shard == 100000U);
    NX_CHECK(default_config.file_name == "execution_manager.jsonl");
    NX_CHECK(default_config.worker_thread.cpus() == pool);
    NX_CHECK(default_config.app_name == "nexigen-exec");

    const std::string default_directory = unique_dir("default_level");
    NX_CHECK(exec::init_execution_manager_logging(default_directory, defaults,
                                                  defaults.options().initial_log_level())
                 .has_value());
    exec::log_execution_manager(core::LogLevel::Info, "default-info");
    exec::log_execution_manager(core::LogLevel::Debug, "default-debug");
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    const std::string default_log = read_text(default_directory + "/execution_manager.jsonl");
    // @scenario exec/logging#Missing settings fall through to info
    NX_CHECK(contains(default_log, "default-info"));
    NX_CHECK(!contains(default_log, "default-debug"));
    exec::shutdown_execution_manager_logging();
    remove_tree(default_directory);
}

// @scenario logging/config-api#In-repo callers migrate to worker_thread

void test_config_mapper() {
    const int cpu = first_allowed_cpu();
    NX_CHECK(cpu >= 0);
    if (cpu < 0) {
        return;
    }

    logging::Settings settings{};
    settings = settings.with_loaded(true);
    settings = settings.with_max_file_size_set(true);
    settings =
        settings.with_options(settings.options().with_initial_log_level(core::LogLevel::Warning));
    settings = settings.with_sinks(
        settings.sinks().with_file(logging::FileSinkSettings{"/tmp/opencode/em-source", 4096ULL}));
    settings = settings.with_options(
        settings.options().with_worker_poll_interval_us(2500U).with_spam_protection(
            settings.options()
                .spam_protection()
                .with_max_messages_per_sec_per_shard(25U)
                .with_enable_repeat_suppression(true)
                .with_bypass_min_level(core::LogLevel::Error)));

    const nexigen::runtime::CpuSet pool =
        nexigen::runtime::CpuSet::from_core_mask(1ULL << static_cast<std::uint32_t>(cpu));

    logging::FileLogDraft config{};
    NX_CHECK(exec::make_execution_manager_logger_config(settings, "/tmp/opencode/em-config",
                                                        "suite-em", core::LogLevel::Debug, pool,
                                                        config)
                 .has_value());
    NX_CHECK(config.app_name == "suite-em");
    NX_CHECK(config.base_dir == "/tmp/opencode/em-config");
    NX_CHECK(config.file_name == "execution_manager.jsonl");
    NX_CHECK(config.file.rotation.kind == logging::RotationSchedule::None);
    NX_CHECK(config.policy.initial_level == core::LogLevel::Debug);
    NX_CHECK(config.worker_thread.cpus() == pool);
    NX_CHECK(config.policy.worker_poll_interval_us == 2500U);
    NX_CHECK(config.policy.spam_protection.max_messages_per_sec_per_shard == 25U);
    NX_CHECK(config.policy.spam_protection.enable_repeat_suppression);
    NX_CHECK(config.policy.spam_protection.bypass_min_level == core::LogLevel::Error);
    NX_CHECK(config.file.max_file_size_bytes == 4096ULL);
    // @scenario exec/logging#Anti-spam settings do not become a file throttle
    NX_CHECK(!config.throttle.enabled);

    // An absent presence flag keeps the execution_manager unlimited default.
    logging::Settings absent = settings;
    absent = absent.with_max_file_size_set(false);
    NX_CHECK(exec::make_execution_manager_logger_config(absent, "/tmp/opencode/em-config", "",
                                                        core::LogLevel::Info, pool, config)
                 .has_value());
    NX_CHECK(config.file.max_file_size_bytes == 0ULL);
    // @scenario exec/app-suite#ExecutionManager name is optional
    NX_CHECK(config.app_name == "nexigen-exec");

    // An explicit zero is applied as unlimited through its presence flag.
    logging::Settings zero = settings;
    zero = zero.with_max_file_size_set(true);
    {
        auto file = *zero.sinks().file();
        file.max_file_size_bytes = 0ULL;
        zero = zero.with_sinks(zero.sinks().with_file(std::move(file)));
    }
    NX_CHECK(exec::make_execution_manager_logger_config(zero, "/tmp/opencode/em-config", "suite-em",
                                                        core::LogLevel::Info, pool, config)
                 .has_value());
    NX_CHECK(config.file.max_file_size_bytes == 0ULL);
}

void test_settings_diagnostic_warnings() {
    exec::shutdown_execution_manager_logging();

    logging::Settings settings{};
    settings = settings.with_diagnostics(
        {core::SettingsDiagnostic{core::SettingsSource::Local, "max_file_size_bytes",
                                  "expected a non-negative integer"},
         core::SettingsDiagnostic{core::SettingsSource::Environment, "initial_log_level",
                                  "expected a known log level"}});
    const core::Status failed = std::unexpected(core::ErrorCode::InvalidArgument);

    const std::string text =
        capture_stderr([&] { exec::warn_logging_settings_diagnostics(settings, failed); });
    NX_CHECK(contains(text, "event=logging_settings_invalid"));
    NX_CHECK(contains(text, "source=local"));
    NX_CHECK(contains(text, "field=max_file_size_bytes"));
    NX_CHECK(contains(text, "source=environment"));
    NX_CHECK(contains(text, "field=initial_log_level"));
    NX_CHECK(contains(text, "expected a known log level"));

    // A failure with no diagnostics still emits one fallback warning.
    logging::Settings empty{};
    const std::string fallback =
        capture_stderr([&] { exec::warn_logging_settings_diagnostics(empty, failed); });
    NX_CHECK(contains(fallback, "event=logging_settings_invalid"));
    NX_CHECK(contains(fallback, "detail=using best-effort settings"));

    // A successful load is silent.
    const std::string quiet =
        capture_stderr([&] { exec::warn_logging_settings_diagnostics(settings, core::Status{}); });
    NX_CHECK(quiet.empty());
}

void test_fallback_directory() {
    exec::shutdown_execution_manager_logging();
    const std::string directory = unique_dir("fallback");
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    char previous[4096]{};
    NX_CHECK(::getcwd(previous, sizeof(previous)) != nullptr);
    NX_CHECK(::chdir(directory.c_str()) == 0);
    const logging::Settings settings{};
    NX_CHECK(exec::init_execution_manager_logging("/proc/nexigen_exec_log_denied", settings,
                                                  core::LogLevel::Info)
                 .has_value());
    NX_CHECK(exec::execution_manager_logging_path() ==
             directory + "/.nexigen-exec/execution_manager.jsonl");
    exec::log_execution_manager(core::LogLevel::Info, "fallback-event");
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    NX_CHECK(contains(read_text(directory + "/.nexigen-exec/execution_manager.jsonl"),
                      "fallback-event"));
    exec::shutdown_execution_manager_logging();
    NX_CHECK(::chdir(previous) == 0);
    remove_tree(directory);
}

void test_affinity_and_logger_mask() {
    const int cpu = first_allowed_cpu();
    NX_CHECK(cpu >= 0);
    if (cpu < 0 || cpu >= 64) {
        return;
    }
    const std::uint32_t core = static_cast<std::uint32_t>(cpu);
    const std::array<std::uint32_t, 1> requested{core};
    NX_CHECK(exec::apply_execution_manager_affinity(requested).has_value());
    cpu_set_t mask;
    CPU_ZERO(&mask);
    NX_CHECK(::sched_getaffinity(0, sizeof(mask), &mask) == 0);
    NX_CHECK(cpu_is_set(cpu, mask));
    NX_CHECK(CPU_COUNT(&mask) == 1);
    const std::array<std::uint32_t, 1> invalid{99999};
    NX_CHECK(!exec::apply_execution_manager_affinity(invalid).has_value());
    NX_CHECK(exec::reset_execution_manager_affinity().has_value());

    const std::string directory = unique_dir("mask");
    const logging::Settings settings{};
    const nexigen::runtime::CpuSet pool = nexigen::runtime::CpuSet::from_core_mask(1ULL << core);
    NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info, pool)
                 .has_value());
    // @scenario exec/logging#Logger worker is pinned
    NX_CHECK(exec::execution_manager_logging_writer_mask() == (1ULL << core));
    exec::shutdown_execution_manager_logging();
    remove_tree(directory);
}

/// @brief Metadata records the pool, and that recorded pool places the logger.
void test_suite_metadata_background_pool() {
    const int cpu = first_allowed_cpu();
    NX_CHECK(cpu >= 0);
    if (cpu < 0) {
        return;
    }
    exec::SuiteMetadata metadata{};
    metadata.suite_id = "meta";
    metadata.run_id = "run-meta";
    metadata.run_dir = "/tmp/opencode";
    metadata.artifacts_path = "/tmp/opencode";
    metadata.background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(1ULL << cpu);
    NX_CHECK(metadata.execution_manager_control_thread.set_name("em-control").has_value());
    nexigen::runtime::CpuSet wide_cpus{};
    NX_CHECK(wide_cpus.add(64).has_value());
    metadata.execution_manager_control_thread.set_cpus(wide_cpus);

    nlohmann::json document;
    exec::to_json(document, metadata);
    exec::SuiteMetadata parsed{};
    exec::from_json(document, parsed);
    NX_CHECK(parsed.background_cpu_affinity == metadata.background_cpu_affinity);
    NX_CHECK(parsed.execution_manager_control_thread.name() == "em-control");
    NX_CHECK(parsed.execution_manager_control_thread.cpus().contains(64U));

    // `--suite-dir` feeds exactly this recorded set into the logger target.
    const std::string directory = unique_dir("metadata-pool");
    const logging::Settings settings{};
    NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info,
                                                  parsed.background_cpu_affinity)
                 .has_value());
    // @scenario exec/logging#Suite directory reproduces affinity
    NX_CHECK(exec::execution_manager_logging_writer_mask() == (1ULL << cpu));
    exec::shutdown_execution_manager_logging();
    remove_tree(directory);
}

void test_legacy_metadata_affinity_impl() {
    const std::uint64_t inherited = self_affinity_mask();
    nlohmann::json document;
    document["suite_id"] = "legacy";
    document["execution_manager_control_cpus"] = nlohmann::json::array({0U, 1U});
    document["execution_manager_logger_cpus"] = nlohmann::json::array({2U});
    exec::SuiteMetadata metadata{};
    exec::from_json(document, metadata);
    NX_CHECK(metadata.execution_manager_control_thread.cpus().contains(0U));
    NX_CHECK(metadata.execution_manager_control_thread.cpus().contains(1U));
    NX_CHECK(metadata.execution_manager_control_thread.apply_mode() ==
             nexigen::runtime::ThreadApplyMode::BestEffort);
    NX_CHECK(metadata.execution_manager_logger_thread.cpus().contains(2U));
    NX_CHECK(metadata.background_cpu_affinity.empty());

    const std::string directory = unique_dir("legacy_meta");
    const logging::Settings settings{};
    NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info,
                                                  metadata.background_cpu_affinity)
                 .has_value());
    // @scenario exec/logging#Legacy suite metadata remains readable
    NX_CHECK(exec::execution_manager_logging_writer_mask() == inherited);
    exec::shutdown_execution_manager_logging();
    remove_tree(directory);
}

void test_missing_metadata_affinity_impl() {
    const std::uint64_t inherited = self_affinity_mask();
    const nlohmann::json document{{"suite_id", "plain"}};
    exec::SuiteMetadata metadata{};
    exec::from_json(document, metadata);
    NX_CHECK(metadata.execution_manager_control_thread.cpus().empty());
    NX_CHECK(metadata.execution_manager_logger_thread.cpus().empty());
    NX_CHECK(metadata.background_cpu_affinity.empty());
    nexigen::runtime::ThreadApplyReport report{};
    NX_CHECK(exec::apply_execution_manager_thread_spec(metadata.execution_manager_control_thread,
                                                       report, "empty")
                 .has_value());
    NX_CHECK(report.requested() == 0U);
    NX_CHECK(self_affinity_mask() == inherited);

    const std::string directory = unique_dir("missing_meta");
    const logging::Settings settings{};
    NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info,
                                                  metadata.background_cpu_affinity)
                 .has_value());
    // @scenario exec/logging#Missing execution_manager lists mean no pinning
    NX_CHECK(exec::execution_manager_logging_writer_mask() == inherited);
    exec::shutdown_execution_manager_logging();
    remove_tree(directory);
}

void test_empty_lists_no_pinning_impl() {
    const std::uint64_t inherited = self_affinity_mask();
    nexigen::runtime::ThreadSpec empty{};
    empty.set_cpus(nexigen::runtime::CpuSet{});
    nexigen::runtime::ThreadApplyReport report{};
    NX_CHECK(exec::apply_execution_manager_thread_spec(empty, report, "empty").has_value());
    NX_CHECK(report.requested() == 0U);
    NX_CHECK(self_affinity_mask() == inherited);

    const std::string directory = unique_dir("empty_lists");
    const logging::Settings settings{};
    NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info)
                 .has_value());
    // @scenario exec/logging#Empty lists mean no pinning
    NX_CHECK(exec::execution_manager_logging_writer_mask() == inherited);
    exec::shutdown_execution_manager_logging();
    remove_tree(directory);
}

void test_inherited_logger_affinity_impl() {
    const std::uint64_t inherited = self_affinity_mask();
    const std::string directory = unique_dir("inherited_affinity");
    const logging::Settings settings{};
    NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info)
                 .has_value());
    // @scenario exec/logging#Logger falls back to global affinity
    NX_CHECK(exec::execution_manager_logging_writer_mask() == inherited);
    exec::shutdown_execution_manager_logging();
    remove_tree(directory);
}

void test_fork_safe_lifecycle_impl() {
    exec::shutdown_execution_manager_logging();
    const std::string directory = unique_dir("fork_safe");
    const logging::Settings settings{};
    NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info)
                 .has_value());
    exec::log_execution_manager(core::LogLevel::Info, "before-restart");
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    exec::suspend_execution_manager_logging();
    // @scenario exec/logging#Restart does not inherit a logger thread
    NX_CHECK(!exec::execution_manager_logging_active());
    NX_CHECK(exec::execution_manager_logging_path().empty());
    const pid_t child = ::fork();
    NX_CHECK(child >= 0);
    if (child == 0) {
        _exit(exec::execution_manager_logging_active() ? 1 : 0);
    }
    if (child > 0) {
        int status = 0;
        NX_CHECK(::waitpid(child, &status, 0) == child);
        NX_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
        NX_CHECK(exec::resume_execution_manager_logging().has_value());
        NX_CHECK(exec::execution_manager_logging_active());
        exec::log_execution_manager(core::LogLevel::Info, "after-restart");
        NX_CHECK(exec::flush_execution_manager_logging().has_value());
        const std::string text = read_text(directory + "/execution_manager.jsonl");
        NX_CHECK(contains(text, "before-restart"));
        NX_CHECK(contains(text, "after-restart"));
    }
    exec::shutdown_execution_manager_logging();
    remove_tree(directory);
}

void test_state_write_warning() {
    exec::shutdown_execution_manager_logging();
    const std::string directory = unique_dir("writefail");
    std::error_code error;
    std::filesystem::create_directories(directory + "/state.json", error);
    const logging::Settings settings{};
    NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info)
                 .has_value());
    nlohmann::json document;
    document["state"] = "running";
    const core::Status written = exec::write_json_file(directory + "/state.json", document);
    NX_CHECK(!written.has_value());
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    const std::string text = read_text(directory + "/execution_manager.jsonl");
    NX_CHECK(contains(text, "json_write_failed"));
    NX_CHECK(contains(text, "state.json"));
    exec::shutdown_execution_manager_logging();
    remove_tree(directory);
}

void test_instance_exit_write_warning_and_quiet_impl() {
    exec::shutdown_execution_manager_logging();
    const std::string directory = unique_dir("exit_write");
    const logging::Settings settings{};
    NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info)
                 .has_value());
    const nlohmann::json document{{"state", "running"}};
    NX_CHECK(exec::write_json_file(directory + "/ok-state.json", document).has_value());
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    const std::string quiet = read_text(directory + "/execution_manager.jsonl");
    // @scenario exec/logging#Successful writes stay quiet
    NX_CHECK(!contains(quiet, "json_write_failed"));
    NX_CHECK(!contains(quiet, "ok-state.json"));

    std::error_code error;
    std::filesystem::create_directories(directory + "/exit.json", error);
    exec::ExitMetadata metadata{};
    NX_CHECK(!exec::write_exit_json(directory, metadata).has_value());
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    const std::string text = read_text(directory + "/execution_manager.jsonl");
    // @scenario exec/logging#Failed instance exit write is recorded
    NX_CHECK(contains(text, "event=json_write_failed"));
    NX_CHECK(contains(text, "exit.json"));
    NX_CHECK(contains(text, "\"level\":\"warning\""));
    exec::shutdown_execution_manager_logging();
    remove_tree(directory);
}

void test_inactive_and_invalid_config() {
    exec::shutdown_execution_manager_logging();
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    exec::log_execution_manager(core::LogLevel::Info, "inactive");
    exec::warn_execution_manager("inactive-warning");
    NX_CHECK(exec::execution_manager_logging_path().empty());
    NX_CHECK(exec::execution_manager_logging_writer_mask() == 0);
    NX_CHECK(!exec::resume_execution_manager_logging().has_value());

    const std::array<std::uint32_t, 1> invalid{99999};
    NX_CHECK(!exec::apply_execution_manager_affinity(invalid).has_value());
    const int cpu = first_allowed_cpu();
    if (cpu >= 0) {
        const std::array<std::uint32_t, 2> duplicate{static_cast<std::uint32_t>(cpu),
                                                     static_cast<std::uint32_t>(cpu)};
        NX_CHECK(!exec::apply_execution_manager_affinity(duplicate).has_value());
    }

    const std::string directory = unique_dir("invalid_config");
    logging::Settings settings{};
    settings = settings.with_loaded(true);
    NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info)
                 .has_value());
    exec::shutdown_execution_manager_logging();

    if (cpu >= 0) {
        const nexigen::runtime::CpuSet pool = nexigen::runtime::CpuSet::from_core_mask(1ULL << cpu);
        NX_CHECK(
            exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info, pool)
                .has_value());
        NX_CHECK(exec::execution_manager_logging_writer_mask() == (1ULL << cpu));
        exec::shutdown_execution_manager_logging();
    }
    remove_tree(directory);
}

void test_thread_spec_report_diagnostics() {
    // describe_thread_apply_report renders masks to attribute labels, no
    // syscalls required: build a report from JSON and check the labels.
    {
        nlohmann::json j = nlohmann::json{
            {"requested", 7U},
            {"applied", 3U},
            {"failed", 4U},
            {"rollback_failed", 0U},
            {"first_error", "SystemError"},
        };
        nexigen::runtime::ThreadApplyReport report{};
        nexigen::runtime::from_json(j, report);
        const std::string text = exec::describe_thread_apply_report(report);
        NX_CHECK(contains(text, "requested=name,affinity,scheduler"));
        NX_CHECK(contains(text, "applied=name,affinity"));
        NX_CHECK(contains(text, "failed=scheduler"));
        NX_CHECK(contains(text, "first_error=SystemError"));
    }

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    // BestEffort: name + affinity apply, scheduler fails; the report reflects the
    // partial application and the diagnostic names the scheduler attribute.
    {
        using nexigen::core::fault_injection::FaultPoint;
        const int cpu = first_allowed_cpu();
        if (cpu >= 0 && cpu < 64) {
            nexigen::runtime::ThreadSpec spec{};
            spec.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL << cpu));
            NX_CHECK(spec.set_name("rt-diag").has_value());
            NX_CHECK(spec.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 1).has_value());
            const auto hook = [](FaultPoint point) noexcept {
                return point == FaultPoint::Thread_set_scheduler;
            };
            nexigen::core::fault_injection::set_fault_hook(hook);
            nexigen::runtime::ThreadApplyReport report{};
            core::Status status{};
            std::jthread worker(
                [&] { status = exec::apply_execution_manager_thread_spec(spec, report, "test"); });
            worker.join();
            nexigen::core::fault_injection::set_fault_hook(nullptr);
            NX_CHECK(!status.has_value());
            // @scenario exec/logging#Kernel rejection is ignored
            NX_CHECK(report.applied() == (nexigen::runtime::ThreadApplyReport::name_mask |
                                          nexigen::runtime::ThreadApplyReport::affinity_mask));
            NX_CHECK(report.failed() == nexigen::runtime::ThreadApplyReport::scheduler_mask);
            NX_CHECK(report.first_error() == core::ErrorCode::SystemError);
            const std::string text = exec::describe_thread_apply_report(report);
            // @scenario exec/logging#Scheduler rejection is reported by attribute
            NX_CHECK(contains(text, "failed=scheduler"));
            NX_CHECK(!contains(text, "failed=name,affinity"));
            NX_CHECK(!contains(text, "cpus"));
            // @scenario exec/logging#Partial application is reported accurately
            NX_CHECK(contains(text, "applied=name,affinity"));
            NX_CHECK(!contains(text, "unpinned"));
            NX_CHECK(!contains(text, "invalid cpus"));
        }
    }
#endif
}

/// Initialization failure paths: invalid background pool, an unwritable primary
/// directory, a totally unavailable fallback, and a missing current directory.
void test_initialization_failures() {
    exec::shutdown_execution_manager_logging();
    const logging::Settings settings{};

    // An offline pool disables placement but must not fail logging.
    {
        const std::string directory = unique_dir("offline_pool");
        const std::uint64_t inherited = self_affinity_mask();
        const std::array<std::uint32_t, 1> offline_cpus{1000U};
        const nexigen::runtime::CpuSet offline = *nexigen::runtime::CpuSet::from_cpus(offline_cpus);
        core::Status initialized{};
        const std::string warning = capture_stderr([&] {
            initialized = exec::init_execution_manager_logging(directory, settings,
                                                               core::LogLevel::Info, offline);
        });
        NX_CHECK(initialized.has_value());
        NX_CHECK(contains(warning, "logger background CPU set is invalid; affinity disabled"));
        NX_CHECK(!exec::execution_manager_logging_path().empty());
        // @scenario exec/logging#Invalid logger CPU is ignored
        NX_CHECK(exec::execution_manager_logging_writer_mask() == inherited);
        exec::shutdown_execution_manager_logging();
        remove_tree(directory);
    }

    // A primary directory we cannot write to falls back to the working tree.
    {
        const std::string directory = unique_dir("unwritable_primary");
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        std::filesystem::permissions(
            directory, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec,
            std::filesystem::perm_options::replace, error);
        char previous[4096]{};
        NX_CHECK(::getcwd(previous, sizeof(previous)) != nullptr);
        const std::string work = unique_dir("unwritable_cwd");
        std::filesystem::create_directories(work, error);
        NX_CHECK(::chdir(work.c_str()) == 0);
        NX_CHECK(exec::init_execution_manager_logging(directory, settings, core::LogLevel::Info)
                     .has_value());
        NX_CHECK(exec::execution_manager_logging_path() ==
                 work + "/.nexigen-exec/execution_manager.jsonl");
        exec::shutdown_execution_manager_logging();
        NX_CHECK(::chdir(previous) == 0);
        remove_tree(work);
        std::filesystem::permissions(directory, std::filesystem::perms::owner_all,
                                     std::filesystem::perm_options::replace, error);
        remove_tree(directory);
    }

    // Both the primary directory and the working-tree fallback unavailable:
    // logging degrades to stderr instead of failing the caller.
    {
        const std::string directory = unique_dir("read_only_cwd");
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        std::filesystem::permissions(
            directory, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec,
            std::filesystem::perm_options::replace, error);
        char previous[4096]{};
        NX_CHECK(::getcwd(previous, sizeof(previous)) != nullptr);
        NX_CHECK(::chdir(directory.c_str()) == 0);
        const auto status = exec::init_execution_manager_logging("/proc/nexigen_exec_log_denied",
                                                                 settings, core::LogLevel::Info);
        NX_CHECK(!status.has_value());
        NX_CHECK(exec::execution_manager_logging_path().empty());
        exec::shutdown_execution_manager_logging();
        NX_CHECK(::chdir(previous) == 0);
        std::filesystem::permissions(directory, std::filesystem::perms::owner_all,
                                     std::filesystem::perm_options::replace, error);
        remove_tree(directory);
    }

    // getcwd() fails when the current directory has been removed; the fallback
    // directory is then the fixed /tmp location.
    {
        const std::string directory = unique_dir("vanished_cwd");
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        char previous[4096]{};
        NX_CHECK(::getcwd(previous, sizeof(previous)) != nullptr);
        NX_CHECK(::chdir(directory.c_str()) == 0);
        NX_CHECK(::rmdir(directory.c_str()) == 0);
        NX_CHECK(exec::init_execution_manager_logging("/proc/nexigen_exec_log_denied", settings,
                                                      core::LogLevel::Info)
                     .has_value());
        NX_CHECK(exec::execution_manager_logging_path() ==
                 "/tmp/.nexigen-exec/execution_manager.jsonl");
        exec::shutdown_execution_manager_logging();
        NX_CHECK(::chdir(previous) == 0);
        remove_tree("/tmp/.nexigen-exec");
    }
}

/// Thread-spec and affinity edge inputs: empty affinity, and a Required mode
/// naming an offline CPU.
void test_thread_spec_edges() {
    NX_CHECK(exec::apply_execution_manager_affinity(std::span<const std::uint32_t>{}).has_value());

    const std::uint64_t inherited = self_affinity_mask();
    const std::array<std::uint32_t, 1> offline_cpus{1000U};
    const nexigen::runtime::CpuSet offline = *nexigen::runtime::CpuSet::from_cpus(offline_cpus);
    nexigen::runtime::ThreadSpec required{};
    required.set_cpus(offline);
    required.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    nexigen::runtime::ThreadApplyReport report{};
    NX_CHECK(!exec::apply_execution_manager_thread_spec(required, report, "edge").has_value());

    nexigen::runtime::ThreadSpec best_effort{};
    best_effort.set_cpus(offline);
    best_effort.set_apply_mode(nexigen::runtime::ThreadApplyMode::BestEffort);
    nexigen::runtime::ThreadApplyReport best_effort_report{};
    core::Status best_effort_status{};
    const std::string warning = capture_stderr([&] {
        best_effort_status =
            exec::apply_execution_manager_thread_spec(best_effort, best_effort_report, "edge");
    });
    // @scenario exec/logging#Invalid control CPU is ignored
    NX_CHECK(best_effort_status.has_value());
    NX_CHECK(contains(warning, "execution_manager control CPU set is invalid; affinity disabled"));
    NX_CHECK(best_effort_report.requested() == 0U);
    NX_CHECK(self_affinity_mask() == inherited);
}

} // namespace

void test_append_only_reinit() {
    std::thread(&test_append_only_reinit_impl).join();
}
void test_application_logs_stay_separate() {
    std::thread(&test_application_logs_stay_separate_impl).join();
}
void test_empty_lists_no_pinning() {
    std::thread(&test_empty_lists_no_pinning_impl).join();
}
void test_fork_safe_lifecycle() {
    std::thread(&test_fork_safe_lifecycle_impl).join();
}
void test_inherited_logger_affinity() {
    std::thread(&test_inherited_logger_affinity_impl).join();
}
void test_instance_exit_write_warning_and_quiet() {
    std::thread(&test_instance_exit_write_warning_and_quiet_impl).join();
}
void test_legacy_metadata_affinity() {
    std::thread(&test_legacy_metadata_affinity_impl).join();
}
void test_missing_metadata_affinity() {
    std::thread(&test_missing_metadata_affinity_impl).join();
}

int main() {
    run_suite("init_level_file", test_init_level_and_file);
    run_suite("reinit", test_reinit);
    run_suite("settings_loader", test_settings_loader);
    run_suite("environment_only", test_environment_only_settings);
    run_suite("config_mapper", test_config_mapper);
    run_suite("diagnostic_warnings", test_settings_diagnostic_warnings);
    run_suite("fallback_directory", test_fallback_directory);
    run_suite("affinity_logger_mask", test_affinity_and_logger_mask);
    run_suite("metadata_background_pool", test_suite_metadata_background_pool);
    run_suite("state_write_warning", test_state_write_warning);
    run_suite("inactive_invalid_config", test_inactive_and_invalid_config);
    run_suite("thread_spec_report", test_thread_spec_report_diagnostics);
    run_suite("initialization_failures", test_initialization_failures);
    run_suite("append_only", test_append_only_reinit);
    run_suite("application_logs_separate", test_application_logs_stay_separate);
    run_suite("legacy_metadata_affinity", test_legacy_metadata_affinity);
    run_suite("missing_metadata_affinity", test_missing_metadata_affinity);
    run_suite("empty_lists_no_pinning", test_empty_lists_no_pinning);
    run_suite("inherited_logger_affinity", test_inherited_logger_affinity);
    run_suite("fork_safe_lifecycle", test_fork_safe_lifecycle);
    run_suite("exit_write_warning_quiet", test_instance_exit_write_warning_and_quiet);
    run_suite("thread_spec_edges", test_thread_spec_edges);

    std::printf("total: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
