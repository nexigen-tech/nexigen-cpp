// nexigen::tools::probe::protocol — bounded little-endian codec implementation.
#include "nexigen/tools/probe/protocol/probe_codec.hpp"

#include <algorithm>
#include <cstring>

namespace nexigen::tools::probe::protocol {
namespace {

void put_u8(std::span<std::uint8_t> out, std::size_t& pos, std::uint8_t v) noexcept {
    out[pos++] = v;
}
void put_u16(std::span<std::uint8_t> out, std::size_t& pos, std::uint16_t v) noexcept {
    out[pos++] = static_cast<std::uint8_t>(v & 0xFFU);
    out[pos++] = static_cast<std::uint8_t>((v >> 8U) & 0xFFU);
}
void put_u32(std::span<std::uint8_t> out, std::size_t& pos, std::uint32_t v) noexcept {
    for (std::size_t i = 0; i < 4; ++i) {
        out[pos++] = static_cast<std::uint8_t>((v >> (8U * static_cast<unsigned>(i))) & 0xFFU);
    }
}
void put_u64(std::span<std::uint8_t> out, std::size_t& pos, std::uint64_t v) noexcept {
    for (std::size_t i = 0; i < 8; ++i) {
        out[pos++] = static_cast<std::uint8_t>((v >> (8U * static_cast<unsigned>(i))) & 0xFFU);
    }
}
void put_i64(std::span<std::uint8_t> out, std::size_t& pos, std::int64_t v) noexcept {
    put_u64(out, pos, static_cast<std::uint64_t>(v));
}
void put_f64(std::span<std::uint8_t> out, std::size_t& pos, double v) noexcept {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    put_u64(out, pos, bits);
}
void put_bytes(std::span<std::uint8_t> out, std::size_t& pos, const void* data,
               std::size_t size) noexcept {
    if (size == 0) return;
    std::memcpy(out.data() + pos, data, size);
    pos += size;
}
bool has_nul(const char* data, std::size_t size) noexcept {
    for (std::size_t i = 0; i < size; ++i) {
        if (data[i] == '\0') return true;
    }
    return false;
}
std::uint8_t get_u8(std::span<const std::uint8_t> in, std::size_t& pos) noexcept {
    return in[pos++];
}
std::uint16_t get_u16(std::span<const std::uint8_t> in, std::size_t& pos) noexcept {
    const auto v = static_cast<std::uint16_t>(static_cast<std::uint16_t>(in[pos]) |
                                              (static_cast<std::uint16_t>(in[pos + 1]) << 8U));
    pos += 2;
    return v;
}
std::uint32_t get_u32(std::span<const std::uint8_t> in, std::size_t& pos) noexcept {
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        v |= static_cast<std::uint32_t>(in[pos + i]) << (8U * static_cast<unsigned>(i));
    }
    pos += 4;
    return v;
}
std::uint64_t get_u64(std::span<const std::uint8_t> in, std::size_t& pos) noexcept {
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        v |= static_cast<std::uint64_t>(in[pos + i]) << (8U * static_cast<unsigned>(i));
    }
    pos += 8;
    return v;
}
std::int64_t get_i64(std::span<const std::uint8_t> in, std::size_t& pos) noexcept {
    return static_cast<std::int64_t>(get_u64(in, pos));
}
double get_f64(std::span<const std::uint8_t> in, std::size_t& pos) noexcept {
    const std::uint64_t bits = get_u64(in, pos);
    double v = 0.0;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
}
void get_bytes(std::span<const std::uint8_t> in, std::size_t& pos, void* data,
               std::size_t size) noexcept {
    if (size == 0) return;
    std::memcpy(data, in.data() + pos, size);
    pos += size;
}
template <std::size_t N>
bool put_char_array(std::span<std::uint8_t> out, std::size_t& pos, const char (&data)[N]) noexcept {
    if (!has_nul(data, N)) return false;
    put_bytes(out, pos, data, N);
    return true;
}
template <std::size_t N>
void get_char_array(std::span<const std::uint8_t> in, std::size_t& pos, char (&out)[N]) noexcept {
    get_bytes(in, pos, out, N);
    out[N - 1] = '\0';
}

[[maybe_unused]] bool valid_enum(ProbeSourceKind v) noexcept {
    return v == ProbeSourceKind::Pmu || v == ProbeSourceKind::Resctrl ||
           v == ProbeSourceKind::Ebpf || v == ProbeSourceKind::Nvme || v == ProbeSourceKind::Gpu;
}
[[maybe_unused]] bool valid_enum(ProbeSourceState v) noexcept {
    return v == ProbeSourceState::Disabled || v == ProbeSourceState::Available ||
           v == ProbeSourceState::Degraded || v == ProbeSourceState::Unavailable;
}
[[maybe_unused]] bool valid_enum(ProbeLifecycleState v) noexcept {
    return v == ProbeLifecycleState::Disabled || v == ProbeLifecycleState::Starting ||
           v == ProbeLifecycleState::Running || v == ProbeLifecycleState::Degraded ||
           v == ProbeLifecycleState::Stopping || v == ProbeLifecycleState::Stopped ||
           v == ProbeLifecycleState::Failed;
}
[[maybe_unused]] bool valid_enum(ProbeDegradationReason v) noexcept {
    return v == ProbeDegradationReason::None || v == ProbeDegradationReason::DisabledByConfig ||
           v == ProbeDegradationReason::CapabilityMissing ||
           v == ProbeDegradationReason::PermissionDenied ||
           v == ProbeDegradationReason::HardwareMissing ||
           v == ProbeDegradationReason::KernelUnsupported ||
           v == ProbeDegradationReason::ResourceExhausted ||
           v == ProbeDegradationReason::InternalError;
}
[[maybe_unused]] bool valid_enum(ProbeMessageKind v) noexcept {
    return v == ProbeMessageKind::Hello || v == ProbeMessageKind::HelloAck ||
           v == ProbeMessageKind::Request || v == ProbeMessageKind::Response ||
           v == ProbeMessageKind::Batch || v == ProbeMessageKind::Gap ||
           v == ProbeMessageKind::Health || v == ProbeMessageKind::Bye;
}
[[maybe_unused]] bool valid_enum(ProbeRequestKind v) noexcept {
    return v == ProbeRequestKind::Status || v == ProbeRequestKind::Subscribe ||
           v == ProbeRequestKind::Resync || v == ProbeRequestKind::Bye ||
           v == ProbeRequestKind::ListMetrics || v == ProbeRequestKind::ListClients ||
           v == ProbeRequestKind::QueryValues;
}
[[maybe_unused]] bool valid_enum(ProbeErrorCode v) noexcept {
    return v == ProbeErrorCode::Ok || v == ProbeErrorCode::InvalidRequest ||
           v == ProbeErrorCode::Unauthorized || v == ProbeErrorCode::VersionMismatch ||
           v == ProbeErrorCode::Unsupported || v == ProbeErrorCode::Overloaded ||
           v == ProbeErrorCode::Unavailable || v == ProbeErrorCode::InvalidPayload ||
           v == ProbeErrorCode::InternalError;
}
[[maybe_unused]] bool valid_enum(ProbeGapReason v) noexcept {
    return v == ProbeGapReason::BufferOverflow || v == ProbeGapReason::SourceUnavailable ||
           v == ProbeGapReason::CounterReset || v == ProbeGapReason::Backpressure ||
           v == ProbeGapReason::Resync;
}

bool put_struct_ProbeProtocolVersion(std::span<std::uint8_t> out, std::size_t& pos,
                                     const ProbeProtocolVersion& v) noexcept;
bool get_struct_ProbeProtocolVersion(std::span<const std::uint8_t> in, std::size_t& pos,
                                     ProbeProtocolVersion& v) noexcept;
bool put_struct_ProbeHello(std::span<std::uint8_t> out, std::size_t& pos,
                           const ProbeHello& v) noexcept;
bool get_struct_ProbeHello(std::span<const std::uint8_t> in, std::size_t& pos,
                           ProbeHello& v) noexcept;
bool put_struct_ProbeHelloAck(std::span<std::uint8_t> out, std::size_t& pos,
                              const ProbeHelloAck& v) noexcept;
bool get_struct_ProbeHelloAck(std::span<const std::uint8_t> in, std::size_t& pos,
                              ProbeHelloAck& v) noexcept;
bool put_struct_ProbeRequest(std::span<std::uint8_t> out, std::size_t& pos,
                             const ProbeRequest& v) noexcept;
bool get_struct_ProbeRequest(std::span<const std::uint8_t> in, std::size_t& pos,
                             ProbeRequest& v) noexcept;
bool put_struct_ProbeResponse(std::span<std::uint8_t> out, std::size_t& pos,
                              const ProbeResponse& v) noexcept;
bool get_struct_ProbeResponse(std::span<const std::uint8_t> in, std::size_t& pos,
                              ProbeResponse& v) noexcept;
bool put_struct_ProbeSourceHealth(std::span<std::uint8_t> out, std::size_t& pos,
                                  const ProbeSourceHealth& v) noexcept;
bool get_struct_ProbeSourceHealth(std::span<const std::uint8_t> in, std::size_t& pos,
                                  ProbeSourceHealth& v) noexcept;
bool put_struct_ProbePlacementStatus(std::span<std::uint8_t> out, std::size_t& pos,
                                     const ProbePlacementStatus& v) noexcept;
bool get_struct_ProbePlacementStatus(std::span<const std::uint8_t> in, std::size_t& pos,
                                     ProbePlacementStatus& v) noexcept;
bool put_struct_ProbeResourceLimitsStatus(std::span<std::uint8_t> out, std::size_t& pos,
                                          const ProbeResourceLimitsStatus& v) noexcept;
bool get_struct_ProbeResourceLimitsStatus(std::span<const std::uint8_t> in, std::size_t& pos,
                                          ProbeResourceLimitsStatus& v) noexcept;
bool put_struct_ProbeHealthStatus(std::span<std::uint8_t> out, std::size_t& pos,
                                  const ProbeHealthStatus& v) noexcept;
bool get_struct_ProbeHealthStatus(std::span<const std::uint8_t> in, std::size_t& pos,
                                  ProbeHealthStatus& v) noexcept;
bool put_struct_ProbeSeriesLabels(std::span<std::uint8_t> out, std::size_t& pos,
                                  const ProbeSeriesLabels& v) noexcept;
bool get_struct_ProbeSeriesLabels(std::span<const std::uint8_t> in, std::size_t& pos,
                                  ProbeSeriesLabels& v) noexcept;
bool put_struct_ProbeGapMarker(std::span<std::uint8_t> out, std::size_t& pos,
                               const ProbeGapMarker& v) noexcept;
bool get_struct_ProbeGapMarker(std::span<const std::uint8_t> in, std::size_t& pos,
                               ProbeGapMarker& v) noexcept;
bool put_struct_ProbeSeriesEnvelope(std::span<std::uint8_t> out, std::size_t& pos,
                                    const ProbeSeriesEnvelope& v) noexcept;
bool get_struct_ProbeSeriesEnvelope(std::span<const std::uint8_t> in, std::size_t& pos,
                                    ProbeSeriesEnvelope& v) noexcept;
bool put_struct_ProbeBatch(std::span<std::uint8_t> out, std::size_t& pos,
                           const ProbeBatch& v) noexcept;
bool get_struct_ProbeBatch(std::span<const std::uint8_t> in, std::size_t& pos,
                           ProbeBatch& v) noexcept;
bool put_struct_ProbeMetricCatalogEntry(std::span<std::uint8_t> out, std::size_t& pos,
                                        const ProbeMetricCatalogEntry& v) noexcept;
bool get_struct_ProbeMetricCatalogEntry(std::span<const std::uint8_t> in, std::size_t& pos,
                                        ProbeMetricCatalogEntry& v) noexcept;
bool put_struct_ProbeMetricCatalog(std::span<std::uint8_t> out, std::size_t& pos,
                                   const ProbeMetricCatalog& v) noexcept;
bool get_struct_ProbeMetricCatalog(std::span<const std::uint8_t> in, std::size_t& pos,
                                   ProbeMetricCatalog& v) noexcept;
bool put_struct_ProbeClientStatus(std::span<std::uint8_t> out, std::size_t& pos,
                                  const ProbeClientStatus& v) noexcept;
bool get_struct_ProbeClientStatus(std::span<const std::uint8_t> in, std::size_t& pos,
                                  ProbeClientStatus& v) noexcept;
bool put_struct_ProbeClientList(std::span<std::uint8_t> out, std::size_t& pos,
                                const ProbeClientList& v) noexcept;
bool get_struct_ProbeClientList(std::span<const std::uint8_t> in, std::size_t& pos,
                                ProbeClientList& v) noexcept;
bool put_struct_ProbeMetricValue(std::span<std::uint8_t> out, std::size_t& pos,
                                 const ProbeMetricValue& v) noexcept;
bool get_struct_ProbeMetricValue(std::span<const std::uint8_t> in, std::size_t& pos,
                                 ProbeMetricValue& v) noexcept;
bool put_struct_ProbeValueSnapshot(std::span<std::uint8_t> out, std::size_t& pos,
                                   const ProbeValueSnapshot& v) noexcept;
bool get_struct_ProbeValueSnapshot(std::span<const std::uint8_t> in, std::size_t& pos,
                                   ProbeValueSnapshot& v) noexcept;
bool put_struct_ProbeFrameHeader(std::span<std::uint8_t> out, std::size_t& pos,
                                 const ProbeFrameHeader& v) noexcept;
bool get_struct_ProbeFrameHeader(std::span<const std::uint8_t> in, std::size_t& pos,
                                 ProbeFrameHeader& v) noexcept;
bool put_struct_ProbeOfflineSnapshotHeader(std::span<std::uint8_t> out, std::size_t& pos,
                                           const ProbeOfflineSnapshotHeader& v) noexcept;
bool get_struct_ProbeOfflineSnapshotHeader(std::span<const std::uint8_t> in, std::size_t& pos,
                                           ProbeOfflineSnapshotHeader& v) noexcept;
bool put_struct_ProbeOfflineRecordHeader(std::span<std::uint8_t> out, std::size_t& pos,
                                         const ProbeOfflineRecordHeader& v) noexcept;
bool get_struct_ProbeOfflineRecordHeader(std::span<const std::uint8_t> in, std::size_t& pos,
                                         ProbeOfflineRecordHeader& v) noexcept;

bool put_struct_ProbeProtocolVersion(std::span<std::uint8_t> out, std::size_t& pos,
                                     const ProbeProtocolVersion& v) noexcept {
    put_u16(out, pos, v.major);
    put_u16(out, pos, v.minor);
    return true;
}
bool get_struct_ProbeProtocolVersion(std::span<const std::uint8_t> in, std::size_t& pos,
                                     ProbeProtocolVersion& v) noexcept {
    v.major = get_u16(in, pos);
    v.minor = get_u16(in, pos);
    return true;
}

bool put_struct_ProbeHello(std::span<std::uint8_t> out, std::size_t& pos,
                           const ProbeHello& v) noexcept {
    if (!put_struct_ProbeProtocolVersion(out, pos, v.version)) return false;
    if (!put_char_array(out, pos, v.client_id)) return false;
    put_u64(out, pos, v.nonce);
    return true;
}
bool get_struct_ProbeHello(std::span<const std::uint8_t> in, std::size_t& pos,
                           ProbeHello& v) noexcept {
    if (!get_struct_ProbeProtocolVersion(in, pos, v.version)) return false;
    get_char_array(in, pos, v.client_id);
    v.nonce = get_u64(in, pos);
    return true;
}

bool put_struct_ProbeHelloAck(std::span<std::uint8_t> out, std::size_t& pos,
                              const ProbeHelloAck& v) noexcept {
    if (!put_struct_ProbeProtocolVersion(out, pos, v.version)) return false;
    put_u64(out, pos, v.instance_id);
    put_u64(out, pos, v.session_id);
    put_u16(out, pos, v.supported_source_mask);
    put_u32(out, pos, v.max_payload_bytes);
    put_u16(out, pos, v.max_queued_batches);
    put_u16(out, pos, v.max_points_per_envelope);
    put_u16(out, pos, v.max_series_per_batch);
    put_u32(out, pos, v.sampling_interval_ms);
    return true;
}
bool get_struct_ProbeHelloAck(std::span<const std::uint8_t> in, std::size_t& pos,
                              ProbeHelloAck& v) noexcept {
    if (!get_struct_ProbeProtocolVersion(in, pos, v.version)) return false;
    v.instance_id = get_u64(in, pos);
    v.session_id = get_u64(in, pos);
    v.supported_source_mask = get_u16(in, pos);
    v.max_payload_bytes = get_u32(in, pos);
    v.max_queued_batches = get_u16(in, pos);
    v.max_points_per_envelope = get_u16(in, pos);
    v.max_series_per_batch = get_u16(in, pos);
    v.sampling_interval_ms = get_u32(in, pos);
    return true;
}

bool put_struct_ProbeRequest(std::span<std::uint8_t> out, std::size_t& pos,
                             const ProbeRequest& v) noexcept {
    put_u64(out, pos, v.request_id);
    if (!valid_enum(v.kind)) return false;
    put_u8(out, pos, static_cast<std::uint8_t>(v.kind));
    put_u16(out, pos, v.source_mask);
    put_u16(out, pos, v.limit);
    put_u64(out, pos, v.cursor);
    put_u32(out, pos, v.schema_version);
    if (!put_char_array(out, pos, v.entity)) return false;
    if (!put_char_array(out, pos, v.cgroup)) return false;
    if (!put_char_array(out, pos, v.device)) return false;
    if (!put_char_array(out, pos, v.metric)) return false;
    return true;
}
bool get_struct_ProbeRequest(std::span<const std::uint8_t> in, std::size_t& pos,
                             ProbeRequest& v) noexcept {
    v.request_id = get_u64(in, pos);
    {
        const auto raw = get_u8(in, pos);
        const auto ev = static_cast<ProbeRequestKind>(raw);
        if (!valid_enum(ev)) return false;
        v.kind = ev;
    }
    v.source_mask = get_u16(in, pos);
    v.limit = get_u16(in, pos);
    v.cursor = get_u64(in, pos);
    v.schema_version = get_u32(in, pos);
    get_char_array(in, pos, v.entity);
    get_char_array(in, pos, v.cgroup);
    get_char_array(in, pos, v.device);
    get_char_array(in, pos, v.metric);
    return true;
}

bool put_struct_ProbeResponse(std::span<std::uint8_t> out, std::size_t& pos,
                              const ProbeResponse& v) noexcept {
    put_u64(out, pos, v.request_id);
    if (!valid_enum(v.error)) return false;
    put_u8(out, pos, static_cast<std::uint8_t>(v.error));
    put_u16(out, pos, v.flags);
    put_u16(out, pos, v.reserved);
    put_u32(out, pos, v.payload_size);
    return true;
}
bool get_struct_ProbeResponse(std::span<const std::uint8_t> in, std::size_t& pos,
                              ProbeResponse& v) noexcept {
    v.request_id = get_u64(in, pos);
    {
        const auto raw = get_u8(in, pos);
        const auto ev = static_cast<ProbeErrorCode>(raw);
        if (!valid_enum(ev)) return false;
        v.error = ev;
    }
    v.flags = get_u16(in, pos);
    v.reserved = get_u16(in, pos);
    v.payload_size = get_u32(in, pos);
    return true;
}

bool put_struct_ProbeSourceHealth(std::span<std::uint8_t> out, std::size_t& pos,
                                  const ProbeSourceHealth& v) noexcept {
    if (!valid_enum(v.source)) return false;
    put_u8(out, pos, static_cast<std::uint8_t>(v.source));
    if (!valid_enum(v.state)) return false;
    put_u8(out, pos, static_cast<std::uint8_t>(v.state));
    if (!valid_enum(v.reason)) return false;
    put_u8(out, pos, static_cast<std::uint8_t>(v.reason));
    put_u64(out, pos, v.samples_total);
    put_u64(out, pos, v.drops_total);
    put_u64(out, pos, v.gaps_total);
    put_u64(out, pos, v.collection_errors_total);
    put_u64(out, pos, v.latest_values_dropped_total);
    return true;
}
bool get_struct_ProbeSourceHealth(std::span<const std::uint8_t> in, std::size_t& pos,
                                  ProbeSourceHealth& v) noexcept {
    {
        const auto raw = get_u8(in, pos);
        const auto ev = static_cast<ProbeSourceKind>(raw);
        if (!valid_enum(ev)) return false;
        v.source = ev;
    }
    {
        const auto raw = get_u8(in, pos);
        const auto ev = static_cast<ProbeSourceState>(raw);
        if (!valid_enum(ev)) return false;
        v.state = ev;
    }
    {
        const auto raw = get_u8(in, pos);
        const auto ev = static_cast<ProbeDegradationReason>(raw);
        if (!valid_enum(ev)) return false;
        v.reason = ev;
    }
    v.samples_total = get_u64(in, pos);
    v.drops_total = get_u64(in, pos);
    v.gaps_total = get_u64(in, pos);
    v.collection_errors_total = get_u64(in, pos);
    v.latest_values_dropped_total = get_u64(in, pos);
    return true;
}

bool put_struct_ProbePlacementStatus(std::span<std::uint8_t> out, std::size_t& pos,
                                     const ProbePlacementStatus& v) noexcept {
    put_u16(out, pos, v.applied_roles_mask);
    put_u16(out, pos, v.failed_roles_mask);
    return true;
}
bool get_struct_ProbePlacementStatus(std::span<const std::uint8_t> in, std::size_t& pos,
                                     ProbePlacementStatus& v) noexcept {
    v.applied_roles_mask = get_u16(in, pos);
    v.failed_roles_mask = get_u16(in, pos);
    return true;
}

bool put_struct_ProbeResourceLimitsStatus(std::span<std::uint8_t> out, std::size_t& pos,
                                          const ProbeResourceLimitsStatus& v) noexcept {
    put_u64(out, pos, v.memory_limit_bytes);
    put_u64(out, pos, v.max_open_files);
    put_u64(out, pos, v.cgroup_cpu_quota_us);
    put_u64(out, pos, v.cgroup_cpu_period_us);
    put_u64(out, pos, v.cgroup_memory_max_bytes);
    put_u64(out, pos, v.cgroup_pids_max);
    put_u8(out, pos, v.flags);
    put_bytes(out, pos, &v.reserved, 7);
    return true;
}
bool get_struct_ProbeResourceLimitsStatus(std::span<const std::uint8_t> in, std::size_t& pos,
                                          ProbeResourceLimitsStatus& v) noexcept {
    v.memory_limit_bytes = get_u64(in, pos);
    v.max_open_files = get_u64(in, pos);
    v.cgroup_cpu_quota_us = get_u64(in, pos);
    v.cgroup_cpu_period_us = get_u64(in, pos);
    v.cgroup_memory_max_bytes = get_u64(in, pos);
    v.cgroup_pids_max = get_u64(in, pos);
    v.flags = get_u8(in, pos);
    get_bytes(in, pos, &v.reserved, 7);
    return true;
}

bool put_struct_ProbeHealthStatus(std::span<std::uint8_t> out, std::size_t& pos,
                                  const ProbeHealthStatus& v) noexcept {
    if (!valid_enum(v.lifecycle)) return false;
    put_u8(out, pos, static_cast<std::uint8_t>(v.lifecycle));
    put_u8(out, pos, v.privileges_dropped);
    if (!put_struct_ProbePlacementStatus(out, pos, v.placement)) return false;
    if (!put_struct_ProbeResourceLimitsStatus(out, pos, v.resources)) return false;
    for (std::size_t i = 0; i < 5; ++i) {
        if (!put_struct_ProbeSourceHealth(out, pos, v.sources[i])) return false;
    }
    put_u32(out, pos, v.connected_clients);
    put_u64(out, pos, v.client_batches_enqueued);
    put_u64(out, pos, v.client_batches_sent);
    put_u64(out, pos, v.client_batches_dropped);
    put_u64(out, pos, v.client_bytes_sent);
    put_u64(out, pos, v.client_bytes_dropped);
    return true;
}
bool get_struct_ProbeHealthStatus(std::span<const std::uint8_t> in, std::size_t& pos,
                                  ProbeHealthStatus& v) noexcept {
    {
        const auto raw = get_u8(in, pos);
        const auto ev = static_cast<ProbeLifecycleState>(raw);
        if (!valid_enum(ev)) return false;
        v.lifecycle = ev;
    }
    v.privileges_dropped = get_u8(in, pos);
    if (!get_struct_ProbePlacementStatus(in, pos, v.placement)) return false;
    if (!get_struct_ProbeResourceLimitsStatus(in, pos, v.resources)) return false;
    for (std::size_t i = 0; i < 5; ++i) {
        if (!get_struct_ProbeSourceHealth(in, pos, v.sources[i])) return false;
    }
    v.connected_clients = get_u32(in, pos);
    v.client_batches_enqueued = get_u64(in, pos);
    v.client_batches_sent = get_u64(in, pos);
    v.client_batches_dropped = get_u64(in, pos);
    v.client_bytes_sent = get_u64(in, pos);
    v.client_bytes_dropped = get_u64(in, pos);
    return true;
}

bool put_struct_ProbeSeriesLabels(std::span<std::uint8_t> out, std::size_t& pos,
                                  const ProbeSeriesLabels& v) noexcept {
    if (!valid_enum(v.source)) return false;
    put_u8(out, pos, static_cast<std::uint8_t>(v.source));
    put_bytes(out, pos, &v.reserved, 7);
    if (!put_char_array(out, pos, v.entity)) return false;
    if (!put_char_array(out, pos, v.cgroup)) return false;
    if (!put_char_array(out, pos, v.device)) return false;
    if (!put_char_array(out, pos, v.metric)) return false;
    if (!put_char_array(out, pos, v.unit)) return false;
    return true;
}
bool get_struct_ProbeSeriesLabels(std::span<const std::uint8_t> in, std::size_t& pos,
                                  ProbeSeriesLabels& v) noexcept {
    {
        const auto raw = get_u8(in, pos);
        const auto ev = static_cast<ProbeSourceKind>(raw);
        if (!valid_enum(ev)) return false;
        v.source = ev;
    }
    get_bytes(in, pos, &v.reserved, 7);
    get_char_array(in, pos, v.entity);
    get_char_array(in, pos, v.cgroup);
    get_char_array(in, pos, v.device);
    get_char_array(in, pos, v.metric);
    get_char_array(in, pos, v.unit);
    return true;
}

bool put_struct_ProbeGapMarker(std::span<std::uint8_t> out, std::size_t& pos,
                               const ProbeGapMarker& v) noexcept {
    put_i64(out, pos, v.start_mono_ns);
    put_i64(out, pos, v.end_mono_ns);
    put_u64(out, pos, v.lost_count);
    if (!valid_enum(v.reason)) return false;
    put_u8(out, pos, static_cast<std::uint8_t>(v.reason));
    put_bytes(out, pos, &v.reserved, 7);
    return true;
}
bool get_struct_ProbeGapMarker(std::span<const std::uint8_t> in, std::size_t& pos,
                               ProbeGapMarker& v) noexcept {
    v.start_mono_ns = get_i64(in, pos);
    v.end_mono_ns = get_i64(in, pos);
    v.lost_count = get_u64(in, pos);
    {
        const auto raw = get_u8(in, pos);
        const auto ev = static_cast<ProbeGapReason>(raw);
        if (!valid_enum(ev)) return false;
        v.reason = ev;
    }
    get_bytes(in, pos, &v.reserved, 7);
    return true;
}

bool put_struct_ProbeSeriesEnvelope(std::span<std::uint8_t> out, std::size_t& pos,
                                    const ProbeSeriesEnvelope& v) noexcept {
    put_u32(out, pos, v.schema_version);
    put_u16(out, pos, v.point_count);
    put_u16(out, pos, v.gap_count);
    if (!put_struct_ProbeSeriesLabels(out, pos, v.labels)) return false;
    for (std::size_t i = 0; i < 64; ++i)
        put_i64(out, pos, v.t_mono_ns[i]);
    for (std::size_t i = 0; i < 64; ++i)
        put_u64(out, pos, v.t_utc_ns[i]);
    put_u64(out, pos, v.utc_valid_bits);
    for (std::size_t i = 0; i < 64; ++i)
        put_f64(out, pos, v.values[i]);
    for (std::size_t i = 0; i < 8; ++i) {
        if (!put_struct_ProbeGapMarker(out, pos, v.gaps[i])) return false;
    }
    return true;
}
bool get_struct_ProbeSeriesEnvelope(std::span<const std::uint8_t> in, std::size_t& pos,
                                    ProbeSeriesEnvelope& v) noexcept {
    v.schema_version = get_u32(in, pos);
    v.point_count = get_u16(in, pos);
    v.gap_count = get_u16(in, pos);
    if (!get_struct_ProbeSeriesLabels(in, pos, v.labels)) return false;
    for (std::size_t i = 0; i < 64; ++i)
        v.t_mono_ns[i] = get_i64(in, pos);
    for (std::size_t i = 0; i < 64; ++i)
        v.t_utc_ns[i] = get_u64(in, pos);
    v.utc_valid_bits = get_u64(in, pos);
    for (std::size_t i = 0; i < 64; ++i)
        v.values[i] = get_f64(in, pos);
    for (std::size_t i = 0; i < 8; ++i) {
        if (!get_struct_ProbeGapMarker(in, pos, v.gaps[i])) return false;
    }
    return true;
}

bool put_struct_ProbeBatch(std::span<std::uint8_t> out, std::size_t& pos,
                           const ProbeBatch& v) noexcept {
    put_u32(out, pos, v.schema_version);
    put_u16(out, pos, v.series_count);
    put_u16(out, pos, v.flags);
    put_u64(out, pos, v.batch_seq);
    for (std::size_t i = 0; i < 8; ++i) {
        if (!put_struct_ProbeSeriesEnvelope(out, pos, v.series[i])) return false;
    }
    return true;
}
bool get_struct_ProbeBatch(std::span<const std::uint8_t> in, std::size_t& pos,
                           ProbeBatch& v) noexcept {
    v.schema_version = get_u32(in, pos);
    v.series_count = get_u16(in, pos);
    v.flags = get_u16(in, pos);
    v.batch_seq = get_u64(in, pos);
    for (std::size_t i = 0; i < 8; ++i) {
        if (!get_struct_ProbeSeriesEnvelope(in, pos, v.series[i])) return false;
    }
    return true;
}

bool put_struct_ProbeMetricCatalogEntry(std::span<std::uint8_t> out, std::size_t& pos,
                                        const ProbeMetricCatalogEntry& v) noexcept {
    if (!valid_enum(v.source)) return false;
    put_u8(out, pos, static_cast<std::uint8_t>(v.source));
    put_u8(out, pos, v.flags);
    put_u16(out, pos, v.scope_bits);
    put_u32(out, pos, v.reserved);
    if (!put_char_array(out, pos, v.metric)) return false;
    if (!put_char_array(out, pos, v.unit)) return false;
    return true;
}
bool get_struct_ProbeMetricCatalogEntry(std::span<const std::uint8_t> in, std::size_t& pos,
                                        ProbeMetricCatalogEntry& v) noexcept {
    {
        const auto raw = get_u8(in, pos);
        const auto ev = static_cast<ProbeSourceKind>(raw);
        if (!valid_enum(ev)) return false;
        v.source = ev;
    }
    v.flags = get_u8(in, pos);
    v.scope_bits = get_u16(in, pos);
    v.reserved = get_u32(in, pos);
    get_char_array(in, pos, v.metric);
    get_char_array(in, pos, v.unit);
    return true;
}

bool put_struct_ProbeMetricCatalog(std::span<std::uint8_t> out, std::size_t& pos,
                                   const ProbeMetricCatalog& v) noexcept {
    put_u32(out, pos, v.schema_version);
    put_u16(out, pos, v.total);
    put_u16(out, pos, v.count);
    for (std::size_t i = 0; i < 5; ++i) {
        if (!valid_enum(v.source_states[i])) return false;
        put_u8(out, pos, static_cast<std::uint8_t>(v.source_states[i]));
    }
    for (std::size_t i = 0; i < 5; ++i) {
        if (!valid_enum(v.source_reasons[i])) return false;
        put_u8(out, pos, static_cast<std::uint8_t>(v.source_reasons[i]));
    }
    put_bytes(out, pos, &v.reserved, 6);
    for (std::size_t i = 0; i < 64; ++i) {
        if (!put_struct_ProbeMetricCatalogEntry(out, pos, v.entries[i])) return false;
    }
    return true;
}
bool get_struct_ProbeMetricCatalog(std::span<const std::uint8_t> in, std::size_t& pos,
                                   ProbeMetricCatalog& v) noexcept {
    v.schema_version = get_u32(in, pos);
    v.total = get_u16(in, pos);
    v.count = get_u16(in, pos);
    for (std::size_t i = 0; i < 5; ++i) {
        const auto raw = get_u8(in, pos);
        const auto ev = static_cast<ProbeSourceState>(raw);
        if (!valid_enum(ev)) return false;
        v.source_states[i] = ev;
    }
    for (std::size_t i = 0; i < 5; ++i) {
        const auto raw = get_u8(in, pos);
        const auto ev = static_cast<ProbeDegradationReason>(raw);
        if (!valid_enum(ev)) return false;
        v.source_reasons[i] = ev;
    }
    get_bytes(in, pos, &v.reserved, 6);
    for (std::size_t i = 0; i < 64; ++i) {
        if (!get_struct_ProbeMetricCatalogEntry(in, pos, v.entries[i])) return false;
    }
    return true;
}

bool put_struct_ProbeClientStatus(std::span<std::uint8_t> out, std::size_t& pos,
                                  const ProbeClientStatus& v) noexcept {
    if (!put_char_array(out, pos, v.client_id)) return false;
    put_u32(out, pos, v.peer_pid);
    put_u32(out, pos, v.peer_uid);
    put_u32(out, pos, v.peer_gid);
    put_u32(out, pos, v.flags);
    put_u16(out, pos, v.source_mask);
    put_u16(out, pos, v.queue_depth);
    put_u16(out, pos, v.queue_capacity);
    put_u16(out, pos, v.reserved);
    put_u64(out, pos, v.connected_since_ns);
    put_u64(out, pos, v.last_activity_ns);
    put_u64(out, pos, v.last_send_ns);
    put_u64(out, pos, v.batches_enqueued);
    put_u64(out, pos, v.batches_sent);
    put_u64(out, pos, v.batches_dropped);
    put_u64(out, pos, v.bytes_enqueued);
    put_u64(out, pos, v.bytes_sent);
    put_u64(out, pos, v.bytes_dropped);
    put_u64(out, pos, v.gaps_sent);
    put_u64(out, pos, v.resyncs);
    return true;
}
bool get_struct_ProbeClientStatus(std::span<const std::uint8_t> in, std::size_t& pos,
                                  ProbeClientStatus& v) noexcept {
    get_char_array(in, pos, v.client_id);
    v.peer_pid = get_u32(in, pos);
    v.peer_uid = get_u32(in, pos);
    v.peer_gid = get_u32(in, pos);
    v.flags = get_u32(in, pos);
    v.source_mask = get_u16(in, pos);
    v.queue_depth = get_u16(in, pos);
    v.queue_capacity = get_u16(in, pos);
    v.reserved = get_u16(in, pos);
    v.connected_since_ns = get_u64(in, pos);
    v.last_activity_ns = get_u64(in, pos);
    v.last_send_ns = get_u64(in, pos);
    v.batches_enqueued = get_u64(in, pos);
    v.batches_sent = get_u64(in, pos);
    v.batches_dropped = get_u64(in, pos);
    v.bytes_enqueued = get_u64(in, pos);
    v.bytes_sent = get_u64(in, pos);
    v.bytes_dropped = get_u64(in, pos);
    v.gaps_sent = get_u64(in, pos);
    v.resyncs = get_u64(in, pos);
    return true;
}

bool put_struct_ProbeClientList(std::span<std::uint8_t> out, std::size_t& pos,
                                const ProbeClientList& v) noexcept {
    put_u32(out, pos, v.schema_version);
    put_u16(out, pos, v.count);
    put_u16(out, pos, v.self_index);
    put_u32(out, pos, v.reserved);
    put_u32(out, pos, v.connected_total);
    for (std::size_t i = 0; i < 16; ++i) {
        if (!put_struct_ProbeClientStatus(out, pos, v.clients[i])) return false;
    }
    return true;
}
bool get_struct_ProbeClientList(std::span<const std::uint8_t> in, std::size_t& pos,
                                ProbeClientList& v) noexcept {
    v.schema_version = get_u32(in, pos);
    v.count = get_u16(in, pos);
    v.self_index = get_u16(in, pos);
    v.reserved = get_u32(in, pos);
    v.connected_total = get_u32(in, pos);
    for (std::size_t i = 0; i < 16; ++i) {
        if (!get_struct_ProbeClientStatus(in, pos, v.clients[i])) return false;
    }
    return true;
}

bool put_struct_ProbeMetricValue(std::span<std::uint8_t> out, std::size_t& pos,
                                 const ProbeMetricValue& v) noexcept {
    if (!put_struct_ProbeSeriesLabels(out, pos, v.labels)) return false;
    put_i64(out, pos, v.t_mono_ns);
    put_u64(out, pos, v.t_utc_ns);
    put_f64(out, pos, v.value);
    put_u8(out, pos, v.flags);
    if (!valid_enum(v.gap_reason)) return false;
    put_u8(out, pos, static_cast<std::uint8_t>(v.gap_reason));
    put_bytes(out, pos, &v.reserved, 6);
    return true;
}
bool get_struct_ProbeMetricValue(std::span<const std::uint8_t> in, std::size_t& pos,
                                 ProbeMetricValue& v) noexcept {
    if (!get_struct_ProbeSeriesLabels(in, pos, v.labels)) return false;
    v.t_mono_ns = get_i64(in, pos);
    v.t_utc_ns = get_u64(in, pos);
    v.value = get_f64(in, pos);
    v.flags = get_u8(in, pos);
    {
        const auto raw = get_u8(in, pos);
        const auto ev = static_cast<ProbeGapReason>(raw);
        if (!valid_enum(ev)) return false;
        v.gap_reason = ev;
    }
    get_bytes(in, pos, &v.reserved, 6);
    return true;
}

bool put_struct_ProbeValueSnapshot(std::span<std::uint8_t> out, std::size_t& pos,
                                   const ProbeValueSnapshot& v) noexcept {
    put_u32(out, pos, v.schema_version);
    put_u16(out, pos, v.count);
    put_u16(out, pos, v.flags);
    put_u64(out, pos, v.next_cursor);
    put_u64(out, pos, v.total_matched);
    for (std::size_t i = 0; i < 64; ++i) {
        if (!put_struct_ProbeMetricValue(out, pos, v.entries[i])) return false;
    }
    return true;
}
bool get_struct_ProbeValueSnapshot(std::span<const std::uint8_t> in, std::size_t& pos,
                                   ProbeValueSnapshot& v) noexcept {
    v.schema_version = get_u32(in, pos);
    v.count = get_u16(in, pos);
    v.flags = get_u16(in, pos);
    v.next_cursor = get_u64(in, pos);
    v.total_matched = get_u64(in, pos);
    for (std::size_t i = 0; i < 64; ++i) {
        if (!get_struct_ProbeMetricValue(in, pos, v.entries[i])) return false;
    }
    return true;
}

bool put_struct_ProbeFrameHeader(std::span<std::uint8_t> out, std::size_t& pos,
                                 const ProbeFrameHeader& v) noexcept {
    put_u32(out, pos, v.magic);
    put_u16(out, pos, v.kind);
    put_u16(out, pos, v.flags);
    put_u32(out, pos, v.schema_version);
    put_u32(out, pos, v.payload_size);
    put_u64(out, pos, v.sequence);
    put_u64(out, pos, v.request_id);
    return true;
}
bool get_struct_ProbeFrameHeader(std::span<const std::uint8_t> in, std::size_t& pos,
                                 ProbeFrameHeader& v) noexcept {
    v.magic = get_u32(in, pos);
    v.kind = get_u16(in, pos);
    v.flags = get_u16(in, pos);
    v.schema_version = get_u32(in, pos);
    v.payload_size = get_u32(in, pos);
    v.sequence = get_u64(in, pos);
    v.request_id = get_u64(in, pos);
    return true;
}

bool put_struct_ProbeOfflineSnapshotHeader(std::span<std::uint8_t> out, std::size_t& pos,
                                           const ProbeOfflineSnapshotHeader& v) noexcept {
    put_u32(out, pos, v.magic);
    put_u16(out, pos, v.format_version);
    put_u16(out, pos, v.header_size);
    put_u32(out, pos, v.schema_version);
    put_u32(out, pos, v.flags);
    put_i64(out, pos, v.created_mono_ns);
    put_u64(out, pos, v.created_utc_ns);
    put_u64(out, pos, v.record_count);
    put_u64(out, pos, v.payload_bytes);
    put_u64(out, pos, v.max_bytes);
    put_u32(out, pos, v.header_crc32c);
    put_bytes(out, pos, &v.reserved, 4);
    return true;
}
bool get_struct_ProbeOfflineSnapshotHeader(std::span<const std::uint8_t> in, std::size_t& pos,
                                           ProbeOfflineSnapshotHeader& v) noexcept {
    v.magic = get_u32(in, pos);
    v.format_version = get_u16(in, pos);
    v.header_size = get_u16(in, pos);
    v.schema_version = get_u32(in, pos);
    v.flags = get_u32(in, pos);
    v.created_mono_ns = get_i64(in, pos);
    v.created_utc_ns = get_u64(in, pos);
    v.record_count = get_u64(in, pos);
    v.payload_bytes = get_u64(in, pos);
    v.max_bytes = get_u64(in, pos);
    v.header_crc32c = get_u32(in, pos);
    get_bytes(in, pos, &v.reserved, 4);
    return true;
}

bool put_struct_ProbeOfflineRecordHeader(std::span<std::uint8_t> out, std::size_t& pos,
                                         const ProbeOfflineRecordHeader& v) noexcept {
    put_u16(out, pos, v.record_type);
    put_u16(out, pos, v.flags);
    put_u32(out, pos, v.payload_size);
    put_u32(out, pos, v.payload_crc32c);
    put_u32(out, pos, v.sequence);
    return true;
}
bool get_struct_ProbeOfflineRecordHeader(std::span<const std::uint8_t> in, std::size_t& pos,
                                         ProbeOfflineRecordHeader& v) noexcept {
    v.record_type = get_u16(in, pos);
    v.flags = get_u16(in, pos);
    v.payload_size = get_u32(in, pos);
    v.payload_crc32c = get_u32(in, pos);
    v.sequence = get_u32(in, pos);
    return true;
}

bool batch_series_schema_valid(const ProbeBatch& value) noexcept {
    for (std::size_t i = 0; i < value.series_count; ++i) {
        if (value.series[i].schema_version != 1U) return false;
    }
    return true;
}
bool batch_series_bounds_valid(const ProbeBatch& value) noexcept {
    for (std::size_t i = 0; i < value.series_count; ++i) {
        if (value.series[i].point_count > 64U || value.series[i].gap_count > 8U) return false;
    }
    return true;
}

} // namespace

core::Status encode_probe_protocol_version(std::span<std::uint8_t> out,
                                           const ProbeProtocolVersion& value) noexcept {
    if (out.size() < 4) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeProtocolVersion(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 4) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_protocol_version(std::span<const std::uint8_t> bytes,
                                           ProbeProtocolVersion& value) noexcept {
    if (bytes.size() != 4) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeProtocolVersion tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeProtocolVersion(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 4) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_hello(std::span<std::uint8_t> out, const ProbeHello& value) noexcept {
    if (out.size() < 76) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeHello(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 76) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_hello(std::span<const std::uint8_t> bytes, ProbeHello& value) noexcept {
    if (bytes.size() != 76) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeHello tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeHello(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 76) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_hello_ack(std::span<std::uint8_t> out,
                                    const ProbeHelloAck& value) noexcept {
    if (out.size() < 36) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeHelloAck(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 36) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_hello_ack(std::span<const std::uint8_t> bytes,
                                    ProbeHelloAck& value) noexcept {
    if (bytes.size() != 36) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeHelloAck tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeHelloAck(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 36) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_request(std::span<std::uint8_t> out, const ProbeRequest& value) noexcept {
    if (out.size() < 329) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeRequest(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 329) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_request(std::span<const std::uint8_t> bytes,
                                  ProbeRequest& value) noexcept {
    if (bytes.size() != 329) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeRequest tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeRequest(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 329) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_response(std::span<std::uint8_t> out,
                                   const ProbeResponse& value) noexcept {
    if (out.size() < 17) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeResponse(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 17) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_response(std::span<const std::uint8_t> bytes,
                                   ProbeResponse& value) noexcept {
    if (bytes.size() != 17) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeResponse tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeResponse(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 17) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_source_health(std::span<std::uint8_t> out,
                                        const ProbeSourceHealth& value) noexcept {
    if (out.size() < 43) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeSourceHealth(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 43) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_source_health(std::span<const std::uint8_t> bytes,
                                        ProbeSourceHealth& value) noexcept {
    if (bytes.size() != 43) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeSourceHealth tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeSourceHealth(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 43) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_placement_status(std::span<std::uint8_t> out,
                                           const ProbePlacementStatus& value) noexcept {
    if (out.size() < 4) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbePlacementStatus(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 4) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_placement_status(std::span<const std::uint8_t> bytes,
                                           ProbePlacementStatus& value) noexcept {
    if (bytes.size() != 4) return std::unexpected(core::ErrorCode::CorruptData);
    ProbePlacementStatus tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbePlacementStatus(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 4) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_resource_limits_status(std::span<std::uint8_t> out,
                                                 const ProbeResourceLimitsStatus& value) noexcept {
    if (out.size() < 56) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeResourceLimitsStatus(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 56) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_resource_limits_status(std::span<const std::uint8_t> bytes,
                                                 ProbeResourceLimitsStatus& value) noexcept {
    if (bytes.size() != 56) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeResourceLimitsStatus tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeResourceLimitsStatus(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 56) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_health_status(std::span<std::uint8_t> out,
                                        const ProbeHealthStatus& value) noexcept {
    if (out.size() < 321) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeHealthStatus(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 321) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_health_status(std::span<const std::uint8_t> bytes,
                                        ProbeHealthStatus& value) noexcept {
    if (bytes.size() != 321) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeHealthStatus tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeHealthStatus(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 321) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_series_labels(std::span<std::uint8_t> out,
                                        const ProbeSeriesLabels& value) noexcept {
    if (out.size() < 328) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeSeriesLabels(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 328) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_series_labels(std::span<const std::uint8_t> bytes,
                                        ProbeSeriesLabels& value) noexcept {
    if (bytes.size() != 328) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeSeriesLabels tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeSeriesLabels(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 328) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_gap_marker(std::span<std::uint8_t> out,
                                     const ProbeGapMarker& value) noexcept {
    if (out.size() < 32) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeGapMarker(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 32) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_gap_marker(std::span<const std::uint8_t> bytes,
                                     ProbeGapMarker& value) noexcept {
    if (bytes.size() != 32) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeGapMarker tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeGapMarker(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 32) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_series_envelope(std::span<std::uint8_t> out,
                                          const ProbeSeriesEnvelope& value) noexcept {
    if (out.size() < 2136) return std::unexpected(core::ErrorCode::InvalidArgument);
    if (value.schema_version != 1U) return std::unexpected(core::ErrorCode::UnsupportedFormat);
    if (value.point_count > 64U) return std::unexpected(core::ErrorCode::CorruptData);
    if (value.gap_count > 8U) return std::unexpected(core::ErrorCode::CorruptData);
    std::size_t pos = 0;
    if (!put_struct_ProbeSeriesEnvelope(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 2136) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_series_envelope(std::span<const std::uint8_t> bytes,
                                          ProbeSeriesEnvelope& value) noexcept {
    if (bytes.size() != 2136) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeSeriesEnvelope tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeSeriesEnvelope(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (tmp.schema_version != 1U) return std::unexpected(core::ErrorCode::UnsupportedFormat);
    if (tmp.point_count > 64U) return std::unexpected(core::ErrorCode::CorruptData);
    if (tmp.gap_count > 8U) return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 2136) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_batch(std::span<std::uint8_t> out, const ProbeBatch& value) noexcept {
    if (out.size() < 17104) return std::unexpected(core::ErrorCode::InvalidArgument);
    if (value.schema_version != 1U) return std::unexpected(core::ErrorCode::UnsupportedFormat);
    if (value.series_count > 8U) return std::unexpected(core::ErrorCode::CorruptData);
    if (!batch_series_schema_valid(value))
        return std::unexpected(core::ErrorCode::UnsupportedFormat);
    if (!batch_series_bounds_valid(value)) return std::unexpected(core::ErrorCode::CorruptData);
    std::size_t pos = 0;
    if (!put_struct_ProbeBatch(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 17104) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_batch(std::span<const std::uint8_t> bytes, ProbeBatch& value) noexcept {
    if (bytes.size() != 17104) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeBatch tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeBatch(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (tmp.schema_version != 1U) return std::unexpected(core::ErrorCode::UnsupportedFormat);
    if (tmp.series_count > 8U) return std::unexpected(core::ErrorCode::CorruptData);
    if (!batch_series_schema_valid(tmp)) return std::unexpected(core::ErrorCode::UnsupportedFormat);
    if (!batch_series_bounds_valid(tmp)) return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 17104) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_metric_catalog_entry(std::span<std::uint8_t> out,
                                               const ProbeMetricCatalogEntry& value) noexcept {
    if (out.size() < 72) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeMetricCatalogEntry(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 72) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_metric_catalog_entry(std::span<const std::uint8_t> bytes,
                                               ProbeMetricCatalogEntry& value) noexcept {
    if (bytes.size() != 72) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeMetricCatalogEntry tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeMetricCatalogEntry(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 72) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_metric_catalog(std::span<std::uint8_t> out,
                                         const ProbeMetricCatalog& value) noexcept {
    if (out.size() < 4632) return std::unexpected(core::ErrorCode::InvalidArgument);
    if (value.schema_version != 1U) return std::unexpected(core::ErrorCode::UnsupportedFormat);
    if (value.count > 64U) return std::unexpected(core::ErrorCode::CorruptData);
    if (value.total > 64U) return std::unexpected(core::ErrorCode::CorruptData);
    std::size_t pos = 0;
    if (!put_struct_ProbeMetricCatalog(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 4632) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_metric_catalog(std::span<const std::uint8_t> bytes,
                                         ProbeMetricCatalog& value) noexcept {
    if (bytes.size() != 4632) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeMetricCatalog tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeMetricCatalog(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (tmp.schema_version != 1U) return std::unexpected(core::ErrorCode::UnsupportedFormat);
    if (tmp.count > 64U) return std::unexpected(core::ErrorCode::CorruptData);
    if (tmp.total > 64U) return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 4632) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_client_status(std::span<std::uint8_t> out,
                                        const ProbeClientStatus& value) noexcept {
    if (out.size() < 176) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeClientStatus(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 176) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_client_status(std::span<const std::uint8_t> bytes,
                                        ProbeClientStatus& value) noexcept {
    if (bytes.size() != 176) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeClientStatus tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeClientStatus(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 176) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_client_list(std::span<std::uint8_t> out,
                                      const ProbeClientList& value) noexcept {
    if (out.size() < 2832) return std::unexpected(core::ErrorCode::InvalidArgument);
    if (value.schema_version != 1U) return std::unexpected(core::ErrorCode::UnsupportedFormat);
    if (value.count > 16U) return std::unexpected(core::ErrorCode::CorruptData);
    std::size_t pos = 0;
    if (!put_struct_ProbeClientList(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 2832) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_client_list(std::span<const std::uint8_t> bytes,
                                      ProbeClientList& value) noexcept {
    if (bytes.size() != 2832) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeClientList tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeClientList(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (tmp.schema_version != 1U) return std::unexpected(core::ErrorCode::UnsupportedFormat);
    if (tmp.count > 16U) return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 2832) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_metric_value(std::span<std::uint8_t> out,
                                       const ProbeMetricValue& value) noexcept {
    if (out.size() < 360) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeMetricValue(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 360) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_metric_value(std::span<const std::uint8_t> bytes,
                                       ProbeMetricValue& value) noexcept {
    if (bytes.size() != 360) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeMetricValue tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeMetricValue(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 360) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_value_snapshot(std::span<std::uint8_t> out,
                                         const ProbeValueSnapshot& value) noexcept {
    if (out.size() < 23064) return std::unexpected(core::ErrorCode::InvalidArgument);
    if (value.schema_version != 1U) return std::unexpected(core::ErrorCode::UnsupportedFormat);
    if (value.count > 64U) return std::unexpected(core::ErrorCode::CorruptData);
    std::size_t pos = 0;
    if (!put_struct_ProbeValueSnapshot(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 23064) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_value_snapshot(std::span<const std::uint8_t> bytes,
                                         ProbeValueSnapshot& value) noexcept {
    if (bytes.size() != 23064) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeValueSnapshot tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeValueSnapshot(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (tmp.schema_version != 1U) return std::unexpected(core::ErrorCode::UnsupportedFormat);
    if (tmp.count > 64U) return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 23064) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_frame_header(std::span<std::uint8_t> out,
                                       const ProbeFrameHeader& value) noexcept {
    if (out.size() < 32) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeFrameHeader(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 32) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_frame_header(std::span<const std::uint8_t> bytes,
                                       ProbeFrameHeader& value) noexcept {
    if (bytes.size() != 32) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeFrameHeader tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeFrameHeader(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 32) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status
encode_probe_offline_snapshot_header(std::span<std::uint8_t> out,
                                     const ProbeOfflineSnapshotHeader& value) noexcept {
    if (out.size() < 64) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeOfflineSnapshotHeader(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 64) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_offline_snapshot_header(std::span<const std::uint8_t> bytes,
                                                  ProbeOfflineSnapshotHeader& value) noexcept {
    if (bytes.size() != 64) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeOfflineSnapshotHeader tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeOfflineSnapshotHeader(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 64) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_offline_record_header(std::span<std::uint8_t> out,
                                                const ProbeOfflineRecordHeader& value) noexcept {
    if (out.size() < 16) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeOfflineRecordHeader(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 16) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_offline_record_header(std::span<const std::uint8_t> bytes,
                                                ProbeOfflineRecordHeader& value) noexcept {
    if (bytes.size() != 16) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeOfflineRecordHeader tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeOfflineRecordHeader(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 16) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

namespace {

bool valid_message_kind(std::uint16_t raw) noexcept {
    return raw <= static_cast<std::uint16_t>(ProbeMessageKind::Bye);
}

} // namespace

core::Status encode_frame_header(std::span<std::uint8_t> out, const ProbeFrameHeader& header,
                                 std::uint32_t max_payload_bytes) noexcept {
    if (out.size() < probe_frame_header_size) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (header.magic != probe_frame_magic || header.schema_version != probe_schema_version ||
        !valid_message_kind(header.kind) || header.payload_size > max_payload_bytes ||
        header.payload_size > probe_hard_max_payload_bytes) {
        return std::unexpected(core::ErrorCode::CorruptData);
    }
    return encode_probe_frame_header(out, header);
}

core::Result<ProbeFrameHeader, ProbeErrorCode>
decode_frame_header(std::span<const std::uint8_t> bytes, std::uint32_t max_payload_bytes) noexcept {
    if (bytes.size() != probe_frame_header_size) {
        return std::unexpected(ProbeErrorCode::InvalidPayload);
    }
    ProbeFrameHeader header{};
    if (!decode_probe_frame_header(bytes, header)) {
        return std::unexpected(ProbeErrorCode::InvalidPayload);
    }
    if (header.magic != probe_frame_magic) {
        return std::unexpected(ProbeErrorCode::InvalidPayload);
    }
    if (header.schema_version != probe_schema_version) {
        return std::unexpected(ProbeErrorCode::Unsupported);
    }
    if (!valid_message_kind(header.kind)) {
        return std::unexpected(ProbeErrorCode::Unsupported);
    }
    if (header.payload_size > max_payload_bytes ||
        header.payload_size > probe_hard_max_payload_bytes) {
        return std::unexpected(ProbeErrorCode::InvalidPayload);
    }
    return header;
}

core::Status encode_frame(std::span<std::uint8_t> out, const ProbeFrameHeader& header,
                          std::span<const std::uint8_t> payload,
                          std::uint32_t max_payload_bytes) noexcept {
    if (out.size() < probe_frame_header_size + payload.size()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    ProbeFrameHeader framed = header;
    framed.magic = probe_frame_magic;
    framed.payload_size = static_cast<std::uint32_t>(payload.size());
    const auto status =
        encode_frame_header(out.first(probe_frame_header_size), framed, max_payload_bytes);
    if (!status) {
        return status;
    }
    if (!payload.empty()) {
        std::memcpy(out.data() + probe_frame_header_size, payload.data(), payload.size());
    }
    return {};
}

core::Status decode_frame(std::span<const std::uint8_t> bytes, std::uint32_t max_payload_bytes,
                          ProbeFrameHeader& header, std::span<std::uint8_t> payload_out,
                          std::size_t& payload_size) noexcept {
    if (bytes.size() < probe_frame_header_size) {
        return std::unexpected(core::ErrorCode::CorruptData);
    }
    const auto decoded =
        decode_frame_header(bytes.first(probe_frame_header_size), max_payload_bytes);
    if (!decoded) {
        return std::unexpected(core::ErrorCode::CorruptData);
    }
    header = *decoded;
    payload_size = header.payload_size;
    if (bytes.size() != probe_frame_header_size + payload_size ||
        payload_out.size() < payload_size) {
        return std::unexpected(core::ErrorCode::CorruptData);
    }
    if (payload_size > 0) {
        std::memcpy(payload_out.data(), bytes.data() + probe_frame_header_size, payload_size);
    }
    return {};
}

} // namespace nexigen::tools::probe::protocol
