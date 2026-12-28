// nexigen::tools::probe — configuration and summary cold-path serialization.
#include <algorithm>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json.hpp>

#include <nexigen/core/json_field.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

#include "nexigen/tools/probe/probe_config.hpp"
#include "nexigen/tools/probe/probe_snapshot_summary.hpp"
#include "nexigen/tools/probe/probe_source_config.hpp"
#include "nexigen/tools/probe/probe_selectors.hpp"
#include "nexigen/tools/probe/probe_ipc_config.hpp"
#include "nexigen/tools/probe/probe_offline_config.hpp"
#include "nexigen/tools/probe/probe_thread_placement.hpp"
#include "nexigen/tools/probe/probe_source_placements.hpp"
#include "nexigen/tools/probe/probe_placement_config.hpp"
#include "nexigen/tools/probe/probe_cgroup_limits_config.hpp"
#include "nexigen/tools/probe/probe_resource_limits_config.hpp"

namespace nexigen::tools::probe {
namespace {

using nlohmann::json;

bool json_bool(const json& j, const char* key, bool& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    if (!it->is_boolean()) return false;
    out = it->get<bool>();
    return true;
}
bool json_u32(const json& j, const char* key, std::uint32_t& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    return core::json_field::to_unsigned(*it, out);
}
bool json_u64(const json& j, const char* key, std::uint64_t& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    return core::json_field::to_unsigned(*it, out);
}
bool json_i64(const json& j, const char* key, std::int64_t& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    return core::json_field::to_signed(*it, out);
}
bool json_string_field(const json& j, const char* key, std::string& out) {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    if (!it->is_string()) return false;
    out = it->get<std::string>();
    return true;
}
bool json_vec_string(const json& j, const char* key, std::vector<std::string>& out) {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    if (!it->is_array()) return false;
    std::vector<std::string> parsed;
    parsed.reserve(it->size());
    for (const auto& item : *it) {
        if (!item.is_string()) return false;
        parsed.push_back(item.get<std::string>());
    }
    out = std::move(parsed);
    return true;
}
bool json_vec_u32(const json& j, const char* key, std::vector<std::uint32_t>& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    if (!it->is_array()) return false;
    std::vector<std::uint32_t> parsed;
    parsed.reserve(it->size());
    for (const auto& item : *it) {
        std::uint32_t value = 0;
        if (!core::json_field::to_unsigned(item, value)) return false;
        parsed.push_back(value);
    }
    out = std::move(parsed);
    return true;
}
bool json_cpus(const json& j, const char* key, runtime::CpuSet& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    runtime::CpuSet parsed{};
    if (!runtime::parse_cpu_set_json(*it, parsed)) return false;
    out = parsed;
    return true;
}
template <class T, bool (*Parse)(const json&, T&) noexcept>
bool json_nested(const json& j, const char* key, T& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    if (!it->is_object()) return false;
    return Parse(*it, out);
}
bool json_apply_mode(const json& j, const char* key, runtime::ThreadApplyMode& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    if (!it->is_string()) return false;
    const auto* name = it->get_ptr<const json::string_t*>();
    if (name == nullptr) return false;
    runtime::ThreadApplyMode parsed = out;
    if (!runtime::from_string(std::string_view(*name), parsed)) return false;
    out = parsed;
    return true;
}

} // namespace

std::string ProbeSourceConfig::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeSourceConfig& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeSourceConfig& v) {
    j = nlohmann::json::object();
    j["enabled"] = v.enabled;
    j["ring_slots"] = v.ring_slots;
    j["ring_bytes"] = v.ring_bytes;
}
namespace {
bool parse_probe_source_config(const json& j, ProbeSourceConfig& tmp) noexcept {
    if (!j.is_object()) return false;
    if (!json_bool(j, "enabled", tmp.enabled)) return false;
    if (!json_u32(j, "ring_slots", tmp.ring_slots)) return false;
    if (!json_u32(j, "ring_bytes", tmp.ring_bytes)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeSourceConfig& v) noexcept {
    if (!j.is_object()) return;
    ProbeSourceConfig tmp = v;
    if (!parse_probe_source_config(j, tmp)) return;
    v = tmp;
}

std::string ProbeSelectors::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeSelectors& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeSelectors& v) {
    j = nlohmann::json::object();
    j["allowed_cgroups"] = v.allowed_cgroups;
    j["allowed_processes"] = v.allowed_processes;
    j["allowed_devices"] = v.allowed_devices;
}
namespace {
bool parse_probe_selectors(const json& j, ProbeSelectors& tmp) noexcept {
    if (!j.is_object()) return false;
    if (!json_vec_string(j, "allowed_cgroups", tmp.allowed_cgroups)) return false;
    if (!json_vec_string(j, "allowed_processes", tmp.allowed_processes)) return false;
    if (!json_vec_string(j, "allowed_devices", tmp.allowed_devices)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeSelectors& v) noexcept {
    if (!j.is_object()) return;
    ProbeSelectors tmp = v;
    if (!parse_probe_selectors(j, tmp)) return;
    v = tmp;
}

std::string ProbeIpcConfig::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeIpcConfig& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeIpcConfig& v) {
    j = nlohmann::json::object();
    j["enabled"] = v.enabled;
    j["socket_path"] = v.socket_path;
    j["client_group"] = v.client_group;
    j["allowed_peer_uids"] = v.allowed_peer_uids;
    j["auth_token_file"] = v.auth_token_file;
    j["max_payload_bytes"] = v.max_payload_bytes;
    j["max_queued_batches"] = v.max_queued_batches;
    j["max_clients"] = v.max_clients;
    j["max_points_per_envelope"] = v.max_points_per_envelope;
    j["max_series_per_batch"] = v.max_series_per_batch;
    j["handshake_timeout_ms"] = v.handshake_timeout_ms;
}
namespace {
bool parse_probe_ipc_config(const json& j, ProbeIpcConfig& tmp) noexcept {
    if (!j.is_object()) return false;
    if (!json_bool(j, "enabled", tmp.enabled)) return false;
    if (!json_string_field(j, "socket_path", tmp.socket_path)) return false;
    if (!json_u32(j, "client_group", tmp.client_group)) return false;
    if (!json_vec_u32(j, "allowed_peer_uids", tmp.allowed_peer_uids)) return false;
    if (!json_string_field(j, "auth_token_file", tmp.auth_token_file)) return false;
    if (!json_u32(j, "max_payload_bytes", tmp.max_payload_bytes)) return false;
    if (!json_u32(j, "max_queued_batches", tmp.max_queued_batches)) return false;
    if (!json_u32(j, "max_clients", tmp.max_clients)) return false;
    if (!json_u32(j, "max_points_per_envelope", tmp.max_points_per_envelope)) return false;
    if (!json_u32(j, "max_series_per_batch", tmp.max_series_per_batch)) return false;
    if (!json_u32(j, "handshake_timeout_ms", tmp.handshake_timeout_ms)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeIpcConfig& v) noexcept {
    if (!j.is_object()) return;
    ProbeIpcConfig tmp = v;
    if (!parse_probe_ipc_config(j, tmp)) return;
    v = tmp;
}

std::string ProbeOfflineConfig::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeOfflineConfig& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeOfflineConfig& v) {
    j = nlohmann::json::object();
    j["capture_path"] = v.capture_path;
    j["max_bytes"] = v.max_bytes;
    j["max_samples"] = v.max_samples;
}
namespace {
bool parse_probe_offline_config(const json& j, ProbeOfflineConfig& tmp) noexcept {
    if (!j.is_object()) return false;
    if (!json_string_field(j, "capture_path", tmp.capture_path)) return false;
    if (!json_u64(j, "max_bytes", tmp.max_bytes)) return false;
    if (!json_u32(j, "max_samples", tmp.max_samples)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeOfflineConfig& v) noexcept {
    if (!j.is_object()) return;
    ProbeOfflineConfig tmp = v;
    if (!parse_probe_offline_config(j, tmp)) return;
    v = tmp;
}

std::string ProbeThreadPlacement::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeThreadPlacement& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeThreadPlacement& v) {
    j = nlohmann::json::object();
    {
        nlohmann::json cpus;
        runtime::to_json(cpus, v.cpus);
        j["cpus"] = std::move(cpus);
    }
    j["apply_mode"] = std::string(runtime::to_string(v.apply_mode));
}
namespace {
bool parse_probe_thread_placement(const json& j, ProbeThreadPlacement& tmp) noexcept {
    if (!j.is_object()) return false;
    if (!json_cpus(j, "cpus", tmp.cpus)) return false;
    if (!json_apply_mode(j, "apply_mode", tmp.apply_mode)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeThreadPlacement& v) noexcept {
    if (!j.is_object()) return;
    ProbeThreadPlacement tmp = v;
    if (!parse_probe_thread_placement(j, tmp)) return;
    v = tmp;
}

std::string ProbeSourcePlacements::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeSourcePlacements& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeSourcePlacements& v) {
    j = nlohmann::json::object();
    {
        nlohmann::json item;
        to_json(item, v.pmu);
        j["pmu"] = std::move(item);
    }
    {
        nlohmann::json item;
        to_json(item, v.resctrl);
        j["resctrl"] = std::move(item);
    }
    {
        nlohmann::json item;
        to_json(item, v.ebpf);
        j["ebpf"] = std::move(item);
    }
    {
        nlohmann::json item;
        to_json(item, v.nvme);
        j["nvme"] = std::move(item);
    }
    {
        nlohmann::json item;
        to_json(item, v.gpu);
        j["gpu"] = std::move(item);
    }
}
namespace {
bool parse_probe_source_placements(const json& j, ProbeSourcePlacements& tmp) noexcept {
    if (!j.is_object()) return false;
    if (!json_nested<ProbeThreadPlacement, parse_probe_thread_placement>(j, "pmu", tmp.pmu))
        return false;
    if (!json_nested<ProbeThreadPlacement, parse_probe_thread_placement>(j, "resctrl", tmp.resctrl))
        return false;
    if (!json_nested<ProbeThreadPlacement, parse_probe_thread_placement>(j, "ebpf", tmp.ebpf))
        return false;
    if (!json_nested<ProbeThreadPlacement, parse_probe_thread_placement>(j, "nvme", tmp.nvme))
        return false;
    if (!json_nested<ProbeThreadPlacement, parse_probe_thread_placement>(j, "gpu", tmp.gpu))
        return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeSourcePlacements& v) noexcept {
    if (!j.is_object()) return;
    ProbeSourcePlacements tmp = v;
    if (!parse_probe_source_placements(j, tmp)) return;
    v = tmp;
}

std::string ProbePlacementConfig::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbePlacementConfig& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbePlacementConfig& v) {
    j = nlohmann::json::object();
    {
        nlohmann::json item;
        to_json(item, v.default_placement);
        j["default"] = std::move(item);
    }
    {
        nlohmann::json item;
        to_json(item, v.main_placement);
        j["main"] = std::move(item);
    }
    {
        nlohmann::json item;
        to_json(item, v.sources);
        j["sources"] = std::move(item);
    }
    {
        nlohmann::json item;
        to_json(item, v.dispatcher);
        j["dispatcher"] = std::move(item);
    }
    {
        nlohmann::json item;
        to_json(item, v.endpoint);
        j["endpoint"] = std::move(item);
    }
    {
        nlohmann::json item;
        to_json(item, v.offline_writer);
        j["offline_writer"] = std::move(item);
    }
}
namespace {
bool parse_probe_placement_config(const json& j, ProbePlacementConfig& tmp) noexcept {
    if (!j.is_object()) return false;
    if (!json_nested<ProbeThreadPlacement, parse_probe_thread_placement>(j, "default",
                                                                         tmp.default_placement))
        return false;
    if (!json_nested<ProbeThreadPlacement, parse_probe_thread_placement>(j, "main",
                                                                         tmp.main_placement))
        return false;
    if (!json_nested<ProbeSourcePlacements, parse_probe_source_placements>(j, "sources",
                                                                           tmp.sources))
        return false;
    if (!json_nested<ProbeThreadPlacement, parse_probe_thread_placement>(j, "dispatcher",
                                                                         tmp.dispatcher))
        return false;
    if (!json_nested<ProbeThreadPlacement, parse_probe_thread_placement>(j, "endpoint",
                                                                         tmp.endpoint))
        return false;
    if (!json_nested<ProbeThreadPlacement, parse_probe_thread_placement>(j, "offline_writer",
                                                                         tmp.offline_writer))
        return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbePlacementConfig& v) noexcept {
    if (!j.is_object()) return;
    ProbePlacementConfig tmp = v;
    if (!parse_probe_placement_config(j, tmp)) return;
    v = tmp;
}

std::string ProbeCgroupLimitsConfig::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeCgroupLimitsConfig& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeCgroupLimitsConfig& v) {
    j = nlohmann::json::object();
    j["expected_path"] = v.expected_path;
    j["cpu_quota_us"] = v.cpu_quota_us;
    j["cpu_period_us"] = v.cpu_period_us;
    j["memory_max_bytes"] = v.memory_max_bytes;
    j["pids_max"] = v.pids_max;
}
namespace {
bool parse_probe_cgroup_limits_config(const json& j, ProbeCgroupLimitsConfig& tmp) noexcept {
    if (!j.is_object()) return false;
    if (!json_string_field(j, "expected_path", tmp.expected_path)) return false;
    if (!json_u64(j, "cpu_quota_us", tmp.cpu_quota_us)) return false;
    if (!json_u64(j, "cpu_period_us", tmp.cpu_period_us)) return false;
    if (!json_u64(j, "memory_max_bytes", tmp.memory_max_bytes)) return false;
    if (!json_u64(j, "pids_max", tmp.pids_max)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeCgroupLimitsConfig& v) noexcept {
    if (!j.is_object()) return;
    ProbeCgroupLimitsConfig tmp = v;
    if (!parse_probe_cgroup_limits_config(j, tmp)) return;
    v = tmp;
}

std::string ProbeResourceLimitsConfig::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeResourceLimitsConfig& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeResourceLimitsConfig& v) {
    j = nlohmann::json::object();
    j["memory_limit_bytes"] = v.memory_limit_bytes;
    j["max_open_files"] = v.max_open_files;
    {
        nlohmann::json item;
        to_json(item, v.cgroup);
        j["cgroup"] = std::move(item);
    }
}
namespace {
bool parse_probe_resource_limits_config(const json& j, ProbeResourceLimitsConfig& tmp) noexcept {
    if (!j.is_object()) return false;
    if (!json_u64(j, "memory_limit_bytes", tmp.memory_limit_bytes)) return false;
    if (!json_u64(j, "max_open_files", tmp.max_open_files)) return false;
    if (!json_nested<ProbeCgroupLimitsConfig, parse_probe_cgroup_limits_config>(j, "cgroup",
                                                                                tmp.cgroup))
        return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeResourceLimitsConfig& v) noexcept {
    if (!j.is_object()) return;
    ProbeResourceLimitsConfig tmp = v;
    if (!parse_probe_resource_limits_config(j, tmp)) return;
    v = tmp;
}

std::string ProbeSnapshotSummary::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeSnapshotSummary& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeSnapshotSummary& v) {
    j = nlohmann::json::object();
    j["format_version"] = v.format_version;
    j["schema_version"] = v.schema_version;
    j["flags"] = v.flags;
    j["created_mono_ns"] = v.created_mono_ns;
    j["created_utc_ns"] = v.created_utc_ns;
    j["record_count"] = v.record_count;
    j["payload_bytes"] = v.payload_bytes;
    j["max_bytes"] = v.max_bytes;
    j["batch_records"] = v.batch_records;
    j["gap_records"] = v.gap_records;
    j["health_records"] = v.health_records;
}
namespace {
bool parse_probe_snapshot_summary(const json& j, ProbeSnapshotSummary& tmp) noexcept {
    if (!j.is_object()) return false;
    if (!json_u32(j, "format_version", tmp.format_version)) return false;
    if (!json_u32(j, "schema_version", tmp.schema_version)) return false;
    if (!json_u32(j, "flags", tmp.flags)) return false;
    if (!json_i64(j, "created_mono_ns", tmp.created_mono_ns)) return false;
    if (!json_u64(j, "created_utc_ns", tmp.created_utc_ns)) return false;
    if (!json_u64(j, "record_count", tmp.record_count)) return false;
    if (!json_u64(j, "payload_bytes", tmp.payload_bytes)) return false;
    if (!json_u64(j, "max_bytes", tmp.max_bytes)) return false;
    if (!json_u64(j, "batch_records", tmp.batch_records)) return false;
    if (!json_u64(j, "gap_records", tmp.gap_records)) return false;
    if (!json_u64(j, "health_records", tmp.health_records)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeSnapshotSummary& v) noexcept {
    if (!j.is_object()) return;
    ProbeSnapshotSummary tmp = v;
    if (!parse_probe_snapshot_summary(j, tmp)) return;
    v = tmp;
}

std::string ProbeConfig::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeConfig& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeConfig& v) {
    j = nlohmann::json::object();
    j["config_version"] = v.config_version;
    j["sampling_interval_ms"] = v.sampling_interval_ms;
    nlohmann::json sources = nlohmann::json::object();
    const char* keys[5] = {"pmu", "resctrl", "ebpf", "nvme", "gpu"};
    for (std::size_t i = 0; i < 5; ++i) {
        nlohmann::json item;
        to_json(item, v.sources[i]);
        sources[keys[i]] = std::move(item);
    }
    j["sources"] = std::move(sources);
    nlohmann::json item;
    to_json(item, v.selectors);
    j["selectors"] = std::move(item);
    item = nlohmann::json();
    to_json(item, v.ipc);
    j["ipc"] = std::move(item);
    item = nlohmann::json();
    to_json(item, v.offline);
    j["offline"] = std::move(item);
    item = nlohmann::json();
    to_json(item, v.placement);
    j["placement"] = std::move(item);
    item = nlohmann::json();
    to_json(item, v.resources);
    j["resources"] = std::move(item);
    j["run_as_uid"] = v.run_as_uid;
    j["run_as_gid"] = v.run_as_gid;
}
namespace {
bool parse_probe_sources_field(const nlohmann::json& j, ProbeConfig& tmp) noexcept {
    const auto it = j.find("sources");
    if (it == j.end()) return true;
    if (!it->is_object()) return false;
    const char* keys[5] = {"pmu", "resctrl", "ebpf", "nvme", "gpu"};
    for (std::size_t i = 0; i < 5; ++i) {
        const auto src = it->find(keys[i]);
        if (src == it->end()) continue;
        if (!src->is_object() || !parse_probe_source_config(*src, tmp.sources[i])) return false;
    }
    return true;
}

bool parse_probe_config(const nlohmann::json& j, ProbeConfig& tmp) noexcept {
    if (!j.is_object()) return false;
    if (!json_u32(j, "config_version", tmp.config_version)) return false;
    if (!json_u32(j, "sampling_interval_ms", tmp.sampling_interval_ms)) return false;
    if (!parse_probe_sources_field(j, tmp)) return false;
    if (!json_nested<ProbeSelectors, parse_probe_selectors>(j, "selectors", tmp.selectors)) {
        return false;
    }
    if (!json_nested<ProbeIpcConfig, parse_probe_ipc_config>(j, "ipc", tmp.ipc)) return false;
    if (!json_nested<ProbeOfflineConfig, parse_probe_offline_config>(j, "offline", tmp.offline)) {
        return false;
    }
    if (!json_nested<ProbePlacementConfig, parse_probe_placement_config>(j, "placement",
                                                                         tmp.placement)) {
        return false;
    }
    if (!json_nested<ProbeResourceLimitsConfig, parse_probe_resource_limits_config>(
            j, "resources", tmp.resources)) {
        return false;
    }
    if (!json_u32(j, "run_as_uid", tmp.run_as_uid)) return false;
    if (!json_u32(j, "run_as_gid", tmp.run_as_gid)) return false;
    return true;
}

} // namespace
void from_json(const nlohmann::json& j, ProbeConfig& v) noexcept {
    if (!j.is_object()) return;
    ProbeConfig tmp = v;
    if (!parse_probe_config(j, tmp)) return;
    v = tmp;
}
bool parse_probe_config_strict(const nlohmann::json& document, ProbeConfig& out) noexcept {
    if (!document.is_object()) return false;
    ProbeConfig tmp = out;
    if (!parse_probe_config(document, tmp)) return false;
    out = tmp;
    return true;
}
} // namespace nexigen::tools::probe
