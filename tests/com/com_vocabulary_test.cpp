#include <iox2/iceoryx2.hpp>
#include "../../src/com/backend/iceoryx2/error_mapping.hpp"
#include <nexigen/com/schema/schema_descriptor.hpp>
#include "com_test_support.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>

#include <nexigen/core/error_code.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>
#include <nexigen/synchro/sync_payload.hpp>
#include <nexigen/wire/can/can_message_batch.hpp>

#include <nexigen/com/pubsub/timestamp_domain.hpp>

namespace {

constexpr bool loss_reason_parse_constexpr() noexcept {
    nexigen::com::LossReason reason = nexigen::com::LossReason::TransportGap;
    return nexigen::com::from_string("Duplicate", reason) &&
           reason == nexigen::com::LossReason::Duplicate;
}

} // namespace

void test_error() {
    // Full conversion set: round-trip every canonical name.
    // @scenario com/service-management#Error codes are distinct and round-trip
    const com::Error all[] = {
        com::Error::Ok,
        com::Error::ServiceAlreadyExists,
        com::Error::ServiceNotFound,
        com::Error::CreationFailed,
        com::Error::ConnectionFailure,
        com::Error::IncompatibleTypeLayout,
        com::Error::OutOfSamples,
        com::Error::UnableToDeliver,
        com::Error::Timeout,
        com::Error::InvalidArgument,
        com::Error::Unknown,
        com::Error::InvalidState,
    };
    for (const com::Error error : all) {
        const std::string_view name = com::to_string(error);
        NX_CHECK(!name.empty());
        com::Error back = com::Error::Ok;
        NX_CHECK(com::from_string(name, back));
        NX_CHECK(back == error);
        nlohmann::json j;
        com::to_json(j, error);
        NX_CHECK(j == std::string(name));
        com::Error parsed = com::Error::Ok;
        com::from_json(j, parsed);
        NX_CHECK(parsed == error);
        NX_CHECK(std::format("{}", error) == std::string(name));
    }

    // Garbage-cast renders Unknown; hostile JSON leaves the target unchanged.
    NX_CHECK(com::to_string(static_cast<com::Error>(0x7f)) == "Unknown");
    com::Error untouched = com::Error::Timeout;
    com::from_json(nlohmann::json{42}, untouched);
    NX_CHECK(untouched == com::Error::Timeout);
    com::from_json(nlohmann::json{"Nope"}, untouched);
    NX_CHECK(untouched == com::Error::Timeout);

    // Result/Status are std::expected over com::Error.
    const com::Result<int> ok_value = 42;
    NX_CHECK(ok_value.has_value() && *ok_value == 42);
    const com::Result<int> failed = std::unexpected(com::Error::Timeout);
    NX_CHECK(!failed.has_value() && failed.error() == com::Error::Timeout);

    // @scenario com/service-management#Error is separate from core vocabulary
    static_assert(std::is_enum_v<com::Error>);
    static_assert(!std::is_same_v<com::Error, nexigen::core::ErrorCode>);
    const auto failed_name = com::ServiceName::create("");
    NX_CHECK(!failed_name.has_value());
    static_assert(std::is_same_v<std::remove_cvref_t<decltype(failed_name.error())>, com::Error>);
    NX_CHECK(failed_name.error() == com::Error::InvalidArgument);

    // Delivery-failure classification used by send_copy(): a broken or corrupted
    // connection is ConnectionFailure, an exhausted loan pool is OutOfSamples,
    // and an unclassified transport error is Unknown. End-to-end delivery
    // failure has no deterministic injection point, so the mapping is pinned
    // directly; Publisher::send_copy() wraps exactly this call.
    NX_CHECK(com::detail::map_error(iox2::SendError::ConnectionBrokenSinceSenderNoLongerExists) ==
             com::Error::ConnectionFailure);
    NX_CHECK(com::detail::map_error(iox2::SendError::ConnectionCorrupted) ==
             com::Error::ConnectionFailure);
    NX_CHECK(com::detail::map_error(iox2::SendError::LoanErrorOutOfMemory) ==
             com::Error::OutOfSamples);
    NX_CHECK(com::detail::map_error(iox2::SendError::LoanErrorExceedsMaxLoans) ==
             com::Error::OutOfSamples);
    NX_CHECK(com::detail::map_error(iox2::SendError::UnableToDeliver) == com::Error::Unknown);
}

void test_service_name() {
    // @scenario com/service-management#Service name is a value
    const auto created = com::ServiceName::create("My/Funk/ServiceName");
    NX_CHECK(created.has_value());
    const com::ServiceName copy = *created;
    NX_CHECK(copy == *created);
    NX_CHECK(copy.to_string() == "My/Funk/ServiceName");
    NX_CHECK(com::to_string(copy) == copy.to_string());
    NX_CHECK(std::format("{}", copy) == copy.to_string());

    // Empty name is an InvalidArgument, not a crash.
    const auto empty = com::ServiceName::create("");
    NX_CHECK(!empty.has_value());
    NX_CHECK(empty.error() == com::Error::InvalidArgument);
}

void test_message_concept() {
    // @scenario com/publish-subscribe#POD payload is accepted
    static_assert(com::concepts::Message<PodPayload>);
    static_assert(com::concepts::Message<std::int32_t>);
    static_assert(com::concepts::Message<double>);
    static_assert(!com::concepts::Message<NonPodPayload>);
    static_assert(!com::concepts::Message<std::string>);
    static_assert(!com::concepts::Message<std::vector<int>>);
    // @scenario com/publish-subscribe#Alias resolves to the core concept
    static_assert(com::concepts::Message<PodPayload> ==
                  nexigen::core::concepts::Message<PodPayload>);
    static_assert(com::concepts::Message<NonPodPayload> ==
                  nexigen::core::concepts::Message<NonPodPayload>);
    static_assert(com::concepts::Message<std::vector<int>> ==
                  nexigen::core::concepts::Message<std::vector<int>>);
    NX_CHECK(true); // the concept predicates above are compile-time law
}

void test_safe_id_and_video_naming() {
    NX_CHECK(com::is_safe_id("up_right_front_cam"));
    NX_CHECK(com::is_safe_id("rear"));
    NX_CHECK(com::is_safe_id("cam-1.front"));
    NX_CHECK(!com::is_safe_id(""));
    NX_CHECK(!com::is_safe_id("cam/1"));
    NX_CHECK(!com::is_safe_id(".."));
    NX_CHECK(!com::is_safe_id("a..b"));
    NX_CHECK(!com::is_safe_id(std::string(129U, 'a')));
    NX_CHECK(com::is_safe_stream_name("rear"));

    // @scenario com/publish-subscribe#Each stream uses its own service
    auto exact = com::video_stream_service("run-42", "up_right_front_cam");
    NX_CHECK(exact.has_value());
    if (exact.has_value()) {
        NX_CHECK(*exact == "Nexigen/run-42/Video/up_right_front_cam");
    }
    const auto rear_exact = com::video_stream_service("run-42", "rear");
    NX_CHECK(rear_exact.has_value());
    if (rear_exact.has_value()) {
        NX_CHECK(*rear_exact == "Nexigen/run-42/Video/rear");
    }
    NX_CHECK(!com::video_stream_service("", "rear").has_value());
    NX_CHECK(!com::video_stream_service("run/42", "rear").has_value());
    // @scenario com/publish-subscribe#Invalid name is rejected
    const auto rejected_slash = com::video_stream_service("run-42", "re/ar");
    NX_CHECK(!rejected_slash.has_value());
    if (!rejected_slash.has_value()) {
        NX_CHECK(rejected_slash.error() == com::Error::InvalidArgument);
    }
    const auto rejected_dots = com::video_stream_service("run-42", "..");
    NX_CHECK(!rejected_dots.has_value());
    if (!rejected_dots.has_value()) {
        NX_CHECK(rejected_dots.error() == com::Error::InvalidArgument);
    }
    static_cast<void>(::setenv("NEXIGEN_RUN_ID", "run-42", 1));
    const auto from_env = com::video_stream_service_for_env("rear");
    NX_CHECK(from_env.has_value());
    if (from_env.has_value()) {
        NX_CHECK(*from_env == "Nexigen/run-42/Video/rear");
    }
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
}

/// Producer-announced schema descriptor (change recorder-suite-scoped-capture):
/// a fixed-size descriptor round-trips as an ordinary pub-sub message so a
/// type-agnostic consumer can learn a payload type's schema.
void test_schema_descriptor() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/SchemaDescriptor");
    NX_CHECK(name.has_value());

    auto publisher = com::Publisher<com::SchemaDescriptor>::create(*node, *name);
    NX_CHECK(publisher.has_value());
    auto subscriber = com::Subscriber<com::SchemaDescriptor>::create(*node, *name);
    NX_CHECK(subscriber.has_value());

    com::SchemaDescriptor descriptor{};
    const std::string type_name = "nexigen.hw.can.CanMessageBatch";
    std::memcpy(descriptor.name, type_name.c_str(), type_name.size());
    const std::string encoding = "jsonschema";
    std::memcpy(descriptor.encoding, encoding.c_str(), encoding.size());
    const std::string data = R"({"type":"object"})";
    descriptor.data_size = static_cast<std::uint32_t>(data.size());
    std::memcpy(descriptor.data.data(), data.data(), data.size());

    auto loaned = publisher->loan_uninit();
    NX_CHECK(loaned.has_value());
    auto sample = loaned->write_payload(descriptor);
    NX_CHECK(publisher->send(std::move(sample)).has_value());

    for (int i = 0; i < 500; ++i) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            const auto& roundtrip = (*got)->payload();
            NX_CHECK(roundtrip.name_view() == type_name);
            NX_CHECK(roundtrip.encoding_view() == encoding);
            NX_CHECK(roundtrip.data_size == static_cast<std::uint32_t>(data.size()));
            NX_CHECK(std::string_view(reinterpret_cast<const char*>(roundtrip.data.data()),
                                      roundtrip.data_size) == data);
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    NX_CHECK(false); // descriptor never received
}

/// Schema re-announcement (change recorder-suite-scoped-capture): a late
/// subscriber still learns the schema because the publisher re-announces it on
/// an interval — no handshake.
void test_schema_publisher() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/SchemaPublisher");
    NX_CHECK(name.has_value());

    auto publisher = com::Publisher<com::SchemaDescriptor>::create(*node, *name);
    NX_CHECK(publisher.has_value());

    com::SchemaDescriptor descriptor{};
    const std::string type_name = "nexigen.hw.can.CanMessageBatch";
    std::memcpy(descriptor.name, type_name.c_str(), type_name.size());
    const std::string encoding = "jsonschema";
    std::memcpy(descriptor.encoding, encoding.c_str(), encoding.size());

    // Re-announce every 20 ms; the announcer owns its worker thread.
    com::SchemaPublisher announcer(&*publisher, descriptor, std::chrono::milliseconds(20));

    // @scenario com/publish-subscribe#a late consumer learns the schema
    // @scenario com/service-management#Late subscriber joins an existing service
    // A late subscriber connects after the announcer has already published.
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    auto subscriber = com::Subscriber<com::SchemaDescriptor>::create(*node, *name);
    NX_CHECK(subscriber.has_value());

    bool received = false;
    for (int i = 0; i < 200 && !received; ++i) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            NX_CHECK((*got)->payload().name_view() == type_name);
            received = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(received);
}

/// Per-suite service naming (change recorder-producer-schema-publication): the
/// helper derives `Nexigen/<run_id>/<stream>` from `NEXIGEN_RUN_ID` and falls
/// back to the caller's default when the variable is unset.
void test_service_naming() {
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
    // @scenario com/compiled-units#The COM-optional helpers stay inline
    // @scenario com/publish-subscribe#an unscoped producer keeps the default name
    NX_CHECK(com::run_scoped_service("Log", "Nexigen/Log/nexigen") == "Nexigen/Log/nexigen");
    NX_CHECK(com::run_scoped_service("Metrics", "nexigen/metrics/stream") ==
             "nexigen/metrics/stream");
    NX_CHECK(com::run_scoped_service("Tracing", "nexigen/trace/stream") == "nexigen/trace/stream");

    static_cast<void>(::setenv("NEXIGEN_RUN_ID", "run-42", 1));
    // @scenario com/publish-subscribe#a run-scoped producer publishes on its run's service
    NX_CHECK(com::run_scoped_service("Log", "Nexigen/Log/nexigen") == "Nexigen/run-42/Log");
    NX_CHECK(com::run_scoped_service("Metrics", "nexigen/metrics/stream") ==
             "Nexigen/run-42/Metrics");
    NX_CHECK(com::run_scoped_service("Tracing", "nexigen/trace/stream") ==
             "Nexigen/run-42/Tracing");
    NX_CHECK(com::run_scoped_service("Schema", "") == "Nexigen/run-42/Schema");
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
}

/// Reusable schema announcer (change event-schema-announcer): a producer hands
/// its payload descriptor to one payload-type-agnostic announcer, which opens
/// the run-scoped schema channel and re-announces so a late subscriber learns
/// the schema without a handshake.
void test_schema_announcer() {
    static_cast<void>(::setenv("NEXIGEN_RUN_ID", "run-42", 1));
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
        return;
    }

    const std::string_view data = R"({"type":"object","fields":[]})";
    const com::SchemaDescriptor descriptor =
        com::make_schema_descriptor("nexigen.synchro.SyncPayload", "nexigen.pod.v1", data);

    // @scenario com/publish-subscribe#a producer owns a reusable announcer
    com::SchemaAnnouncer announcer(*node, descriptor, std::chrono::milliseconds(20));
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
    NX_CHECK(announcer.active());
    NX_CHECK(std::format("{}", announcer) == announcer.to_string());

    const auto name = com::ServiceName::create("Nexigen/run-42/Schema");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    // @scenario com/publish-subscribe#a late consumer learns the schema from an announcer
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    auto subscriber = com::Subscriber<com::SchemaDescriptor>::create(*node, *name);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }

    bool received = false;
    for (int i = 0; i < 200 && !received; ++i) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            const auto& payload = (*got)->payload();
            NX_CHECK(payload.name_view() == "nexigen.synchro.SyncPayload");
            NX_CHECK(payload.encoding_view() == "nexigen.pod.v1");
            NX_CHECK(payload.data_size == static_cast<std::uint32_t>(data.size()));
            received = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(received);

    // @scenario com/publish-subscribe#the schema names the type
    const auto data_name = com::ServiceName::create("Nexigen/Test/SchemaAnnouncerData");
    NX_CHECK(data_name.has_value());
    if (data_name.has_value()) {
        com::VariablePayloadOptions data_options{};
        data_options.max_payload_bytes = 16U;
        data_options.type_name = "nexigen.synchro.SyncPayload";
        com::PublishSubscribeOptions data_service{};
        data_service.subscriber_max_buffer_size = 8U;
        data_service.subscriber_buffer_size = 8U;
        auto data_publisher =
            com::VariablePublisher<>::create(*node, *data_name, data_options, data_service);
        NX_CHECK(data_publisher.has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        std::optional<com::RawSubscriber> raw{};
        for (int attempt = 0; attempt < 200 && !raw.has_value(); ++attempt) {
            auto created = com::RawSubscriber::create(*data_name);
            if (created.has_value()) {
                raw.emplace(std::move(*created));
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        }
        NX_CHECK(raw.has_value());
        if (raw.has_value()) {
            NX_CHECK(raw->payload_type() == "nexigen.synchro.SyncPayload");
        }
    }
}

/// Unscoped schema announcement (change event-schema-announcer): without a run
/// id the announcer opens no schema channel, publishes nothing, and leaves the
/// producer's existing behavior untouched.
void test_schema_announcer_failures() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string_view data = R"({"type":"object","fields":[]})";
    const com::SchemaDescriptor descriptor =
        com::make_schema_descriptor("nexigen.synchro.SyncPayload", "nexigen.pod.v1", data);

    const std::string long_run_id(300, 'r');
    static_cast<void>(::setenv("NEXIGEN_RUN_ID", long_run_id.c_str(), 1));
    com::SchemaAnnouncer invalid_name(*node, descriptor, std::chrono::milliseconds{20});
    NX_CHECK(!invalid_name.active());

    static_cast<void>(::setenv("NEXIGEN_RUN_ID", "run-bad-schema", 1));
    const auto conflicting_name = com::ServiceName::create("Nexigen/run-bad-schema/Schema");
    NX_CHECK(conflicting_name.has_value());
    if (conflicting_name.has_value()) {
        auto conflicting = com::Subscriber<int>::create(*node, *conflicting_name);
        NX_CHECK(conflicting.has_value());
        com::SchemaAnnouncer failed(*node, descriptor, std::chrono::milliseconds{20});
        NX_CHECK(!failed.active());
    }
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
}

// @scenario com/publish-subscribe#an unscoped producer does not announce
void test_schema_announcer_unscoped() {
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    const std::string_view data = R"({"type":"object","fields":[]})";
    const com::SchemaDescriptor descriptor =
        com::make_schema_descriptor("nexigen.synchro.SyncPayload", "nexigen.pod.v1", data);

    com::SchemaAnnouncer announcer(*node, descriptor, std::chrono::milliseconds(20));
    NX_CHECK(!announcer.active());
    NX_CHECK(announcer.to_string().find("active=false") != std::string::npos);

    // No port was opened, so nothing appears on the run-scoped schema channel.
    const auto name = com::ServiceName::create("Nexigen/run-unscoped/Schema");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto subscriber = com::Subscriber<com::SchemaDescriptor>::create(*node, *name);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    for (int i = 0; i < 20; ++i) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            NX_CHECK(false); // unscoped announcer must not publish
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

/// Run-scoped schema announcement (change recorder-producer-schema-publication):
/// a producer re-announces its schema descriptor on `Nexigen/<run_id>/Schema`,
/// so a run-scoped recorder embeds the layout and decodes the payload.
// @scenario com/publish-subscribe#a producer publishes its schema
// @scenario com/publish-subscribe#a producer announces its schema
void test_schema_publisher_run_scoped() {
    static_cast<void>(::setenv("NEXIGEN_RUN_ID", "run-42", 1));
    const std::string service = com::run_scoped_service("Schema", "");
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
    NX_CHECK(service == "Nexigen/run-42/Schema");

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(name.has_value());

    auto publisher = com::Publisher<com::SchemaDescriptor>::create(*node, *name);
    NX_CHECK(publisher.has_value());

    const std::string_view data = R"({"type":"object","fields":[]})";
    com::SchemaDescriptor descriptor =
        com::make_schema_descriptor("nexigen.hw.can.CanMessageBatch", "nexigen.pod.v1", data);
    NX_CHECK(descriptor.name_view() == "nexigen.hw.can.CanMessageBatch");
    NX_CHECK(descriptor.encoding_view() == "nexigen.pod.v1");

    com::SchemaPublisher announcer(&*publisher, descriptor, std::chrono::milliseconds(20));
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    auto subscriber = com::Subscriber<com::SchemaDescriptor>::create(*node, *name);
    NX_CHECK(subscriber.has_value());

    bool received = false;
    for (int i = 0; i < 200 && !received; ++i) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            const auto& payload = (*got)->payload();
            NX_CHECK(payload.name_view() == "nexigen.hw.can.CanMessageBatch");
            NX_CHECK(payload.encoding_view() == "nexigen.pod.v1");
            NX_CHECK(payload.data_size == static_cast<std::uint32_t>(data.size()));
            NX_CHECK(std::string_view(reinterpret_cast<const char*>(payload.data.data()),
                                      payload.data_size) == data);
            received = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(received);
}

/// Minimal concrete consumer so the compiled `IEventConsumer::to_string`
/// default is reachable without a transport round trip.
class StubCodeConsumer final : public com::IEventConsumer {
public:
    explicit StubCodeConsumer(const com::EventListener& listener) : listener_(listener) {}
    [[nodiscard]] com::Status drain() noexcept override { return {}; }
    [[nodiscard]] com::Status consume_activation() noexcept override { return {}; }
    [[nodiscard]] const com::EventListener& listener() const noexcept override { return listener_; }
    [[nodiscard]] bool attached_to_set() const noexcept override { return false; }
    void set_attached_to_set(bool /*attached*/) noexcept override {}
    [[nodiscard]] std::uint64_t received() const noexcept override { return 0U; }

private:
    const com::EventListener& listener_;
};

/// Exercises the definitions that moved out of the vocabulary headers (change
/// com-compiled-units): the free diagnostics, the JSON pairs and the hostile
/// input branches now live in compiled units and need a direct call to score.
void test_compiled_vocabulary_surface() {
    // @scenario com/compiled-units#The library archive provides them
    com::EventConsumerStats consumer_stats{};
    NX_CHECK(com::to_string(consumer_stats) == consumer_stats.to_string());
    com::EventHeader event_header{};
    NX_CHECK(com::to_string(event_header) == event_header.to_string());
    com::EventOptions event_options{};
    NX_CHECK(com::to_string(event_options) == event_options.to_string());
    com::EventProducerStats producer_stats{};
    NX_CHECK(com::to_string(producer_stats) == producer_stats.to_string());
    com::ChannelConfig channel_config{};
    NX_CHECK(com::to_string(channel_config) == channel_config.to_string());
    com::HardwareMetadata hardware_metadata{};
    NX_CHECK(com::to_string(hardware_metadata) == hardware_metadata.to_string());
    com::LossInfo loss_info{};
    NX_CHECK(com::to_string(loss_info) == loss_info.to_string());
    com::PublishSubscribeOptions pubsub_options{};
    NX_CHECK(com::to_string(pubsub_options) == pubsub_options.to_string());
    com::ServiceManifest manifest{};
    NX_CHECK(com::to_string(manifest) == manifest.to_string());
    com::EventId event_id{17U};
    NX_CHECK(com::to_string(event_id) == event_id.to_string());
    // @scenario com/compiled-units#The constexpr enum helpers stay inline
    static_assert(com::to_string(com::LossReason::Duplicate) == "Duplicate");
    static_assert(loss_reason_parse_constexpr());
    NX_CHECK(com::to_string(com::LossReason::Duplicate) == "Duplicate");
    NX_CHECK(com::to_string(com::PublishOutcome::Notified) == "Notified");
    NX_CHECK(com::to_string(com::WaitOutcome::Events) == "Events");
    NX_CHECK(com::to_string(com::CallbackProgression::Continue) == "Continue");

    // @scenario com/publish-subscribe#Header is diagnosed
    com::TransportHeader transport{};
    std::memcpy(transport.app_id, "ABCD", 4U);
    transport.pid = 3U;
    transport.publisher_id = 5U;
    transport.sequence = 8U;
    NX_CHECK(transport.to_string() == com::to_string(transport));
    NX_CHECK(transport.to_string().find("app=ABCD") != std::string::npos);
    NX_CHECK(transport.to_string().find("pid=3") != std::string::npos);
    NX_CHECK(transport.to_string().find("publisher=5") != std::string::npos);
    NX_CHECK(transport.to_string().find("sequence=8") != std::string::npos);
    NX_CHECK(std::format("{}", transport) == transport.to_string());
    // @scenario com/compiled-units#Serialization still works
    nlohmann::json transport_json = transport;
    com::TransportHeader transport_back{};
    com::from_json(transport_json, transport_back);
    NX_CHECK(transport_back.sequence == 8U);
    com::from_json(nlohmann::json{42}, transport_back);
    NX_CHECK(transport_back.sequence == 8U);

    const com::SchemaDescriptor descriptor =
        com::make_schema_descriptor("Type", "jsonschema", "{}");
    NX_CHECK(descriptor.to_string() == com::to_string(descriptor));
    nlohmann::json descriptor_json = descriptor;
    NX_CHECK(descriptor_json["name"] == "Type");

    com::VideoStreamConfigDescriptor video{};
    NX_CHECK(video.set_stream_name("cam").has_value());
    const auto rejected_name = video.set_stream_name("bad/name");
    NX_CHECK(!rejected_name.has_value());
    if (!rejected_name.has_value()) {
        NX_CHECK(rejected_name.error() == com::Error::InvalidArgument);
    }
    video.codec = 1U;
    video.bitstream = 2U;
    video.width = 640U;
    video.height = 480U;
    video.extradata[0] = 0xABU;
    video.extradata_size = 1U;
    video.config_epoch = 9U;
    NX_CHECK(video.to_string() == com::to_string(video));
    nlohmann::json video_json = video;
    com::VideoStreamConfigDescriptor video_back{};
    com::from_json(video_json, video_back);
    NX_CHECK(video_back.codec == 1U);
    NX_CHECK(video_back.stream_name_view() == "cam");
    NX_CHECK(video_back.extradata[0] == 0xABU);
    com::from_json(nlohmann::json{42}, video_back);
    nlohmann::json oversized = video_json;
    oversized["extradata_size"] = 100000U;
    com::from_json(oversized, video_back);
    NX_CHECK(video_back.extradata_size == com::kVideoStreamConfigExtradataBytes);
    nlohmann::json crowded = video_json;
    crowded["codec"] = "not-a-number";
    crowded["extradata_size"] = 100000U;
    crowded["extradata"] = nlohmann::json::array();
    for (std::size_t i = 0U; i < com::kVideoStreamConfigExtradataBytes + 1U; ++i) {
        crowded["extradata"].push_back(0U);
    }
    com::from_json(crowded, video_back);
    NX_CHECK(video_back.extradata_size == com::kVideoStreamConfigExtradataBytes);
    com::SchemaDescriptor wrong_name =
        com::make_schema_descriptor("Other", "nexigen.video.config.v2", std::string(1, '\0'));
    NX_CHECK(!com::parse_video_stream_config_descriptor(wrong_name).has_value());
    com::VideoStreamConfigDescriptor bad_bounds{};
    bad_bounds.stream_name_size = static_cast<std::uint16_t>(com::kVideoStreamConfigNameBytes + 1U);
    const auto bad_descriptor = com::make_video_stream_config_descriptor(bad_bounds);
    NX_CHECK(!com::parse_video_stream_config_descriptor(bad_descriptor).has_value());

    com::E2eConfig e2e{};
    e2e.profile = com::E2eProfile::P04;
    e2e.data_id = 7U;
    e2e.max_delta_counter = 4U;
    NX_CHECK(e2e.to_string() == com::to_string(e2e));
    nlohmann::json e2e_json = e2e;
    com::E2eConfig e2e_back{};
    com::from_json(e2e_json, e2e_back);
    NX_CHECK(e2e_back.data_id == 7U);
    com::from_json(nlohmann::json{42}, e2e_back);
    com::E2eConfig zero_delta{};
    zero_delta.max_delta_counter = 0U;
    NX_CHECK(!com::valid_e2e_config(zero_delta));

    com::E2eStatus status = com::E2eStatus::Ok;
    com::from_json(nlohmann::json{"Ok"}, status);
    NX_CHECK(status == com::E2eStatus::Ok);
    com::from_json(nlohmann::json{42}, status);
    NX_CHECK(status == com::E2eStatus::Ok);

    // Full parsing side of the vocabulary enums (the formatter-only headers).
    com::LossReason reason = com::LossReason::Duplicate;
    NX_CHECK(com::from_string("ProducerRestart", reason));
    NX_CHECK(reason == com::LossReason::ProducerRestart);
    com::PublishOutcome outcome = com::PublishOutcome::Notified;
    NX_CHECK(com::from_string("NotifyFailed", outcome));
    NX_CHECK(outcome == com::PublishOutcome::NotifyFailed);
    com::WaitOutcome wait = com::WaitOutcome::Events;
    NX_CHECK(com::from_string("Timeout", wait));
    NX_CHECK(wait == com::WaitOutcome::Timeout);
    com::E2eProfile profile = com::E2eProfile::None;
    NX_CHECK(com::from_string("P04", profile));
    NX_CHECK(profile == com::E2eProfile::P04);
    com::E2eStatus status_name = com::E2eStatus::Ok;
    NX_CHECK(com::from_string("Ok", status_name));
    NX_CHECK(status_name == com::E2eStatus::Ok);
    com::TimestampDomain domain = com::TimestampDomain::Unknown;
    NX_CHECK(com::from_string("Hardware", domain));
    NX_CHECK(domain == com::TimestampDomain::Hardware);

    auto consumer_node = com::Node::create();
    NX_CHECK(consumer_node.has_value());
    if (consumer_node.has_value()) {
        const auto consumer_name = com::ServiceName::create("Nexigen/Test/IEventConsumerStub");
        NX_CHECK(consumer_name.has_value());
        if (consumer_name.has_value()) {
            auto listener = com::EventListener::create(*consumer_node, *consumer_name);
            NX_CHECK(listener.has_value());
            if (listener.has_value()) {
                StubCodeConsumer stub{*listener};
                NX_CHECK(stub.to_string() == "IEventConsumer()");
            }
        }
    }

    com::detail::EventSequenceTracker tracker{32U};
    com::EventConsumerStats tracked{};
    for (std::uint32_t app = 0U; app < 20U; ++app) {
        com::EventHeader header{};
        header.app_id[0] = static_cast<char>('A' + app);
        header.sequence_id = 1U;
        header.producer_epoch = 1U;
        static_cast<void>(tracker.observe(header));
    }
    tracked = tracker.stats();
    NX_CHECK(tracked.has_received);
}

void test_schema_announcer_distinct_types() {
    static_cast<void>(::setenv("NEXIGEN_RUN_ID", "run-42", 1));
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
        return;
    }
    // @scenario com/publish-subscribe#the announcer is payload-type-agnostic
    com::SchemaAnnouncer batch(*node, nexigen::hw::can::can_message_batch_schema(),
                               std::chrono::milliseconds(20));
    com::SchemaAnnouncer status(*node, nexigen::hw::can::can_channel_status_schema(),
                                std::chrono::milliseconds(20));
    com::SchemaAnnouncer sync(*node, nexigen::synchro::sync_payload_schema(),
                              std::chrono::milliseconds(20));
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
    NX_CHECK(batch.active() && status.active() && sync.active());
    const auto name = com::ServiceName::create("Nexigen/run-42/Schema");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto subscriber = com::Subscriber<com::SchemaDescriptor>::create(*node, *name);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    std::set<std::string_view> seen{};
    for (int attempt = 0; attempt < 300 && seen.size() < 3U; ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got.has_value()) {
            auto& pending = *got;
            if (pending.has_value()) {
                seen.insert(pending->payload().name_view());
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    NX_CHECK(seen.contains("nexigen.hw.can.CanMessageBatch"));
    NX_CHECK(seen.contains("nexigen.hw.can.CanChannelStatus"));
    NX_CHECK(seen.contains("nexigen.synchro.SyncPayload"));
}

void test_schema_name_identity() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const com::SchemaDescriptor descriptor = nexigen::hw::can::can_message_batch_schema();
    NX_CHECK(descriptor.name_view() == nexigen::wire::can::CanMessageBatch::IOX2_TYPE_NAME);
    const auto name = com::ServiceName::create("Nexigen/Test/SchemaNameIdentity");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 8U;
    options.subscriber_buffer_size = 8U;
    auto publisher =
        com::Publisher<nexigen::wire::can::CanMessageBatch>::create(*node, *name, options);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    // @scenario com/publish-subscribe#the transport and descriptor agree on the name
    auto raw = com::RawSubscriber::create(*name);
    NX_CHECK(raw.has_value());
    if (raw.has_value()) {
        NX_CHECK(raw->payload_type() == descriptor.name_view());
    }
}

void test_business_code_transport_agnostic() {
    // The pub-sub suite is an application-style translation unit: it creates
    // publishers/subscribers through nexigen::com names on a single Node.
    std::filesystem::path source =
        std::filesystem::path(__FILE__).parent_path() / "com_pubsub_test.cpp";
    if (!std::filesystem::exists(source)) {
        source = std::filesystem::path("tests/com/com_pubsub_test.cpp");
    }
    std::ifstream input(source);
    NX_CHECK(input.is_open());
    const std::string text((std::istreambuf_iterator<char>(input)),
                           std::istreambuf_iterator<char>());
    // @scenario com/service-management#Business code is transport-agnostic
    NX_CHECK(text.find("com::Publisher") != std::string::npos);
    NX_CHECK(text.find("com::Subscriber") != std::string::npos);
    NX_CHECK(text.find("iox2::") == std::string::npos);
    NX_CHECK(text.find("iox2/") == std::string::npos);
}
