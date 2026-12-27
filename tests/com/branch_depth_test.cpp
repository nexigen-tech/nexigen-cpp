// nexigen::com tests — cold-path event-system serialization edge cases
// (change quality-9-5, branch depth).
//
// Every from_json arm is a hostile-input contract: a non-object, a mistyped
// field, an unknown enum spelling and the legacy diagnostic fields all have an
// explicit "leave the destination unchanged" outcome.
#include <cstdint>
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/com/pubsub/channel_config.hpp>
#include <nexigen/com/event/event_consumer_stats.hpp>
#include <nexigen/com/event/event_header.hpp>
#include <nexigen/com/event/event_producer_stats.hpp>
#include <nexigen/com/event/event_header.hpp>
#include <nexigen/com/pubsub/hardware_metadata.hpp>
#include <nexigen/com/pubsub/loss_info.hpp>

#include <nexigen/com/pubsub/timestamp_domain.hpp>
namespace com = nexigen::com;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void run_suite(const char* name, void (*body)()) {
    const int before_checks = g_checks;
    const int before_failures = g_failures;
    body();
    std::printf("[%-24s] %d checks, %d failed\n", name, g_checks - before_checks,
                g_failures - before_failures);
}

void test_event_header_json() {
    com::EventHeader header{};
    header.sequence_id = 11U;
    header.timestamp_ns = 22U;
    header.producer_epoch = 3U;
    header.ingest_timestamp_ns = 44U;
    header.domain_epoch = 5U;
    header.hardware_sequence = 66U;
    header.native_ticks = 77U;
    header.event_code = 88U;
    header.hardware_event_code = 99U;
    header.domain_id = 2U;
    header.flags = 0U;
    header.app_id[0] = 'A';
    header.app_id[1] = 'P';
    header.app_id[2] = 'P';
    header.app_id[3] = '\0';

    nlohmann::json encoded;
    com::to_json(encoded, header);
    NX_CHECK(encoded["sequence_id"] == 11U);
    NX_CHECK(encoded["app_id"] == "APP");
    com::EventHeader parsed{};
    com::from_json(encoded, parsed);
    NX_CHECK(parsed.sequence_id == 11U);
    NX_CHECK(parsed.app_id_text() == "APP");

    com::EventHeader kept{};
    kept.sequence_id = 9U;
    com::from_json(nlohmann::json::array(), kept);
    NX_CHECK(kept.sequence_id == 9U);
    com::from_json(
        nlohmann::json{{"sequence_id", "x"}, {"app_id", 5}, {"timestamp_domain", "Hardware"}},
        kept);
    NX_CHECK(kept.sequence_id == 9U);
    NX_CHECK(kept.domain_id == 1U); // legacy domain name promotes 0 -> 1

    com::EventHeader with_domain{};
    with_domain.domain_id = 7U;
    com::from_json(nlohmann::json{{"timestamp_domain", "Hardware"}}, with_domain);
    NX_CHECK(with_domain.domain_id == 7U);

    com::EventHeader long_app{};
    com::from_json(nlohmann::json{{"app_id", "an-app-id-that-is-longer-than-storage"}}, long_app);
    NX_CHECK(std::string(long_app.app_id_text()).size() == sizeof(long_app.app_id));
}

void test_channel_and_time_json() {
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.max_publishers = 3U;
    config.queue_size = 4U;
    config.history_size = 1U;
    config.default_timestamp_domain = com::TimestampDomain::MonotonicRaw;
    nlohmann::json encoded;
    com::to_json(encoded, config);
    com::ChannelConfig parsed{};
    com::from_json(encoded, parsed);
    NX_CHECK(parsed.max_consumers == 2U);
    NX_CHECK(parsed.default_timestamp_domain == com::TimestampDomain::MonotonicRaw);

    com::ChannelConfig kept{};
    kept.queue_size = 9U;
    com::from_json(nlohmann::json::array(), kept);
    NX_CHECK(kept.queue_size == 9U);
    com::from_json(nlohmann::json{{"queue_size", "x"}, {"default_timestamp_domain", "bogus"}},
                   kept);
    NX_CHECK(kept.queue_size == 9U);
    NX_CHECK(kept.default_timestamp_domain == com::ChannelConfig{}.default_timestamp_domain);

    com::EventTime time{};
    time.ns = 5U;
    time.domain = com::TimestampDomain::Hardware;
    nlohmann::json encoded_time;
    com::to_json(encoded_time, time);
    com::EventTime parsed_time{};
    com::from_json(encoded_time, parsed_time);
    NX_CHECK(parsed_time.ns == 5U);
    NX_CHECK(parsed_time.domain == com::TimestampDomain::Hardware);
    com::from_json(nlohmann::json::array(), parsed_time);
    NX_CHECK(parsed_time.ns == 5U);
    com::from_json(nlohmann::json{{"domain", "bogus"}, {"ns", "x"}}, parsed_time);
    NX_CHECK(parsed_time.domain == com::TimestampDomain::Hardware);
    NX_CHECK(parsed_time.ns == 5U);
}

void test_hardware_metadata_json() {
    com::HardwareMetadata metadata{};
    metadata.sequence = 1U;
    metadata.native_ticks = 2U;
    metadata.domain_id = 3U;
    metadata.domain_epoch = 4U;
    metadata.canonical_ns = 5U;
    metadata.event_code = 6U;
    metadata.has_sequence = true;
    metadata.has_ticks = true;
    metadata.has_canonical = true;
    metadata.has_event_code = true;
    nlohmann::json encoded;
    com::to_json(encoded, metadata);
    com::HardwareMetadata parsed{};
    com::from_json(encoded, parsed);
    NX_CHECK(parsed.sequence == 1U);
    NX_CHECK(parsed.has_event_code);

    com::HardwareMetadata kept{};
    com::from_json(nlohmann::json::array(), kept);
    NX_CHECK(!kept.has_ticks);
    com::from_json(nlohmann::json{{"timestamp_ns", 42U}, {"has_timestamp", true}}, kept);
    NX_CHECK(kept.native_ticks == 42U);
    NX_CHECK(kept.has_ticks);
    com::HardwareMetadata legacy_false{};
    com::from_json(nlohmann::json{{"has_timestamp", false}}, legacy_false);
    NX_CHECK(!legacy_false.has_ticks);
}

void test_loss_and_stats_json() {
    com::LossInfo info{};
    info.reason = com::LossReason::Duplicate;
    info.expected_sequence = 1U;
    info.actual_sequence = 2U;
    info.lost_count = 3U;
    info.old_epoch = 4U;
    info.new_epoch = 5U;
    info.actual_timestamp_ns = 6U;
    info.actual_timestamp_domain = com::TimestampDomain::Hardware;
    nlohmann::json encoded;
    com::to_json(encoded, info);
    com::LossInfo parsed{};
    com::from_json(encoded, parsed);
    NX_CHECK(parsed.reason == com::LossReason::Duplicate);
    NX_CHECK(parsed.actual_timestamp_domain == com::TimestampDomain::Hardware);

    com::LossInfo kept{};
    kept.reason = com::LossReason::TransportGap;
    com::from_json(nlohmann::json::array(), kept);
    NX_CHECK(kept.reason == com::LossReason::TransportGap);
    com::from_json(nlohmann::json{{"reason", "bogus"}, {"actual_timestamp_domain", "bogus"}}, kept);
    NX_CHECK(kept.reason == com::LossReason::TransportGap);

    com::EventProducerStats producer{};
    producer.published = 1U;
    producer.send_failures = 2U;
    producer.notify_failures = 3U;
    producer.last_notify_error = com::Error::Timeout;
    producer.current_sequence = 4U;
    producer.current_epoch = 5U;
    nlohmann::json encoded_producer;
    com::to_json(encoded_producer, producer);
    com::EventProducerStats parsed_producer{};
    com::from_json(encoded_producer, parsed_producer);
    NX_CHECK(parsed_producer.published == 1U);
    NX_CHECK(parsed_producer.last_notify_error == com::Error::Timeout);
    com::from_json(nlohmann::json::array(), parsed_producer);
    NX_CHECK(parsed_producer.published == 1U);
    com::from_json(nlohmann::json{{"last_notify_error", "bogus"}, {"published", "x"}},
                   parsed_producer);
    NX_CHECK(parsed_producer.last_notify_error == com::Error::Timeout);

    com::EventConsumerStats consumer{};
    consumer.received = 1U;
    consumer.has_received = true;
    nlohmann::json encoded_consumer;
    com::to_json(encoded_consumer, consumer);
    com::EventConsumerStats parsed_consumer{};
    com::from_json(encoded_consumer, parsed_consumer);
    NX_CHECK(parsed_consumer.received == 1U);
    NX_CHECK(parsed_consumer.has_received);
    com::from_json(nlohmann::json::array(), parsed_consumer);
    NX_CHECK(parsed_consumer.received == 1U);
    com::from_json(nlohmann::json{{"received", "x"}, {"has_received", 5}}, parsed_consumer);
    NX_CHECK(parsed_consumer.received == 1U);
    NX_CHECK(parsed_consumer.has_received);
}

} // namespace

int main() {
    run_suite("event_header", test_event_header_json);
    run_suite("channel_time", test_channel_and_time_json);
    run_suite("hardware_metadata", test_hardware_metadata_json);
    run_suite("loss_stats", test_loss_and_stats_json);
    std::printf("nexigen_com_branch_tests: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
