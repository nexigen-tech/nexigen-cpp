// Protocol serialization, formatter and hostile JSON tests.
#include <array>
#include <cstring>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "probe_protocol_support.hpp"
#include "nexigen/tools/probe/protocol/probe_auth.hpp"
#include "nexigen/tools/probe/protocol/probe_codec.hpp"
#include "nexigen/tools/probe/protocol/probe_message_kind.hpp"

namespace probe_protocol_test {
namespace {

namespace proto = nexigen::tools::probe::protocol;
using nlohmann::json;

template <std::size_t N> void set_text(char (&dst)[N], std::string_view text) {
    for (std::size_t i = 0; i < N; ++i)
        dst[i] = '\0';
    const std::size_t take = text.size() < N - 1 ? text.size() : N - 1;
    for (std::size_t i = 0; i < take; ++i)
        dst[i] = text[i];
}

template <class T> std::string rendered(const T& value) {
    if constexpr (requires { value.to_string(); }) {
        return value.to_string();
    } else {
        return std::string(to_string(value));
    }
}

template <class T> void check_roundtrip(const T& value, const char* name) {
    json encoded = value;
    T decoded{};
    from_json(encoded, decoded);
    const json encoded_again = decoded;
    if (encoded != encoded_again) {
        std::fprintf(stderr, "roundtrip mismatch for %s: %s vs %s\n", name, encoded.dump().c_str(),
                     encoded_again.dump().c_str());
        ++failures;
    }
    const std::string expected = rendered(value);
    NX_CHECK(std::format("{}", value) == expected);
    if constexpr (requires { value.to_string(); }) {
        NX_CHECK(to_string(value) == expected);
    }
}

template <class T> void check_hostile(const T& value, const char* name) {
    const json good = value;
    T fallback = value;
    const json before = fallback;
    for (const json& hostile : {json::array({1, 2}), json(42), json(nullptr), json("bogus")}) {
        from_json(hostile, fallback);
        if (json(fallback) != before) {
            std::fprintf(stderr, "hostile input changed %s\n", name);
            ++failures;
        }
    }
    if (good.is_object()) {
        json bad = good;
        bad["__hostile__"] = true;
        from_json(bad, fallback);
        NX_CHECK(json(fallback) == before);
    }
}

template <class E> void check_enum(const std::array<E, 0>&) {}
template <class E, std::size_t N> void check_enum(const std::array<E, N>& values) {
    for (const E value : values) {
        check_roundtrip(value, "enum");
        E parsed{};
        NX_CHECK(from_string(to_string(value), parsed));
        NX_CHECK(parsed == value);
    }
}

template <class E> void check_enum_hostile(E fallback) {
    const E before = fallback;
    for (const json& hostile : {json::array(), json::object(), json(7), json(nullptr),
                                json("Unknown"), json("not_an_enumerator")}) {
        from_json(hostile, fallback);
        NX_CHECK(fallback == before);
    }
}

proto::ProbeSeriesLabels make_labels() {
    proto::ProbeSeriesLabels labels{};
    labels.source = proto::ProbeSourceKind::Pmu;
    set_text(labels.entity, "pid=42;start_ticks=7");
    set_text(labels.cgroup, "/suite/app");
    set_text(labels.device, "cpu0");
    set_text(labels.metric, "pmu.cycles");
    set_text(labels.unit, "count");
    return labels;
}

proto::ProbeMetricValue make_metric_value() {
    proto::ProbeMetricValue value{};
    value.labels = make_labels();
    value.t_mono_ns = 123456;
    value.t_utc_ns = 654321;
    value.value = 42.5;
    value.flags = 3;
    value.gap_reason = proto::ProbeGapReason::BufferOverflow;
    return value;
}

proto::ProbeHealthStatus make_health() {
    proto::ProbeHealthStatus health{};
    health.lifecycle = proto::ProbeLifecycleState::Degraded;
    health.privileges_dropped = 1;
    health.placement.applied_roles_mask = 0x1F;
    health.placement.failed_roles_mask = 0x20;
    health.resources.memory_limit_bytes = 64U * 1024U * 1024U;
    health.resources.max_open_files = 1024;
    health.resources.cgroup_cpu_quota_us = 50000;
    health.resources.cgroup_cpu_period_us = 100000;
    health.resources.cgroup_memory_max_bytes = 128U * 1024U * 1024U;
    health.resources.cgroup_pids_max = 64;
    health.resources.flags = 7;
    for (std::size_t i = 0; i < 5; ++i) {
        health.sources[i].source = static_cast<proto::ProbeSourceKind>(i);
        health.sources[i].state = proto::ProbeSourceState::Available;
        health.sources[i].reason = proto::ProbeDegradationReason::None;
        health.sources[i].samples_total = 100 + i;
        health.sources[i].drops_total = i;
        health.sources[i].gaps_total = i + 1;
        health.sources[i].collection_errors_total = i + 2;
        health.sources[i].latest_values_dropped_total = i + 3;
    }
    health.connected_clients = 2;
    health.client_batches_enqueued = 10;
    health.client_batches_sent = 9;
    health.client_batches_dropped = 1;
    health.client_bytes_sent = 4096;
    health.client_bytes_dropped = 512;
    return health;
}

void check_enums() {
    // @scenario observe/probe-protocol#Every shared enum round-trips and renders
    check_enum(std::array<proto::ProbeSourceKind, 5>{
        proto::ProbeSourceKind::Pmu, proto::ProbeSourceKind::Resctrl, proto::ProbeSourceKind::Ebpf,
        proto::ProbeSourceKind::Nvme, proto::ProbeSourceKind::Gpu});
    check_enum(std::array<proto::ProbeSourceState, 4>{
        proto::ProbeSourceState::Disabled, proto::ProbeSourceState::Available,
        proto::ProbeSourceState::Degraded, proto::ProbeSourceState::Unavailable});
    check_enum(std::array<proto::ProbeLifecycleState, 7>{
        proto::ProbeLifecycleState::Disabled, proto::ProbeLifecycleState::Starting,
        proto::ProbeLifecycleState::Running, proto::ProbeLifecycleState::Degraded,
        proto::ProbeLifecycleState::Stopping, proto::ProbeLifecycleState::Stopped,
        proto::ProbeLifecycleState::Failed});
    check_enum(std::array<proto::ProbeDegradationReason, 8>{
        proto::ProbeDegradationReason::None, proto::ProbeDegradationReason::DisabledByConfig,
        proto::ProbeDegradationReason::CapabilityMissing,
        proto::ProbeDegradationReason::PermissionDenied,
        proto::ProbeDegradationReason::HardwareMissing,
        proto::ProbeDegradationReason::KernelUnsupported,
        proto::ProbeDegradationReason::ResourceExhausted,
        proto::ProbeDegradationReason::InternalError});
    check_enum(std::array<proto::ProbeMessageKind, 8>{
        proto::ProbeMessageKind::Hello, proto::ProbeMessageKind::HelloAck,
        proto::ProbeMessageKind::Request, proto::ProbeMessageKind::Response,
        proto::ProbeMessageKind::Batch, proto::ProbeMessageKind::Gap,
        proto::ProbeMessageKind::Health, proto::ProbeMessageKind::Bye});
    check_enum(std::array<proto::ProbeRequestKind, 7>{
        proto::ProbeRequestKind::Status, proto::ProbeRequestKind::Subscribe,
        proto::ProbeRequestKind::Resync, proto::ProbeRequestKind::Bye,
        proto::ProbeRequestKind::ListMetrics, proto::ProbeRequestKind::ListClients,
        proto::ProbeRequestKind::QueryValues});
    check_enum(std::array<proto::ProbeErrorCode, 9>{
        proto::ProbeErrorCode::Ok, proto::ProbeErrorCode::InvalidRequest,
        proto::ProbeErrorCode::Unauthorized, proto::ProbeErrorCode::VersionMismatch,
        proto::ProbeErrorCode::Unsupported, proto::ProbeErrorCode::Overloaded,
        proto::ProbeErrorCode::Unavailable, proto::ProbeErrorCode::InvalidPayload,
        proto::ProbeErrorCode::InternalError});
    check_enum(std::array<proto::ProbeGapReason, 5>{
        proto::ProbeGapReason::BufferOverflow, proto::ProbeGapReason::SourceUnavailable,
        proto::ProbeGapReason::CounterReset, proto::ProbeGapReason::Backpressure,
        proto::ProbeGapReason::Resync});

    // @scenario observe/probe-protocol#Shared enum JSON rejects hostile input without throwing
    check_enum_hostile(proto::ProbeSourceKind::Pmu);
    check_enum_hostile(proto::ProbeSourceState::Available);
    check_enum_hostile(proto::ProbeLifecycleState::Running);
    check_enum_hostile(proto::ProbeDegradationReason::None);
    check_enum_hostile(proto::ProbeMessageKind::Hello);
    check_enum_hostile(proto::ProbeRequestKind::Status);
    check_enum_hostile(proto::ProbeErrorCode::Ok);
    check_enum_hostile(proto::ProbeGapReason::BufferOverflow);
}

void check_handshake_structs() {
    // @scenario observe/probe-protocol#Handshake and request structs round-trip and render
    proto::ProbeProtocolVersion version{};
    version.major = 1;
    version.minor = 3;
    check_roundtrip(version, "ProbeProtocolVersion");

    proto::ProbeHello hello{};
    hello.version = version;
    set_text(hello.client_id, "nexigen-probe-cli");
    hello.nonce = 0x1122334455667788ULL;
    check_roundtrip(hello, "ProbeHello");

    proto::ProbeHelloAck ack{};
    ack.version = {1, 2};
    ack.instance_id = 77;
    ack.session_id = 88;
    ack.supported_source_mask = 0x1F;
    ack.max_payload_bytes = 32768;
    ack.max_queued_batches = 32;
    ack.max_points_per_envelope = 64;
    ack.max_series_per_batch = 8;
    ack.sampling_interval_ms = 1000;
    check_roundtrip(ack, "ProbeHelloAck");

    proto::ProbeRequest request{};
    request.request_id = 9;
    request.kind = proto::ProbeRequestKind::QueryValues;
    request.source_mask = 0x3;
    request.limit = 16;
    request.cursor = 5;
    request.schema_version = 1;
    set_text(request.entity, "pid=7;start_ticks=3");
    set_text(request.cgroup, "/suite/app");
    set_text(request.device, "nvme0");
    set_text(request.metric, "pmu.cycles");
    check_roundtrip(request, "ProbeRequest");

    proto::ProbeResponse response{};
    response.request_id = 9;
    response.error = proto::ProbeErrorCode::InvalidRequest;
    response.flags = 1;
    response.reserved = 0;
    response.payload_size = 128;
    check_roundtrip(response, "ProbeResponse");

    // @scenario observe/probe-protocol#Hostile request JSON is ignored without throwing
    for (const json& hostile : {json::array({1}), json("text"), json(3), json(nullptr)}) {
        proto::ProbeRequest fallback = request;
        const json before = fallback;
        from_json(hostile, fallback);
        NX_CHECK(json(fallback) == before);
        proto::ProbeHello hello_fallback = hello;
        const json before_hello = hello_fallback;
        from_json(hostile, hello_fallback);
        NX_CHECK(json(hello_fallback) == before_hello);
        proto::ProbeHelloAck ack_fallback = ack;
        const json before_ack = ack_fallback;
        from_json(hostile, ack_fallback);
        NX_CHECK(json(ack_fallback) == before_ack);
        proto::ProbeProtocolVersion version_fallback = version;
        const json before_version = version_fallback;
        from_json(hostile, version_fallback);
        NX_CHECK(json(version_fallback) == before_version);
        proto::ProbeResponse response_fallback = response;
        const json before_response = response_fallback;
        from_json(hostile, response_fallback);
        NX_CHECK(json(response_fallback) == before_response);
    }
    json bad_request = request;
    bad_request["kind"] = "ControlReload";
    proto::ProbeRequest request_fallback = request;
    const json before_request = request_fallback;
    from_json(bad_request, request_fallback);
    NX_CHECK(json(request_fallback) == before_request);

    json bad_hello_version = hello;
    bad_hello_version["version"] = {{"major", "not-a-number"}, {"minor", 1}};
    proto::ProbeHello hello_nested_fallback = hello;
    const json before_hello_nested = hello_nested_fallback;
    from_json(bad_hello_version, hello_nested_fallback);
    NX_CHECK(json(hello_nested_fallback) == before_hello_nested);
    json bad_ack_version = ack;
    bad_ack_version["version"] = {{"major", 1}, {"minor", "bad"}};
    proto::ProbeHelloAck ack_nested_fallback = ack;
    const json before_ack_nested = ack_nested_fallback;
    from_json(bad_ack_version, ack_nested_fallback);
    NX_CHECK(json(ack_nested_fallback) == before_ack_nested);

    // @scenario observe/probe-protocol#Handshake diagnostics omit authentication secret
    const std::string secret = "super-secret-token-value";
    const std::string diagnostic =
        "handshake token=" + std::string(proto::redact_probe_secret(secret));
    NX_CHECK(diagnostic.find(secret) == std::string::npos);
    NX_CHECK(diagnostic.find("<redacted>") != std::string::npos);
    NX_CHECK(proto::constant_time_token_equal(secret, secret));
    NX_CHECK(!proto::constant_time_token_equal(secret, "short"));
    std::array<char, 8> token{'t', 'o', 'k', 'e', 'n', '1', '2', '3'};
    proto::zeroize_token(std::span<char>(token));
    for (const char c : token)
        NX_CHECK(c == '\0');
}

void check_health_and_series() {
    // @scenario observe/probe-protocol#Health and series structs round-trip and render
    const proto::ProbeHealthStatus health = make_health();
    check_roundtrip(health, "ProbeHealthStatus");
    check_roundtrip(health.sources[0], "ProbeSourceHealth");

    proto::ProbePlacementStatus placement{};
    placement.applied_roles_mask = 0x3;
    placement.failed_roles_mask = 0x4;
    check_roundtrip(placement, "ProbePlacementStatus");

    proto::ProbeResourceLimitsStatus limits{};
    limits.memory_limit_bytes = 32U * 1024U * 1024U;
    limits.max_open_files = 512;
    limits.cgroup_cpu_quota_us = 10000;
    limits.cgroup_cpu_period_us = 100000;
    limits.cgroup_memory_max_bytes = 32U * 1024U * 1024U;
    limits.cgroup_pids_max = 128;
    limits.flags = 3;
    check_roundtrip(limits, "ProbeResourceLimitsStatus");

    const proto::ProbeSeriesLabels labels = make_labels();
    check_roundtrip(labels, "ProbeSeriesLabels");

    proto::ProbeGapMarker gap{};
    gap.start_mono_ns = 100;
    gap.end_mono_ns = 200;
    gap.lost_count = 7;
    gap.reason = proto::ProbeGapReason::CounterReset;
    check_roundtrip(gap, "ProbeGapMarker");

    proto::ProbeSeriesEnvelope envelope{};
    envelope.schema_version = 1;
    envelope.point_count = 2;
    envelope.gap_count = 1;
    envelope.labels = labels;
    envelope.t_mono_ns[0] = 10;
    envelope.t_mono_ns[1] = 20;
    envelope.t_utc_ns[0] = 110;
    envelope.t_utc_ns[1] = 120;
    envelope.utc_valid_bits = 3;
    envelope.values[0] = 1.5;
    envelope.values[1] = 2.5;
    envelope.gaps[0] = gap;
    check_roundtrip(envelope, "ProbeSeriesEnvelope");

    proto::ProbeBatch batch{};
    batch.schema_version = 1;
    batch.series_count = 1;
    batch.flags = 1;
    batch.batch_seq = 4;
    batch.series[0] = envelope;
    check_roundtrip(batch, "ProbeBatch");

    // @scenario observe/probe-protocol#Hostile health and series JSON is ignored without throwing
    check_hostile(health, "ProbeHealthStatus");
    check_hostile(health.sources[0], "ProbeSourceHealth");
    check_hostile(placement, "ProbePlacementStatus");
    check_hostile(limits, "ProbeResourceLimitsStatus");
    check_hostile(labels, "ProbeSeriesLabels");
    check_hostile(gap, "ProbeGapMarker");
    check_hostile(envelope, "ProbeSeriesEnvelope");
    check_hostile(batch, "ProbeBatch");
    json bad_count = envelope;
    bad_count["point_count"] = 65;
    proto::ProbeSeriesEnvelope envelope_fallback = envelope;
    const json before_envelope = envelope_fallback;
    from_json(bad_count, envelope_fallback);
    NX_CHECK(json(envelope_fallback) == before_envelope);
    json bad_type = health;
    bad_type["lifecycle"] = "not-a-lifecycle";
    proto::ProbeHealthStatus health_fallback = health;
    const json before_health = health_fallback;
    from_json(bad_type, health_fallback);
    NX_CHECK(json(health_fallback) == before_health);
    json bad_placement_nested = health;
    bad_placement_nested["placement"] = {{"applied_roles_mask", "not-a-number"}};
    proto::ProbeHealthStatus placement_fallback = health;
    const json before_placement = placement_fallback;
    from_json(bad_placement_nested, placement_fallback);
    NX_CHECK(json(placement_fallback) == before_placement);
    json bad_resources_nested = health;
    bad_resources_nested["resources"] = {{"flags", "bad"}};
    proto::ProbeHealthStatus resources_fallback = health;
    const json before_resources = resources_fallback;
    from_json(bad_resources_nested, resources_fallback);
    NX_CHECK(json(resources_fallback) == before_resources);
    json bad_sources_nested = health;
    bad_sources_nested["sources"] = json::array({{{"source", "not-a-source"}}});
    proto::ProbeHealthStatus sources_fallback = health;
    const json before_sources = sources_fallback;
    from_json(bad_sources_nested, sources_fallback);
    NX_CHECK(json(sources_fallback) == before_sources);

    json bad_labels_nested = envelope;
    bad_labels_nested["labels"] = {{"source", "not-a-source"}};
    proto::ProbeSeriesEnvelope envelope_nested_fallback = envelope;
    const json before_envelope_nested = envelope_nested_fallback;
    from_json(bad_labels_nested, envelope_nested_fallback);
    NX_CHECK(json(envelope_nested_fallback) == before_envelope_nested);
    json bad_gap_nested = envelope;
    bad_gap_nested["gaps"] = json::array({{{"reason", "not-a-reason"}}});
    proto::ProbeSeriesEnvelope gap_nested_fallback = envelope;
    const json before_gap_nested = gap_nested_fallback;
    from_json(bad_gap_nested, gap_nested_fallback);
    NX_CHECK(json(gap_nested_fallback) == before_gap_nested);
    json bad_batch_nested = batch;
    bad_batch_nested["series"] = json::array({{{"schema_version", 1}, {"point_count", "bad"}}});
    proto::ProbeBatch batch_nested_fallback = batch;
    const json before_batch_nested = batch_nested_fallback;
    from_json(bad_batch_nested, batch_nested_fallback);
    NX_CHECK(json(batch_nested_fallback) == before_batch_nested);
}

void check_introspection_structs() {
    // @scenario observe/probe-protocol#Introspection payloads round-trip and render
    proto::ProbeMetricCatalogEntry entry{};
    entry.source = proto::ProbeSourceKind::Ebpf;
    entry.flags = 7;
    entry.scope_bits = 2;
    set_text(entry.metric, "ebpf.network_rx_bytes");
    set_text(entry.unit, "bytes");
    check_roundtrip(entry, "ProbeMetricCatalogEntry");

    proto::ProbeMetricCatalog catalog{};
    catalog.schema_version = 1;
    catalog.total = 1;
    catalog.count = 1;
    catalog.source_states[2] = proto::ProbeSourceState::Available;
    catalog.source_reasons[2] = proto::ProbeDegradationReason::None;
    catalog.entries[0] = entry;
    check_roundtrip(catalog, "ProbeMetricCatalog");

    proto::ProbeClientStatus client{};
    set_text(client.client_id, "nexigen-metrics-bridge");
    client.peer_pid = 1234;
    client.peer_uid = 1000;
    client.peer_gid = 1000;
    client.flags = 0x5;
    client.source_mask = 0x1F;
    client.queue_depth = 3;
    client.queue_capacity = 32;
    client.connected_since_ns = 1000;
    client.last_activity_ns = 2000;
    client.last_send_ns = 3000;
    client.batches_enqueued = 10;
    client.batches_sent = 8;
    client.batches_dropped = 2;
    client.bytes_enqueued = 10000;
    client.bytes_sent = 8000;
    client.bytes_dropped = 2000;
    client.gaps_sent = 1;
    client.resyncs = 2;
    check_roundtrip(client, "ProbeClientStatus");

    proto::ProbeClientList list{};
    list.schema_version = 1;
    list.count = 1;
    list.self_index = 0;
    list.connected_total = 1;
    list.clients[0] = client;
    check_roundtrip(list, "ProbeClientList");

    const proto::ProbeMetricValue metric_value = make_metric_value();
    check_roundtrip(metric_value, "ProbeMetricValue");

    proto::ProbeValueSnapshot snapshot{};
    snapshot.schema_version = 1;
    snapshot.count = 1;
    snapshot.flags = 2;
    snapshot.next_cursor = 3;
    snapshot.total_matched = 10;
    snapshot.entries[0] = metric_value;
    check_roundtrip(snapshot, "ProbeValueSnapshot");

    // @scenario observe/probe-protocol#Hostile introspection payloads are ignored
    check_hostile(entry, "ProbeMetricCatalogEntry");
    check_hostile(catalog, "ProbeMetricCatalog");
    check_hostile(client, "ProbeClientStatus");
    check_hostile(list, "ProbeClientList");
    check_hostile(metric_value, "ProbeMetricValue");
    check_hostile(snapshot, "ProbeValueSnapshot");
    json bad_count = snapshot;
    bad_count["count"] = 65;
    proto::ProbeValueSnapshot snapshot_fallback = snapshot;
    const json before_snapshot = snapshot_fallback;
    from_json(bad_count, snapshot_fallback);
    NX_CHECK(json(snapshot_fallback) == before_snapshot);
    json bad_list_count = list;
    bad_list_count["count"] = 17;
    proto::ProbeClientList list_fallback = list;
    const json before_list = list_fallback;
    from_json(bad_list_count, list_fallback);
    NX_CHECK(json(list_fallback) == before_list);
    json bad_nested = snapshot;
    bad_nested["entries"] = json::array({json(1), json(2)});
    proto::ProbeValueSnapshot nested_fallback = snapshot;
    const json before_nested = nested_fallback;
    from_json(bad_nested, nested_fallback);
    NX_CHECK(json(nested_fallback) == before_nested);
    json bad_catalog_nested = catalog;
    bad_catalog_nested["entries"] = json::array({{{"source", "not-a-source"}}});
    proto::ProbeMetricCatalog catalog_nested_fallback = catalog;
    const json before_catalog_nested = catalog_nested_fallback;
    from_json(bad_catalog_nested, catalog_nested_fallback);
    NX_CHECK(json(catalog_nested_fallback) == before_catalog_nested);
    json bad_client_nested = list;
    bad_client_nested["clients"] = json::array({{{"client_id", 7}}});
    proto::ProbeClientList list_nested_fallback = list;
    const json before_list_nested = list_nested_fallback;
    from_json(bad_client_nested, list_nested_fallback);
    NX_CHECK(json(list_nested_fallback) == before_list_nested);
    json bad_value_nested = snapshot;
    bad_value_nested["entries"] = json::array({{{"labels", {{"metric", 5}}}}});
    proto::ProbeValueSnapshot value_nested_fallback = snapshot;
    const json before_value_nested = value_nested_fallback;
    from_json(bad_value_nested, value_nested_fallback);
    NX_CHECK(json(value_nested_fallback) == before_value_nested);
}

void check_frame_and_offline_structs() {
    proto::ProbeFrameHeader header{};
    header.magic = proto::probe_frame_magic;
    header.kind = static_cast<std::uint16_t>(proto::ProbeMessageKind::Batch);
    header.flags = 3;
    header.schema_version = proto::probe_schema_version;
    header.payload_size = proto::probe_batch_encoded_size;
    header.sequence = 77;
    header.request_id = 9;
    check_roundtrip(header, "ProbeFrameHeader");
    check_hostile(header, "ProbeFrameHeader");
    for (const char* field :
         {"magic", "kind", "flags", "schema_version", "payload_size", "sequence", "request_id"}) {
        json bad = header;
        bad[field] = "not-a-number";
        proto::ProbeFrameHeader fallback = header;
        const json before = fallback;
        from_json(bad, fallback);
        NX_CHECK(json(fallback) == before);
    }

    proto::ProbeOfflineSnapshotHeader offline{};
    offline.magic = proto::probe_offline_snapshot_magic;
    offline.format_version = 1;
    offline.header_size = 64;
    offline.schema_version = proto::probe_schema_version;
    offline.flags = 2;
    offline.created_mono_ns = -5;
    offline.created_utc_ns = 1234;
    offline.record_count = 3;
    offline.payload_bytes = 4096;
    offline.max_bytes = 8192;
    offline.header_crc32c = 0xAABBCCDD;
    check_roundtrip(offline, "ProbeOfflineSnapshotHeader");
    check_hostile(offline, "ProbeOfflineSnapshotHeader");
    for (const char* field : {"magic", "format_version", "header_size", "schema_version", "flags",
                              "created_mono_ns", "created_utc_ns", "record_count"}) {
        json bad = offline;
        bad[field] = "not-a-number";
        proto::ProbeOfflineSnapshotHeader fallback = offline;
        const json before = fallback;
        from_json(bad, fallback);
        NX_CHECK(json(fallback) == before);
    }
    for (const char* field : {"payload_bytes", "max_bytes", "header_crc32c"}) {
        json bad = offline;
        bad[field] = "not-a-number";
        proto::ProbeOfflineSnapshotHeader fallback = offline;
        const json before = fallback;
        from_json(bad, fallback);
        NX_CHECK(json(fallback) == before);
    }

    proto::ProbeOfflineRecordHeader record{};
    record.record_type = 2;
    record.flags = 1;
    record.payload_size = proto::probe_batch_encoded_size;
    record.payload_crc32c = 0x11223344;
    record.sequence = 5;
    check_roundtrip(record, "ProbeOfflineRecordHeader");
    check_hostile(record, "ProbeOfflineRecordHeader");
    for (const char* field :
         {"record_type", "flags", "payload_size", "payload_crc32c", "sequence"}) {
        json bad = record;
        bad[field] = "not-a-number";
        proto::ProbeOfflineRecordHeader fallback = record;
        const json before = fallback;
        from_json(bad, fallback);
        NX_CHECK(json(fallback) == before);
    }
}

} // namespace

void run_json_tests() {
    check_enums();
    check_handshake_structs();
    check_health_and_series();
    check_introspection_structs();
    check_frame_and_offline_structs();
}

} // namespace probe_protocol_test
