// nexigen::observe — nexigen-observe executable entry point.
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

#include <nexigen/core/result.hpp>
#include <nexigen/observe/host_collector.hpp>
#include <nexigen/observe/http_server.hpp>
#include <nexigen/observe/live_collector.hpp>
#include <nexigen/observe/live_model.hpp>
#include <nexigen/observe/observe_config.hpp>
#include <nexigen/observe/observe_log.hpp>
#include <nexigen/observe/observe_placement.hpp>
#include <nexigen/observe/observe_security.hpp>
#include <nexigen/observe/snapshot_builder.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/worker_thread.hpp>

namespace core = nexigen::core;
namespace runtime = nexigen::runtime;

namespace {

volatile std::sig_atomic_t g_signal = 0;

void handle_signal(int) {
    g_signal = 1;
}

void print_usage() {
    std::printf(
        "Usage: nexigen-observe [options]\n\n"
        "Read-only observability console (live, offline, snapshot).\n"
        "  --config <path>              strict JSON configuration\n"
        "  --listen <host:port>         listen address (default 127.0.0.1:8090)\n"
        "  --auth-token-file <path>     bearer token file (overrides NEXIGEN_OBSERVE_TOKEN)\n"
        "  --tls-cert <path>            TLS certificate (requires --tls-key)\n"
        "  --tls-key <path>             TLS private key\n"
        "  --run-dir <path>             monitored run directory (read-only)\n"
        "  --session <path>             monitored session path (read-only)\n"
        "  --snapshot-json              headless JSON snapshot to stdout\n"
        "  --snapshot-out <path>        explicit snapshot output file\n"
        "  --sample-interval-ms <n>     live sample interval (100..60000)\n"
        "  --live-window-minutes <n>    live ring window (1..1440)\n"
        "  --max-series <n>             bounded series budget (1..1024)\n"
        "  --log-dir <path>             own log directory (default ./logs/observe)\n"
        "  --log-level <level>          verbose|debug|info|warning|error|fatal\n"
        "  --log-max-file-size-bytes <n> own log segment size\n"
        "  --log-max-files <n>          own log retained file count (0 = unlimited)\n"
        "  --log-max-total-bytes <n>    own log retained total bytes (0 = unlimited)\n"
        "  --offline                    durable artifacts only; no COM node or shm attach\n"
        "  --help                       show this help\n");
}

bool preflight_role(const runtime::ThreadSpec& spec, std::string_view role, std::string& warning,
                    std::string& error) {
    if (!spec.has_requests() && !spec.scheduler_configured()) {
        return true;
    }
    if (runtime::probe_thread_spec(spec)) {
        return true;
    }
    if (spec.apply_mode() == runtime::ThreadApplyMode::Required) {
        error = "required thread placement failed for role " + std::string(role);
        return false;
    }
    warning = "best-effort placement failure for role " + std::string(role);
    return true;
}

struct CollectorBody {
    nexigen::observe::LiveCollector* collector;
    core::Status on_start() noexcept { return collector->on_start(); }
    void run(std::stop_token stop) noexcept { collector->run(stop); }
};

struct HttpBody {
    nexigen::observe::ObserveHttpServer* server;
    core::Status on_start() noexcept { return {}; }
    void run(std::stop_token stop) noexcept { server->run(stop); }
};

int fail_boot(const std::string& event, const std::string& detail, const std::string& secret) {
    nexigen::observe::emit_boot_diagnostic(event, nexigen::observe::redact_secret(detail, secret));
    return 1;
}

int run_snapshot_mode(const nexigen::observe::ObserveConfig& config) {
    std::string error;
    if (!nexigen::observe::validate_snapshot_output_path(config, config.snapshot_out, error)
             .has_value()) {
        return fail_boot("snapshot_failed", error, config.auth_token);
    }
    std::string json;
    if (!nexigen::observe::build_snapshot_json(config, json, error).has_value()) {
        return fail_boot("snapshot_failed", error, config.auth_token);
    }
    if (config.snapshot_out.empty()) {
        std::cout.write(json.data(), static_cast<std::streamsize>(json.size()));
        std::cout.flush();
        return 0;
    }
    if (!nexigen::observe::write_snapshot_output(config, json, error).has_value()) {
        return fail_boot("snapshot_failed", error, config.auth_token);
    }
    return 0;
}

int validate_runtime_policy(const nexigen::observe::ObserveConfig& config) {
    if (config.mode != nexigen::observe::ObserveRunMode::Live) {
        return 0;
    }
    std::string error;
    if (!nexigen::observe::validate_rt_cgroup(config, "/proc", "/sys/fs/cgroup", error)
             .has_value()) {
        return fail_boot("startup_failed", error, config.auth_token);
    }
    if (!nexigen::observe::audit_inherited_cgroup(config, "/proc", "/sys/fs/cgroup", error)
             .has_value()) {
        return fail_boot("startup_failed", error, config.auth_token);
    }
    return 0;
}

void prepare_model_context(const nexigen::observe::ObserveConfig& config,
                           nexigen::observe::LiveModel& model) {
    const char* env_run = std::getenv("NEXIGEN_RUN_ID");
    const std::string env_run_id = env_run == nullptr ? std::string{} : std::string(env_run);
    model.configure_context(env_run_id, "", config.run_dir, config.session_path,
                            std::string(nexigen::observe::to_string(config.mode)));
    if (config.mode == nexigen::observe::ObserveRunMode::Live) {
        return;
    }
    nexigen::observe::HostCollector collector{};
    const std::uint64_t now = nexigen::observe::observe_mono_now_ns();
    model.ingest_host(collector.collect(now), now);
    model.refresh(now);
}

bool preflight_worker_roles(const nexigen::observe::ObserveConfig& config, std::string& warning,
                            std::string& error) {
    return preflight_role(config.threads.collector, "collector", warning, error) &&
           preflight_role(config.threads.http, "http", warning, error);
}

template <class Body>
bool start_http_worker(const nexigen::observe::ObserveConfig& config,
                       nexigen::observe::ObserveHttpServer& server,
                       runtime::WorkerThread<Body>& worker) {
    return worker.start(config.threads.http, Body{&server}).has_value();
}

int run_server_mode(const nexigen::observe::ObserveConfig& config) {
    using namespace nexigen::observe;
    if (const int policy = validate_runtime_policy(config); policy != 0) {
        return policy;
    }
    std::string error;
    std::string main_warning;
    if (!apply_main_thread_spec(config, main_warning, error).has_value()) {
        return fail_boot("placement_failed", error, config.auth_token);
    }
    ObserveLog log;
    if (!log.initialize(config.logging, config.threads, config.run_dir, config.session_path, true,
                        error)
             .has_value()) {
        return fail_boot("log_init_failed", error, config.auth_token);
    }
    if (!main_warning.empty()) {
        log.log(ObserveRole::Main, core::LogLevel::Warning, __LINE__, main_warning);
    }
    log.logf(ObserveRole::Main, core::LogLevel::Info, __LINE__,
             "OBS-BOOT event=starting mode={} listen={}", to_string(config.mode),
             std::string_view(config.listen_endpoint()));
    const bool live = config.mode == ObserveRunMode::Live;
    LiveModel model(config);
    prepare_model_context(config, model);
    if (!apply_resource_limits(config, error).has_value()) {
        static_cast<void>(log.shutdown());
        return fail_boot("resource_limit_failed", error, config.auth_token);
    }
    std::string role_warning;
    if (!preflight_worker_roles(config, role_warning, error)) {
        static_cast<void>(log.shutdown());
        return fail_boot("placement_failed", error, config.auth_token);
    }
    if (!role_warning.empty()) {
        log.log(ObserveRole::Main, core::LogLevel::Warning, __LINE__, role_warning);
    }
    ObserveHttpServer server(config, model, log);
    if (!server.bind_listener(error).has_value()) {
        static_cast<void>(log.shutdown());
        return fail_boot("bind_failed", error, config.auth_token);
    }
    runtime::WorkerThread<CollectorBody> collector_worker;
    std::unique_ptr<LiveCollector> collector;
    if (live) {
        collector = std::make_unique<LiveCollector>(config, model, log, model.run_id());
        if (!collector_worker.start(config.threads.collector, CollectorBody{collector.get()})
                 .has_value()) {
            server.close();
            static_cast<void>(log.shutdown());
            return fail_boot("placement_failed", "collector thread start failed",
                             config.auth_token);
        }
    }
    runtime::WorkerThread<HttpBody> http_worker;
    if (!start_http_worker<HttpBody>(config, server, http_worker)) {
        collector_worker.stop();
        server.close();
        static_cast<void>(log.shutdown());
        return fail_boot("placement_failed", "http thread start failed", config.auth_token);
    }
    model.set_ready(true);
    log.logf(ObserveRole::Main, core::LogLevel::Info, __LINE__,
             "OBS-BOOT event=ready port={} mode={}", server.bound_port(), to_string(config.mode));
    g_signal = 0;
    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);
    while (g_signal == 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    model.set_ready(false);
    collector_worker.stop();
    server.request_stop();
    http_worker.stop();
    server.close();
    const core::Status flushed = log.shutdown();
    log.log(ObserveRole::Main, core::LogLevel::Info, __LINE__, "OBS-BOOT event=stopped");
    return flushed ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    using namespace nexigen::observe;
    ObserveConfig config{};
    std::string error;
    if (!parse_cli(argc, argv, config, error).has_value()) {
        return fail_boot("startup_failed", error, config.auth_token);
    }
    if (config.help) {
        print_usage();
        return 0;
    }
    if (!config.validate().has_value()) {
        return fail_boot("startup_failed", config.validation_error(), config.auth_token);
    }
    if (!validate_tls_pair(config.tls_cert, config.tls_key, error).has_value()) {
        return fail_boot("startup_failed", error, config.auth_token);
    }
    if (config.snapshot_json || !config.snapshot_out.empty()) {
        return run_snapshot_mode(config);
    }
    return run_server_mode(config);
}
