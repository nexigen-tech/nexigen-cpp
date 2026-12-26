// nexigen::tools::probe — ProbeConfig loading, strict bounds and validation.
#include "nexigen/tools/probe/probe_config_parse.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <sys/un.h>

#include <nlohmann/json.hpp>

#include <nexigen/tools/probe/protocol/probe_codec.hpp>

#include "generated/json_schema_validation.hpp"

namespace nexigen::tools::probe {

namespace {

using nlohmann::json;

template <class T, class U, class V> constexpr bool in_range(T value, U low, V high) noexcept {
    return value >= low && value <= high;
}

constexpr std::size_t k_max_config_bytes = 1024U * 1024U;
constexpr std::uint32_t k_min_payload_bytes = static_cast<std::uint32_t>(
    protocol::probe_response_encoded_size + protocol::probe_health_status_encoded_size +
    protocol::probe_value_snapshot_encoded_size);

bool valid_selector_cgroup(std::string_view value) {
    constexpr std::string_view prefix = "cgroup:";
    if (!value.starts_with(prefix)) return false;
    const std::string_view path = value.substr(prefix.size());
    if (path.empty() || path.front() != '/') return false;
    if (path.find("..") != std::string_view::npos) return false;
    for (const char c : path) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '/' || c == '_' || c == '-' ||
              c == '.' || c == ':')) {
            return false;
        }
    }
    return true;
}

bool valid_selector_process(std::string_view value) {
    if (value.starts_with("pid:")) {
        const std::string_view digits = value.substr(4);
        if (digits.empty() || digits.size() > 10) return false;
        for (const char c : digits) {
            if (!std::isdigit(static_cast<unsigned char>(c))) return false;
        }
        return true;
    }
    if (value.starts_with("comm:")) {
        const std::string_view name = value.substr(5);
        return !name.empty() && name.size() <= 127 && name.find('/') == std::string_view::npos;
    }
    return false;
}

bool valid_selector_device(std::string_view value) {
    if (value.starts_with("nvme:")) {
        return value.size() > 5 && value.substr(5).find('/') == std::string_view::npos;
    }
    if (value.starts_with("pci:")) {
        return value.size() > 4 && value.substr(4).find('/') == std::string_view::npos;
    }
    if (value.starts_with("drm:")) {
        return value.size() > 4 && value.substr(4).find('/') == std::string_view::npos;
    }
    return false;
}

bool valid_selector_list(const std::vector<std::string>& items, std::size_t max_count,
                         bool (*validator)(std::string_view)) {
    if (items.size() > max_count) return false;
    for (const auto& item : items) {
        if (item.empty() || item.size() > 127 || !validator(item)) return false;
    }
    return true;
}

std::string check_source_configs(const ProbeConfig& config) {
    for (std::uint32_t i = 0; i < 5U; ++i) {
        const auto& source = config.sources[i];
        if (!in_range(source.ring_slots, 64U, 4096U)) {
            return "sources.ring_slots: out of range 64..4096";
        }
        if (!in_range(source.ring_bytes, 65536U, 8U * 1024U * 1024U)) {
            return "sources.ring_bytes: out of range 64 KiB..8 MiB";
        }
        if (static_cast<std::uint64_t>(source.ring_slots) * 384ULL >
            static_cast<std::uint64_t>(source.ring_bytes)) {
            return "sources.ring_bytes: must be >= ring_slots * 384";
        }
    }
    return {};
}

std::string check_ipc_bounds(const ProbeConfig& config) {
    const auto& ipc = config.ipc;
    if (!in_range(ipc.max_payload_bytes, k_min_payload_bytes,
                  protocol::probe_hard_max_payload_bytes)) {
        return "ipc.max_payload_bytes: out of range fixed-response minimum..65536";
    }
    if (!in_range(ipc.max_queued_batches, 4U, 256U)) {
        return "ipc.max_queued_batches: out of range 4..256";
    }
    if (!in_range(ipc.max_clients, 1U, 16U)) {
        return "ipc.max_clients: out of range 1..16";
    }
    if (!in_range(ipc.max_points_per_envelope, 1U, 64U)) {
        return "ipc.max_points_per_envelope: out of range 1..64";
    }
    if (!in_range(ipc.max_series_per_batch, 1U, 8U)) {
        return "ipc.max_series_per_batch: out of range 1..8";
    }
    if (!in_range(ipc.handshake_timeout_ms, 100U, 10000U)) {
        return "ipc.handshake_timeout_ms: out of range 100..10000";
    }
    return {};
}

std::string check_ipc_fields(const ProbeConfig& config) {
    const auto& ipc = config.ipc;
    if (ipc.allowed_peer_uids.size() > 16U) {
        return "ipc.allowed_peer_uids: more than 16 entries";
    }
    if (protocol::probe_series_envelope_encoded_size + 8U > ipc.max_payload_bytes) {
        return "ipc.max_payload_bytes: too small for one series envelope plus batch header";
    }
    if (ipc.socket_path.empty() || ipc.socket_path.size() >= sizeof(sockaddr_un::sun_path)) {
        return "ipc.socket_path: must fit in AF_UNIX sun_path";
    }
    if (ipc.auth_token_file.size() > 4096U) {
        return "ipc.auth_token_file: path too long";
    }
    return {};
}

std::string check_ipc_config(const ProbeConfig& config) {
    const std::string bounds = check_ipc_bounds(config);
    return bounds.empty() ? check_ipc_fields(config) : bounds;
}

std::string check_offline_config(const ProbeConfig& config) {
    const auto& offline = config.offline;
    if (!in_range(offline.max_bytes, 65536ULL, 256ULL * 1024ULL * 1024ULL)) {
        return "offline.max_bytes: out of range 64 KiB..256 MiB";
    }
    if (!in_range(offline.max_samples, 1U, 1000000U)) {
        return "offline.max_samples: out of range 1..1000000";
    }
    return {};
}

std::string check_resource_config(const ProbeConfig& config) {
    const auto& resources = config.resources;
    if (resources.memory_limit_bytes != 0ULL &&
        !in_range(resources.memory_limit_bytes, 1024ULL * 1024ULL, 1024ULL * 1024ULL * 1024ULL)) {
        return "resources.memory_limit_bytes: out of range 1 MiB..1 GiB";
    }
    if (resources.max_open_files != 0ULL && !in_range(resources.max_open_files, 256ULL, 65536ULL)) {
        return "resources.max_open_files: out of range 256..65536";
    }
    const auto& cgroup = resources.cgroup;
    if (!cgroup.expected_path.empty()) {
        if (cgroup.expected_path.front() != '/' ||
            cgroup.expected_path.find("..") != std::string::npos) {
            return "resources.cgroup.expected_path: invalid normalized path";
        }
    }
    if (!in_range(cgroup.cpu_period_us, 1000ULL, 1000000ULL)) {
        return "resources.cgroup.cpu_period_us: out of range 1000..1000000";
    }
    if (cgroup.cpu_quota_us != 0ULL && cgroup.cpu_period_us == 0ULL) {
        return "resources.cgroup.cpu_period_us: must be non-zero";
    }
    return {};
}

bool valid_placement_keys(const json& placement) {
    if (!placement.is_object()) return false;
    static constexpr const char* allowed[] = {"default",    "main",     "sources",
                                              "dispatcher", "endpoint", "offline_writer"};
    for (const auto& [key, value] : placement.items()) {
        const bool known = std::any_of(std::begin(allowed), std::end(allowed),
                                       [&](const char* candidate) { return key == candidate; });
        if (!known) return false;
        if (key == "sources") {
            if (!value.is_object()) return false;
            static constexpr const char* source_keys[] = {"pmu", "resctrl", "ebpf", "nvme", "gpu"};
            for (const auto& [source_key, source_value] : value.items()) {
                const bool source_known =
                    std::any_of(std::begin(source_keys), std::end(source_keys),
                                [&](const char* candidate) { return source_key == candidate; });
                if (!source_known || !source_value.is_object()) return false;
            }
        } else if (!value.is_object()) {
            return false;
        }
    }
    return true;
}

bool validate_placement_object_keys(const nlohmann::json& document) {
    if (!document.is_object()) return false;
    const auto it = document.find("placement");
    if (it == document.end()) return true;
    if (!valid_placement_keys(*it)) return false;
    const auto check_keys = [](const json& object) {
        for (const auto& [key, value] : object.items()) {
            if (key != "cpus" && key != "apply_mode") return false;
            (void)value;
        }
        return true;
    };
    for (const auto& [key, value] : it->items()) {
        if (key == "sources") {
            for (const auto& [source_key, source_value] : value.items()) {
                (void)source_key;
                if (!check_keys(source_value)) return false;
            }
        } else if (!check_keys(value)) {
            return false;
        }
    }
    return true;
}

bool validate_top_level_keys(const nlohmann::json& document) {
    if (!document.is_object()) return false;
    static constexpr const char* allowed[] = {"config_version",
                                              "sampling_interval_ms",
                                              "sources",
                                              "selectors",
                                              "ipc",
                                              "offline",
                                              "placement",
                                              "resources",
                                              "run_as_uid",
                                              "run_as_gid"};
    for (const auto& [key, value] : document.items()) {
        (void)value;
        const bool known = std::any_of(std::begin(allowed), std::end(allowed),
                                       [&](const char* candidate) { return key == candidate; });
        if (!known) return false;
    }
    return true;
}

bool validate_source_keys(const nlohmann::json& document) {
    const auto it = document.find("sources");
    if (it == document.end()) return true;
    if (!it->is_object()) return false;
    static constexpr const char* allowed[] = {"pmu", "resctrl", "ebpf", "nvme", "gpu"};
    for (const auto& [key, value] : it->items()) {
        (void)value;
        const bool known = std::any_of(std::begin(allowed), std::end(allowed),
                                       [&](const char* candidate) { return key == candidate; });
        if (!known) return false;
    }
    return true;
}

} // namespace

std::uint16_t probe_enabled_source_mask(const ProbeConfig& config) noexcept {
    std::uint16_t mask = 0;
    for (std::uint32_t i = 0; i < 5U; ++i) {
        if (config.sources[i].enabled) {
            mask |= static_cast<std::uint16_t>(1U << i);
        }
    }
    return mask;
}

bool probe_any_source_enabled(const ProbeConfig& config) noexcept {
    return probe_enabled_source_mask(config) != 0;
}

core::Result<void, std::string> validate_probe_header(const ProbeConfig& config) {
    if (config.config_version != 1U) {
        return std::unexpected("config_version: must be 1");
    }
    if (!in_range(config.sampling_interval_ms, 100U, 60000U)) {
        return std::unexpected("sampling_interval_ms: out of range 100..60000");
    }
    return {};
}

core::Result<void, std::string> validate_probe_selectors_config(const ProbeConfig& config) {
    if (!valid_selector_list(config.selectors.allowed_cgroups, 64U, &valid_selector_cgroup)) {
        return std::unexpected("selectors.allowed_cgroups: invalid or too many entries");
    }
    if (!valid_selector_list(config.selectors.allowed_processes, 64U, &valid_selector_process)) {
        return std::unexpected("selectors.allowed_processes: invalid or too many entries");
    }
    if (!valid_selector_list(config.selectors.allowed_devices, 32U, &valid_selector_device)) {
        return std::unexpected("selectors.allowed_devices: invalid or too many entries");
    }
    return {};
}

core::Result<void, std::string> validate_probe_sections(const ProbeConfig& config) {
    if (const std::string error = check_source_configs(config); !error.empty()) {
        return std::unexpected(error);
    }
    if (const std::string error = check_ipc_config(config); !error.empty()) {
        return std::unexpected(error);
    }
    if (const std::string error = check_offline_config(config); !error.empty()) {
        return std::unexpected(error);
    }
    if (const std::string error = check_resource_config(config); !error.empty()) {
        return std::unexpected(error);
    }
    return {};
}

core::Result<void, std::string> validate_probe_runtime(const ProbeConfig& config,
                                                       bool require_live) {
    const bool drops_identity = config.run_as_uid != 0U || config.run_as_gid != 0U;
    if (drops_identity && probe_any_source_enabled(config) &&
        config.sources[static_cast<std::size_t>(protocol::ProbeSourceKind::Nvme)].enabled) {
        return std::unexpected("run_as_uid/run_as_gid: rejected while NVMe retains CAP_SYS_ADMIN");
    }
    if (!require_live || !probe_any_source_enabled(config) || !config.ipc.enabled) {
        return {};
    }
    if (config.ipc.allowed_peer_uids.empty()) {
        return std::unexpected("ipc.allowed_peer_uids: live mode requires non-empty list");
    }
    if (config.ipc.auth_token_file.empty()) {
        return std::unexpected("ipc.auth_token_file: live mode requires a token file");
    }
    return {};
}

core::Result<void, std::string> validate_probe_config(const ProbeConfig& config,
                                                      bool require_live) {
    for (const auto& check :
         {validate_probe_header(config), validate_probe_selectors_config(config),
          validate_probe_sections(config), validate_probe_runtime(config, require_live)}) {
        if (!check) return std::unexpected(check.error());
    }
    return {};
}

core::Result<ProbeConfig, std::string> parse_probe_config_json(const nlohmann::json& document) {
    if (!document.is_object()) {
        return std::unexpected("config: expected JSON object");
    }
    if (!document.contains("config_version")) {
        return std::unexpected("config_version: missing required field");
    }
    if (!validate_top_level_keys(document)) {
        return std::unexpected("config: unknown top-level field");
    }
    if (!validate_source_keys(document)) {
        return std::unexpected("sources: unknown source key");
    }
    if (!validate_placement_object_keys(document)) {
        return std::unexpected("placement: unknown role or field");
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_probe_config(document, failure)) {
        return std::unexpected("config: wrong-typed or invalid field");
    }
    ProbeConfig config{};
    if (!parse_probe_config_strict(document, config)) {
        return std::unexpected("config: wrong-typed or invalid field");
    }
    const auto valid = validate_probe_config(config, false);
    if (!valid) {
        return std::unexpected(valid.error());
    }
    return config;
}

core::Result<ProbeConfig, std::string> parse_probe_config_text(std::string_view text) {
    nlohmann::json document;
    // Parse non-throwing under JSON_NOEXCEPTION=1.
    if (!nlohmann::json::accept(text)) {
        return std::unexpected("config: malformed JSON");
    }
    document = nlohmann::json::parse(text.begin(), text.end(), nullptr, false);
    if (document.is_discarded()) {
        return std::unexpected("config: malformed JSON");
    }
    return parse_probe_config_json(document);
}

core::Result<ProbeConfig, std::string> load_probe_config_file(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return std::unexpected("config: cannot open " + path);
    }
    std::ostringstream buffer;
    std::array<char, 4096> chunk{};
    std::size_t total = 0;
    while (input) {
        input.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        const auto got = static_cast<std::size_t>(input.gcount());
        if (got == 0) break;
        total += got;
        if (total > k_max_config_bytes) {
            return std::unexpected("config: file exceeds 1 MiB bound");
        }
        buffer.write(chunk.data(), static_cast<std::streamsize>(got));
    }
    if (input.bad() || !input.eof()) {
        return std::unexpected("config: read failed");
    }
    return parse_probe_config_text(buffer.str());
}

} // namespace nexigen::tools::probe
