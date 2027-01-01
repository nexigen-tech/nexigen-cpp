// nexigen::tools::probe::protocol — series, batch, catalog, client and health status codecs.
#include "probe_codec_util.hpp"

namespace nexigen::tools::probe::protocol::detail {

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

} // namespace nexigen::tools::probe::protocol::detail

namespace nexigen::tools::probe::protocol {

namespace {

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

using namespace detail;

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

} // namespace nexigen::tools::probe::protocol
