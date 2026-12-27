// nexigen-chronod — the platform time-base daemon (change
// add-time-base-service; spec chrono/time-base, chrono/chronod-observability).
//
// Forms the single monotonic scale: it samples CLOCK_MONOTONIC_RAW, publishes
// the canonical and (when validated) TSC domain rows into a POSIX shared-memory
// block under a seqlock, appends every change to the history stream, and
// refreshes the heartbeat once per interval. It is deliberately built on
// nexigen::chrono directly, never on app::TelemetryCore, because applications
// depend on this daemon and must not be part of its bootstrap. The observability
// contour is wired directly on the low-level logging/metrics/spool adapters.
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <nexigen/chrono/boot_identity.hpp>
#include <nexigen/chrono/daemon_runtime.hpp>
#include <nexigen/chrono/detail/deadline.hpp>
#include <nexigen/chrono/json_file_sink_config.hpp>
#include <nexigen/chrono/phc_cross_timestamp.hpp>
#include <nexigen/chrono/time_base_access.hpp>
#include <nexigen/chrono/time_base_daemon_config.hpp>
#include <nexigen/chrono/time_base_history_writer.hpp>
#include <nexigen/chrono/time_base_host_domain.hpp>
#include <nexigen/chrono/time_base_publisher.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

#include "chronod_telemetry.hpp"
#include "../detail/daemon_placement.hpp"

namespace {

volatile std::sig_atomic_t g_stop = 0;

void handle_signal(int) {
    g_stop = 1;
}

void print_usage() {
    std::printf("usage: nexigen-chronod [--settings <path>] [--segment <name>] "
                "[--history <path>] [--app-id <id>] [--telemetry-settings <dir>] "
                "[--once]\n"
                "  --settings            daemon configuration JSON (defaults when omitted)\n"
                "  --segment             POSIX shared-memory name (default from configuration)\n"
                "  --history             history JSONL path (default from configuration)\n"
                "  --app-id              telemetry application identity (default CHRN)\n"
                "  --telemetry-settings  suite telemetry profile directory\n"
                "  --once                publish one generation and exit (smoke tests)\n");
}

struct Options {
    std::string settings{};
    std::string segment{};
    std::string history{};
    std::string app_id{};
    std::string telemetry_settings{};
    bool once{false};
    bool help{false};
    bool valid{true};
};

Options parse_args(int argc, char** argv) {
    Options options{};
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--help" || argument == "-h") {
            options.help = true;
        } else if (argument == "--once") {
            options.once = true;
        } else if (argument == "--settings" && i + 1 < argc) {
            options.settings = argv[++i];
        } else if (argument == "--segment" && i + 1 < argc) {
            options.segment = argv[++i];
        } else if (argument == "--history" && i + 1 < argc) {
            options.history = argv[++i];
        } else if (argument == "--app-id" && i + 1 < argc) {
            options.app_id = argv[++i];
        } else if (argument == "--telemetry-settings" && i + 1 < argc) {
            options.telemetry_settings = argv[++i];
        } else {
            options.valid = false;
        }
    }
    return options;
}

/// @brief Apply the RT thread spec and lock the daemon's memory.
///
/// @param config Daemon configuration carrying the thread specification.
/// @param report Receives the observed runtime report.
/// @return `false` when the thread specification could not be applied.
[[nodiscard]] bool apply_runtime(const nexigen::chrono::ValidatedTimeBaseDaemonConfig& config,
                                 nexigen::chrono::DaemonRuntimeReport& report) {
    using namespace nexigen;
    chrono::DaemonRuntimeConfig runtime{};
    runtime.thread = config.main_thread();
    runtime.lock_memory = config.lock_memory();
    const core::Status status = chrono::apply_daemon_runtime(runtime, report);
    return static_cast<bool>(status);
}

/// @brief Publish at a fixed cadence until a stop signal arrives.
///
/// @param publish_once Callable performing one publication.
/// @param interval Publication cadence.
template <typename Publish>
void run_loop(Publish& publish_once, std::chrono::nanoseconds interval) {
    ::timespec next{};
    static_cast<void>(::clock_gettime(CLOCK_MONOTONIC, &next));
    const long interval_sec = static_cast<long>(interval.count() / 1'000'000'000LL);
    const long interval_rem = static_cast<long>(interval.count() % 1'000'000'000LL);
    while (g_stop == 0) {
        publish_once();
        ::timespec now{};
        static_cast<void>(::clock_gettime(CLOCK_MONOTONIC, &now));
        // Never chase a backlog: next_deadline drops a missed deadline and
        // schedules the next one from now.
        next = nexigen::chrono::detail::next_deadline(next, now, interval_sec, interval_rem);
        // A stop signal interrupts the wait promptly instead of re-sleeping to
        // the full deadline.
        int sleep_status = 0;
        do {
            sleep_status = ::clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, nullptr);
        } while (sleep_status == EINTR && g_stop == 0);
    }
}

} // namespace

[[nodiscard]] nexigen::chrono::ValidatedTimeBaseDaemonConfig::Builder
copy_daemon_config(const nexigen::chrono::ValidatedTimeBaseDaemonConfig& config) {
    nexigen::chrono::ValidatedTimeBaseDaemonConfig::Builder builder;
    builder.set_segment_name(std::string(config.segment_name()));
    builder.set_publish_interval(config.publish_interval());
    builder.set_max_residual_ns(config.max_residual_ns());
    builder.set_publish_tsc(config.publish_tsc());
    builder.set_sync_mode(config.sync_mode());
    builder.set_time_sync(config.time_sync());
    builder.set_holdover_window(config.holdover_window());
    builder.set_record_session_path(std::string(config.record_session_path()));
    builder.set_history_path(std::string(config.history_path()));
    builder.set_telemetry_spool_path(std::string(config.telemetry_spool_path()));
    builder.set_telemetry_spool_max_bytes(config.telemetry_spool_max_bytes());
    builder.set_domains(config.domains());
    builder.set_main_thread(config.main_thread());
    builder.set_bg_thread(config.bg_thread());
    builder.set_lock_memory(config.lock_memory());
    return builder;
}

[[nodiscard]] nexigen::core::Result<nexigen::chrono::ValidatedTimeBaseDaemonConfig>
load_validated_config(const Options& options) {
    using namespace nexigen;
    chrono::ValidatedTimeBaseDaemonConfig::Builder builder;
    if (!options.settings.empty()) {
        const auto loaded = chrono::load_validated_time_base_daemon_config(options.settings);
        if (!loaded) {
            return std::unexpected(loaded.error());
        }
        builder = copy_daemon_config(*loaded);
    }
    if (!options.segment.empty()) {
        builder.set_segment_name(options.segment);
    }
    if (!options.history.empty()) {
        builder.set_history_path(options.history);
    }
    return builder.build();
}

/// @brief Stable storage for every backend the publisher borrows.
struct DeviceStorage {
    std::vector<std::unique_ptr<nexigen::chrono::PhcCrossTimestampClock>> phc{};
    std::vector<std::unique_ptr<nexigen::chrono::SimulatedTimeBaseDevice>> simulated{};
    std::vector<std::unique_ptr<nexigen::chrono::RegisterPairDevice>> register_pairs{};
};

/// @brief One declared domain whose backend was opened before RT placement.
struct PreparedDomainDevice {
    const nexigen::chrono::HardwareDomainConfig* domain{nullptr};
    bool available{false};
    nexigen::chrono::TimeBaseDeviceBackend backend{};
};

/// @brief Report one declared-domain binding failure through telemetry or stderr.
void report_domain_failure(nexigen::chronod::TelemetryRuntime* telemetry,
                           const nexigen::chrono::HardwareDomainConfig& domain,
                           std::string_view detail) {
    using namespace nexigen;
    if (telemetry != nullptr && telemetry->active()) {
        telemetry->warning("event=domain_bind_failed domain={} mode={} detail={}",
                           std::string_view(domain.name()), chrono::to_string(domain.mode()),
                           detail);
        return;
    }
    std::fprintf(stderr, "nexigen-chronod: domain %s: %.*s\n", domain.name().c_str(),
                 static_cast<int>(detail.size()), detail.data());
}

/// @brief Outcome of binding every declared hardware domain.
struct DeviceBindingCounts {
    std::uint32_t bound{0U};
    std::uint32_t failed{0U};
};

/// @brief Open every declared hardware domain backend before RT placement.
[[nodiscard]] DeviceBindingCounts
prepare_declared_devices(const nexigen::chrono::ValidatedTimeBaseDaemonConfig& config,
                         DeviceStorage& storage, std::vector<PreparedDomainDevice>& prepared,
                         nexigen::chronod::TelemetryRuntime* telemetry) {
    using namespace nexigen;
    const auto& domains = config.domains();
    storage.phc.reserve(domains.size());
    storage.simulated.reserve(domains.size());
    storage.register_pairs.reserve(domains.size());
    prepared.clear();
    prepared.reserve(domains.size());
    std::uint16_t next_device_id = chrono::device_domain_base;
    DeviceBindingCounts counts{};
    for (const chrono::HardwareDomainConfig& domain : domains) {
        PreparedDomainDevice entry{};
        entry.domain = &domain;
        if (domain.mode() == chrono::DeviceAccessMode::PhcCrossTimestamp) {
            auto clock = chrono::PhcCrossTimestampClock::open(domain.access());
            if (!clock) {
                if (telemetry != nullptr && telemetry->active()) {
                    report_domain_failure(telemetry, domain, "open");
                } else {
                    std::fprintf(stderr, "nexigen-chronod: domain %s: cannot open %s: %s\n",
                                 domain.name().c_str(), domain.access().c_str(),
                                 std::string(core::to_string(clock.error())).c_str());
                }
                ++counts.failed;
            } else {
                storage.phc.push_back(
                    std::make_unique<chrono::PhcCrossTimestampClock>(std::move(*clock)));
                entry.available = true;
                entry.backend = storage.phc.back()->backend(next_device_id, 1U, domain.name());
            }
        } else if (domain.mode() == chrono::DeviceAccessMode::RegisterPair && domain.simulate()) {
            storage.simulated.push_back(std::make_unique<chrono::SimulatedTimeBaseDevice>(
                next_device_id, 1U, 1ULL << 32U,
                static_cast<std::uint64_t>(next_device_id) * 1'000U, 50U));
            storage.register_pairs.push_back(std::make_unique<chrono::RegisterPairDevice>(
                storage.simulated.back()->register_pair_backend()));
            entry.available = true;
            entry.backend = storage.register_pairs.back()->backend();
        } else {
            if (telemetry != nullptr && telemetry->active()) {
                telemetry->warning("event=domain_bind_failed domain={} mode={} detail=unavailable",
                                   std::string_view(domain.name()),
                                   chrono::to_string(domain.mode()));
            } else {
                std::fprintf(
                    stderr,
                    "nexigen-chronod: domain %s: %s backend is not available in this build\n",
                    domain.name().c_str(), std::string(chrono::to_string(domain.mode())).c_str());
            }
            ++counts.failed;
        }
        prepared.push_back(entry);
        ++next_device_id; // id tracks the declared index, not the success count
    }
    return counts;
}

/// @brief Bind prepared backends to the publisher once the segment exists.
[[nodiscard]] DeviceBindingCounts
bind_prepared_devices(nexigen::chrono::TimeBasePublisher& publisher,
                      std::vector<PreparedDomainDevice>& prepared,
                      nexigen::chronod::TelemetryRuntime* telemetry) {
    using namespace nexigen;
    DeviceBindingCounts counts{};
    for (PreparedDomainDevice& entry : prepared) {
        if (!entry.available) {
            continue;
        }
        if (publisher.bind_device(entry.backend)) {
            ++counts.bound;
        } else {
            ++counts.failed;
            if (entry.domain != nullptr) {
                report_domain_failure(telemetry, *entry.domain, "bind");
            }
        }
    }
    return counts;
}

/// @brief Bind every declared hardware domain to its own backend.
[[nodiscard]] DeviceBindingCounts
bind_declared_devices(nexigen::chrono::TimeBasePublisher& publisher,
                      const nexigen::chrono::ValidatedTimeBaseDaemonConfig& config,
                      DeviceStorage& storage, nexigen::chronod::TelemetryRuntime* telemetry) {
    using namespace nexigen;
    std::vector<PreparedDomainDevice> prepared;
    DeviceBindingCounts counts = prepare_declared_devices(config, storage, prepared, telemetry);
    const DeviceBindingCounts bound = bind_prepared_devices(publisher, prepared, telemetry);
    counts.bound += bound.bound;
    counts.failed += bound.failed;
    return counts;
}

/// @brief Assemble the daemon runtime service flags from the observed report.
[[nodiscard]] nexigen::chrono::ServiceFlags
runtime_flags(const nexigen::chrono::ValidatedTimeBaseDaemonConfig& config,
              const nexigen::chrono::DaemonRuntimeReport& report) {
    return nexigen::chrono::runtime_service_flags(config.sync_mode(), report);
}

[[nodiscard]] bool resolve_app_id(const Options& options, nexigen::core::AppId& app_id) {
    using namespace nexigen;
    app_id = core::AppId::from_literal("CHRN");
    if (options.app_id.empty()) {
        return true;
    }
    auto parsed = core::AppId::create(options.app_id);
    if (!parsed.has_value()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-chronod: invalid --app-id\n");
        return false;
    }
    app_id = *parsed;
    return true;
}

[[nodiscard]] bool open_telemetry(const Options& options,
                                  const nexigen::chrono::ValidatedTimeBaseDaemonConfig& config,
                                  const nexigen::core::AppId& app_id,
                                  nexigen::chronod::TelemetryRuntime& telemetry,
                                  const nexigen::runtime::CpuSet& background_cpus = {}) {
    if (options.once) {
        return true;
    }
    std::string telemetry_error;
    if (!telemetry.start(config, app_id, options.telemetry_settings, telemetry_error,
                         background_cpus)) {
        std::fprintf(stderr, "OBS-BOOT nexigen-chronod: telemetry: %s\n", telemetry_error.c_str());
        return false;
    }
    return true;
}

void emit_runtime_warning(nexigen::chronod::TelemetryRuntime* telemetry_ptr,
                          std::string_view line) {
    std::fprintf(stderr, "OBS-BOOT nexigen-chronod: %.*s\n", static_cast<int>(line.size()),
                 line.data());
    if (telemetry_ptr != nullptr) {
        telemetry_ptr->warning("{}", line);
    }
}

void emit_runtime_error(nexigen::chronod::TelemetryRuntime* telemetry_ptr, std::string_view line) {
    std::fprintf(stderr, "OBS-BOOT nexigen-chronod: %.*s\n", static_cast<int>(line.size()),
                 line.data());
    if (telemetry_ptr != nullptr) {
        telemetry_ptr->error("{}", line);
    }
}

void emit_runtime_info(nexigen::chronod::TelemetryRuntime* telemetry_ptr, std::string_view line) {
    if (telemetry_ptr != nullptr) {
        telemetry_ptr->info("{}", line);
    }
}

[[nodiscard]] bool
apply_runtime_or_report(const nexigen::chrono::ValidatedTimeBaseDaemonConfig& config,
                        nexigen::chronod::TelemetryRuntime* telemetry_ptr,
                        nexigen::chrono::DaemonRuntimeReport& runtime_report) {
    using namespace nexigen;
    if (!apply_runtime(config, runtime_report)) {
        emit_runtime_error(telemetry_ptr,
                           tools::daemon_placement::thread_spec_failed_line(runtime_report.thread));
        return false;
    }
    if (runtime_report.thread.failed() != 0U || runtime_report.thread.rollback_failed() != 0U) {
        emit_runtime_warning(telemetry_ptr, tools::daemon_placement::thread_spec_warning_line(
                                                runtime_report.thread));
    }
    if (config.lock_memory() && !runtime_report.memory_locked) {
        std::fprintf(stderr, "nexigen-chronod: mlockall failed; continuing\n");
        emit_runtime_warning(telemetry_ptr, "event=mlockall_failed");
    }
    const std::string summary = tools::daemon_placement::runtime_placement_line(
        runtime_report.thread, runtime_report.memory_locked);
    std::fprintf(stderr, "OBS-BOOT nexigen-chronod: %s\n", summary.c_str());
    emit_runtime_info(telemetry_ptr, summary);
    return true;
}

void log_initial_telemetry(nexigen::chronod::TelemetryRuntime* telemetry_ptr,
                           const nexigen::chrono::ValidatedTimeBaseDaemonConfig& config,
                           const nexigen::chrono::TimeBaseHistoryWriter& history,
                           bool history_open_failed, const DeviceBindingCounts& bindings,
                           const nexigen::chrono::TimeBasePublisher& publisher) {
    if (telemetry_ptr == nullptr) {
        return;
    }
    if (history_open_failed) {
        telemetry_ptr->warning("event=history_open_failed path={}",
                               std::string_view(config.history_path()));
    }
    telemetry_ptr->info("event=time_base_started interval_ns={} domains={}",
                        config.publish_interval().count(), bindings.bound);
    telemetry_ptr->set_state(publisher.status(), publisher.sync_mode());
    telemetry_ptr->set_domains_bound(publisher.device_count());
    telemetry_ptr->update_history(history);
}

void record_published_uncertainty(nexigen::chrono::time_base_access::TimeBaseSegment& segment,
                                  nexigen::chronod::TelemetryRuntime& telemetry) {
    using namespace nexigen;
    chrono::TimeBaseBlock published{};
    if (!chrono::time_base_access::TimeBaseReader{*segment.block()}.read(published)) {
        return;
    }
    std::uint64_t max_uncertainty = 0U;
    const std::uint32_t count = published.domain_count < published.capacity
                                    ? published.domain_count
                                    : static_cast<std::uint32_t>(chrono::time_base_max_domains);
    for (std::uint32_t i = 0U; i < count; ++i) {
        if (published.rows[i].unc_ns > max_uncertainty) {
            max_uncertainty = published.rows[i].unc_ns;
        }
    }
    telemetry.record_domain_uncertainty(max_uncertainty);
}

struct PublishContext {
    nexigen::chrono::TimeBasePublisher& publisher;
    nexigen::chrono::time_base_access::TimeBaseSegment& segment;
    nexigen::chrono::TimeBaseHistoryWriter& history;
    nexigen::chronod::TelemetryRuntime* telemetry_ptr;
    nexigen::chrono::TimeBaseStatus last_logged_status{nexigen::chrono::TimeBaseStatus::NotReady};

    void log_status_edge(nexigen::chrono::TimeBaseStatus status) {
        using namespace nexigen;
        const bool degraded =
            status == chrono::TimeBaseStatus::Degraded || status == chrono::TimeBaseStatus::Lost;
        if (degraded && status != last_logged_status) {
            telemetry_ptr->warning("event=time_base_degraded status={} missing={}",
                                   chrono::to_string(status), publisher.missing_domain_count());
        } else if (status == chrono::TimeBaseStatus::Ready &&
                   (last_logged_status == chrono::TimeBaseStatus::Degraded ||
                    last_logged_status == chrono::TimeBaseStatus::Lost)) {
            telemetry_ptr->info("event=time_base_recovered status={}", chrono::to_string(status));
        }
        last_logged_status = status;
    }

    void operator()() { publish(); }

    void publish() {
        using namespace nexigen;
        const core::Result<chrono::Timestamp> now = chrono::Timestamp::now();
        if (!now) {
            // A failed clock read must not fabricate an instant: skip this tick
            // so the heartbeat goes stale and clients fail over to holdover/lost
            // instead of trusting a made-up calibration.
            if (telemetry_ptr != nullptr) {
                telemetry_ptr->record_clock_failure();
                telemetry_ptr->publish_tick();
            }
            return;
        }
        const std::uint64_t canonical = now->nanoseconds();
        const auto publish_start = std::chrono::steady_clock::now();
        publisher.publish(canonical);
        const auto publish_end = std::chrono::steady_clock::now();
        if (telemetry_ptr == nullptr) {
            return;
        }
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::nanoseconds>(publish_end - publish_start)
                .count();
        telemetry_ptr->record_publish(elapsed > 0 ? static_cast<std::uint64_t>(elapsed)
                                                  : std::uint64_t{0});
        const chrono::TimeBaseStatus status = publisher.status();
        log_status_edge(status);
        telemetry_ptr->set_state(status, publisher.sync_mode());
        telemetry_ptr->set_domains_bound(publisher.device_count());
        telemetry_ptr->update_history(history);
        record_published_uncertainty(segment, *telemetry_ptr);
        telemetry_ptr->publish_tick();
    }
};

void finish_daemon(nexigen::chrono::TimeBasePublisher& publisher,
                   nexigen::chrono::TimeBaseHistoryWriter& history,
                   nexigen::chronod::TelemetryRuntime* telemetry_ptr) {
    using namespace nexigen;
    const core::Result<chrono::Timestamp> final_now = chrono::Timestamp::now();
    publisher.mark_lost(final_now ? final_now->nanoseconds() : 0U);
    const core::Status flushed = history.flush();
    if (telemetry_ptr == nullptr) {
        return;
    }
    telemetry_ptr->set_state(publisher.status(), publisher.sync_mode());
    telemetry_ptr->update_history(history);
    if (!flushed.has_value()) {
        telemetry_ptr->warning("event=history_write_failed detail=flush");
    }
    telemetry_ptr->info("event=time_base_stopped status={}", chrono::to_string(publisher.status()));
    telemetry_ptr->publish_tick();
}

int run_daemon(const Options& options, const nexigen::core::AppId& app_id,
               const nexigen::chrono::ValidatedTimeBaseDaemonConfig& config) {
    using namespace nexigen;
    const chrono::BootIdentity boot_identity = chrono::read_boot_identity();
    const std::string boot_uuid{boot_identity.uuid.data()};
    const std::uint64_t boot_token = boot_identity.token;

    // Open the heap-allocating writers before `mlockall`, so their buffers are
    // part of the locked set instead of failing against RLIMIT_MEMLOCK later.
    // The history is append-only across daemon restarts: the earlier entries
    // must stay valid for their intervals (spec "History survives a daemon
    // restart").
    chrono::TimeBaseHistoryWriter history{chrono::JsonFileSinkConfig{config.history_path(), true}};
    const bool history_open_failed = !history.is_open();
    if (history_open_failed) {
        std::fprintf(stderr,
                     "OBS-BOOT nexigen-chronod: event=history_open_failed path=%s; continuing\n",
                     config.history_path().c_str());
    }

    // Resolve the background worker pool before telemetry starts.
    runtime::CpuSet background_cpus{};
    bool background_env_invalid = false;
    const runtime::ThreadSpec background_spec = tools::daemon_placement::resolve_background_spec(
        config.bg_thread(), config.main_thread(), background_cpus, background_env_invalid);
    static_cast<void>(background_spec);
    if (background_env_invalid) {
        std::fprintf(stderr, "OBS-BOOT nexigen-chronod: event=background_cpus_invalid\n");
    }

    // Telemetry workers and the spool are created before RT placement and
    // `mlockall`; `--once` never opens telemetry transports or spool files.
    chronod::TelemetryRuntime telemetry;
    if (!open_telemetry(options, config, app_id, telemetry, background_cpus)) {
        return 1;
    }
    chronod::TelemetryRuntime* const telemetry_ptr = telemetry.active() ? &telemetry : nullptr;
    if (background_env_invalid && telemetry_ptr != nullptr) {
        telemetry_ptr->warning("event=background_cpus_invalid");
    }
    // Open every declared device backend before RT placement and `mlockall`.
    DeviceStorage device_storage{};
    std::vector<PreparedDomainDevice> prepared_devices;
    DeviceBindingCounts bindings =
        prepare_declared_devices(config, device_storage, prepared_devices, telemetry_ptr);

    // Apply the RT thread spec and lock memory now that every heap allocation
    // (config copy, device backends, writers, telemetry workers) is done. A
    // required failure aborts before the segment is created or published.
    chrono::DaemonRuntimeReport runtime_report{};
    if (!apply_runtime_or_report(config, telemetry_ptr, runtime_report)) {
        return 1;
    }

    auto created =
        chrono::time_base_access::TimeBaseSegment::create(config.segment_name(), boot_token);
    if (!created) {
        std::fprintf(
            stderr, "OBS-BOOT nexigen-chronod: event=segment_create_failed segment=%s: %s\n",
            config.segment_name().c_str(), std::string(core::to_string(created.error())).c_str());
        return 1;
    }
    chrono::time_base_access::TimeBaseSegment segment = std::move(*created);
    chrono::HostClockState clock_state{};
    const chrono::HostClockSource source = chrono::production_host_clock(clock_state);
    chrono::TimeBasePublisher publisher{segment,        config,    source,
                                        history.sink(), boot_uuid, boot_token};
    const DeviceBindingCounts bound =
        bind_prepared_devices(publisher, prepared_devices, telemetry_ptr);
    bindings.bound += bound.bound;
    bindings.failed += bound.failed;
    if (telemetry_ptr != nullptr) {
        telemetry_ptr->add_domain_bind_failures(bindings.failed);
        telemetry_ptr->set_domains_bound(bindings.bound);
    }
    publisher.measure(std::chrono::milliseconds{2});
    publisher.set_sync_mode(config.sync_mode());
    publisher.set_service_flags(runtime_flags(config, runtime_report));
    log_initial_telemetry(telemetry_ptr, config, history, history_open_failed, bindings, publisher);
    PublishContext publish_context{publisher, segment, history, telemetry_ptr};

    if (options.once) {
        publish_context.publish();
        static_cast<void>(history.flush());
        std::printf("nexigen-chronod: one generation published (status=%s)\n",
                    std::string(chrono::to_string(publisher.status())).c_str());
        return 0;
    }

    static_cast<void>(std::signal(SIGINT, handle_signal));
    static_cast<void>(std::signal(SIGTERM, handle_signal));
    std::printf("nexigen-chronod: publishing every %lld ns to %s (boot=%s)\n",
                static_cast<long long>(config.publish_interval().count()),
                config.segment_name().c_str(), boot_uuid.c_str());
    run_loop(publish_context, config.publish_interval());
    finish_daemon(publisher, history, telemetry_ptr);
    telemetry.stop();
    std::printf("nexigen-chronod: stopped; final status=%s\n",
                std::string(chrono::to_string(publisher.status())).c_str());
    return 0;
}

int main(int argc, char** argv) {
    using namespace nexigen;
    const Options options = parse_args(argc, argv);
    if (options.help) {
        print_usage();
        return 0;
    }
    if (!options.valid) {
        print_usage();
        return 2;
    }
    core::AppId app_id = core::AppId::from_literal("CHRN");
    if (!resolve_app_id(options, app_id)) {
        return 2;
    }
    auto env_scope = com::run_scope_from_env_if_present();
    if (!env_scope.has_value()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-chronod: invalid NEXIGEN_RUN_ID\n");
        return 1;
    }
    auto loaded = load_validated_config(options);
    if (!loaded) {
        std::fprintf(stderr, "OBS-BOOT nexigen-chronod: settings: %s\n",
                     std::string(core::to_string(loaded.error())).c_str());
        return 1;
    }
    const chrono::ValidatedTimeBaseDaemonConfig& config = *loaded;
    if (!config.record_session_path().empty()) {
        std::fprintf(stderr,
                     "OBS-BOOT nexigen-chronod: warning: record_session_path is deprecated and "
                     "ignored\n");
    }
    return run_daemon(options, app_id, config);
}
