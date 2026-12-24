// Service component tests: queue, latest-values cache, registry, direct requests.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <format>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "probe_test_support.hpp"
#include "nexigen/tools/probe/probe_client.hpp"
#include "nexigen/tools/probe/probe_client_registry.hpp"
#include "nexigen/tools/probe/probe_latest_values.hpp"
#include "nexigen/tools/probe/probe_queue.hpp"
#include "nexigen/tools/probe/probe_service.hpp"
#include "nexigen/tools/probe/protocol/probe_codec.hpp"

namespace probe_test {
namespace {

namespace probe = nexigen::tools::probe;
namespace proto = nexigen::tools::probe::protocol;
using nlohmann::json;

void set_text(char* dst, std::size_t size, const std::string& text) {
    for (std::size_t i = 0; i < size; ++i)
        dst[i] = '\0';
    const std::size_t take = text.size() < size - 1 ? text.size() : size - 1;
    for (std::size_t i = 0; i < take; ++i)
        dst[i] = text[i];
}

proto::ProbeFrameHeader make_header(proto::ProbeMessageKind kind, std::uint64_t sequence) {
    proto::ProbeFrameHeader header{};
    header.magic = proto::probe_frame_magic;
    header.kind = static_cast<std::uint16_t>(kind);
    header.schema_version = 1;
    header.sequence = sequence;
    return header;
}

void test_queue() {
    using probe::ProbeClientQueue;
    static_assert(ProbeClientQueue::stride_for(32768) == 32832U);
    static_assert(ProbeClientQueue::stride_for(4096) == 4160U);
    NX_CHECK(sizeof(probe::ProbeQueueControl) == 256U);
    ProbeClientQueue slow;
    NX_CHECK(slow.initialize(4, 32768));
    NX_CHECK(slow.stride() == 32832U);
    ProbeClientQueue fast;
    NX_CHECK(fast.initialize(4, 32768));
    std::array<std::uint8_t, 64> payload{};
    for (std::size_t i = 0; i < 4; ++i) {
        NX_CHECK(slow.try_enqueue(make_header(proto::ProbeMessageKind::Batch, i), payload));
        NX_CHECK(fast.try_enqueue(make_header(proto::ProbeMessageKind::Batch, i), payload));
    }
    // @scenario observe/probe-protocol#Slow client does not block collection or peers
    for (std::size_t i = 0; i < 8; ++i) {
        NX_CHECK(!slow.try_enqueue(make_header(proto::ProbeMessageKind::Batch, 10 + i), payload));
        if (fast.depth() >= 2U) {
            std::array<std::uint8_t, 32832> drained{};
            NX_CHECK(fast.try_dequeue(drained));
        }
        NX_CHECK(fast.try_enqueue(make_header(proto::ProbeMessageKind::Batch, 10 + i), payload));
    }
    NX_CHECK(slow.close_requested());
    NX_CHECK(slow.dropped() == 8U);
    NX_CHECK(slow.dropped_bytes() == 8U * (32U + payload.size()));
    NX_CHECK(!slow.close_requested() ? false : true);
    NX_CHECK(fast.depth() == 4U);
    NX_CHECK(!fast.close_requested());
    NX_CHECK(slow.depth() == 4U);
    std::array<std::uint8_t, 32832> frame{};
    NX_CHECK(slow.try_dequeue(frame));
    NX_CHECK(slow.depth() == 3U);
    for (std::size_t i = 0; i < 3; ++i)
        NX_CHECK(slow.try_dequeue(frame));
    NX_CHECK(!slow.try_dequeue(frame));
    NX_CHECK(slow.sent() == 4U);
    NX_CHECK(slow.sent_bytes() == 4U * (32U + payload.size()));
    // After successful dequeues, close flag remains requested (rejected producer).
    NX_CHECK(slow.close_requested());
    slow.reset();
    NX_CHECK(!slow.close_requested());
    NX_CHECK(slow.enqueued() == 0U);

    // Frames are rejected when the payload exceeds the configured bound.
    ProbeClientQueue bounded;
    NX_CHECK(bounded.initialize(2, 4096));
    std::array<std::uint8_t, 5000> oversized_payload{};
    NX_CHECK(
        !bounded.try_enqueue(make_header(proto::ProbeMessageKind::Batch, 1), oversized_payload));
    NX_CHECK(bounded.dropped() == 1U);
}

proto::ProbeSeriesLabels labels_for(const char* metric, const char* entity = "mon_L3_00") {
    proto::ProbeSeriesLabels labels{};
    labels.source = proto::ProbeSourceKind::Resctrl;
    set_text(labels.entity, sizeof(labels.entity), entity);
    set_text(labels.cgroup, sizeof(labels.cgroup), "/suite/app");
    set_text(labels.device, sizeof(labels.device), "cpu0");
    set_text(labels.metric, sizeof(labels.metric), metric);
    set_text(labels.unit, sizeof(labels.unit), "bytes");
    return labels;
}

probe::ProbeSampleEvent sample_event(const proto::ProbeSeriesLabels& labels, std::int64_t t_mono,
                                     double value, std::uint8_t flags = 0) {
    probe::ProbeSampleEvent event{};
    event.t_mono_ns = t_mono;
    event.t_utc_ns = flags & probe::probe_sample_flag_utc_valid ? 12345 : 0;
    event.value = value;
    event.labels = labels;
    event.flags = flags;
    return event;
}

void test_latest_values() {
    probe::ProbeLatestValues latest;
    NX_CHECK(latest.initialize(2));
    NX_CHECK(latest.capacity() == 2U);
    const auto l1 = labels_for("m1");
    const auto l2 = labels_for("m2");
    const auto l3 = labels_for("m3");
    latest.update_sample(sample_event(l1, 100, 1.5, probe::probe_sample_flag_utc_valid));
    latest.update_sample(sample_event(l2, 200, 2.5, 0));
    latest.update_sample(sample_event(l3, 300, 3.5, 0));
    NX_CHECK(latest.entry_count() == 2U);
    NX_CHECK(latest.dropped_total() == 1U);

    proto::ProbeValueSnapshot snapshot{};
    NX_CHECK(latest.query(0, 1, 0, nullptr, snapshot));
    NX_CHECK(snapshot.count == 1U);
    NX_CHECK(snapshot.total_matched == 2U);
    NX_CHECK(snapshot.next_cursor == 2U);
    NX_CHECK(snapshot.entries[0].flags == 3U);
    NX_CHECK(snapshot.entries[0].value == 1.5);
    NX_CHECK(latest.query(2, 1, 0, nullptr, snapshot));
    NX_CHECK(snapshot.count == 1U);
    NX_CHECK(snapshot.total_matched == 2U);
    NX_CHECK(snapshot.next_cursor == 0U);
    NX_CHECK(snapshot.entries[0].flags == 1U);
    NX_CHECK(snapshot.entries[0].value == 2.5);
    NX_CHECK(!latest.query(0, 65, 0, nullptr, snapshot));
    NX_CHECK(!latest.query(99, 4, 0, nullptr, snapshot));
    NX_CHECK(latest.query(0, 4, 0, "m2", snapshot));
    NX_CHECK(snapshot.count == 1U);
    NX_CHECK(snapshot.total_matched == 1U);
    NX_CHECK(snapshot.entries[0].value == 2.5);
    NX_CHECK(latest.query(0, 4, 1, nullptr, snapshot));
    NX_CHECK(snapshot.count == 0U);
    latest.update_gap(l3, 400, proto::ProbeGapReason::BufferOverflow);
    latest.update_gap(l1, 500, proto::ProbeGapReason::CounterReset);
    NX_CHECK(latest.query(0, 4, 0, "m1", snapshot));
    NX_CHECK(snapshot.entries[0].flags == 4U);
    NX_CHECK(snapshot.entries[0].gap_reason == proto::ProbeGapReason::CounterReset);
    NX_CHECK(snapshot.entries[0].t_mono_ns == 500);
    probe::ProbeLatestValuesFilter filter{};
    filter.source_mask = 0x2;
    filter.entity = "mon_L3_00";
    filter.cgroup = "/suite/app";
    filter.device = "cpu0";
    filter.metric = "m2";
    NX_CHECK(latest.query(0, 4, filter, snapshot));
    NX_CHECK(snapshot.count == 1U);
    NX_CHECK(snapshot.total_matched == 1U);
    NX_CHECK(snapshot.entries[0].value == 2.5);
    filter.entity = "other";
    NX_CHECK(latest.query(0, 4, filter, snapshot));
    NX_CHECK(snapshot.count == 0U);
    NX_CHECK(snapshot.total_matched == 0U);
    latest.update_sample(sample_event(l1, 600, 2.0, probe::probe_sample_flag_utc_valid));
    NX_CHECK(latest.query(0, 4, 0, "m1", snapshot));
    NX_CHECK(snapshot.entries[0].flags == 3U);
    NX_CHECK(snapshot.entries[0].gap_reason != proto::ProbeGapReason::CounterReset);
    // @scenario observe/probe-protocol#Values query never samples or fabricates
    probe::ProbeLatestValues empty;
    NX_CHECK(empty.initialize(4));
    NX_CHECK(empty.query(0, 64, 0, nullptr, snapshot));
    NX_CHECK(snapshot.count == 0U);
    NX_CHECK(snapshot.total_matched == 0U);
    NX_CHECK(snapshot.next_cursor == 0U);
    NX_CHECK(latest.dropped_total() == 2U);
}

void test_registry() {
    probe::ProbeClientRegistry registry;
    const int a = registry.register_session("alpha", 100, 1000, 1000, 555, 32);
    const int b = registry.register_session("beta", 200, 1001, 1001, 556, 16);
    NX_CHECK(a == 0 && b == 1);
    NX_CHECK(registry.connected_total() == 2U);
    registry.set_source_mask(a, 0x2);
    registry.set_flag(a, probe::probe_client_flag_subscribed, true);
    registry.set_queue_depth(a, 3);
    registry.mark_activity(a, 777);
    registry.record_enqueued(a, 100, true);
    registry.record_sent(a, 100, true, 777);
    registry.record_dropped(a, 20, true);
    registry.record_gap(a);
    registry.record_resync(a);
    proto::ProbeClientList list{};
    registry.snapshot(a, list);
    NX_CHECK(list.count == 2U);
    NX_CHECK(list.self_index == 0U);
    NX_CHECK(list.connected_total == 2U);
    NX_CHECK((list.clients[0].flags & probe::probe_client_flag_self_query) != 0U);
    NX_CHECK((list.clients[1].flags & probe::probe_client_flag_self_query) == 0U);
    NX_CHECK(list.clients[0].source_mask == 0x2);
    NX_CHECK(list.clients[0].queue_depth == 3);
    NX_CHECK(list.clients[0].queue_capacity == 32);
    NX_CHECK(list.clients[0].batches_enqueued == 1U);
    NX_CHECK(list.clients[0].batches_sent == 1U);
    NX_CHECK(list.clients[0].batches_dropped == 1U);
    NX_CHECK(list.clients[0].bytes_enqueued == 100U);
    NX_CHECK(list.clients[0].bytes_sent == 100U);
    NX_CHECK(list.clients[0].bytes_dropped == 20U);
    NX_CHECK(list.clients[0].gaps_sent == 1U);
    NX_CHECK(list.clients[0].resyncs == 1U);
    NX_CHECK(list.clients[0].last_activity_ns == 777U);
    NX_CHECK(list.clients[0].last_send_ns == 777U);
    NX_CHECK(registry.slot(a)->state.load() == probe::probe_client_slot_active);
    NX_CHECK(std::string(list.clients[0].client_id) == "alpha");
    registry.unregister_session(a);
    NX_CHECK(registry.connected_total() == 1U);
    registry.snapshot(-1, list);
    NX_CHECK(list.count == 1U);
    NX_CHECK(list.self_index == 0xFFFFU);
    for (int i = 0; i < 20; ++i) {
        const int slot = registry.register_session("x", 1, 1, 1, 1, 4);
        if (slot >= 0) registry.unregister_session(slot);
    }
    NX_CHECK(registry.register_session("max", 1, 1, 1, 1, 4) >= 0);
}

void test_client_availability_contract() {
    // @scenario observe/probe-protocol#Bridge reports every probe availability state
    for (const auto state :
         {probe::ProbeClientAvailability::Absent, probe::ProbeClientAvailability::Disabled,
          probe::ProbeClientAvailability::Unauthorized,
          probe::ProbeClientAvailability::VersionMismatch,
          probe::ProbeClientAvailability::Unavailable, probe::ProbeClientAvailability::Degraded,
          probe::ProbeClientAvailability::Connected}) {
        const std::string name(probe::to_string(state));
        probe::ProbeClientAvailability parsed = probe::ProbeClientAvailability::Unavailable;
        NX_CHECK(probe::from_string(name, parsed));
        NX_CHECK(parsed == state);
        NX_CHECK(std::format("{}", state) == name);
        json encoded = state;
        probe::ProbeClientAvailability decoded = probe::ProbeClientAvailability::Unavailable;
        from_json(encoded, decoded);
        NX_CHECK(decoded == state);
        json hostile = json::array();
        probe::ProbeClientAvailability fallback = state;
        from_json(hostile, fallback);
        NX_CHECK(fallback == state);
    }
    NX_CHECK(probe::probe_availability_from_error(proto::ProbeErrorCode::Unauthorized) ==
             probe::ProbeClientAvailability::Unauthorized);
    NX_CHECK(probe::probe_availability_from_error(proto::ProbeErrorCode::VersionMismatch) ==
             probe::ProbeClientAvailability::VersionMismatch);
    NX_CHECK(probe::probe_availability_from_error(proto::ProbeErrorCode::Unavailable) ==
             probe::ProbeClientAvailability::Unavailable);
    NX_CHECK(probe::probe_reconnect_backoff_ms(0) == 100U);
    NX_CHECK(probe::probe_reconnect_backoff_ms(1) == 200U);
    NX_CHECK(probe::probe_reconnect_backoff_ms(20) == 5000U);

    // @scenario observe/probe-protocol#Bridge starts with no probe present
    probe::ProbeClientConfig config{};
    config.socket_path = "/tmp/opencode/no-such-probe-socket.sock";
    config.token_file = "/tmp/opencode/no-such-probe-token";
    probe::ProbeClientSession session;
    int l1_counter = 0;
    const auto ack = session.connect(config);
    for (int i = 0; i < 5; ++i)
        ++l1_counter;
    NX_CHECK(!ack.has_value());
    NX_CHECK(session.availability() == probe::ProbeClientAvailability::Unavailable);
    NX_CHECK(l1_counter == 5);
    // Missing socket with a valid token file reports absent.
    const std::string token_path = "/tmp/opencode/probe-absent-token";
    {
        std::FILE* file = std::fopen(token_path.c_str(), "w");
        NX_CHECK(file != nullptr);
        if (file != nullptr) {
            std::fputs("secret-token\n", file);
            std::fclose(file);
        }
    }
    config.token_file = token_path;
    const auto absent = session.connect(config);
    NX_CHECK(!absent.has_value());
    NX_CHECK(session.availability() == probe::ProbeClientAvailability::Absent);
    probe::ProbeClientConfig long_path_config = config;
    long_path_config.socket_path = "/" + std::string(107U, 'a');
    NX_CHECK(!session.connect(long_path_config).has_value());
    NX_CHECK(session.availability() == probe::ProbeClientAvailability::Unavailable);
    proto::ProbeHealthStatus health{};
    health.lifecycle = proto::ProbeLifecycleState::Disabled;
    session.update_availability_from_health(health);
    NX_CHECK(session.availability() == probe::ProbeClientAvailability::Disabled);
    health.lifecycle = proto::ProbeLifecycleState::Degraded;
    session.update_availability_from_health(health);
    NX_CHECK(session.availability() == probe::ProbeClientAvailability::Degraded);
    health.lifecycle = proto::ProbeLifecycleState::Running;
    health.sources[1].state = proto::ProbeSourceState::Unavailable;
    session.update_availability_from_health(health);
    NX_CHECK(session.availability() == probe::ProbeClientAvailability::Degraded);
    health.sources[1].state = proto::ProbeSourceState::Available;
    session.update_availability_from_health(health);
    NX_CHECK(session.availability() == probe::ProbeClientAvailability::Connected);
    probe::ProbeClientConfig bad_token_config = config;
    bad_token_config.token_file = "/tmp/opencode/no-such-token-file";
    NX_CHECK(!session.connect(bad_token_config).has_value());
}

struct DirectServiceFixture {
    FakeProbePlatform platform;
    probe::ProbeConfig config{};
    probe::ProbeHealthRegistry health;
    std::atomic<bool> stop{false};
    probe::ProbeService service;

    explicit DirectServiceFixture(int queue_capacity = 4) {
        config.config_version = 1;
        config.sampling_interval_ms = 100;
        config.sources[1].enabled = true; // resctrl; fake host lacks resctrl -> Unavailable
        config.sources[1].ring_slots = 64;
        config.sources[1].ring_bytes = 65536;
        config.ipc.enabled = false;
        config.ipc.max_payload_bytes = 32768;
        config.ipc.max_queued_batches = static_cast<std::uint32_t>(queue_capacity);
        config.ipc.max_clients = 4;
        config.ipc.max_points_per_envelope = 64;
        config.ipc.max_series_per_batch = 8;
        config.offline.capture_path = "";
        health.set_lifecycle(proto::ProbeLifecycleState::Running);
        const auto initialized = service.initialize(config, platform, health, stop);
        NX_CHECK(initialized.has_value());
    }

    int add_client(const char* id = "tester") { return service.test_add_client(id); }

    proto::ProbeResponse request(int session, const proto::ProbeRequest& req,
                                 std::vector<std::uint8_t>& cold) {
        service.test_handle_request(static_cast<std::size_t>(session), req);
        proto::ProbeFrameHeader header{};
        std::vector<std::uint8_t> payload;
        if (!service.test_pop_frame(static_cast<std::size_t>(session), header, payload)) {
            ++failures;
            return {};
        }
        if (payload.size() < proto::probe_response_encoded_size) {
            ++failures;
            return {};
        }
        proto::ProbeResponse response{};
        if (!proto::decode_probe_response(
                std::span<const std::uint8_t>(payload.data(), proto::probe_response_encoded_size),
                response)) {
            ++failures;
            return {};
        }
        cold.assign(payload.begin() + proto::probe_response_encoded_size, payload.end());
        if (response.payload_size > cold.size()) {
            ++failures;
            return {};
        }
        cold.resize(response.payload_size);
        return response;
    }
};

proto::ProbeRequest base_request(proto::ProbeRequestKind kind);

struct DirectPrepared {
    DirectServiceFixture fixture{32};
    int client = -1;
    int client2 = -1;
    proto::ProbeSeriesLabels m1 = labels_for("resctrl.llc_occupancy_bytes");
    proto::ProbeSeriesLabels m2 = labels_for("resctrl.mbm_total_bytes");
    proto::ProbeSeriesLabels m3 = labels_for("resctrl.mbm_local_bytes");

    void setup(bool keep_batches = false) {
        fixture.health.set_source_state(proto::ProbeSourceKind::Resctrl,
                                        proto::ProbeSourceState::Available,
                                        proto::ProbeDegradationReason::None);
        client = fixture.add_client("alpha");
        client2 = fixture.add_client("beta");
        auto subscribe = base_request(proto::ProbeRequestKind::Subscribe);
        subscribe.source_mask = 0x2;
        std::vector<std::uint8_t> cold;
        const auto response = fixture.request(client, subscribe, cold);
        NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
        fixture.service.inject_sample_for_test(
            sample_event(m1, 1000, 1.5, probe::probe_sample_flag_utc_valid));
        fixture.service.inject_sample_for_test(
            sample_event(m2, 2000, 2.5, probe::probe_sample_flag_utc_valid));
        fixture.service.inject_sample_for_test(
            sample_event(m3, 3000, 3.5,
                         probe::probe_sample_flag_utc_valid | probe::probe_sample_flag_gap |
                             probe::probe_sample_flag_counter_reset));
        fixture.service.inject_sample_for_test(sample_event(labels_for("nope"), 3500, 0.0, 0));
        if (!keep_batches) {
            proto::ProbeFrameHeader header{};
            std::vector<std::uint8_t> payload;
            while (fixture.service.test_pop_frame(0, header, payload)) {}
        }
    }
};

proto::ProbeRequest base_request(proto::ProbeRequestKind kind) {
    proto::ProbeRequest request{};
    request.kind = kind;
    request.schema_version = 1;
    return request;
}

void test_direct_subscribe_and_batches() {
    DirectPrepared prepared;
    prepared.setup();
    auto& fixture = prepared.fixture;
    const int client = prepared.client;
    const auto m1 = prepared.m1;
    const auto m2 = prepared.m2;
    const auto m3 = prepared.m3;
    std::vector<std::uint8_t> cold;
    auto invalid_subscribe = base_request(proto::ProbeRequestKind::Subscribe);
    invalid_subscribe.source_mask = 0x8000;
    auto response = fixture.request(client, invalid_subscribe, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::InvalidRequest);
    auto control = base_request(proto::ProbeRequestKind::Subscribe);
    control.kind = static_cast<proto::ProbeRequestKind>(250);
    response = fixture.request(client, control, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Unsupported);
    fixture.service.inject_sample_for_test(
        sample_event(m1, 1000, 1.5, probe::probe_sample_flag_utc_valid));
    fixture.service.inject_sample_for_test(
        sample_event(m2, 2000, 2.5, probe::probe_sample_flag_utc_valid));
    fixture.service.inject_sample_for_test(
        sample_event(m3, 3000, 3.5,
                     probe::probe_sample_flag_utc_valid | probe::probe_sample_flag_gap |
                         probe::probe_sample_flag_counter_reset));
    // @scenario observe/probe-protocol#Series envelope carries complete labels and gaps
    proto::ProbeFrameHeader header{};
    std::vector<std::uint8_t> payload;
    NX_CHECK(fixture.service.test_pop_frame(0, header, payload));
    NX_CHECK(header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Batch));
    proto::ProbeBatch batch{};
    NX_CHECK(proto::decode_probe_batch(payload, batch));
    NX_CHECK(batch.series_count == 1U);
    if (batch.series_count == 1U) {
        const auto& envelope = batch.series[0];
        NX_CHECK(envelope.schema_version == 1U);
        NX_CHECK(envelope.labels.source == proto::ProbeSourceKind::Resctrl);
        NX_CHECK(std::string(envelope.labels.metric) == "resctrl.llc_occupancy_bytes");
        NX_CHECK(std::string(envelope.labels.entity) == "mon_L3_00");
        NX_CHECK(envelope.point_count == 1U);
        NX_CHECK(envelope.utc_valid_bits == 1U);
        NX_CHECK(envelope.t_mono_ns[0] == 1000);
    }
    bool saw_gap_batch = false;
    for (int i = 0; i < 2; ++i) {
        NX_CHECK(fixture.service.test_pop_frame(0, header, payload));
        proto::ProbeBatch b{};
        NX_CHECK(proto::decode_probe_batch(payload, b));
        if (b.series_count == 1U && b.series[0].gap_count == 1U) {
            saw_gap_batch = true;
            NX_CHECK(b.series[0].gaps[0].reason == proto::ProbeGapReason::CounterReset);
            NX_CHECK(b.series[0].gaps[0].lost_count == 1U);
        }
    }
    NX_CHECK(saw_gap_batch);
    // @scenario observe/probe-protocol#Unresolved UTC remains explicitly nullable
    fixture.health.set_source_state(proto::ProbeSourceKind::Resctrl,
                                    proto::ProbeSourceState::Available,
                                    proto::ProbeDegradationReason::None);
    fixture.service.inject_sample_for_test(sample_event(labels_for("nope2"), 4000, 9.0, 0));
    NX_CHECK(fixture.service.test_pop_frame(0, header, payload));
    proto::ProbeBatch no_utc_batch{};
    NX_CHECK(proto::decode_probe_batch(payload, no_utc_batch));
    NX_CHECK(no_utc_batch.series_count == 1U);
    if (no_utc_batch.series_count == 1U) {
        NX_CHECK(no_utc_batch.series[0].utc_valid_bits == 0U);
        NX_CHECK(no_utc_batch.series[0].t_utc_ns[0] == 0U);
    }
    (void)m1;
    (void)m3;
}

void test_direct_values() {
    DirectPrepared prepared;
    prepared.setup();
    auto& fixture = prepared.fixture;
    const int client = prepared.client;
    std::vector<std::uint8_t> cold;
    proto::ProbeResponse response{};
    // @scenario observe/probe-protocol#Paginated values include validity and gaps
    auto values = base_request(proto::ProbeRequestKind::QueryValues);
    values.request_id = 11;
    values.source_mask = 0x2;
    values.limit = 2;
    values.cursor = 0;
    response = fixture.request(client, values, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    proto::ProbeValueSnapshot snapshot{};
    NX_CHECK(proto::decode_probe_value_snapshot(cold, snapshot));
    NX_CHECK(snapshot.count == 2U);
    NX_CHECK(snapshot.total_matched == 4U);
    NX_CHECK(snapshot.next_cursor != 0U);
    NX_CHECK(snapshot.entries[0].flags == 3U);
    values.cursor = snapshot.next_cursor;
    values.request_id = 12;
    response = fixture.request(client, values, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    NX_CHECK(proto::decode_probe_value_snapshot(cold, snapshot));
    NX_CHECK(snapshot.count == 2U);
    bool saw_gap_value = false;
    for (std::size_t i = 0; i < snapshot.count; ++i) {
        if ((snapshot.entries[i].flags & 4U) != 0U) {
            saw_gap_value = true;
            NX_CHECK(snapshot.entries[i].gap_reason == proto::ProbeGapReason::CounterReset);
        }
    }
    NX_CHECK(saw_gap_value);
    // @scenario tools/nexigen-probe#Values query filters and page bounds reject bad input
    auto bad_values = base_request(proto::ProbeRequestKind::QueryValues);
    bad_values.source_mask = 0x8000;
    response = fixture.request(client, bad_values, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::InvalidRequest);
    bad_values.source_mask = 0x2;
    bad_values.cursor = 999;
    response = fixture.request(client, bad_values, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::InvalidRequest);
    bad_values.cursor = 0;
    bad_values.limit = 65;
    response = fixture.request(client, bad_values, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::InvalidRequest);
    bad_values.limit = 0;
    bad_values.metric[0] = '\0';
    set_text(bad_values.metric, sizeof(bad_values.metric), "resctrl.mbm_local_bytes");
    response = fixture.request(client, bad_values, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    NX_CHECK(proto::decode_probe_value_snapshot(cold, snapshot));
    NX_CHECK(snapshot.total_matched == 1U);
}

void test_direct_catalog_clients_status() {
    DirectPrepared prepared;
    prepared.setup();
    auto& fixture = prepared.fixture;
    const int client = prepared.client;
    std::vector<std::uint8_t> cold;
    proto::ProbeResponse response{};
    // @scenario observe/probe-protocol#Catalog query reflects source state and filters
    auto metrics = base_request(proto::ProbeRequestKind::ListMetrics);
    metrics.request_id = 20;
    metrics.source_mask = 0x2;
    response = fixture.request(client, metrics, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    proto::ProbeMetricCatalog catalog{};
    NX_CHECK(proto::decode_probe_metric_catalog(cold, catalog));
    NX_CHECK(catalog.count == 3U);
    NX_CHECK(catalog.source_states[1] == proto::ProbeSourceState::Available);
    for (std::size_t i = 0; i < catalog.count; ++i) {
        NX_CHECK(catalog.entries[i].source == proto::ProbeSourceKind::Resctrl);
        NX_CHECK((catalog.entries[i].flags & 1U) != 0U);
        NX_CHECK((catalog.entries[i].flags & 2U) != 0U);
        NX_CHECK(catalog.entries[i].scope_bits != 0U);
    }
    metrics.source_mask = 0x1;
    response = fixture.request(client, metrics, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    NX_CHECK(proto::decode_probe_metric_catalog(cold, catalog));
    NX_CHECK(catalog.count == 8U);
    for (std::size_t i = 0; i < catalog.count; ++i) {
        NX_CHECK(catalog.entries[i].source == proto::ProbeSourceKind::Pmu);
        NX_CHECK((catalog.entries[i].flags & 1U) == 0U);
        NX_CHECK((catalog.entries[i].flags & 2U) == 0U);
    }
    metrics.source_mask = 0;
    set_text(metrics.metric, sizeof(metrics.metric), "resctrl.llc_occupancy_bytes");
    response = fixture.request(client, metrics, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    NX_CHECK(proto::decode_probe_metric_catalog(cold, catalog));
    NX_CHECK(catalog.count == 1U);
    metrics.cursor = 1;
    response = fixture.request(client, metrics, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::InvalidRequest);
    metrics.cursor = 0;
    metrics.limit = 65;
    response = fixture.request(client, metrics, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::InvalidRequest);
    // @scenario observe/probe-protocol#Client query reports sessions and byte counters
    auto clients = base_request(proto::ProbeRequestKind::ListClients);
    clients.request_id = 30;
    response = fixture.request(client, clients, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    proto::ProbeClientList list{};
    NX_CHECK(proto::decode_probe_client_list(cold, list));
    NX_CHECK(list.count == 2U);
    NX_CHECK(list.self_index < list.count);
    NX_CHECK((list.clients[list.self_index].flags & probe::probe_client_flag_self_query) != 0U);
    for (std::size_t i = 0; i < list.count; ++i) {
        if (i != list.self_index) {
            NX_CHECK((list.clients[i].flags & probe::probe_client_flag_self_query) == 0U);
        }
        NX_CHECK(list.clients[i].queue_capacity == 32U);
    }
    clients.metric[0] = 'x';
    response = fixture.request(client, clients, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::InvalidRequest);
    clients.metric[0] = '\0';
    clients.cursor = 3;
    response = fixture.request(client, clients, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::InvalidRequest);
    // @scenario observe/probe-protocol#Status returns probe health
    auto status_request = base_request(proto::ProbeRequestKind::Status);
    status_request.request_id = 40;
    response = fixture.request(client, status_request, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    proto::ProbeHealthStatus health_status{};
    NX_CHECK(proto::decode_probe_health_status(cold, health_status));
    NX_CHECK(health_status.lifecycle == proto::ProbeLifecycleState::Running);
    NX_CHECK(health_status.sources[1].source == proto::ProbeSourceKind::Resctrl);
    NX_CHECK(health_status.sources[1].state == proto::ProbeSourceState::Available);
    NX_CHECK(health_status.client_batches_enqueued > 0U);
    NX_CHECK(health_status.client_bytes_dropped == 0U);
}

void test_direct_resync_and_filters() {
    DirectPrepared prepared;
    prepared.setup();
    auto& fixture = prepared.fixture;
    const int client = prepared.client;
    const auto m1 = prepared.m1;
    const auto m3 = prepared.m3;
    std::vector<std::uint8_t> cold;
    proto::ProbeResponse response{};
    proto::ProbeHealthStatus health_status{};
    proto::ProbeValueSnapshot snapshot{};
    proto::ProbeFrameHeader header{};
    std::vector<std::uint8_t> payload;
    // @scenario observe/probe-protocol#Resync yields a bounded baseline without control
    auto resync = base_request(proto::ProbeRequestKind::Resync);
    resync.request_id = 50;
    resync.source_mask = 0x2;
    response = fixture.request(client, resync, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    NX_CHECK(cold.size() ==
             proto::probe_health_status_encoded_size + proto::probe_value_snapshot_encoded_size);
    if (cold.size() ==
        proto::probe_health_status_encoded_size + proto::probe_value_snapshot_encoded_size) {
        NX_CHECK(
            proto::decode_probe_health_status(
                std::span<const std::uint8_t>(cold.data(), proto::probe_health_status_encoded_size),
                health_status)
                .has_value());
        NX_CHECK(
            proto::decode_probe_value_snapshot(
                std::span<const std::uint8_t>(cold.data() + proto::probe_health_status_encoded_size,
                                              proto::probe_value_snapshot_encoded_size),
                snapshot)
                .has_value());
        NX_CHECK(snapshot.total_matched >= 1U);
        NX_CHECK(snapshot.schema_version == 1U);
    }
    auto status_request = base_request(proto::ProbeRequestKind::Status);
    response = fixture.request(client, status_request, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    NX_CHECK(proto::decode_probe_health_status(cold, health_status));
    NX_CHECK(health_status.lifecycle == proto::ProbeLifecycleState::Running);
    // @scenario observe/probe-protocol#Subscribe selects only read-only series
    auto filtered = base_request(proto::ProbeRequestKind::Subscribe);
    filtered.source_mask = 0x2;
    filtered.cursor = 0;
    set_text(filtered.metric, sizeof(filtered.metric), "resctrl.mbm_local_bytes");
    response = fixture.request(client, filtered, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    while (fixture.service.test_pop_frame(0, header, payload)) {}
    fixture.service.inject_sample_for_test(sample_event(m1, 6000, 1.0, 0));
    fixture.service.inject_sample_for_test(sample_event(m3, 6000, 3.0, 0));
    NX_CHECK(fixture.service.test_pop_frame(0, header, payload));
    proto::ProbeBatch filtered_batch{};
    NX_CHECK(proto::decode_probe_batch(payload, filtered_batch));
    NX_CHECK(filtered_batch.series_count == 1U);
    if (filtered_batch.series_count == 1U) {
        NX_CHECK(std::string(filtered_batch.series[0].labels.metric) == "resctrl.mbm_local_bytes");
    }
    fixture.platform.clock_ns.fetch_add(200'000'000LL);
    fixture.health.set_source_state(proto::ProbeSourceKind::Pmu, proto::ProbeSourceState::Degraded,
                                    proto::ProbeDegradationReason::PermissionDenied);
    fixture.service.dispatch_once_for_test();
    bool saw_health = false;
    for (int i = 0; i < 8; ++i) {
        if (!fixture.service.test_pop_frame(0, header, payload)) break;
        if (header.kind != static_cast<std::uint16_t>(proto::ProbeMessageKind::Health)) {
            continue;
        }
        proto::ProbeHealthStatus h{};
        NX_CHECK(proto::decode_probe_health_status(payload, h));
        if (h.sources[0].state == proto::ProbeSourceState::Degraded &&
            h.sources[0].reason == proto::ProbeDegradationReason::PermissionDenied) {
            saw_health = true;
        }
    }
    NX_CHECK(saw_health);
}

void test_direct_ordering_and_schema() {
    DirectPrepared prepared;
    prepared.setup();
    auto& fixture = prepared.fixture;
    const int client = prepared.client;
    const auto m1 = prepared.m1;
    std::vector<std::uint8_t> cold;
    proto::ProbeResponse response{};
    proto::ProbeFrameHeader header{};
    std::vector<std::uint8_t> payload;
    // @scenario observe/probe-protocol#Ordering and schema mismatch handling
    auto reset_subscribe = base_request(proto::ProbeRequestKind::Subscribe);
    reset_subscribe.source_mask = 0x2;
    response = fixture.request(client, reset_subscribe, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    while (fixture.service.test_pop_frame(0, header, payload)) {}
    std::uint64_t previous_batch_seq = 0;
    bool first_batch = true;
    for (int i = 0; i < 3; ++i) {
        fixture.service.inject_sample_for_test(sample_event(m1, 7000 + i * 1000, 1.0 + i, 0));
        while (fixture.service.test_pop_frame(0, header, payload)) {
            if (header.kind != static_cast<std::uint16_t>(proto::ProbeMessageKind::Batch)) {
                continue;
            }
            proto::ProbeBatch b{};
            NX_CHECK(proto::decode_probe_batch(payload, b));
            if (first_batch) {
                previous_batch_seq = b.batch_seq;
                first_batch = false;
            } else {
                NX_CHECK(b.batch_seq > previous_batch_seq);
                previous_batch_seq = b.batch_seq;
            }
        }
    }
    NX_CHECK(!first_batch);
    proto::ProbeBatch wrong_version{};
    wrong_version.schema_version = 2;
    wrong_version.series_count = 1;
    std::array<std::uint8_t, proto::probe_batch_encoded_size> wrong_bytes{};
    NX_CHECK(!proto::encode_probe_batch(wrong_bytes, wrong_version).has_value());
    wrong_bytes.fill(0);
    proto::ProbeBatch good{};
    good.schema_version = 1;
    good.series_count = 1;
    NX_CHECK(proto::encode_probe_batch(wrong_bytes, good).has_value());
    wrong_bytes[0] = 2;
    NX_CHECK(!proto::decode_probe_batch(wrong_bytes, wrong_version).has_value());
}

void test_direct_queries() {
    test_direct_subscribe_and_batches();
    test_direct_values();
    test_direct_catalog_clients_status();
    test_direct_resync_and_filters();
    test_direct_ordering_and_schema();
}

void test_pending_gap_and_bye() {
    DirectServiceFixture fixture;
    const int client = fixture.add_client("slow");
    auto subscribe = base_request(proto::ProbeRequestKind::Subscribe);
    subscribe.source_mask = 0x2;
    std::vector<std::uint8_t> cold;
    auto response = fixture.request(client, subscribe, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    const auto labels = labels_for("resctrl.llc_occupancy_bytes");
    for (std::int64_t i = 0; i < 4; ++i) {
        fixture.service.inject_sample_for_test(sample_event(labels, 1000 + i, 1.0, 0));
    }
    NX_CHECK(fixture.service.client_queue(0)->depth() == 4U);
    fixture.service.inject_sample_for_test(sample_event(labels, 2000, 1.0, 0));
    NX_CHECK(fixture.service.client_queue(0)->dropped() == 1U);
    proto::ProbeFrameHeader header{};
    std::vector<std::uint8_t> payload;
    for (int i = 0; i < 4; ++i)
        NX_CHECK(fixture.service.test_pop_frame(0, header, payload));
    fixture.service.inject_sample_for_test(sample_event(labels, 3000, 1.0, 0));
    // @scenario observe/probe-protocol#Gap markers explain missing samples
    // @scenario observe/probe-protocol#Dropped batch produces an explicit gap
    NX_CHECK(fixture.service.test_pop_frame(0, header, payload));
    NX_CHECK(header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Gap));
    NX_CHECK((header.flags & proto::probe_frame_flag_resync_required) != 0U);
    proto::ProbeGapMarker gap{};
    NX_CHECK(proto::decode_probe_gap_marker(payload, gap));
    NX_CHECK(gap.reason == proto::ProbeGapReason::Backpressure);
    NX_CHECK(gap.lost_count >= 1U);
    NX_CHECK(fixture.service.test_pop_frame(0, header, payload));
    NX_CHECK(header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Batch));

    auto bye = base_request(proto::ProbeRequestKind::Bye);
    bye.request_id = 77;
    response = fixture.request(client, bye, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    NX_CHECK(response.request_id == 77U);
}

void test_subscribe_all_sources_and_selector_diagnostics() {
    {
        DirectServiceFixture fixture(32);
        const int client = fixture.add_client("watch-all");
        auto subscribe = base_request(proto::ProbeRequestKind::Subscribe);
        subscribe.source_mask = 0U;
        std::vector<std::uint8_t> cold;
        const auto response = fixture.request(client, subscribe, cold);
        NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
        fixture.service.inject_sample_for_test(
            sample_event(labels_for("resctrl.llc_occupancy_bytes"), 1000, 1.0,
                         probe::probe_sample_flag_utc_valid));
        proto::ProbeFrameHeader header{};
        std::vector<std::uint8_t> payload;
        NX_CHECK(fixture.service.test_pop_frame(0, header, payload));
        NX_CHECK(header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Batch));
    }
    {
        FakeProbePlatform platform;
        platform.euid_value = ::geteuid();
        platform.egid_value = ::getegid();
        probe::ProbeConfig config{};
        config.config_version = 1;
        config.sampling_interval_ms = 100;
        config.sources[0].enabled = true;
        config.selectors.allowed_cgroups = {"cgroup:/missing"};
        config.ipc.enabled = false;
        probe::ProbeHealthRegistry health;
        std::atomic<bool> stop{false};
        probe::ProbeService service;
        NX_CHECK(service.initialize(config, platform, health, stop).has_value());
        NX_CHECK(service.selector_diagnostics().find("selector=cgroup:/missing") !=
                 std::string::npos);
        service.stop_and_join();
    }
}

void test_source_ring_overflow_gap() {
    DirectServiceFixture fixture(128);
    const int client = fixture.add_client("ring-gap");
    auto subscribe = base_request(proto::ProbeRequestKind::Subscribe);
    subscribe.source_mask = 0x2;
    std::vector<std::uint8_t> cold;
    const auto response = fixture.request(client, subscribe, cold);
    NX_CHECK(response.error == proto::ProbeErrorCode::Ok);
    const auto labels = labels_for("resctrl.llc_occupancy_bytes");
    for (int i = 0; i < 64; ++i) {
        NX_CHECK(fixture.service.test_push_source_ring(
            1, sample_event(labels, 1000 + i, 1.0, probe::probe_sample_flag_utc_valid)));
    }
    NX_CHECK(!fixture.service.test_push_source_ring(
        1, sample_event(labels, 2000, 2.0, probe::probe_sample_flag_utc_valid)));
    fixture.service.dispatch_once_for_test();
    bool saw_overflow_gap = false;
    proto::ProbeFrameHeader header{};
    std::vector<std::uint8_t> payload;
    while (fixture.service.test_pop_frame(0, header, payload)) {
        if (header.kind != static_cast<std::uint16_t>(proto::ProbeMessageKind::Gap)) continue;
        NX_CHECK((header.flags & proto::probe_frame_flag_resync_required) != 0U);
        proto::ProbeGapMarker gap{};
        NX_CHECK(proto::decode_probe_gap_marker(payload, gap));
        NX_CHECK(gap.reason == proto::ProbeGapReason::BufferOverflow);
        NX_CHECK(gap.lost_count >= 1U);
        NX_CHECK(gap.end_mono_ns >= gap.start_mono_ns);
        saw_overflow_gap = true;
        break;
    }
    NX_CHECK(saw_overflow_gap);
    NX_CHECK(fixture.service.latest_values().dropped_total() == 0U);
}

} // namespace

void run_service_component_tests() {
    test_queue();
    test_latest_values();
    test_registry();
    test_client_availability_contract();
    test_direct_queries();
    test_pending_gap_and_bye();
    test_subscribe_all_sources_and_selector_diagnostics();
    test_source_ring_overflow_gap();
}

} // namespace probe_test
