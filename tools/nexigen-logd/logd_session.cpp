// nexigen::tools::logd_daemon — config, options, placement, transport, waitset and session.
#include "logd_internal.hpp"

namespace nexigen::tools::logd_daemon {

/// Load and validate LogDaemonConfig from a JSON file.
ConfigLoad load_config(const char* path) noexcept {
    ConfigLoad result{};
    std::ifstream file(path);
    if (!file) {
        result.status = std::unexpected(core::ErrorCode::SystemError);
        return result;
    }
    nlohmann::json j = nlohmann::json::parse(file, nullptr, false);
    if (j.is_discarded()) {
        result.status = std::unexpected(core::ErrorCode::InvalidArgument);
        result.malformed_json = true;
        return result;
    }
    if (!j.is_object()) {
        result.status = std::unexpected(core::ErrorCode::InvalidArgument);
        result.non_object = true;
        return result;
    }
    auto parsed = logging::parse_log_daemon_config(j, &result.diagnostic);
    result.status = parsed ? core::Status{} : core::Status{std::unexpected(parsed.error())};
    if (parsed) {
        result.config = std::move(*parsed);
    }
    return result;
}

[[nodiscard]] std::optional<int> parse_args(int argc, char* argv[], Options& options) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            options.config_path = argv[++i];
        } else if (std::strcmp(argv[i], "--help") == 0) {
            std::printf("nexigen-logd - Log Daemon\nUsage: nexigen-logd --config <path>\n");
            return 0;
        }
    }
    if (options.config_path == nullptr) {
        std::fprintf(stderr, "nexigen-logd: missing --config <path>\n");
        return 1;
    }
    return std::nullopt;
}

/// Open every endpoint, run the drain loop until SIGTERM, then flush.
/// Apply the canonical main-thread placement spec.
[[nodiscard]] bool apply_main_thread_spec(const logging::ValidatedLogDaemonConfig& cfg) noexcept {
    nexigen::runtime::ThreadApplyReport report{};
    const core::Status applied =
        nexigen::runtime::apply_thread_spec_self(cfg.main_thread(), report);
    if (!applied) {
        std::fprintf(stderr, "nexigen-logd: main thread spec failed (%s)\n",
                     std::string(core::to_string(applied.error())).c_str());
        return false;
    }
    return true;
}

/// @brief Create the daemon transport node.
///
/// @return The node, or `std::nullopt` after reporting the failure.
std::optional<com::Node> create_daemon_node() {
    auto node = com::Node::create();
    if (!node) {
        std::fprintf(stderr, "nexigen-logd: failed to create iceoryx2 node\n");
        return std::nullopt;
    }
    return std::make_optional<com::Node>(std::move(*node));
}

/// @brief Sample the wall-clock offset and attach the published base when present.
///
/// @return The sampled offset, or `std::nullopt` after reporting the failure.
std::optional<std::int64_t> resolve_utc_offset() {
    std::int64_t utc_offset_ns = 0;
    if (!chrono::sample_utc_offset(utc_offset_ns)) {
        std::fprintf(stderr, "nexigen-logd: failed to sample UTC offset\n");
        return std::nullopt;
    }
    // Best effort: when the suite publishes a time base under the default name,
    // rendered UTC comes from it; otherwise the sampled offset is used.
    static_cast<void>(chrono::TimeBaseClock::attach("/nexigen-timebase"));
    return utc_offset_ns;
}

/// @brief Resolve the configured log service name.
///
/// @param name Configured service name.
/// @return The validated name, or `std::nullopt` after reporting the failure.
std::optional<com::ServiceName> resolve_log_service(const std::string& name) {
    const auto svc = com::ServiceName::create(name.c_str());
    if (!svc) {
        std::fprintf(stderr, "nexigen-logd: invalid service name '%s'\n", name.c_str());
        return std::nullopt;
    }
    return *svc;
}

/// @brief Reject a live service whose capacities differ from this build's shape.
///
/// The daemon normally starts first and therefore fixes the service shape: every
/// later publisher and subscriber must see the same capacities. If a live
/// service was created with the old shape, name both shapes instead of letting
/// the subscriber creation fail with a generic error.
///
/// @param node Transport node.
/// @param cfg Daemon configuration.
/// @return `false` when the live shape is incompatible.
bool check_log_service_shape(com::Node& node, const logging::ValidatedLogDaemonConfig& cfg) {
    const std::string service_name(cfg.service_name());
    const auto shape = logging::detail::query_log_service_shape(node, service_name.c_str());
    if (!shape.has_value() || shape->compatible()) {
        return true;
    }
    char diagnostic[512];
    static_cast<void>(logging::detail::format_shape_mismatch(cfg.service_name(), *shape, diagnostic,
                                                             sizeof(diagnostic)));
    std::fprintf(stderr, "nexigen-logd: %s\n", diagnostic);
    return false;
}

/// @brief Create the log-frame subscriber.
///
/// @param node Transport node.
/// @param svc Log service name.
/// @return The subscriber, or `std::nullopt` after reporting the failure.
std::optional<com::Subscriber<logging::LogFrame, com::TransportHeader>>
create_log_subscriber(com::Node& node, const com::ServiceName& svc) {
    auto sub = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        node, svc, logging::log_service_options());
    if (!sub) {
        std::fprintf(stderr, "nexigen-logd: failed to create subscriber\n");
        return std::nullopt;
    }
    return std::make_optional<com::Subscriber<logging::LogFrame, com::TransportHeader>>(
        std::move(*sub));
}

/// @brief Create the wake-up event listener for the log service.
///
/// @param node Transport node.
/// @param cfg Daemon configuration.
/// @return The listener, or `std::nullopt` after reporting the failure.
std::optional<com::EventListener>
create_log_listener(com::Node& node, const logging::ValidatedLogDaemonConfig& cfg) {
    const std::string ev_svc = std::string(cfg.service_name()) + "Event";
    const auto ev_nm = com::ServiceName::create(ev_svc.c_str());
    if (!ev_nm) {
        std::fprintf(stderr, "nexigen-logd: invalid event service name\n");
        return std::nullopt;
    }
    auto listener = com::EventListener::create(node, *ev_nm);
    if (!listener) {
        std::fprintf(stderr, "nexigen-logd: failed to create event listener\n");
        return std::nullopt;
    }
    return std::make_optional<com::EventListener>(std::move(*listener));
}

/// @brief Create the WaitSet the daemon multiplexes on.
///
/// @return The WaitSet, or `std::nullopt` after reporting the failure.
std::optional<com::WaitSet> create_daemon_waitset() {
    auto ws = com::WaitSet::create_without_signal_handling();
    if (!ws) {
        std::fprintf(stderr, "nexigen-logd: failed to create WaitSet\n");
        return std::nullopt;
    }
    return std::make_optional<com::WaitSet>(std::move(*ws));
}

/// @brief Drain frames until the stop flag is raised or the WaitSet fails.
///
/// @param ws WaitSet with the event listener and flush timer attached.
/// @param sub Log-frame subscriber.
/// @param listener Wake-up event listener.
/// @param cfg Daemon configuration.
/// @param utc_offset_ns Sampled wall-clock offset.
/// @param sink Rotating JSON-lines sink.
void run_dispatch_loop(com::WaitSet& ws,
                       com::Subscriber<logging::LogFrame, com::TransportHeader>& sub,
                       com::EventListener& listener, const logging::ValidatedLogDaemonConfig& cfg,
                       std::int64_t utc_offset_ns, Sink& sink) {
    while (!g_stop.load(std::memory_order_relaxed)) {
        const auto status = ws.wait_and_process([&](com::WaitSetAttachmentId) {
            static_cast<void>(listener.try_wait([](com::EventId) noexcept {}));
            drain_subscriber(sub, cfg, utc_offset_ns, sink);
            return com::CallbackProgression::Continue;
        });
        if (!status) {
            break;
        }
    }
}

bool attach_waitset_guards(com::WaitSet& ws, com::EventListener& listener,
                           const logging::ValidatedLogDaemonConfig& cfg,
                           std::optional<com::WaitSetGuard>& guard_ev,
                           std::optional<com::WaitSetGuard>& guard_tm) {
    auto event_guard = ws.attach_notification(listener);
    if (!event_guard) {
        std::fprintf(stderr, "nexigen-logd: failed to attach event listener\n");
        return false;
    }
    guard_ev.emplace(std::move(*event_guard));
    const auto flush_ms = std::chrono::milliseconds(
        cfg.batch_flush_interval_ms() > 0U ? cfg.batch_flush_interval_ms() : 500U);
    auto timer_guard = ws.attach_interval(flush_ms);
    if (!timer_guard) {
        std::fprintf(stderr, "nexigen-logd: failed to attach flush timer\n");
        return false;
    }
    guard_tm.emplace(std::move(*timer_guard));
    return true;
}

/// @brief Run one daemon session until a stop signal or a transport failure.
///
/// @param cfg Validated daemon configuration.
/// @return 0 after a graceful stop with no storage failure; 1 when startup,
///         node, subscriber, listener or WaitSet setup fails, or when the
///         storage-error counter is non-zero after the final flush and close.
/// @note The `stopped (storage_errors=..., skipped_lines=...)` summary is
///       printed before the status is computed, so a non-zero exit is always
///       explained on stderr/stdout. Skipped oversized lines do not affect the
///       status (spec `logging/log-daemon`, requirement "Daemon reports storage
///       failures").
int run_session(const logging::ValidatedLogDaemonConfig& cfg) {
    if (!apply_main_thread_spec(cfg)) {
        return 1;
    }
    auto node = create_daemon_node();
    if (!node) {
        return 1;
    }
    const auto utc_offset_ns = resolve_utc_offset();
    if (!utc_offset_ns) {
        return 1;
    }
    const auto svc = resolve_log_service(std::string(cfg.service_name()));
    if (!svc) {
        return 1;
    }
    if (!check_log_service_shape(*node, cfg)) {
        return 1;
    }
    auto sub = create_log_subscriber(*node, *svc);
    if (!sub) {
        return 1;
    }
    auto listener = create_log_listener(*node, cfg);
    if (!listener) {
        return 1;
    }

    Sink sink{};
    constexpr std::uint64_t mib = 1024ULL * 1024ULL;
    sink.max_file_bytes = cfg.max_file_size_mb() > std::numeric_limits<std::uint64_t>::max() / mib
                              ? std::numeric_limits<std::uint64_t>::max()
                              : cfg.max_file_size_mb() * mib;
    sink.max_archive_files = cfg.max_archive_files();
    open_initial(sink, std::string(cfg.log_directory()), *utc_offset_ns);

    auto ws = create_daemon_waitset();
    if (!ws) {
        return 1;
    }
    std::optional<com::WaitSetGuard> guard_ev;
    std::optional<com::WaitSetGuard> guard_tm;
    if (!attach_waitset_guards(*ws, *listener, cfg, guard_ev, guard_tm)) {
        return 1;
    }

    const std::string service_name(cfg.service_name());
    const std::string log_directory(cfg.log_directory());
    std::printf("nexigen-logd: listening on %s, writing to %s\n", service_name.c_str(),
                log_directory.c_str());

    run_dispatch_loop(*ws, *sub, *listener, cfg, *utc_offset_ns, sink);

    flush_and_close(sink);
    std::printf("nexigen-logd: stopped (storage_errors=%llu, skipped_lines=%llu)\n",
                static_cast<unsigned long long>(sink.counters.storage_errors),
                static_cast<unsigned long long>(sink.counters.skipped_lines));
    return sink.counters.exit_status();
}

} // namespace nexigen::tools::logd_daemon
