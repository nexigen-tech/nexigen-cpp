// nexigen::tools::probe — nexigen-probe CLI modes.
#include "nexigen/tools/probe/probe_cli.hpp"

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

namespace nexigen::tools::probe {

namespace {

namespace proto = protocol;

enum class CliMode {
    Default,
    Help,
    ValidateConfig,
    Status,
    Clients,
    Metrics,
    Values,
    Watch,
    OfflineCapture,
    OfflineInspect
};

struct CliOptions {
    CliMode mode = CliMode::Default;
    std::string config_path{};
    std::string offline_path{};
    bool has_source = false;
    proto::ProbeSourceKind source = proto::ProbeSourceKind::Pmu;
    std::string metric{};
    std::string entity{};
    std::string cgroup{};
    std::string device{};
    bool table = false;
};

constexpr const char* kHelp =
    "nexigen-probe — opt-in read-only L2 host probe\n"
    "\n"
    "Usage: nexigen-probe [OPTIONS]\n"
    "\n"
    "Modes:\n"
    "  --config <path>            Load ProbeConfig JSON (live serving if sources enabled)\n"
    "  --validate-config          Validate config and print capability/source diagnostics\n"
    "  --status                   Read-only status query (ProbeHealthStatus JSON/table)\n"
    "  --clients                  Read-only ListClients query\n"
    "  --metrics                  Read-only ListMetrics catalog query\n"
    "  --values                   Read-only paged QueryValues query\n"
    "  --watch                    Read-only JSON-lines stream until SIGINT\n"
    "  --offline-capture <path>   Bounded offline snapshot capture (no IPC endpoint)\n"
    "  --offline-inspect <path>   Validate and summarize an offline snapshot\n"
    "  --help                     Show this help and exit\n"
    "\n"
    "Filters and output:\n"
    "  --source <Pmu|Resctrl|Ebpf|Nvme|Gpu>  Source filter\n"
    "  --metric <name>            Metric filter\n"
    "  --entity <label>           Entity filter\n"
    "  --cgroup <path>            Cgroup filter\n"
    "  --device <name>            Device filter\n"
    "  --format <json|table>      One-shot output format (default json)\n";

bool parse_source_name(std::string_view text, proto::ProbeSourceKind& out) noexcept {
    if (proto::from_string(text, out)) return true;
    std::string lower(text);
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    out = proto::ProbeSourceKind::Pmu;
    if (!proto::from_string(lower, out)) {
        // Accept lowercase canonical names.
        struct Map {
            const char* name;
            proto::ProbeSourceKind kind;
        };
        static constexpr Map kMap[] = {{"pmu", proto::ProbeSourceKind::Pmu},
                                       {"resctrl", proto::ProbeSourceKind::Resctrl},
                                       {"ebpf", proto::ProbeSourceKind::Ebpf},
                                       {"nvme", proto::ProbeSourceKind::Nvme},
                                       {"gpu", proto::ProbeSourceKind::Gpu}};
        for (const auto& entry : kMap) {
            if (lower == entry.name) {
                out = entry.kind;
                return true;
            }
        }
        return false;
    }
    return true;
}

bool set_cli_mode(CliOptions& options, CliMode mode, std::string& error) {
    if (options.mode != CliMode::Default && options.mode != mode) {
        error = "conflicting modes";
        return false;
    }
    options.mode = mode;
    return true;
}

bool apply_help_option(CliOptions& options, const char* /*value*/, std::string& /*error*/) {
    options.mode = CliMode::Help;
    return true;
}

bool apply_config_option(CliOptions& options, const char* value, std::string& error) {
    if (value == nullptr || value[0] == '\0') {
        error = "--config requires a path";
        return false;
    }
    options.config_path = value;
    return true;
}

bool apply_mode_option(CliOptions& options, CliMode mode, const char* /*value*/,
                       std::string& error) {
    return set_cli_mode(options, mode, error);
}

bool apply_offline_option(CliOptions& options, CliMode mode, const char* value,
                          std::string& error) {
    if (value == nullptr || value[0] == '\0') {
        error = mode == CliMode::OfflineCapture ? "--offline-capture requires a path"
                                                : "--offline-inspect requires a path";
        return false;
    }
    if (!set_cli_mode(options, mode, error)) return false;
    options.offline_path = value;
    return true;
}

bool apply_source_option(CliOptions& options, const char* value, std::string& error) {
    if (value == nullptr || !parse_source_name(value, options.source)) {
        error = "--source: invalid source name";
        return false;
    }
    options.has_source = true;
    return true;
}

bool apply_label_option(std::string& destination, std::size_t limit, bool& has_value,
                        const char* option, const char* value, std::string& error) {
    if (value == nullptr || std::string_view(value).size() >= limit) {
        error = std::string(option) + ": invalid value";
        return false;
    }
    destination = value;
    has_value = true;
    return true;
}

bool apply_metric_option(CliOptions& options, const char* value, std::string& error) {
    bool present = false;
    return apply_label_option(options.metric, 48U, present, "--metric", value, error);
}

bool apply_entity_option(CliOptions& options, const char* value, std::string& error) {
    bool present = false;
    return apply_label_option(options.entity, 64U, present, "--entity", value, error);
}

bool apply_cgroup_option(CliOptions& options, const char* value, std::string& error) {
    bool present = false;
    return apply_label_option(options.cgroup, 128U, present, "--cgroup", value, error);
}

bool apply_device_option(CliOptions& options, const char* value, std::string& error) {
    bool present = false;
    return apply_label_option(options.device, 64U, present, "--device", value, error);
}

bool apply_format_option(CliOptions& options, const char* value, std::string& error) {
    if (value == nullptr ||
        (std::string_view(value) != "json" && std::string_view(value) != "table")) {
        error = "--format: expected json or table";
        return false;
    }
    options.table = std::string_view(value) == "table";
    return true;
}

bool apply_validate_option(CliOptions& options, const char* value, std::string& error) {
    return apply_mode_option(options, CliMode::ValidateConfig, value, error);
}
bool apply_status_option(CliOptions& options, const char* value, std::string& error) {
    return apply_mode_option(options, CliMode::Status, value, error);
}
bool apply_clients_option(CliOptions& options, const char* value, std::string& error) {
    return apply_mode_option(options, CliMode::Clients, value, error);
}
bool apply_metrics_option(CliOptions& options, const char* value, std::string& error) {
    return apply_mode_option(options, CliMode::Metrics, value, error);
}
bool apply_values_option(CliOptions& options, const char* value, std::string& error) {
    return apply_mode_option(options, CliMode::Values, value, error);
}
bool apply_watch_option(CliOptions& options, const char* value, std::string& error) {
    return apply_mode_option(options, CliMode::Watch, value, error);
}
bool apply_offline_capture_option(CliOptions& options, const char* value, std::string& error) {
    return apply_offline_option(options, CliMode::OfflineCapture, value, error);
}
bool apply_offline_inspect_option(CliOptions& options, const char* value, std::string& error) {
    return apply_offline_option(options, CliMode::OfflineInspect, value, error);
}

struct CliOptionSpec {
    const char* name;
    bool takes_value;
    bool (*apply)(CliOptions&, const char*, std::string&);
};

constexpr CliOptionSpec kCliOptions[] = {
    {"--help", false, &apply_help_option},
    {"-h", false, &apply_help_option},
    {"--config", true, &apply_config_option},
    {"--validate-config", false, &apply_validate_option},
    {"--status", false, &apply_status_option},
    {"--clients", false, &apply_clients_option},
    {"--metrics", false, &apply_metrics_option},
    {"--values", false, &apply_values_option},
    {"--watch", false, &apply_watch_option},
    {"--offline-capture", true, &apply_offline_capture_option},
    {"--offline-inspect", true, &apply_offline_inspect_option},
    {"--source", true, &apply_source_option},
    {"--metric", true, &apply_metric_option},
    {"--entity", true, &apply_entity_option},
    {"--cgroup", true, &apply_cgroup_option},
    {"--device", true, &apply_device_option},
    {"--format", true, &apply_format_option},
};

const CliOptionSpec* find_cli_option(std::string_view arg) noexcept {
    for (const auto& spec : kCliOptions) {
        if (arg == spec.name) return &spec;
    }
    return nullptr;
}

core::Result<CliOptions, std::string> parse_cli(int argc, const char* const argv[]) {
    CliOptions options{};
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        const CliOptionSpec* spec = find_cli_option(arg);
        if (spec == nullptr) {
            return std::unexpected("unknown option: " + std::string(arg));
        }
        const char* value = nullptr;
        if (spec->takes_value) {
            ++i;
            if (i >= argc) return std::unexpected(std::string(spec->name) + " requires a value");
            value = argv[i];
        }
        std::string error;
        if (!spec->apply(options, value, error)) {
            return std::unexpected(error);
        }
    }
    return options;
}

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

struct OfflineCollectors {
    ProbePmuCollector pmu{};
    ProbeResctrlCollector resctrl{};
    ProbeEbpfCollector ebpf{};
    ProbeNvmeCollector nvme{};
    ProbeGpuCollector gpu{};
};

struct OfflineRuntime;

struct OfflineSourceState {
    OfflineRuntime* runtime = nullptr;
    OfflineCollectors* collectors = nullptr;
    int index = 0;
};

nexigen::core::Status offline_source_tick(void* state, ProbePlatform& platform,
                                          std::int64_t t_mono_ns, std::uint64_t t_utc_ns,
                                          bool utc_valid, std::uint64_t& sequence,
                                          ProbeSampleEmitter emit, void* emit_context) noexcept {
    auto* source = static_cast<OfflineSourceState*>(state);
    auto& collectors = *source->collectors;
    switch (source->index) {
        case 0:
            return pmu_collector_sample(collectors.pmu, platform, t_mono_ns, t_utc_ns, utc_valid,
                                        sequence, emit, emit_context);
        case 1:
            return resctrl_collector_sample(collectors.resctrl, platform, t_mono_ns, t_utc_ns,
                                            utc_valid, sequence, emit, emit_context);
        case 2:
            return ebpf_collector_sample(collectors.ebpf, platform, t_mono_ns, t_utc_ns, utc_valid,
                                         sequence, emit, emit_context);
        case 3:
            return nvme_collector_sample(collectors.nvme, platform, t_mono_ns, t_utc_ns, utc_valid,
                                         sequence, emit, emit_context);
        case 4:
            return gpu_collector_sample(collectors.gpu, platform, t_mono_ns, t_utc_ns, utc_valid,
                                        sequence, emit, emit_context);
        default: return {};
    }
}

struct OfflineEmitter {
    ProbeClientQueue* queue = nullptr;
    std::uint8_t* batch_buffer = nullptr;
    bool failed = false;
    bool overflowed = false;
};

bool offline_queue_record(OfflineEmitter& emitter, std::uint16_t record_type, std::uint16_t flags,
                          std::span<const std::uint8_t> payload) noexcept {
    if (emitter.failed || emitter.queue == nullptr) return false;
    proto::ProbeFrameHeader header{};
    header.magic = proto::probe_frame_magic;
    header.kind = record_type;
    header.flags = flags;
    header.schema_version = proto::probe_schema_version;
    header.payload_size = static_cast<std::uint32_t>(payload.size());
    if (!emitter.queue->try_enqueue(header, payload)) {
        emitter.overflowed = true;
        return false;
    }
    return true;
}

void offline_emit(void* context, const ProbeSampleEvent& event) noexcept {
    auto* emitter = static_cast<OfflineEmitter*>(context);
    if (emitter == nullptr || emitter->failed || emitter->overflowed || emitter->queue == nullptr) {
        return;
    }
    if ((event.flags & probe_sample_flag_gap) != 0) {
        proto::ProbeGapMarker gap{};
        gap.start_mono_ns = event.t_mono_ns;
        gap.end_mono_ns = event.t_mono_ns;
        gap.lost_count = 1;
        gap.reason = (event.flags & probe_sample_flag_counter_reset) != 0
                         ? proto::ProbeGapReason::CounterReset
                         : proto::ProbeGapReason::SourceUnavailable;
        std::array<std::uint8_t, proto::probe_gap_marker_encoded_size> payload{};
        if (!proto::encode_probe_gap_marker(payload, gap)) {
            emitter->failed = true;
            return;
        }
        static_cast<void>(offline_queue_record(*emitter, probe_offline_record_gap, 0, payload));
        return;
    }
    proto::ProbeBatch batch{};
    batch.schema_version = 1;
    batch.series_count = 1;
    auto& envelope = batch.series[0];
    envelope.schema_version = 1;
    envelope.point_count = 1;
    envelope.labels = event.labels;
    envelope.t_mono_ns[0] = event.t_mono_ns;
    envelope.t_utc_ns[0] = event.t_utc_ns;
    envelope.values[0] = event.value;
    if ((event.flags & probe_sample_flag_utc_valid) != 0) envelope.utc_valid_bits = 1U;
    if (!proto::encode_probe_batch(
            std::span<std::uint8_t>(emitter->batch_buffer, proto::probe_batch_encoded_size),
            batch)) {
        emitter->failed = true;
        return;
    }
    static_cast<void>(offline_queue_record(
        *emitter, probe_offline_record_batch, 0,
        std::span<const std::uint8_t>(emitter->batch_buffer, proto::probe_batch_encoded_size)));
}

void merge_offline_placement(proto::ProbePlacementStatus& destination,
                             const proto::ProbePlacementStatus& source) noexcept {
    destination.applied_roles_mask |= source.applied_roles_mask;
    destination.failed_roles_mask |= source.failed_roles_mask;
}

struct OfflineRuntime {
    ProbeConfig config{};
    std::string target{};
    OfflineCollectors collectors{};
    proto::ProbePlacementStatus placement{};
    proto::ProbeResourceLimitsStatus resource_status{};
    ProbeOfflineWriter writer{};
    ProbeClientQueue queue{};
    std::uint16_t enabled_mask = 0;
    ProbePlatform* platform = nullptr;
    ProbeHealthRegistry* health = nullptr;
    std::atomic<bool> stop{false};
    std::atomic<bool> producer_done{false};
    std::atomic<bool> abort_requested{false};
    std::atomic<bool> writer_failed{false};
    std::atomic<int> writer_startup{0};
    proto::ProbePlacementStatus writer_placement{};
    std::string writer_error{};
    std::array<ProbeSampleRing, 5> rings{};
    std::array<ProbeSourceLoopContext, 5> source_loops{};
    std::array<OfflineSourceState, 5> source_states{};
    std::array<pthread_t, 5> source_threads{};
    std::array<bool, 5> source_started{};
    std::array<std::atomic<std::uint8_t>, 5> source_startup{};
    pthread_t writer_thread{};
    bool writer_started = false;
};

void* offline_source_thread_entry(void* arg) {
    auto* source = static_cast<OfflineSourceState*>(arg);
    auto& runtime = *source->runtime;
    auto& loop = runtime.source_loops[static_cast<std::size_t>(source->index)];
    const auto status = run_probe_source_loop(loop, source, &offline_source_tick);
    if (!status && loop.startup_result != nullptr) {
        loop.startup_result->store(2U, std::memory_order_release);
    }
    return nullptr;
}

void* offline_writer_thread_entry(void* arg) {
    auto& runtime = *static_cast<OfflineRuntime*>(arg);
    if (runtime.platform == nullptr || runtime.health == nullptr) {
        runtime.writer_startup.store(3, std::memory_order_release);
        runtime.writer_error = "offline writer: missing runtime";
        return nullptr;
    }
    const auto applied = apply_role_placement(*runtime.platform, runtime.config.placement,
                                              ProbeThreadRole::OfflineWriter, "probe-offline",
                                              runtime.writer_placement);
    const bool role_ok =
        applied.has_value() && (runtime.writer_placement.failed_roles_mask &
                                probe_role_bit(ProbeThreadRole::OfflineWriter)) == 0;
    runtime.health->mark_placement_role(probe_role_bit(ProbeThreadRole::OfflineWriter), role_ok);
    if (!applied) {
        runtime.writer_startup.store(2, std::memory_order_release);
        return nullptr;
    }
    const auto opened = runtime.writer.open(runtime.target, runtime.config.offline.max_bytes,
                                            runtime.config.offline.max_samples,
                                            runtime.config.ipc.max_payload_bytes);
    if (!opened) {
        runtime.writer_error = opened.error();
        runtime.writer_startup.store(3, std::memory_order_release);
        return nullptr;
    }
    runtime.writer_startup.store(1, std::memory_order_release);
    while (!runtime.abort_requested.load(std::memory_order_acquire) &&
           (!runtime.producer_done.load(std::memory_order_acquire) || runtime.queue.depth() > 0U)) {
        std::size_t slot_size = 0;
        const auto* slot = runtime.queue.peek_slot(slot_size);
        if (slot == nullptr) {
            ::usleep(100);
            continue;
        }
        const auto decoded_header = proto::decode_frame_header(
            std::span<const std::uint8_t>(slot, 32), runtime.config.ipc.max_payload_bytes);
        if (!decoded_header) {
            runtime.writer_failed.store(true, std::memory_order_release);
            break;
        }
        const auto header = *decoded_header;
        const auto payload = std::span<const std::uint8_t>(slot + 32, slot_size - 32U);
        const auto written = runtime.writer.write_record(header.kind, header.flags, payload);
        runtime.queue.commit_pop(slot_size);
        if (!written) {
            runtime.writer_failed.store(true, std::memory_order_release);
            break;
        }
    }
    return nullptr;
}

bool prepare_offline_capture(const CliOptions& options, ProbePlatform& platform,
                             ProbeHealthRegistry& health, OfflineRuntime& runtime,
                             std::string& error) {
    const auto loaded = load_config(options, true);
    if (!loaded) {
        error = loaded.error();
        return false;
    }
    runtime.config = *loaded;
    runtime.platform = &platform;
    runtime.health = &health;
    runtime.target =
        options.offline_path.empty() ? runtime.config.offline.capture_path : options.offline_path;
    if (runtime.target.empty()) {
        error = "missing path";
        return false;
    }
    if (const auto valid = validate_probe_config(runtime.config, false); !valid) {
        error = valid.error();
        return false;
    }
    proto::ProbePlacementStatus main_placement{};
    if (!apply_role_placement(platform, runtime.config.placement, ProbeThreadRole::Main,
                              "probe-main", main_placement)) {
        error = "placement.main: required placement failed";
        return false;
    }
    runtime.placement = main_placement;
    const ProbeResourcePlan plan = compute_probe_resource_plan(runtime.config);
    const auto resources =
        verify_and_apply_resource_limits(platform, runtime.config, plan, runtime.resource_status);
    if (!resources) {
        error = resources.error();
        return false;
    }
    health.set_resource_status(runtime.resource_status);
    runtime.enabled_mask = probe_enabled_source_mask(runtime.config);
    std::string unresolved;
    const auto selectors = resolve_probe_selectors(platform, runtime.config, unresolved);
    if (!selectors) {
        error = "selectors";
        return false;
    }
    auto& collectors = runtime.collectors;
    static_cast<void>(
        pmu_collector_initialize(collectors.pmu, platform, runtime.config, *selectors));
    static_cast<void>(resctrl_collector_initialize(collectors.resctrl, platform, runtime.config));
    static_cast<void>(
        ebpf_collector_initialize(collectors.ebpf, platform, runtime.config, *selectors));
    static_cast<void>(
        nvme_collector_initialize(collectors.nvme, platform, runtime.config, *selectors));
    static_cast<void>(
        gpu_collector_initialize(collectors.gpu, platform, runtime.config, *selectors));
    for (std::size_t i = 0; i < 5U; ++i) {
        if ((runtime.enabled_mask & (1U << i)) == 0U) continue;
        if (!runtime.rings[i].initialize(runtime.config.sources[i].ring_slots)) {
            error = "offline ring allocation failed";
            return false;
        }
    }
    if (!runtime.queue.initialize(16U, runtime.config.ipc.max_payload_bytes)) {
        error = "offline queue allocation failed";
        return false;
    }
    const bool retain_admin = config_retains_capability_after_init(runtime.config);
    if (!drop_capabilities_after_init(platform, runtime.config, retain_admin)) {
        error = "capability_drop";
        return false;
    }
    health.set_privileges_dropped(true);
    health.set_placement_status(runtime.placement);
    return true;
}

bool start_offline_sources(OfflineRuntime& runtime, ProbePlatform& platform,
                           ProbeHealthRegistry& health) {
    for (std::size_t i = 0; i < 5U; ++i) {
        if ((runtime.enabled_mask & (1U << i)) == 0U) continue;
        auto& loop = runtime.source_loops[i];
        loop.platform = &platform;
        loop.placement = runtime.config.placement;
        loop.source_config = runtime.config.sources[i];
        loop.role = static_cast<ProbeThreadRole>(
            static_cast<std::uint8_t>(ProbeThreadRole::SourcePmu) + static_cast<std::uint8_t>(i));
        loop.source = static_cast<proto::ProbeSourceKind>(i);
        loop.thread_name = probe_role_name(loop.role);
        loop.sampling_interval_ms = runtime.config.sampling_interval_ms;
        loop.stop = &runtime.stop;
        loop.ring = &runtime.rings[i];
        loop.health = &health;
        loop.placement_status = {};
        loop.startup_result = &runtime.source_startup[i];
        runtime.source_startup[i].store(0U, std::memory_order_relaxed);
        runtime.source_states[i] =
            OfflineSourceState{&runtime, &runtime.collectors, static_cast<int>(i)};
        if (pthread_create(&runtime.source_threads[i], nullptr, &offline_source_thread_entry,
                           &runtime.source_states[i]) != 0) {
            return false;
        }
        runtime.source_started[i] = true;
    }
    return true;
}

void join_offline_sources(OfflineRuntime& runtime) noexcept {
    runtime.stop.store(true, std::memory_order_release);
    for (std::size_t i = 0; i < 5U; ++i) {
        if (!runtime.source_started[i]) continue;
        static_cast<void>(pthread_join(runtime.source_threads[i], nullptr));
        runtime.source_started[i] = false;
        merge_offline_placement(runtime.placement, runtime.source_loops[i].placement_status);
    }
}

void join_offline_writer(OfflineRuntime& runtime) noexcept {
    if (!runtime.writer_started) return;
    static_cast<void>(pthread_join(runtime.writer_thread, nullptr));
    runtime.writer_started = false;
    merge_offline_placement(runtime.placement, runtime.writer_placement);
}

bool any_offline_source_failed(const OfflineRuntime& runtime) noexcept {
    for (std::size_t i = 0; i < 5U; ++i) {
        if ((runtime.enabled_mask & (1U << i)) == 0U) continue;
        if (runtime.source_startup[i].load(std::memory_order_acquire) != 1U) return true;
    }
    return false;
}

void wait_offline_startup(const OfflineRuntime& runtime, const ProbeSignalGuard& signals) noexcept {
    for (std::size_t i = 0; i < 5U; ++i) {
        if ((runtime.enabled_mask & (1U << i)) == 0U) continue;
        while (runtime.source_startup[i].load(std::memory_order_acquire) == 0U &&
               !signals.stop_requested()) {
            ::usleep(1000);
        }
    }
}

void shutdown_offline_collectors(OfflineRuntime& runtime) noexcept {
    if (runtime.platform == nullptr) return;
    if (runtime.collectors.pmu.state != protocol::ProbeSourceState::Disabled) {
        pmu_collector_shutdown(runtime.collectors.pmu, *runtime.platform);
    }
    ebpf_collector_shutdown(runtime.collectors.ebpf, *runtime.platform);
    nvme_collector_shutdown(runtime.collectors.nvme, *runtime.platform);
}

void emit_offline_ring_drop_gap(OfflineRuntime& runtime, OfflineEmitter& emitter,
                                std::size_t source, std::uint64_t lost,
                                std::int64_t start_time) noexcept {
    const std::int64_t end = runtime.rings[source].last_drop_mono_ns();
    const std::int64_t start = (start_time > 0 && end >= start_time) ? start_time : end;
    proto::ProbeGapMarker gap{};
    gap.start_mono_ns = start;
    gap.end_mono_ns = end;
    gap.lost_count = lost;
    gap.reason = proto::ProbeGapReason::BufferOverflow;
    std::array<std::uint8_t, proto::probe_gap_marker_encoded_size> payload{};
    if (!proto::encode_probe_gap_marker(payload, gap)) {
        emitter.failed = true;
        return;
    }
    static_cast<void>(offline_queue_record(emitter, probe_offline_record_gap, 0, payload));
}

void drain_offline_rings(OfflineRuntime& runtime, OfflineEmitter& emitter,
                         std::array<std::uint64_t, 5>& last_dropped,
                         std::array<std::int64_t, 5>& last_time) noexcept {
    for (std::size_t source = 0; source < 5U; ++source) {
        if ((runtime.enabled_mask & (1U << source)) == 0U) continue;
        ProbeSampleEvent event{};
        while (!emitter.failed && !emitter.overflowed && runtime.rings[source].try_pop(event)) {
            last_time[source] = event.t_mono_ns;
            offline_emit(&emitter, event);
        }
        const std::uint64_t dropped = runtime.rings[source].dropped();
        if (dropped > last_dropped[source]) {
            const std::uint64_t lost = dropped - last_dropped[source];
            last_dropped[source] = dropped;
            emit_offline_ring_drop_gap(runtime, emitter, source, lost, last_time[source]);
        }
    }
}

bool enqueue_offline_health(OfflineRuntime& runtime, OfflineEmitter& emitter) {
    proto::ProbeHealthStatus snapshot{};
    if (runtime.health != nullptr) snapshot = runtime.health->snapshot();
    snapshot.lifecycle = proto::ProbeLifecycleState::Stopping;
    snapshot.placement = runtime.placement;
    snapshot.resources = runtime.resource_status;
    std::array<std::uint8_t, proto::probe_health_status_encoded_size> payload{};
    if (!proto::encode_probe_health_status(payload, snapshot)) return false;
    proto::ProbeFrameHeader header{};
    header.magic = proto::probe_frame_magic;
    header.kind = probe_offline_record_health;
    header.flags = 0;
    header.schema_version = proto::probe_schema_version;
    header.payload_size = static_cast<std::uint32_t>(payload.size());
    for (int attempt = 0; attempt < 10000; ++attempt) {
        if (runtime.queue.try_enqueue(header, payload)) return true;
        if (runtime.writer_failed.load(std::memory_order_acquire)) return false;
        ::usleep(100);
    }
    emitter.overflowed = true;
    return false;
}

void capture_offline_loop(OfflineRuntime& runtime, ProbePlatform& platform,
                          const ProbeSignalGuard& signals, OfflineEmitter& emitter,
                          bool& limit_stop) {
    std::array<std::uint64_t, 5> last_dropped{};
    std::array<std::int64_t, 5> last_time{};
    if (runtime.enabled_mask == 0U) return;
    const std::int64_t interval_ns =
        static_cast<std::int64_t>(runtime.config.sampling_interval_ms) * 1000000LL;
    std::int64_t deadline = platform.monotonic_raw_ns() + interval_ns;
    std::uint32_t ticks = 0;
    while (!signals.stop_requested() && !runtime.writer_failed.load(std::memory_order_acquire) &&
           !runtime.writer.limit_reached() && !emitter.failed && !emitter.overflowed) {
        const std::int64_t now = platform.monotonic_raw_ns();
        drain_offline_rings(runtime, emitter, last_dropped, last_time);
        if (runtime.writer.limit_reached() || emitter.overflowed || emitter.failed) {
            limit_stop = !emitter.failed;
            break;
        }
        if (now >= deadline) {
            ++ticks;
            deadline = now + interval_ns;
            if (runtime.config.offline.max_samples != 0U &&
                ticks >= runtime.config.offline.max_samples) {
                limit_stop = true;
                break;
            }
        }
        platform.sleep_until(now + 1000000LL, probe_signal_stop_flag());
    }
    if (runtime.writer.limit_reached() || emitter.overflowed) limit_stop = !emitter.failed;
}

int fail_offline_capture(OfflineRuntime& runtime, ProbeHealthRegistry& health, bool abort_writer,
                         const char* message) noexcept {
    if (abort_writer) runtime.abort_requested.store(true, std::memory_order_release);
    join_offline_sources(runtime);
    if (runtime.writer_started) join_offline_writer(runtime);
    if (abort_writer) runtime.writer.abort();
    shutdown_offline_collectors(runtime);
    health.set_lifecycle(proto::ProbeLifecycleState::Failed);
    std::fprintf(stderr, "event=offline_capture status=failed error=%s\n", message);
    return 1;
}

bool start_offline_pipeline(OfflineRuntime& runtime, ProbePlatform& platform,
                            ProbeHealthRegistry& health, const ProbeSignalGuard& signals,
                            std::string& error) {
    if (!start_offline_sources(runtime, platform, health)) {
        error = "source_thread_failed";
        return false;
    }
    wait_offline_startup(runtime, signals);
    if (any_offline_source_failed(runtime)) {
        error = "placement.source";
        return false;
    }
    if (pthread_create(&runtime.writer_thread, nullptr, &offline_writer_thread_entry, &runtime) !=
        0) {
        error = "writer_thread_failed";
        return false;
    }
    runtime.writer_started = true;
    while (runtime.writer_startup.load(std::memory_order_acquire) == 0 &&
           !signals.stop_requested()) {
        ::usleep(1000);
    }
    const int writer_startup = runtime.writer_startup.load(std::memory_order_acquire);
    if (writer_startup != 1) {
        error = writer_startup == 3 ? runtime.writer_error : "placement.offline_writer";
        return false;
    }
    merge_offline_placement(runtime.placement, runtime.writer_placement);
    health.set_placement_status(runtime.placement);
    return true;
}

int run_offline_capture(const CliOptions& options) {
    LinuxProbePlatform platform;
    ProbeHealthRegistry health;
    health.set_lifecycle(proto::ProbeLifecycleState::Starting);
    OfflineRuntime runtime{};
    ProbeSignalGuard signals;
    std::string error;
    if (!prepare_offline_capture(options, platform, health, runtime, error)) {
        health.set_lifecycle(proto::ProbeLifecycleState::Failed);
        std::fprintf(stderr, "event=offline_capture status=failed error=%s\n", error.c_str());
        return 1;
    }
    if (!start_offline_pipeline(runtime, platform, health, signals, error)) {
        return fail_offline_capture(runtime, health, true, error.c_str());
    }
    std::vector<std::uint8_t> batch_buffer(proto::probe_batch_encoded_size);
    OfflineEmitter emitter{&runtime.queue, batch_buffer.data(), false, false};
    bool limit_stop = false;
    capture_offline_loop(runtime, platform, signals, emitter, limit_stop);
    join_offline_sources(runtime);
    if (emitter.failed) {
        return fail_offline_capture(runtime, health, true, "offline_write_failed");
    }
    if (!enqueue_offline_health(runtime, emitter) && emitter.failed) {
        return fail_offline_capture(runtime, health, true, "offline_write_failed");
    }
    runtime.producer_done.store(true, std::memory_order_release);
    join_offline_writer(runtime);
    health.set_placement_status(runtime.placement);
    if (runtime.writer_failed.load(std::memory_order_acquire)) {
        return fail_offline_capture(runtime, health, true, "offline_write_failed");
    }
    shutdown_offline_collectors(runtime);
    const bool stopped_by_signal = signals.stop_requested();
    const bool truncated =
        (limit_stop || emitter.overflowed || runtime.queue.dropped() > 0U) && !stopped_by_signal;
    const auto finalized = runtime.writer.finalize(truncated);
    if (!finalized) {
        health.set_lifecycle(proto::ProbeLifecycleState::Failed);
        std::fprintf(stderr, "event=offline_capture status=failed error=%s\n",
                     finalized.error().c_str());
        return 1;
    }
    health.set_lifecycle(proto::ProbeLifecycleState::Stopped);
    const auto summary =
        inspect_probe_snapshot(runtime.target, runtime.config.ipc.max_payload_bytes);
    if (summary) print_json(nlohmann::json::parse(summary->to_string()));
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

std::string_view probe_cli_help() noexcept {
    return kHelp;
}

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
