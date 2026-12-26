// Binary codec size, framing and hostile-payload tests.
#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <type_traits>
#include <vector>

#include "probe_protocol_support.hpp"
#include "nexigen/tools/probe/protocol/probe_codec.hpp"
#include "nexigen/tools/probe/protocol/probe_message_kind.hpp"

namespace probe_protocol_test {
namespace {

namespace proto = nexigen::tools::probe::protocol;

template <std::size_t N> void set_text(char (&dst)[N], std::string_view text) {
    for (std::size_t i = 0; i < N; ++i)
        dst[i] = '\0';
    const std::size_t take = text.size() < N - 1 ? text.size() : N - 1;
    for (std::size_t i = 0; i < take; ++i)
        dst[i] = text[i];
}

proto::ProbeSeriesLabels labels() {
    proto::ProbeSeriesLabels out{};
    out.source = proto::ProbeSourceKind::Pmu;
    set_text(out.entity, "pid=1;start_ticks=2");
    set_text(out.cgroup, "/suite/app");
    set_text(out.device, "cpu0");
    set_text(out.metric, "pmu.cycles");
    set_text(out.unit, "count");
    return out;
}

template <class T> struct Codec;

#define PROBE_CODEC_SPEC(T, snake)                                                                 \
    template <> struct Codec<T> {                                                                  \
        static nexigen::core::Status encode(const T& value, std::span<std::uint8_t> out) {         \
            return proto::encode_##snake(out, value);                                              \
        }                                                                                          \
        static nexigen::core::Status decode(std::span<const std::uint8_t> in, T& value) {          \
            return proto::decode_##snake(in, value);                                               \
        }                                                                                          \
    };

PROBE_CODEC_SPEC(proto::ProbeProtocolVersion, probe_protocol_version)
PROBE_CODEC_SPEC(proto::ProbeHello, probe_hello)
PROBE_CODEC_SPEC(proto::ProbeHelloAck, probe_hello_ack)
PROBE_CODEC_SPEC(proto::ProbeRequest, probe_request)
PROBE_CODEC_SPEC(proto::ProbeResponse, probe_response)
PROBE_CODEC_SPEC(proto::ProbeSourceHealth, probe_source_health)
PROBE_CODEC_SPEC(proto::ProbePlacementStatus, probe_placement_status)
PROBE_CODEC_SPEC(proto::ProbeResourceLimitsStatus, probe_resource_limits_status)
PROBE_CODEC_SPEC(proto::ProbeHealthStatus, probe_health_status)
PROBE_CODEC_SPEC(proto::ProbeSeriesLabels, probe_series_labels)
PROBE_CODEC_SPEC(proto::ProbeGapMarker, probe_gap_marker)
PROBE_CODEC_SPEC(proto::ProbeSeriesEnvelope, probe_series_envelope)
PROBE_CODEC_SPEC(proto::ProbeBatch, probe_batch)
PROBE_CODEC_SPEC(proto::ProbeMetricCatalogEntry, probe_metric_catalog_entry)
PROBE_CODEC_SPEC(proto::ProbeMetricCatalog, probe_metric_catalog)
PROBE_CODEC_SPEC(proto::ProbeClientStatus, probe_client_status)
PROBE_CODEC_SPEC(proto::ProbeClientList, probe_client_list)
PROBE_CODEC_SPEC(proto::ProbeMetricValue, probe_metric_value)
PROBE_CODEC_SPEC(proto::ProbeValueSnapshot, probe_value_snapshot)
PROBE_CODEC_SPEC(proto::ProbeFrameHeader, probe_frame_header)
PROBE_CODEC_SPEC(proto::ProbeOfflineSnapshotHeader, probe_offline_snapshot_header)
PROBE_CODEC_SPEC(proto::ProbeOfflineRecordHeader, probe_offline_record_header)

#undef PROBE_CODEC_SPEC

template <class T, std::size_t Size> void check_roundtrip_codec(const T& value, const char* name) {
    std::array<std::uint8_t, Size> bytes{};
    const auto enc = Codec<T>::encode(value, std::span<std::uint8_t>(bytes));
    if (!enc) {
        std::fprintf(stderr, "encode failed: %s\n", name);
        ++failures;
        return;
    }
    T decoded{};
    const auto dec = Codec<T>::decode(bytes, decoded);
    if (!dec) {
        std::fprintf(stderr, "decode failed: %s\n", name);
        ++failures;
        return;
    }
    std::array<std::uint8_t, Size> again{};
    const auto enc2 = Codec<T>::encode(decoded, std::span<std::uint8_t>(again));
    if (!enc2 || bytes != again) {
        std::fprintf(stderr, "codec roundtrip mismatch: %s\n", name);
        ++failures;
    }
    if (Size > 0) {
        T untouched = decoded;
        const auto trunc =
            Codec<T>::decode(std::span<const std::uint8_t>(bytes).first(Size - 1), untouched);
        NX_CHECK(!trunc);
        std::array<std::uint8_t, Size + 1> oversized{};
        const auto over = Codec<T>::decode(std::span<const std::uint8_t>(oversized), untouched);
        NX_CHECK(!over);
    }
}

void check_layout_sizes() {
    static_assert(sizeof(proto::ProbePlacementStatus) == 4);
    static_assert(sizeof(proto::ProbeResourceLimitsStatus) == 56);
    static_assert(sizeof(proto::ProbeSeriesLabels) == 328);
    static_assert(sizeof(proto::ProbeGapMarker) == 32);
    static_assert(sizeof(proto::ProbeSeriesEnvelope) == 2136);
    static_assert(sizeof(proto::ProbeBatch) == 17104);
    static_assert(sizeof(proto::ProbeMetricCatalogEntry) == 72);
    static_assert(sizeof(proto::ProbeMetricCatalog) == 4632);
    static_assert(sizeof(proto::ProbeClientStatus) == 176);
    static_assert(sizeof(proto::ProbeClientList) == 2832);
    static_assert(sizeof(proto::ProbeMetricValue) == 360);
    static_assert(sizeof(proto::ProbeValueSnapshot) == 23064);
    static_assert(sizeof(proto::ProbeFrameHeader) == 32);
    static_assert(sizeof(proto::ProbeOfflineSnapshotHeader) == 64);
    static_assert(sizeof(proto::ProbeOfflineRecordHeader) == 16);
    static_assert(proto::probe_frame_header_size == 32);
    static_assert(proto::probe_batch_encoded_size == 17104);
    static_assert(proto::probe_value_snapshot_encoded_size == 23064);
    static_assert(proto::probe_series_envelope_encoded_size == 2136);
    static_assert(proto::probe_client_list_encoded_size == 2832);
    static_assert(proto::probe_metric_catalog_encoded_size == 4632);
}

void check_framing() {
    proto::ProbeFrameHeader header{};
    header.magic = proto::probe_frame_magic;
    header.kind = static_cast<std::uint16_t>(proto::ProbeMessageKind::Request);
    header.flags = 0;
    header.schema_version = proto::probe_schema_version;
    header.sequence = 42;
    header.request_id = 7;

    proto::ProbeRequest request{};
    request.request_id = 7;
    request.kind = proto::ProbeRequestKind::Status;
    request.schema_version = 1;
    std::array<std::uint8_t, proto::probe_request_encoded_size> payload{};
    NX_CHECK(proto::encode_probe_request(payload, request).has_value());

    std::array<std::uint8_t, 32 + proto::probe_request_encoded_size> frame{};
    const auto enc = proto::encode_frame(frame, header, payload, 4096);
    NX_CHECK(enc.has_value());

    proto::ProbeFrameHeader decoded_header{};
    std::array<std::uint8_t, 4096> decoded_payload{};
    std::size_t decoded_size = 0;
    const auto dec =
        proto::decode_frame(frame, 4096, decoded_header, decoded_payload, decoded_size);
    NX_CHECK(dec.has_value());
    NX_CHECK(decoded_header.sequence == 42);
    NX_CHECK(decoded_header.request_id == 7);
    NX_CHECK(decoded_size == payload.size());
    proto::ProbeRequest decoded_request{};
    NX_CHECK(
        proto::decode_probe_request(
            std::span<const std::uint8_t>(decoded_payload).first(decoded_size), decoded_request)
            .has_value());
    NX_CHECK(decoded_request.request_id == 7);
    NX_CHECK(decoded_request.kind == proto::ProbeRequestKind::Status);

    // Oversized frame relative to configured bound rejected before parsing.
    std::array<std::uint8_t, 32 + proto::probe_request_encoded_size> small{};
    NX_CHECK(!proto::encode_frame(small, header, payload, 8).has_value());
    NX_CHECK(
        !proto::decode_frame(frame, 8, decoded_header, decoded_payload, decoded_size).has_value());

    // Wrong magic / wrong version / truncated header.
    auto bad = frame;
    bad[0] = 0;
    NX_CHECK(
        !proto::decode_frame(bad, 4096, decoded_header, decoded_payload, decoded_size).has_value());
    proto::ProbeFrameHeader version_header = header;
    version_header.schema_version = 2;
    std::array<std::uint8_t, 32> header_bytes{};
    NX_CHECK(!proto::encode_frame_header(header_bytes, version_header, 4096).has_value());
    NX_CHECK(!proto::decode_frame_header(std::span<const std::uint8_t>(frame).first(31), 4096)
                  .has_value());
    std::vector<std::uint8_t> truncated(frame.begin(), frame.end() - 1);
    NX_CHECK(!proto::decode_frame(truncated, 4096, decoded_header, decoded_payload, decoded_size)
                  .has_value());
    std::vector<std::uint8_t> extended(frame.begin(), frame.end());
    extended.push_back(0);
    NX_CHECK(!proto::decode_frame(extended, 4096, decoded_header, decoded_payload, decoded_size)
                  .has_value());

    // Unknown message kind is Unsupported without side effects.
    auto unknown_kind = frame;
    unknown_kind[4] = 0xFF;
    const auto unknown =
        proto::decode_frame_header(std::span<const std::uint8_t>(unknown_kind).first(32), 4096);
    NX_CHECK(!unknown.has_value());
    if (!unknown.has_value()) {
        NX_CHECK(unknown.error() == proto::ProbeErrorCode::Unsupported);
    }
}

void check_payloads() {
    proto::ProbeProtocolVersion version{};
    version.major = 1;
    version.minor = 3;
    check_roundtrip_codec<proto::ProbeProtocolVersion, proto::probe_protocol_version_encoded_size>(
        version, "ProbeProtocolVersion");

    proto::ProbeHello hello{};
    hello.version = {1, 0};
    set_text(hello.client_id, "cli");
    hello.nonce = 99;
    check_roundtrip_codec<proto::ProbeHello, proto::probe_hello_encoded_size>(hello, "ProbeHello");

    proto::ProbeHelloAck ack{};
    ack.version = {1, 0};
    ack.instance_id = 1;
    ack.session_id = 2;
    ack.supported_source_mask = 0x1F;
    ack.max_payload_bytes = 32768;
    ack.max_queued_batches = 32;
    ack.max_points_per_envelope = 64;
    ack.max_series_per_batch = 8;
    ack.sampling_interval_ms = 1000;
    check_roundtrip_codec<proto::ProbeHelloAck, proto::probe_hello_ack_encoded_size>(
        ack, "ProbeHelloAck");
    ack.max_payload_bytes = 65536;
    check_roundtrip_codec<proto::ProbeHelloAck, proto::probe_hello_ack_encoded_size>(
        ack, "ProbeHelloAckMaxPayload");

    proto::ProbeRequest request{};
    request.request_id = 5;
    request.kind = proto::ProbeRequestKind::ListMetrics;
    request.source_mask = 0x4;
    request.limit = 64;
    request.cursor = 0;
    request.schema_version = 1;
    set_text(request.metric, "ebpf.network_rx_bytes");
    check_roundtrip_codec<proto::ProbeRequest, proto::probe_request_encoded_size>(request,
                                                                                  "ProbeRequest");

    proto::ProbeResponse response{};
    response.request_id = 5;
    response.error = proto::ProbeErrorCode::Ok;
    response.payload_size = 4632;
    check_roundtrip_codec<proto::ProbeResponse, proto::probe_response_encoded_size>(
        response, "ProbeResponse");

    proto::ProbePlacementStatus placement{};
    placement.applied_roles_mask = 0x1F;
    placement.failed_roles_mask = 0x20;
    check_roundtrip_codec<proto::ProbePlacementStatus, proto::probe_placement_status_encoded_size>(
        placement, "ProbePlacementStatus");

    proto::ProbeResourceLimitsStatus limits{};
    limits.memory_limit_bytes = 64U * 1024U * 1024U;
    limits.max_open_files = 1024;
    limits.cgroup_cpu_quota_us = 50000;
    limits.cgroup_cpu_period_us = 100000;
    limits.cgroup_memory_max_bytes = 128U * 1024U * 1024U;
    limits.cgroup_pids_max = 128;
    limits.flags = 7;
    check_roundtrip_codec<proto::ProbeResourceLimitsStatus,
                          proto::probe_resource_limits_status_encoded_size>(
        limits, "ProbeResourceLimitsStatus");

    const proto::ProbeSeriesLabels series_labels = labels();
    check_roundtrip_codec<proto::ProbeSeriesLabels, proto::probe_series_labels_encoded_size>(
        series_labels, "ProbeSeriesLabels");

    proto::ProbeGapMarker gap{};
    gap.start_mono_ns = 10;
    gap.end_mono_ns = 20;
    gap.lost_count = 3;
    gap.reason = proto::ProbeGapReason::Backpressure;
    check_roundtrip_codec<proto::ProbeGapMarker, proto::probe_gap_marker_encoded_size>(
        gap, "ProbeGapMarker");

    proto::ProbeSeriesEnvelope envelope{};
    envelope.schema_version = 1;
    envelope.point_count = 2;
    envelope.gap_count = 1;
    envelope.labels = series_labels;
    envelope.t_mono_ns[0] = 10;
    envelope.t_mono_ns[1] = 20;
    envelope.t_utc_ns[0] = 100;
    envelope.t_utc_ns[1] = 200;
    envelope.utc_valid_bits = 3;
    envelope.values[0] = 1.25;
    envelope.values[1] = 2.5;
    envelope.gaps[0] = gap;
    check_roundtrip_codec<proto::ProbeSeriesEnvelope, proto::probe_series_envelope_encoded_size>(
        envelope, "ProbeSeriesEnvelope");

    proto::ProbeBatch batch{};
    batch.schema_version = 1;
    batch.series_count = 1;
    batch.batch_seq = 3;
    batch.series[0] = envelope;
    check_roundtrip_codec<proto::ProbeBatch, proto::probe_batch_encoded_size>(batch, "ProbeBatch");

    proto::ProbeSourceHealth source_health{};
    source_health.source = proto::ProbeSourceKind::Ebpf;
    source_health.state = proto::ProbeSourceState::Degraded;
    source_health.reason = proto::ProbeDegradationReason::PermissionDenied;
    source_health.samples_total = 10;
    source_health.drops_total = 1;
    source_health.gaps_total = 2;
    source_health.collection_errors_total = 3;
    source_health.latest_values_dropped_total = 4;
    check_roundtrip_codec<proto::ProbeSourceHealth, proto::probe_source_health_encoded_size>(
        source_health, "ProbeSourceHealth");

    proto::ProbeHealthStatus health{};
    health.lifecycle = proto::ProbeLifecycleState::Running;
    health.privileges_dropped = 1;
    health.placement = placement;
    health.resources = limits;
    for (std::size_t i = 0; i < 5; ++i)
        health.sources[i] = source_health;
    health.connected_clients = 1;
    health.client_batches_enqueued = 4;
    health.client_batches_sent = 3;
    health.client_batches_dropped = 1;
    health.client_bytes_sent = 100;
    health.client_bytes_dropped = 20;
    // Health has variable-ish nested sizes; use its constexpr encoded size.
    {
        std::array<std::uint8_t, proto::probe_health_status_encoded_size> bytes{};
        NX_CHECK(proto::encode_probe_health_status(bytes, health).has_value());
        proto::ProbeHealthStatus decoded{};
        NX_CHECK(proto::decode_probe_health_status(bytes, decoded).has_value());
        NX_CHECK(decoded.lifecycle == proto::ProbeLifecycleState::Running);
        NX_CHECK(decoded.sources[2].source == proto::ProbeSourceKind::Ebpf);
        NX_CHECK(decoded.client_bytes_dropped == 20);
    }

    proto::ProbeMetricCatalogEntry entry{};
    entry.source = proto::ProbeSourceKind::Nvme;
    entry.flags = 7;
    entry.scope_bits = 4;
    set_text(entry.metric, "nvme.data_units_read");
    set_text(entry.unit, "units");
    check_roundtrip_codec<proto::ProbeMetricCatalogEntry,
                          proto::probe_metric_catalog_entry_encoded_size>(
        entry, "ProbeMetricCatalogEntry");

    proto::ProbeMetricCatalog catalog{};
    catalog.schema_version = 1;
    catalog.total = 1;
    catalog.count = 1;
    catalog.entries[0] = entry;
    check_roundtrip_codec<proto::ProbeMetricCatalog, proto::probe_metric_catalog_encoded_size>(
        catalog, "ProbeMetricCatalog");

    proto::ProbeClientStatus client{};
    set_text(client.client_id, "bridge");
    client.peer_pid = 10;
    client.peer_uid = 1000;
    client.peer_gid = 1000;
    client.flags = 1;
    client.source_mask = 0x1F;
    client.queue_depth = 1;
    client.queue_capacity = 32;
    check_roundtrip_codec<proto::ProbeClientStatus, proto::probe_client_status_encoded_size>(
        client, "ProbeClientStatus");

    proto::ProbeClientList list{};
    list.schema_version = 1;
    list.count = 1;
    list.self_index = 0;
    list.connected_total = 1;
    list.clients[0] = client;
    check_roundtrip_codec<proto::ProbeClientList, proto::probe_client_list_encoded_size>(
        list, "ProbeClientList");

    proto::ProbeMetricValue metric_value{};
    metric_value.labels = series_labels;
    metric_value.t_mono_ns = 10;
    metric_value.t_utc_ns = 20;
    metric_value.value = 3.5;
    metric_value.flags = 1;
    metric_value.gap_reason = proto::ProbeGapReason::Resync;
    check_roundtrip_codec<proto::ProbeMetricValue, proto::probe_metric_value_encoded_size>(
        metric_value, "ProbeMetricValue");

    proto::ProbeValueSnapshot snapshot{};
    snapshot.schema_version = 1;
    snapshot.count = 1;
    snapshot.flags = 0;
    snapshot.next_cursor = 0;
    snapshot.total_matched = 1;
    snapshot.entries[0] = metric_value;
    check_roundtrip_codec<proto::ProbeValueSnapshot, proto::probe_value_snapshot_encoded_size>(
        snapshot, "ProbeValueSnapshot");

    proto::ProbeOfflineSnapshotHeader offline_header{};
    offline_header.magic = proto::probe_offline_snapshot_magic;
    offline_header.created_mono_ns = 100;
    offline_header.created_utc_ns = 200;
    offline_header.record_count = 3;
    offline_header.payload_bytes = 1000;
    offline_header.max_bytes = 4096;
    offline_header.header_crc32c = 123;
    check_roundtrip_codec<proto::ProbeOfflineSnapshotHeader,
                          proto::probe_offline_snapshot_header_encoded_size>(
        offline_header, "ProbeOfflineSnapshotHeader");

    proto::ProbeOfflineRecordHeader record{};
    record.record_type = 1;
    record.flags = 2;
    record.payload_size = 17104;
    record.payload_crc32c = 99;
    record.sequence = 4;
    check_roundtrip_codec<proto::ProbeOfflineRecordHeader,
                          proto::probe_offline_record_header_encoded_size>(
        record, "ProbeOfflineRecordHeader");

    // Count bounds are rejected at encode and decode.
    proto::ProbeBatch bad_batch = batch;
    bad_batch.series_count = 9;
    std::array<std::uint8_t, proto::probe_batch_encoded_size> bad_bytes{};
    NX_CHECK(!proto::encode_probe_batch(bad_bytes, bad_batch).has_value());
    auto raw_batch = bad_bytes;
    NX_CHECK(proto::encode_probe_batch(raw_batch, batch).has_value());
    raw_batch[4] =
        9; // series_count high byte is offset 4; low is 5? schema u32=0..3, count at 4..5.
    raw_batch[5] = 0;
    proto::ProbeBatch decoded_batch{};
    NX_CHECK(!proto::decode_probe_batch(raw_batch, decoded_batch).has_value());

    proto::ProbeBatch nested_schema_bad = batch;
    nested_schema_bad.series[0].schema_version = 2;
    NX_CHECK(!proto::encode_probe_batch(bad_bytes, nested_schema_bad).has_value());
    proto::ProbeBatch nested_bounds_bad = batch;
    nested_bounds_bad.series[0].point_count = 65;
    NX_CHECK(!proto::encode_probe_batch(bad_bytes, nested_bounds_bad).has_value());
    std::array<std::uint8_t, proto::probe_batch_encoded_size> nested_bytes{};
    NX_CHECK(proto::encode_probe_batch(nested_bytes, batch).has_value());
    auto nested_schema_wire = nested_bytes;
    nested_schema_wire[16] = 2; // nested series[0].schema_version
    NX_CHECK(!proto::decode_probe_batch(nested_schema_wire, decoded_batch).has_value());
    auto nested_bounds_wire = nested_bytes;
    nested_bounds_wire[20] = 65; // nested series[0].point_count low byte
    nested_bounds_wire[21] = 0;
    NX_CHECK(!proto::decode_probe_batch(nested_bounds_wire, decoded_batch).has_value());

    proto::ProbeRequest bad_request = request;
    bad_request.kind = static_cast<proto::ProbeRequestKind>(250);
    std::array<std::uint8_t, proto::probe_request_encoded_size> request_bytes{};
    NX_CHECK(!proto::encode_probe_request(request_bytes, bad_request).has_value());

    proto::ProbeSeriesLabels bad_labels = series_labels;
    std::memset(bad_labels.metric, 'x', sizeof(bad_labels.metric));
    std::array<std::uint8_t, proto::probe_series_labels_encoded_size> label_bytes{};
    NX_CHECK(!proto::encode_probe_series_labels(label_bytes, bad_labels).has_value());
}

} // namespace

void run_codec_tests() {
    check_layout_sizes();
    check_framing();
    check_payloads();
}

} // namespace probe_protocol_test
