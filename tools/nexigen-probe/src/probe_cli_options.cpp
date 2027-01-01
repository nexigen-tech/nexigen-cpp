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

#include "probe_cli_options.hpp"

namespace nexigen::tools::probe {

namespace {

namespace proto = protocol;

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

} // namespace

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

std::string_view probe_cli_help() noexcept {
    return kHelp;
}

} // namespace nexigen::tools::probe
