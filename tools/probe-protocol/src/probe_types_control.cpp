// nexigen::tools::probe::protocol — cold-path diagnostics and JSON.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/json_field.hpp>

#include "nexigen/tools/probe/protocol/probe_codec.hpp"

#include "nexigen/tools/probe/protocol/probe_protocol_version.hpp"
#include "nexigen/tools/probe/protocol/probe_hello.hpp"
#include "nexigen/tools/probe/protocol/probe_hello_ack.hpp"
#include "nexigen/tools/probe/protocol/probe_request.hpp"
#include "nexigen/tools/probe/protocol/probe_response.hpp"
#include "nexigen/tools/probe/protocol/probe_source_health.hpp"
#include "nexigen/tools/probe/protocol/probe_placement_status.hpp"
#include "nexigen/tools/probe/protocol/probe_resource_limits_status.hpp"
#include "nexigen/tools/probe/protocol/probe_source_kind.hpp"
#include "nexigen/tools/probe/protocol/probe_source_state.hpp"
#include "nexigen/tools/probe/protocol/probe_lifecycle_state.hpp"
#include "nexigen/tools/probe/protocol/probe_degradation_reason.hpp"
#include "nexigen/tools/probe/protocol/probe_message_kind.hpp"
#include "nexigen/tools/probe/protocol/probe_request_kind.hpp"
#include "nexigen/tools/probe/protocol/probe_error_code.hpp"
#include "nexigen/tools/probe/protocol/probe_gap_reason.hpp"
#include "probe_types_util.hpp"

namespace nexigen::tools::probe::protocol {

using namespace detail;

void to_json(nlohmann::json& j, ProbeSourceKind value) {
    core::mandate::enum_to_json(j, value);
}
void from_json(const nlohmann::json& j, ProbeSourceKind& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, ProbeSourceState value) {
    core::mandate::enum_to_json(j, value);
}
void from_json(const nlohmann::json& j, ProbeSourceState& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, ProbeLifecycleState value) {
    core::mandate::enum_to_json(j, value);
}
void from_json(const nlohmann::json& j, ProbeLifecycleState& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, ProbeDegradationReason value) {
    core::mandate::enum_to_json(j, value);
}
void from_json(const nlohmann::json& j, ProbeDegradationReason& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, ProbeMessageKind value) {
    core::mandate::enum_to_json(j, value);
}
void from_json(const nlohmann::json& j, ProbeMessageKind& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, ProbeRequestKind value) {
    core::mandate::enum_to_json(j, value);
}
void from_json(const nlohmann::json& j, ProbeRequestKind& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, ProbeErrorCode value) {
    core::mandate::enum_to_json(j, value);
}
void from_json(const nlohmann::json& j, ProbeErrorCode& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, ProbeGapReason value) {
    core::mandate::enum_to_json(j, value);
}
void from_json(const nlohmann::json& j, ProbeGapReason& value) noexcept {
    core::mandate::enum_from_json(j, value);
}
std::string ProbeProtocolVersion::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeProtocolVersion& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeProtocolVersion& v) {
    j = nlohmann::json::object();
    j["major"] = v.major;
    j["minor"] = v.minor;
}
namespace {
bool parse_ProbeProtocolVersion_part0(const json& j, ProbeProtocolVersion& tmp) noexcept {
    if (!json_u16(j, "major", tmp.major)) return false;
    if (!json_u16(j, "minor", tmp.minor)) return false;
    return true;
}
} // namespace
namespace detail {
bool parse_ProbeProtocolVersion(const json& j, ProbeProtocolVersion& v) noexcept {
    if (!j.is_object()) return false;
    ProbeProtocolVersion tmp = v;
    if (!parse_ProbeProtocolVersion_part0(j, tmp)) return false;
    v = tmp;
    return true;
}
} // namespace detail
void from_json(const nlohmann::json& j, ProbeProtocolVersion& v) noexcept {
    (void)parse_ProbeProtocolVersion(j, v);
}

std::string ProbeHello::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeHello& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeHello& v) {
    j = nlohmann::json::object();
    {
        nlohmann::json item;
        to_json(item, v.version);
        j["version"] = std::move(item);
    }
    j["client_id"] = std::string(v.client_id);
    j["nonce"] = v.nonce;
}
namespace {
bool parse_ProbeHello_part0(const json& j, ProbeHello& tmp) noexcept {
    if (const auto it = j.find("version"); it != j.end()) {
        if (!parse_ProbeProtocolVersion(*it, tmp.version)) return false;
    }
    if (!json_fixed(j, "client_id", tmp.client_id)) return false;
    if (!json_u64(j, "nonce", tmp.nonce)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeHello& v) noexcept {
    if (!j.is_object()) return;
    ProbeHello tmp = v;
    if (!parse_ProbeHello_part0(j, tmp)) return;
    v = tmp;
}

std::string ProbeHelloAck::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeHelloAck& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeHelloAck& v) {
    j = nlohmann::json::object();
    {
        nlohmann::json item;
        to_json(item, v.version);
        j["version"] = std::move(item);
    }
    j["instance_id"] = v.instance_id;
    j["session_id"] = v.session_id;
    j["supported_source_mask"] = v.supported_source_mask;
    j["max_payload_bytes"] = v.max_payload_bytes;
    j["max_queued_batches"] = v.max_queued_batches;
    j["max_points_per_envelope"] = v.max_points_per_envelope;
    j["max_series_per_batch"] = v.max_series_per_batch;
    j["sampling_interval_ms"] = v.sampling_interval_ms;
}
namespace {
bool parse_ProbeHelloAck_part0(const json& j, ProbeHelloAck& tmp) noexcept {
    if (const auto it = j.find("version"); it != j.end()) {
        if (!parse_ProbeProtocolVersion(*it, tmp.version)) return false;
    }
    if (!json_u64(j, "instance_id", tmp.instance_id)) return false;
    if (!json_u64(j, "session_id", tmp.session_id)) return false;
    if (!json_u16(j, "supported_source_mask", tmp.supported_source_mask)) return false;
    if (!json_u32(j, "max_payload_bytes", tmp.max_payload_bytes)) return false;
    if (!json_u16(j, "max_queued_batches", tmp.max_queued_batches)) return false;
    if (!json_u16(j, "max_points_per_envelope", tmp.max_points_per_envelope)) return false;
    if (!json_u16(j, "max_series_per_batch", tmp.max_series_per_batch)) return false;
    return true;
}
} // namespace
namespace {
bool parse_ProbeHelloAck_part1(const json& j, ProbeHelloAck& tmp) noexcept {
    if (!json_u32(j, "sampling_interval_ms", tmp.sampling_interval_ms)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeHelloAck& v) noexcept {
    if (!j.is_object()) return;
    ProbeHelloAck tmp = v;
    if (!parse_ProbeHelloAck_part0(j, tmp)) return;
    if (!parse_ProbeHelloAck_part1(j, tmp)) return;
    v = tmp;
}

std::string ProbeRequest::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeRequest& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeRequest& v) {
    j = nlohmann::json::object();
    j["request_id"] = v.request_id;
    j["kind"] = std::string(to_string(v.kind));
    j["source_mask"] = v.source_mask;
    j["limit"] = v.limit;
    j["cursor"] = v.cursor;
    j["schema_version"] = v.schema_version;
    j["entity"] = std::string(v.entity);
    j["cgroup"] = std::string(v.cgroup);
    j["device"] = std::string(v.device);
    j["metric"] = std::string(v.metric);
}
namespace {
bool parse_ProbeRequest_part0(const json& j, ProbeRequest& tmp) noexcept {
    if (!json_u64(j, "request_id", tmp.request_id)) return false;
    if (!json_enum(j, "kind", tmp.kind)) return false;
    if (!json_u16(j, "source_mask", tmp.source_mask)) return false;
    if (!json_u16(j, "limit", tmp.limit)) return false;
    if (!json_u64(j, "cursor", tmp.cursor)) return false;
    if (!json_u32(j, "schema_version", tmp.schema_version)) return false;
    if (!json_fixed(j, "entity", tmp.entity)) return false;
    if (!json_fixed(j, "cgroup", tmp.cgroup)) return false;
    return true;
}
} // namespace
namespace {
bool parse_ProbeRequest_part1(const json& j, ProbeRequest& tmp) noexcept {
    if (!json_fixed(j, "device", tmp.device)) return false;
    if (!json_fixed(j, "metric", tmp.metric)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeRequest& v) noexcept {
    if (!j.is_object()) return;
    ProbeRequest tmp = v;
    if (!parse_ProbeRequest_part0(j, tmp)) return;
    if (!parse_ProbeRequest_part1(j, tmp)) return;
    v = tmp;
}

std::string ProbeResponse::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeResponse& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeResponse& v) {
    j = nlohmann::json::object();
    j["request_id"] = v.request_id;
    j["error"] = std::string(to_string(v.error));
    j["flags"] = v.flags;
    j["payload_size"] = v.payload_size;
}
namespace {
bool parse_ProbeResponse_part0(const json& j, ProbeResponse& tmp) noexcept {
    if (!json_u64(j, "request_id", tmp.request_id)) return false;
    if (!json_enum(j, "error", tmp.error)) return false;
    if (!json_u16(j, "flags", tmp.flags)) return false;
    if (!json_u32(j, "payload_size", tmp.payload_size)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeResponse& v) noexcept {
    if (!j.is_object()) return;
    ProbeResponse tmp = v;
    if (!parse_ProbeResponse_part0(j, tmp)) return;
    v = tmp;
}

std::string ProbeSourceHealth::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeSourceHealth& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeSourceHealth& v) {
    j = nlohmann::json::object();
    j["source"] = std::string(to_string(v.source));
    j["state"] = std::string(to_string(v.state));
    j["reason"] = std::string(to_string(v.reason));
    j["samples_total"] = v.samples_total;
    j["drops_total"] = v.drops_total;
    j["gaps_total"] = v.gaps_total;
    j["collection_errors_total"] = v.collection_errors_total;
    j["latest_values_dropped_total"] = v.latest_values_dropped_total;
}
namespace {
bool parse_ProbeSourceHealth_part0(const json& j, ProbeSourceHealth& tmp) noexcept {
    if (!json_enum(j, "source", tmp.source)) return false;
    if (!json_enum(j, "state", tmp.state)) return false;
    if (!json_enum(j, "reason", tmp.reason)) return false;
    if (!json_u64(j, "samples_total", tmp.samples_total)) return false;
    if (!json_u64(j, "drops_total", tmp.drops_total)) return false;
    if (!json_u64(j, "gaps_total", tmp.gaps_total)) return false;
    if (!json_u64(j, "collection_errors_total", tmp.collection_errors_total)) return false;
    if (!json_u64(j, "latest_values_dropped_total", tmp.latest_values_dropped_total)) return false;
    return true;
}
} // namespace
namespace detail {
bool parse_ProbeSourceHealth(const json& j, ProbeSourceHealth& v) noexcept {
    if (!j.is_object()) return false;
    ProbeSourceHealth tmp = v;
    if (!parse_ProbeSourceHealth_part0(j, tmp)) return false;
    v = tmp;
    return true;
}
} // namespace detail
void from_json(const nlohmann::json& j, ProbeSourceHealth& v) noexcept {
    (void)parse_ProbeSourceHealth(j, v);
}

std::string ProbePlacementStatus::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbePlacementStatus& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbePlacementStatus& v) {
    j = nlohmann::json::object();
    j["applied_roles_mask"] = v.applied_roles_mask;
    j["failed_roles_mask"] = v.failed_roles_mask;
}
namespace {
bool parse_ProbePlacementStatus_part0(const json& j, ProbePlacementStatus& tmp) noexcept {
    if (!json_u16(j, "applied_roles_mask", tmp.applied_roles_mask)) return false;
    if (!json_u16(j, "failed_roles_mask", tmp.failed_roles_mask)) return false;
    return true;
}
} // namespace
namespace detail {
bool parse_ProbePlacementStatus(const json& j, ProbePlacementStatus& v) noexcept {
    if (!j.is_object()) return false;
    ProbePlacementStatus tmp = v;
    if (!parse_ProbePlacementStatus_part0(j, tmp)) return false;
    v = tmp;
    return true;
}
} // namespace detail
void from_json(const nlohmann::json& j, ProbePlacementStatus& v) noexcept {
    (void)parse_ProbePlacementStatus(j, v);
}

std::string ProbeResourceLimitsStatus::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeResourceLimitsStatus& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeResourceLimitsStatus& v) {
    j = nlohmann::json::object();
    j["memory_limit_bytes"] = v.memory_limit_bytes;
    j["max_open_files"] = v.max_open_files;
    j["cgroup_cpu_quota_us"] = v.cgroup_cpu_quota_us;
    j["cgroup_cpu_period_us"] = v.cgroup_cpu_period_us;
    j["cgroup_memory_max_bytes"] = v.cgroup_memory_max_bytes;
    j["cgroup_pids_max"] = v.cgroup_pids_max;
    j["flags"] = v.flags;
}
namespace {
bool parse_ProbeResourceLimitsStatus_part0(const json& j, ProbeResourceLimitsStatus& tmp) noexcept {
    if (!json_u64(j, "memory_limit_bytes", tmp.memory_limit_bytes)) return false;
    if (!json_u64(j, "max_open_files", tmp.max_open_files)) return false;
    if (!json_u64(j, "cgroup_cpu_quota_us", tmp.cgroup_cpu_quota_us)) return false;
    if (!json_u64(j, "cgroup_cpu_period_us", tmp.cgroup_cpu_period_us)) return false;
    if (!json_u64(j, "cgroup_memory_max_bytes", tmp.cgroup_memory_max_bytes)) return false;
    if (!json_u64(j, "cgroup_pids_max", tmp.cgroup_pids_max)) return false;
    if (!json_u8(j, "flags", tmp.flags)) return false;
    return true;
}
} // namespace
namespace detail {
bool parse_ProbeResourceLimitsStatus(const json& j, ProbeResourceLimitsStatus& v) noexcept {
    if (!j.is_object()) return false;
    ProbeResourceLimitsStatus tmp = v;
    if (!parse_ProbeResourceLimitsStatus_part0(j, tmp)) return false;
    v = tmp;
    return true;
}
} // namespace detail
void from_json(const nlohmann::json& j, ProbeResourceLimitsStatus& v) noexcept {
    (void)parse_ProbeResourceLimitsStatus(j, v);
}

} // namespace nexigen::tools::probe::protocol
