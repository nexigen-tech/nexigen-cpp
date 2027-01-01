// nexigen::tools::probe — nexigen-probe CLI.
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <string>
#include <time.h>
#include <unistd.h>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/tools/probe/probe_capabilities.hpp>
#include <nexigen/tools/probe/probe_client.hpp>
#include <nexigen/tools/probe/probe_config_parse.hpp>
#include <nexigen/tools/probe/probe_ebpf.hpp>
#include <nexigen/tools/probe/probe_gpu.hpp>
#include <nexigen/tools/probe/probe_health.hpp>
#include <nexigen/tools/probe/probe_identity.hpp>
#include <nexigen/tools/probe/probe_lifecycle.hpp>
#include <nexigen/tools/probe/probe_nvme.hpp>
#include <nexigen/tools/probe/probe_offline.hpp>
#include <nexigen/tools/probe/probe_placement.hpp>
#include <nexigen/tools/probe/probe_queue.hpp>
#include <nexigen/tools/probe/probe_platform.hpp>
#include <nexigen/tools/probe/probe_pmu.hpp>
#include <nexigen/tools/probe/probe_resctrl.hpp>
#include <nexigen/tools/probe/probe_resources.hpp>
#include <nexigen/tools/probe/probe_service.hpp>
#include <nexigen/tools/probe/protocol/probe_codec.hpp>

#include "probe_cli_offline.hpp"
#include "probe_cli_options.hpp"

namespace nexigen::tools::probe {

namespace {

namespace proto = protocol;

void copy_label(char* destination, std::size_t size, const std::string& text) {
    for (std::size_t i = 0; i < size; ++i)
        destination[i] = '\0';
    const std::size_t take = std::min(text.size(), size - 1U);
    for (std::size_t i = 0; i < take; ++i)
        destination[i] = text[i];
}

proto::ProbeRequest make_request(proto::ProbeRequestKind kind, const CliOptions& options) {
    proto::ProbeRequest request{};
    request.kind = kind;
    request.source_mask = static_cast<std::uint16_t>(
        options.has_source ? (1U << static_cast<unsigned>(options.source)) : 0U);
    request.limit = 0;
    request.cursor = 0;
    request.schema_version = 1;
    copy_label(request.metric, sizeof(request.metric), options.metric);
    copy_label(request.entity, sizeof(request.entity), options.entity);
    copy_label(request.cgroup, sizeof(request.cgroup), options.cgroup);
    copy_label(request.device, sizeof(request.device), options.device);
    return request;
}

} // namespace

core::Result<ProbeConfig, std::string> load_config(const CliOptions& options,
                                                   bool default_disabled) {
    if (options.config_path.empty()) {
        if (!default_disabled) {
            ProbeConfig config{};
            const auto valid = validate_probe_config(config, false);
            if (!valid) return std::unexpected(valid.error());
            return config;
        }
        ProbeConfig config{};
        return config;
    }
    return load_probe_config_file(options.config_path);
}

void print_json(const nlohmann::json& value) {
    std::printf("%s\n", value.dump().c_str());
}

namespace {

int run_validate(const CliOptions& options) {
    const auto config = load_config(options, true);
    if (!config) {
        std::fprintf(stderr, "event=validate_config status=failed error=%s\n",
                     config.error().c_str());
        return 1;
    }
    LinuxProbePlatform platform;
    const auto assessment = assess_capabilities(platform, *config);
    std::string unresolved;
    static_cast<void>(resolve_probe_selectors(platform, *config, unresolved));
    nlohmann::json output;
    to_json(output["config"], *config);
    output["enabled_source_mask"] = probe_enabled_source_mask(*config);
    output["any_source_enabled"] = probe_any_source_enabled(*config);
    if (assessment) {
        output["capabilities"] =
            nlohmann::json{{"effective", assessment->effective_caps},
                           {"permitted", assessment->permitted_caps},
                           {"required", assessment->required_caps},
                           {"missing", assessment->missing_caps},
                           {"blocked_sources_mask", assessment->blocked_sources_mask},
                           {"root_euid", assessment->root_euid},
                           {"diagnostic", assessment->diagnostic}};
    }
    output["selector_diagnostics"] = unresolved;
    const ProbeResourcePlan plan = compute_probe_resource_plan(*config);
    output["resource_plan"] = nlohmann::json{{"memory_bytes", plan.memory_bytes},
                                             {"open_fds", plan.open_fds},
                                             {"latest_values_entries", plan.latest_values_entries}};
    print_json(output);
    return 0;
}

int run_help() {
    std::fputs(std::string(probe_cli_help()).c_str(), stdout);
    return 0;
}

int run_default_disabled() {
    ProbeHealthRegistry health;
    health.set_lifecycle(proto::ProbeLifecycleState::Disabled);
    print_json(nlohmann::json::parse(health.snapshot().to_string()));
    return 0;
}

bool connect_client(const CliOptions& options, ProbeClientSession& client,
                    ProbeConfig& config_out) {
    const auto config = load_config(options, false);
    if (!config) {
        std::fprintf(stderr, "event=query status=failed error=%s\n", config.error().c_str());
        return false;
    }
    config_out = *config;
    ProbeClientConfig client_config{};
    client_config.socket_path = config_out.ipc.socket_path;
    client_config.token_file = config_out.ipc.auth_token_file;
    client_config.timeout_ms = config_out.ipc.handshake_timeout_ms;
    const auto ack = client.connect(client_config);
    if (!ack) {
        std::fprintf(stderr, "event=query status=failed availability=%s error=%s\n",
                     std::string(to_string(client.availability())).c_str(),
                     std::string(to_string(ack.error())).c_str());
        return false;
    }
    return true;
}

int run_status(const CliOptions& options) {
    ProbeConfig config{};
    ProbeClientSession client;
    if (!connect_client(options, client, config)) return 1;
    std::vector<std::uint8_t> payload;
    const auto response =
        client.request(make_request(proto::ProbeRequestKind::Status, options), payload);
    if (!response || payload.size() != proto::probe_health_status_encoded_size) {
        std::fprintf(stderr, "event=status status=failed error=%s\n",
                     response ? "invalid_payload"
                              : std::string(to_string(response.error())).c_str());
        return 1;
    }
    proto::ProbeHealthStatus health{};
    if (!proto::decode_probe_health_status(payload, health)) return 1;
    if (!options.table) {
        print_json(nlohmann::json::parse(health.to_string()));
        return 0;
    }
    std::printf("lifecycle\tprivileges_dropped\tconnected_clients\tbatches_enqueued\t"
                "batches_sent\tbatches_dropped\n%s\t%u\t%u\t%llu\t%llu\t%llu\n",
                std::string(proto::to_string(health.lifecycle)).c_str(),
                static_cast<unsigned>(health.privileges_dropped),
                static_cast<unsigned>(health.connected_clients),
                static_cast<unsigned long long>(health.client_batches_enqueued),
                static_cast<unsigned long long>(health.client_batches_sent),
                static_cast<unsigned long long>(health.client_batches_dropped));
    return 0;
}

int run_clients(const CliOptions& options) {
    ProbeConfig config{};
    ProbeClientSession client;
    if (!connect_client(options, client, config)) return 1;
    std::vector<std::uint8_t> payload;
    const auto response =
        client.request(make_request(proto::ProbeRequestKind::ListClients, options), payload);
    if (!response || payload.size() != proto::probe_client_list_encoded_size) {
        std::fprintf(stderr, "event=clients status=failed\n");
        return 1;
    }
    proto::ProbeClientList list{};
    if (!proto::decode_probe_client_list(payload, list)) return 1;
    if (!options.table) {
        print_json(nlohmann::json::parse(list.to_string()));
        return 0;
    }
    std::printf("client_id\tpeer_pid\tpeer_uid\tpeer_gid\tflags\tsource_mask\tqueue_depth\t"
                "queue_capacity\tbatches_enqueued\tbatches_sent\tbatches_dropped\n");
    for (std::size_t i = 0; i < list.count && i < 16U; ++i) {
        const auto& c = list.clients[i];
        std::printf("%s\t%u\t%u\t%u\t0x%x\t0x%x\t%u\t%u\t%llu\t%llu\t%llu\n", c.client_id,
                    static_cast<unsigned>(c.peer_pid), static_cast<unsigned>(c.peer_uid),
                    static_cast<unsigned>(c.peer_gid), c.flags,
                    static_cast<unsigned>(c.source_mask), static_cast<unsigned>(c.queue_depth),
                    static_cast<unsigned>(c.queue_capacity),
                    static_cast<unsigned long long>(c.batches_enqueued),
                    static_cast<unsigned long long>(c.batches_sent),
                    static_cast<unsigned long long>(c.batches_dropped));
    }
    return 0;
}

int run_metrics(const CliOptions& options) {
    ProbeConfig config{};
    ProbeClientSession client;
    if (!connect_client(options, client, config)) return 1;
    std::vector<std::uint8_t> payload;
    const auto response =
        client.request(make_request(proto::ProbeRequestKind::ListMetrics, options), payload);
    if (!response || payload.size() != proto::probe_metric_catalog_encoded_size) {
        std::fprintf(stderr, "event=metrics status=failed\n");
        return 1;
    }
    proto::ProbeMetricCatalog catalog{};
    if (!proto::decode_probe_metric_catalog(payload, catalog)) return 1;
    if (!options.table) {
        print_json(nlohmann::json::parse(catalog.to_string()));
        return 0;
    }
    std::printf("source\tmetric\tunit\tflags\tscope_bits\n");
    for (std::size_t i = 0; i < catalog.count && i < 64U; ++i) {
        const auto& entry = catalog.entries[i];
        std::printf("%s\t%s\t%s\t0x%x\t0x%x\n", std::string(proto::to_string(entry.source)).c_str(),
                    entry.metric, entry.unit, static_cast<unsigned>(entry.flags),
                    static_cast<unsigned>(entry.scope_bits));
    }
    return 0;
}

int run_values(const CliOptions& options) {
    ProbeConfig config{};
    ProbeClientSession client;
    if (!connect_client(options, client, config)) return 1;
    nlohmann::json entries = nlohmann::json::array();
    std::uint64_t cursor = 0;
    std::uint64_t total_matched = 0;
    for (std::size_t page = 0; page < 256U; ++page) {
        proto::ProbeRequest request = make_request(proto::ProbeRequestKind::QueryValues, options);
        request.cursor = cursor;
        request.limit = 64;
        std::vector<std::uint8_t> payload;
        const auto response = client.request(request, payload);
        if (!response || payload.size() != proto::probe_value_snapshot_encoded_size) {
            std::fprintf(stderr, "event=values status=failed\n");
            return 1;
        }
        proto::ProbeValueSnapshot snapshot{};
        if (!proto::decode_probe_value_snapshot(payload, snapshot)) return 1;
        total_matched = snapshot.total_matched;
        for (std::size_t i = 0; i < snapshot.count && i < 64U; ++i) {
            nlohmann::json item;
            to_json(item, snapshot.entries[i]);
            entries.push_back(std::move(item));
        }
        if (snapshot.next_cursor == 0) break;
        if (snapshot.next_cursor <= cursor) break;
        cursor = snapshot.next_cursor;
    }
    if (!options.table) {
        nlohmann::json output{{"schema_version", 1},
                              {"total_matched", total_matched},
                              {"entries", std::move(entries)}};
        print_json(output);
        return 0;
    }
    std::printf("source\tentity\tcgroup\tdevice\tmetric\tunit\tt_mono_ns\tt_utc_ns\tvalue\t"
                "flags\tgap_reason\n");
    for (const auto& item : entries) {
        std::printf("%s\t%s\t%s\t%s\t%s\t%s\t%lld\t%llu\t%.6f\t0x%x\t%s\n",
                    item["labels"]["source"].get<std::string>().c_str(),
                    item["labels"]["entity"].get<std::string>().c_str(),
                    item["labels"]["cgroup"].get<std::string>().c_str(),
                    item["labels"]["device"].get<std::string>().c_str(),
                    item["labels"]["metric"].get<std::string>().c_str(),
                    item["labels"]["unit"].get<std::string>().c_str(),
                    static_cast<long long>(item["t_mono_ns"].get<std::int64_t>()),
                    static_cast<unsigned long long>(item["t_utc_ns"].get<std::uint64_t>()),
                    item["value"].get<double>(), item["flags"].get<std::uint32_t>(),
                    item["gap_reason"].get<std::string>().c_str());
    }
    return 0;
}

nlohmann::json watch_frame_json(const proto::ProbeFrameHeader& header,
                                std::span<const std::uint8_t> payload) {
    nlohmann::json object;
    object["kind"] = static_cast<unsigned>(header.kind);
    object["sequence"] = header.sequence;
    if (header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Batch)) {
        proto::ProbeBatch batch{};
        if (proto::decode_probe_batch(payload, batch)) {
            object["batch"] = nlohmann::json::parse(batch.to_string());
        }
    } else if (header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Gap)) {
        proto::ProbeGapMarker gap{};
        if (proto::decode_probe_gap_marker(payload, gap)) {
            object["gap"] = nlohmann::json::parse(gap.to_string());
        }
    } else if (header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Health)) {
        proto::ProbeHealthStatus health{};
        if (proto::decode_probe_health_status(payload, health)) {
            object["health"] = nlohmann::json::parse(health.to_string());
        }
    } else if (header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Response)) {
        proto::ProbeResponse response{};
        if (payload.size() >= proto::probe_response_encoded_size &&
            proto::decode_probe_response(
                std::span<const std::uint8_t>(payload.data(), proto::probe_response_encoded_size),
                response)) {
            object["response"] = nlohmann::json::parse(response.to_string());
        }
    }
    return object;
}

int run_watch(const CliOptions& options) {
    ProbeConfig config{};
    ProbeClientSession client;
    if (!connect_client(options, client, config)) return 1;
    ProbeSignalGuard signals;
    std::vector<std::uint8_t> payload;
    const auto subscribe =
        client.request(make_request(proto::ProbeRequestKind::Subscribe, options), payload);
    if (!subscribe) {
        std::fprintf(stderr, "event=watch status=failed error=%s\n",
                     std::string(to_string(subscribe.error())).c_str());
        return 1;
    }
    while (!signals.stop_requested()) {
        const auto received = client.receive(100U, payload);
        if (!received) {
            if (signals.stop_requested()) break;
            if (client.is_open()) continue;
            std::fprintf(stderr, "event=watch status=disconnected\n");
            return 1;
        }
        const nlohmann::json object = watch_frame_json(*received, payload);
        std::printf("%s\n", object.dump().c_str());
        std::fflush(stdout);
    }
    return 0;
}

int run_offline_inspect(const CliOptions& options) {
    const auto summary = inspect_probe_snapshot(options.offline_path);
    if (!summary) {
        std::fprintf(stderr, "event=offline_inspect status=failed error=%s\n",
                     summary.error().c_str());
        return 1;
    }
    print_json(nlohmann::json::parse(summary->to_string()));
    return 0;
}

int run_live(const CliOptions& options) {
    const auto loaded = load_config(options, true);
    if (!loaded) {
        std::fprintf(stderr, "event=startup status=failed error=%s\n", loaded.error().c_str());
        return 1;
    }
    ProbeConfig config = *loaded;
    if (!probe_any_source_enabled(config)) {
        return run_default_disabled();
    }
    if (const auto valid = validate_probe_config(config, true); !valid) {
        std::fprintf(stderr, "event=startup status=failed error=%s\n", valid.error().c_str());
        return 1;
    }
    LinuxProbePlatform platform;
    ProbeHealthRegistry health;
    health.set_lifecycle(proto::ProbeLifecycleState::Starting);
    const ProbeResourcePlan plan = compute_probe_resource_plan(config);
    proto::ProbeResourceLimitsStatus resource_status{};
    const auto resources =
        verify_and_apply_resource_limits(platform, config, plan, resource_status);
    if (!resources) {
        health.set_lifecycle(proto::ProbeLifecycleState::Failed);
        std::fprintf(stderr, "event=startup status=failed error=%s\n", resources.error().c_str());
        return 1;
    }
    health.set_resource_status(resource_status);
    std::atomic<bool> stop{false};
    ProbeSignalGuard signals;
    ProbeService service;
    const auto initialized = service.initialize(config, platform, health, stop);
    if (!initialized) {
        health.set_lifecycle(proto::ProbeLifecycleState::Failed);
        std::fprintf(stderr, "event=startup status=failed error=%s\n", initialized.error().c_str());
        return 1;
    }
    if (!service.selector_diagnostics().empty()) {
        std::fprintf(stderr, "event=selectors status=degraded diagnostic=%s\n",
                     service.selector_diagnostics().c_str());
    }
    const bool retain_admin = config_retains_capability_after_init(config);
    const auto dropped = drop_capabilities_after_init(platform, config, retain_admin);
    if (!dropped) {
        health.set_lifecycle(proto::ProbeLifecycleState::Failed);
        service.stop_and_join();
        std::fprintf(stderr, "event=startup status=failed error=capability_drop\n");
        return 1;
    }
    health.set_privileges_dropped(true);
    const auto started = service.start();
    if (!started) {
        health.set_lifecycle(proto::ProbeLifecycleState::Failed);
        service.stop_and_join();
        std::fprintf(stderr, "event=startup status=failed error=%s\n", started.error().c_str());
        return 1;
    }
    while (!signals.stop_requested() && !stop.load(std::memory_order_acquire)) {
        struct timespec ts{0, 100'000'000};
        static_cast<void>(::nanosleep(&ts, nullptr));
    }
    health.set_lifecycle(proto::ProbeLifecycleState::Stopping);
    stop.store(true, std::memory_order_release);
    service.stop_and_join();
    health.set_lifecycle(proto::ProbeLifecycleState::Stopped);
    return 0;
}

} // namespace

int run_probe_cli(int argc, const char* const argv[]) noexcept {
    const auto parsed = parse_cli(argc, argv);
    if (!parsed) {
        std::fprintf(stderr, "error: %s\n", parsed.error().c_str());
        std::fputs(std::string(probe_cli_help()).c_str(), stderr);
        return 2;
    }
    const CliOptions& options = *parsed;
    switch (options.mode) {
        case CliMode::Help:           return run_help();
        case CliMode::ValidateConfig: return run_validate(options);
        case CliMode::Status:         return run_status(options);
        case CliMode::Clients:        return run_clients(options);
        case CliMode::Metrics:        return run_metrics(options);
        case CliMode::Values:         return run_values(options);
        case CliMode::Watch:          return run_watch(options);
        case CliMode::OfflineCapture: return run_offline_capture(options);
        case CliMode::OfflineInspect: return run_offline_inspect(options);
        case CliMode::Default:        return run_live(options);
    }
    return 2;
}

} // namespace nexigen::tools::probe
