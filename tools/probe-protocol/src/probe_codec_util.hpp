// nexigen::tools::probe::protocol — private bounded little-endian codec helpers.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

#include "nexigen/tools/probe/protocol/probe_codec.hpp"

namespace nexigen::tools::probe::protocol::detail {

inline void put_u8(std::span<std::uint8_t> out, std::size_t& pos, std::uint8_t v) noexcept {
    out[pos++] = v;
}
inline void put_u16(std::span<std::uint8_t> out, std::size_t& pos, std::uint16_t v) noexcept {
    out[pos++] = static_cast<std::uint8_t>(v & 0xFFU);
    out[pos++] = static_cast<std::uint8_t>((v >> 8U) & 0xFFU);
}
inline void put_u32(std::span<std::uint8_t> out, std::size_t& pos, std::uint32_t v) noexcept {
    for (std::size_t i = 0; i < 4; ++i) {
        out[pos++] = static_cast<std::uint8_t>((v >> (8U * static_cast<unsigned>(i))) & 0xFFU);
    }
}
inline void put_u64(std::span<std::uint8_t> out, std::size_t& pos, std::uint64_t v) noexcept {
    for (std::size_t i = 0; i < 8; ++i) {
        out[pos++] = static_cast<std::uint8_t>((v >> (8U * static_cast<unsigned>(i))) & 0xFFU);
    }
}
inline void put_i64(std::span<std::uint8_t> out, std::size_t& pos, std::int64_t v) noexcept {
    put_u64(out, pos, static_cast<std::uint64_t>(v));
}
inline void put_f64(std::span<std::uint8_t> out, std::size_t& pos, double v) noexcept {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    put_u64(out, pos, bits);
}
inline void put_bytes(std::span<std::uint8_t> out, std::size_t& pos, const void* data,
                      std::size_t size) noexcept {
    if (size == 0) return;
    std::memcpy(out.data() + pos, data, size);
    pos += size;
}
inline bool has_nul(const char* data, std::size_t size) noexcept {
    for (std::size_t i = 0; i < size; ++i) {
        if (data[i] == '\0') return true;
    }
    return false;
}
inline std::uint8_t get_u8(std::span<const std::uint8_t> in, std::size_t& pos) noexcept {
    return in[pos++];
}
inline std::uint16_t get_u16(std::span<const std::uint8_t> in, std::size_t& pos) noexcept {
    const auto v = static_cast<std::uint16_t>(static_cast<std::uint16_t>(in[pos]) |
                                              (static_cast<std::uint16_t>(in[pos + 1]) << 8U));
    pos += 2;
    return v;
}
inline std::uint32_t get_u32(std::span<const std::uint8_t> in, std::size_t& pos) noexcept {
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        v |= static_cast<std::uint32_t>(in[pos + i]) << (8U * static_cast<unsigned>(i));
    }
    pos += 4;
    return v;
}
inline std::uint64_t get_u64(std::span<const std::uint8_t> in, std::size_t& pos) noexcept {
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        v |= static_cast<std::uint64_t>(in[pos + i]) << (8U * static_cast<unsigned>(i));
    }
    pos += 8;
    return v;
}
inline std::int64_t get_i64(std::span<const std::uint8_t> in, std::size_t& pos) noexcept {
    return static_cast<std::int64_t>(get_u64(in, pos));
}
inline double get_f64(std::span<const std::uint8_t> in, std::size_t& pos) noexcept {
    const std::uint64_t bits = get_u64(in, pos);
    double v = 0.0;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
}
inline void get_bytes(std::span<const std::uint8_t> in, std::size_t& pos, void* data,
                      std::size_t size) noexcept {
    if (size == 0) return;
    std::memcpy(data, in.data() + pos, size);
    pos += size;
}
template <std::size_t N>
inline bool put_char_array(std::span<std::uint8_t> out, std::size_t& pos,
                           const char (&data)[N]) noexcept {
    if (!has_nul(data, N)) return false;
    put_bytes(out, pos, data, N);
    return true;
}
template <std::size_t N>
inline void get_char_array(std::span<const std::uint8_t> in, std::size_t& pos,
                           char (&out)[N]) noexcept {
    get_bytes(in, pos, out, N);
    out[N - 1] = '\0';
}

[[maybe_unused]] inline bool valid_enum(ProbeSourceKind v) noexcept {
    return v == ProbeSourceKind::Pmu || v == ProbeSourceKind::Resctrl ||
           v == ProbeSourceKind::Ebpf || v == ProbeSourceKind::Nvme || v == ProbeSourceKind::Gpu;
}
[[maybe_unused]] inline bool valid_enum(ProbeSourceState v) noexcept {
    return v == ProbeSourceState::Disabled || v == ProbeSourceState::Available ||
           v == ProbeSourceState::Degraded || v == ProbeSourceState::Unavailable;
}
[[maybe_unused]] inline bool valid_enum(ProbeLifecycleState v) noexcept {
    return v == ProbeLifecycleState::Disabled || v == ProbeLifecycleState::Starting ||
           v == ProbeLifecycleState::Running || v == ProbeLifecycleState::Degraded ||
           v == ProbeLifecycleState::Stopping || v == ProbeLifecycleState::Stopped ||
           v == ProbeLifecycleState::Failed;
}
[[maybe_unused]] inline bool valid_enum(ProbeDegradationReason v) noexcept {
    return v == ProbeDegradationReason::None || v == ProbeDegradationReason::DisabledByConfig ||
           v == ProbeDegradationReason::CapabilityMissing ||
           v == ProbeDegradationReason::PermissionDenied ||
           v == ProbeDegradationReason::HardwareMissing ||
           v == ProbeDegradationReason::KernelUnsupported ||
           v == ProbeDegradationReason::ResourceExhausted ||
           v == ProbeDegradationReason::InternalError;
}
[[maybe_unused]] inline bool valid_enum(ProbeMessageKind v) noexcept {
    return v == ProbeMessageKind::Hello || v == ProbeMessageKind::HelloAck ||
           v == ProbeMessageKind::Request || v == ProbeMessageKind::Response ||
           v == ProbeMessageKind::Batch || v == ProbeMessageKind::Gap ||
           v == ProbeMessageKind::Health || v == ProbeMessageKind::Bye;
}
[[maybe_unused]] inline bool valid_enum(ProbeRequestKind v) noexcept {
    return v == ProbeRequestKind::Status || v == ProbeRequestKind::Subscribe ||
           v == ProbeRequestKind::Resync || v == ProbeRequestKind::Bye ||
           v == ProbeRequestKind::ListMetrics || v == ProbeRequestKind::ListClients ||
           v == ProbeRequestKind::QueryValues;
}
[[maybe_unused]] inline bool valid_enum(ProbeErrorCode v) noexcept {
    return v == ProbeErrorCode::Ok || v == ProbeErrorCode::InvalidRequest ||
           v == ProbeErrorCode::Unauthorized || v == ProbeErrorCode::VersionMismatch ||
           v == ProbeErrorCode::Unsupported || v == ProbeErrorCode::Overloaded ||
           v == ProbeErrorCode::Unavailable || v == ProbeErrorCode::InvalidPayload ||
           v == ProbeErrorCode::InternalError;
}
[[maybe_unused]] inline bool valid_enum(ProbeGapReason v) noexcept {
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

} // namespace nexigen::tools::probe::protocol::detail
