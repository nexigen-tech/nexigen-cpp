// nexigen::tools::probe::protocol — protocol version, hello, request/response, source health,
// placement and resource limits codecs.
#include "probe_codec_util.hpp"

namespace nexigen::tools::probe::protocol::detail {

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

} // namespace nexigen::tools::probe::protocol::detail

namespace nexigen::tools::probe::protocol {

using namespace detail;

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

} // namespace nexigen::tools::probe::protocol
