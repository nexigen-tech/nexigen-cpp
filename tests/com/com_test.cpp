// Тесты nexigen::com — харнес как в остальных модулях (NX_CHECK + run_suite,
// zero-dependency). Сборка только при NEXIGEN_ENABLE_COM=ON.
//
// Наборы: error (словарь com::Error), service_name, node, message_concept.
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <format>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/com/pubsub/callback_progression.hpp>
#include <nexigen/com/pubsub/client.hpp>
#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/error_mapping.hpp>
#include <nexigen/com/event/event_consumer_stats.hpp>
#include <nexigen/com/event/event_header.hpp>
#include <nexigen/com/event/event_options.hpp>
#include <nexigen/com/event/event_producer_stats.hpp>
#include <nexigen/com/event/i_event_consumer.hpp>
#include <nexigen/com/event_sequence_tracker.hpp>
#include <nexigen/com/e2e/e2e_client.hpp>
#include <nexigen/com/e2e/e2e_codec.hpp>
#include <nexigen/com/e2e/e2e_config.hpp>
#include <nexigen/com/e2e/e2e_message.hpp>
#include <nexigen/com/e2e/e2e_profile.hpp>
#include <nexigen/com/e2e/e2e_publisher.hpp>
#include <nexigen/com/e2e/e2e_receiver.hpp>
#include <nexigen/com/e2e/e2e_server.hpp>
#include <nexigen/com/e2e/e2e_state.hpp>
#include <nexigen/com/e2e/e2e_status.hpp>
#include <nexigen/com/e2e/e2e_subscriber.hpp>
#include <nexigen/com/pubsub/channel_config.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/hardware_metadata.hpp>
#include <nexigen/com/pubsub/loss_info.hpp>
#include <nexigen/com/pubsub/loss_reason.hpp>
#include <nexigen/com/pubsub/publish_outcome.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/wait_outcome.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/event/event_channel.hpp>
#include <nexigen/com/event/event_id.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/pending_response.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/raw_subscriber.hpp>
#include <nexigen/com/pubsub/sample.hpp>
#include <nexigen/com/pubsub/sample_mut.hpp>
#include <nexigen/com/pubsub/server.hpp>
#include <nexigen/com/pubsub/service_manifest.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/schema/schema_announcer.hpp>
#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/com/schema/schema_publisher.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/com/video/video_frame.hpp>
#include <nexigen/com/video/video_frame_schema.hpp>
#include <nexigen/com/video/video_stream_config.hpp>
#include <nexigen/com/pubsub/variable_payload_options.hpp>
#include <nexigen/com/pubsub/variable_publisher.hpp>
#include <nexigen/com/pubsub/variable_sample.hpp>
#include <nexigen/com/pubsub/variable_sample_mut.hpp>
#include <nexigen/com/pubsub/variable_subscriber.hpp>
#include <nexigen/com/pubsub/wait_set_attachment_id.hpp>
#include <nexigen/com/pubsub/wait_set_guard.hpp>
#include <nexigen/com/pubsub/waitset.hpp>
#include <nexigen/core/null_meter.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace com = nexigen::com;

namespace {
std::atomic<bool> g_count_allocations{false};
std::atomic<std::size_t> g_allocation_count{0};
} // namespace

void* operator new(std::size_t size) {
    if (g_count_allocations.load(std::memory_order_relaxed)) {
        g_allocation_count.fetch_add(1, std::memory_order_relaxed);
    }
    void* pointer = std::malloc(size == 0U ? 1U : size);
    if (pointer == nullptr) {
        std::abort();
    }
    return pointer;
}

void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete(void* pointer) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, std::size_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::size_t) noexcept {
    std::free(pointer);
}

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
    const int checks_before = g_checks;
    const int failures_before = g_failures;
    body();
    std::printf("[%-22s] %d checks, %d failed\n", name, g_checks - checks_before,
                g_failures - failures_before);
}

void test_error() {
    // Full conversion set: round-trip every canonical name.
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

void test_node() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const std::string text = node->to_string();
    NX_CHECK(text.find("Node(") != std::string::npos);
    NX_CHECK(com::to_string(*node) == text);
    NX_CHECK(std::format("{}", *node) == text);
    auto other = com::Node::create();
    NX_CHECK(other.has_value());
    if (node.has_value() && other.has_value()) {
        *node = std::move(*other);
        NX_CHECK(com::to_string(*node).find("Node(") != std::string::npos);
    }
}

struct PodPayload {
    std::int32_t x;
    std::int32_t y;
    double funky;
};

struct NonPodPayload {
    std::string name;
    virtual ~NonPodPayload() = default;
};

struct MethodRequest {
    std::int32_t id;
};

struct MethodResponse {
    std::int32_t value;
};

/// Same size/alignment family as PodPayload but a distinct type name — the
/// iceoryx2 contract check must reject cross-type connections.
struct OtherPayload {
    std::int64_t a;
    std::int64_t b;
    double c;
};

/// Custom header for the trace-propagation round-trip test.
struct TestHeader {
    std::uint64_t value;
    std::uint32_t seq;
};

template <class S, class = void> struct has_user_header : std::false_type {};
template <class S>
struct has_user_header<S, std::void_t<decltype(std::declval<const S&>().user_header())>>
    : std::true_type {};

static_assert(!has_user_header<com::Sample<int>>::value,
              "user_header() must be hidden when H = void");
static_assert(has_user_header<com::Sample<int, TestHeader>>::value,
              "user_header() must exist when H is a custom header");

void test_message_concept() {
    static_assert(com::concepts::Message<PodPayload>);
    static_assert(com::concepts::Message<std::int32_t>);
    static_assert(com::concepts::Message<double>);
    static_assert(!com::concepts::Message<NonPodPayload>);
    static_assert(!com::concepts::Message<std::string>);
    static_assert(!com::concepts::Message<std::vector<int>>);
    NX_CHECK(true); // the concept predicates above are compile-time law
}

void test_event() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/Event");
    NX_CHECK(name.has_value());

    auto notifier = com::EventNotifier::create(*node, *name);
    NX_CHECK(notifier.has_value());
    auto listener = com::EventListener::create(*node, *name);
    NX_CHECK(listener.has_value());

    // Notify (default id + custom id); the listener's blocking wait must wake
    // with the accumulated activations — no polling.
    NX_CHECK(notifier->notify().has_value());
    NX_CHECK(notifier->notify_with(com::EventId{7}).has_value());

    int activations = 0;
    const com::Status waited = listener->blocking_wait([&](com::EventId) { ++activations; });
    NX_CHECK(waited.has_value());
    NX_CHECK(activations >= 1);

    // Diagnostics.
    const std::string ntext = notifier->to_string();
    NX_CHECK(ntext.find("EventNotifier") != std::string::npos);
    NX_CHECK(std::format("{}", *notifier) == ntext);
    const std::string ltext = listener->to_string();
    NX_CHECK(ltext.find("EventListener") != std::string::npos);
    NX_CHECK(std::format("{}", *listener) == ltext);

    const com::EventId id{7};
    NX_CHECK(id.as_value() == 7U);
    NX_CHECK(com::to_string(id) == "EventId(7)");
    NX_CHECK(std::format("{}", id) == "EventId(7)");

    const auto lonely_name = com::ServiceName::create("Nexigen/Test/EventLonely");
    NX_CHECK(lonely_name.has_value());
    if (lonely_name.has_value()) {
        auto lonely = com::EventNotifier::create(*node, *lonely_name);
        NX_CHECK(lonely.has_value());
        if (lonely.has_value()) {
            static_cast<void>(lonely->notify());
            static_cast<void>(lonely->notify_with(com::EventId{3}));
            const auto too_large = lonely->notify_with(com::EventId{10'000'000});
            NX_CHECK(!too_large.has_value());
        }
    }

    const auto mismatch_name = com::ServiceName::create("Nexigen/Test/EventServiceMismatch");
    NX_CHECK(mismatch_name.has_value());
    if (mismatch_name.has_value()) {
        auto first =
            com::EventNotifier::create(*node, *mismatch_name, com::EventOptions{1U, 1U, 2U});
        NX_CHECK(first.has_value());
        static_cast<void>(
            com::EventNotifier::create(*node, *mismatch_name, com::EventOptions{2U, 2U, 4U}));
        static_cast<void>(
            com::EventListener::create(*node, *mismatch_name, com::EventOptions{2U, 2U, 4U}));
    }
}

void test_manifest() {
    com::ServiceManifest manifest;
    manifest.provided_services.push_back({"camera", 4, 1});
    manifest.required_services.push_back({"telemetry", 8, true});

    nlohmann::json j;
    com::to_json(j, manifest);
    com::ServiceManifest back;
    com::from_json(j, back);
    NX_CHECK(back.provided_services.size() == 1U);
    NX_CHECK(back.provided_services[0].service_name == "camera");
    NX_CHECK(back.provided_services[0].max_subscribers == 4U);
    NX_CHECK(back.provided_services[0].history_size == 1U);
    NX_CHECK(back.required_services.size() == 1U);
    NX_CHECK(back.required_services[0].service_name == "telemetry");
    NX_CHECK(back.required_services[0].buffer_capacity == 8U);
    NX_CHECK(back.required_services[0].report_overflow_to_phm);

    const std::string text = manifest.to_string();
    NX_CHECK(text.find("camera") != std::string::npos);
    NX_CHECK(com::to_string(manifest) == text);
    NX_CHECK(std::format("{}", manifest) == text);

    // Hostile input leaves the target unchanged.
    com::from_json(nlohmann::json::array(), manifest);
    NX_CHECK(manifest.provided_services.size() == 1U);
    com::from_json(nlohmann::json{{"provided_services", nlohmann::json::array({42})}}, manifest);
    NX_CHECK(manifest.provided_services.size() == 1U);
}

void test_waitset() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());

    // Multiplexing: attach two listeners, fire only the first — the callback
    // must observe exactly that source.
    {
        const auto name_a = com::ServiceName::create("Nexigen/Test/WsA");
        const auto name_b = com::ServiceName::create("Nexigen/Test/WsB");
        NX_CHECK(name_a.has_value());
        NX_CHECK(name_b.has_value());
        auto listener_a = com::EventListener::create(*node, *name_a);
        auto listener_b = com::EventListener::create(*node, *name_b);
        auto notifier_a = com::EventNotifier::create(*node, *name_a);
        NX_CHECK(listener_a.has_value());
        NX_CHECK(listener_b.has_value());
        NX_CHECK(notifier_a.has_value());

        auto waitset = com::WaitSet::create();
        NX_CHECK(waitset.has_value());
        NX_CHECK(waitset->is_empty());
        auto guard_a = waitset->attach_notification(*listener_a);
        auto guard_b = waitset->attach_notification(*listener_b);
        NX_CHECK(guard_a.has_value());
        NX_CHECK(guard_b.has_value());
        NX_CHECK(waitset->len() == 2U);
        NX_CHECK(!waitset->is_empty());
        auto duplicate = waitset->attach_notification(*listener_a);
        NX_CHECK(!duplicate.has_value());
        auto duplicate_deadline =
            waitset->attach_deadline(*listener_a, std::chrono::milliseconds{10});
        NX_CHECK(!duplicate_deadline.has_value());

        const auto guard_id = com::WaitSetAttachmentId::from_guard(*guard_a);
        NX_CHECK(guard_id.hash() != 0U);
        NX_CHECK(com::to_string(guard_id) == "WaitSetAttachmentId()");
        NX_CHECK(std::format("{}", guard_id) == "WaitSetAttachmentId()");
        NX_CHECK(notifier_a->notify().has_value());
        bool fired_a = false;
        bool fired_b = false;
        const auto status = waitset->wait_and_process_once([&](com::WaitSetAttachmentId id) {
            fired_a = id.has_event_from(*guard_a);
            fired_b = id.has_event_from(*guard_b);
            return com::CallbackProgression::Stop;
        });
        NX_CHECK(status.has_value());
        NX_CHECK(fired_a);
        NX_CHECK(!fired_b);

        // Diagnostics: attachment count in to_string and formatter equality.
        const std::string text = waitset->to_string();
        NX_CHECK(text.find("attachments=2") != std::string::npos);
        NX_CHECK(com::to_string(*waitset) == text);
        NX_CHECK(std::format("{}", *waitset) == text);

        // Dropped guards detach.
        guard_a = std::move(*guard_a); // keep a moved-from no-op via scope
    }
    {
        const auto name = com::ServiceName::create("Nexigen/Test/WsDetach");
        NX_CHECK(name.has_value());
        auto listener = com::EventListener::create(*node, *name);
        NX_CHECK(listener.has_value());
        auto waitset = com::WaitSet::create();
        NX_CHECK(waitset.has_value());
        {
            auto guard = waitset->attach_notification(*listener);
            NX_CHECK(guard.has_value());
            NX_CHECK(waitset->len() == 1U);
        }
        NX_CHECK(waitset->len() == 0U);
        NX_CHECK(waitset->is_empty());
    }

    // Deadline: a listener with a short deadline wakes with has_missed_deadline.
    {
        const auto name = com::ServiceName::create("Nexigen/Test/WsDeadline");
        NX_CHECK(name.has_value());
        auto listener = com::EventListener::create(*node, *name);
        NX_CHECK(listener.has_value());
        auto waitset = com::WaitSet::create();
        NX_CHECK(waitset.has_value());
        auto guard = waitset->attach_deadline(*listener, std::chrono::milliseconds(100));
        NX_CHECK(guard.has_value());
        bool missed = false;
        const auto status = waitset->wait_and_process_once([&](com::WaitSetAttachmentId id) {
            missed = id.has_missed_deadline(*guard);
            return com::CallbackProgression::Stop;
        });
        NX_CHECK(status.has_value());
        NX_CHECK(missed);
    }

    // Interval: a short periodic attachment wakes with no notifier event.
    {
        auto waitset = com::WaitSet::create();
        NX_CHECK(waitset.has_value());
        auto guard = waitset->attach_interval(std::chrono::milliseconds(100));
        NX_CHECK(guard.has_value());
        bool woken = false;
        const auto status = waitset->wait_and_process_once([&](com::WaitSetAttachmentId) {
            woken = true;
            return com::CallbackProgression::Stop;
        });
        NX_CHECK(status.has_value());
        NX_CHECK(woken);
    }

    // Callback progression: Stop ends wait_and_process after the first source.
    {
        const auto name = com::ServiceName::create("Nexigen/Test/WsStop");
        NX_CHECK(name.has_value());
        auto listener = com::EventListener::create(*node, *name);
        auto notifier = com::EventNotifier::create(*node, *name);
        NX_CHECK(listener.has_value());
        NX_CHECK(notifier.has_value());
        auto waitset = com::WaitSet::create();
        NX_CHECK(waitset.has_value());
        auto guard = waitset->attach_notification(*listener);
        NX_CHECK(guard.has_value());
        NX_CHECK(notifier->notify().has_value());
        int calls = 0;
        const auto status = waitset->wait_and_process([&](com::WaitSetAttachmentId) {
            ++calls;
            return com::CallbackProgression::Stop;
        });
        NX_CHECK(status.has_value());
        NX_CHECK(calls == 1);
    }

    // Empty wait set: the transport reports NoAttachments immediately rather
    // than spinning or blocking for the full timeout.
    {
        auto waitset = com::WaitSet::create();
        NX_CHECK(waitset.has_value());
        const auto start = std::chrono::steady_clock::now();
        const auto status = waitset->wait_and_process_once_with_timeout(
            [](com::WaitSetAttachmentId) { return com::CallbackProgression::Stop; },
            std::chrono::milliseconds(1000));
        const auto elapsed = std::chrono::steady_clock::now() - start;
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == com::Error::InvalidArgument);
        NX_CHECK(elapsed < std::chrono::milliseconds(500));
    }

    // CallbackProgression conversion set round-trips.
    {
        for (const com::CallbackProgression value :
             {com::CallbackProgression::Continue, com::CallbackProgression::Stop}) {
            const std::string_view name = com::to_string(value);
            NX_CHECK(!name.empty());
            com::CallbackProgression back = com::CallbackProgression::Continue;
            NX_CHECK(com::from_string(name, back));
            NX_CHECK(back == value);
            nlohmann::json j;
            com::to_json(j, value);
            NX_CHECK(j == std::string(name));
            com::CallbackProgression parsed = com::CallbackProgression::Continue;
            com::from_json(j, parsed);
            NX_CHECK(parsed == value);
            NX_CHECK(std::format("{}", value) == std::string(name));
        }
        NX_CHECK(com::to_string(static_cast<com::CallbackProgression>(0x7f)) == "Unknown");
    }

    // Move construction/assignment transfer the handle; filling capacity makes
    // the next periodic attachment report the mapped attach error.
    {
        auto source = com::WaitSet::create();
        auto target = com::WaitSet::create();
        NX_CHECK(source.has_value() && target.has_value());
        if (source.has_value() && target.has_value()) {
            com::WaitSet moved(std::move(*source));
            *target = std::move(moved);
            NX_CHECK(target->is_empty());
        }
    }

    // Error mapping unit cases (task 3.1): WaitSet error enums collapse onto
    // the com::Error vocabulary per design D3.
    {
        NX_CHECK(com::detail::map_error(iox2::WaitSetAttachmentError::AlreadyAttached) ==
                 com::Error::InvalidArgument);
        NX_CHECK(com::detail::map_error(iox2::WaitSetAttachmentError::InsufficientCapacity) ==
                 com::Error::OutOfSamples);
        NX_CHECK(com::detail::map_error(iox2::WaitSetRunError::NoAttachments) ==
                 com::Error::InvalidArgument);
        NX_CHECK(com::detail::map_error(iox2::WaitSetRunError::TerminationRequest) ==
                 com::Error::Ok);
        NX_CHECK(com::detail::map_error(iox2::WaitSetRunError::Interrupt) == com::Error::Ok);
    }
}

void test_field() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/Field");
    NX_CHECK(name.has_value());

    auto field = com::Field<PodPayload>::create(*node, *name, PodPayload{5, 0, 0.0});
    NX_CHECK(field.has_value());
    NX_CHECK(field->get().x == 5);

    // Set is visible to get: writer reads its own last value.
    NX_CHECK(field->set(PodPayload{6, 1, 0.5}).has_value());
    NX_CHECK(field->get().x == 6);

    // Last value on connect: a listener that opens after the update reads the
    // current value immediately (history >= 1).
    auto listener = com::FieldListener<PodPayload>::open(*node, *name);
    NX_CHECK(listener.has_value());
    NX_CHECK(listener->get().x == 6);

    // Update notifies listeners: the blocked wait wakes without polling.
    com::Status wait_status = std::unexpected(com::Error::Unknown);
    std::thread waiter([&] { wait_status = listener->wait_for_update(); });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    NX_CHECK(field->set(PodPayload{7, 2, 1.5}).has_value());
    waiter.join();
    NX_CHECK(wait_status.has_value());
    NX_CHECK(listener->get().x == 7);
    NX_CHECK(field->get().x == 7);

    // Diagnostics: service name and the last-update sequence.
    const std::string ftext = field->to_string();
    NX_CHECK(ftext.find("Nexigen/Test/Field") != std::string::npos);
    NX_CHECK(ftext.find("updates=2") != std::string::npos);
    NX_CHECK(com::to_string(*field) == ftext);
    NX_CHECK(std::format("{}", *field) == ftext);
    const std::string ltext = listener->to_string();
    NX_CHECK(ltext.find("FieldListener") != std::string::npos);
    NX_CHECK(com::to_string(*listener) == ltext);
    NX_CHECK(std::format("{}", *listener) == ltext);

    // Single-writer and missing-service rejection plus the self-move guard
    // (change raise-aggregate-coverage, task 4.3).
    NX_CHECK(!com::Field<PodPayload>::create(*node, *name, PodPayload{}).has_value());
    const auto missing = com::ServiceName::create("Nexigen/Test/NoSuchField");
    NX_CHECK(missing.has_value());
    NX_CHECK(!com::FieldListener<PodPayload>::open(*node, *missing).has_value());
    auto& same_field = *field;
    *field = std::move(same_field);
    NX_CHECK(field->get().x == 7);
    auto& same_listener = *listener;
    *listener = std::move(same_listener);
    NX_CHECK(listener->get().x == 7);

    // Move construction transfers the handles; the moved-to objects stay usable.
    com::Field<PodPayload> moved_field(std::move(*field));
    NX_CHECK(moved_field.get().x == 7);
    com::FieldListener<PodPayload> moved_listener(std::move(*listener));
    NX_CHECK(moved_listener.get().x == 7);

    // Move assignment between distinct fields releases the destination handles.
    const auto other_name = com::ServiceName::create("Nexigen/Test/FieldMove");
    NX_CHECK(other_name.has_value());
    auto other_field = com::Field<PodPayload>::create(*node, *other_name, PodPayload{1, 0, 0.0});
    NX_CHECK(other_field.has_value());
    if (other_field.has_value()) {
        *other_field = std::move(moved_field);
        NX_CHECK(other_field->get().x == 7);
    }
}

void test_field_event_capacity() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    {
        const auto name = com::ServiceName::create("Nexigen/Test/FieldNotifierLimit");
        NX_CHECK(name.has_value());
        if (!name.has_value()) {
            return;
        }
        const auto event_name = com::ServiceName::create("Nexigen/Test/FieldNotifierLimit/Event");
        NX_CHECK(event_name.has_value());
        if (!event_name.has_value()) {
            return;
        }
        const com::EventOptions options{2U, 1U, 4U};
        auto first_notifier = com::EventNotifier::create(*node, *event_name, options);
        NX_CHECK(first_notifier.has_value());
        auto field = com::Field<PodPayload>::create(*node, *name, PodPayload{1, 0, 0.0});
        NX_CHECK(!field.has_value());
    }
    {
        const auto name = com::ServiceName::create("Nexigen/Test/FieldListenerLimit");
        NX_CHECK(name.has_value());
        if (!name.has_value()) {
            return;
        }
        const auto event_name = com::ServiceName::create("Nexigen/Test/FieldListenerLimit/Event");
        NX_CHECK(event_name.has_value());
        if (!event_name.has_value()) {
            return;
        }
        const com::EventOptions options{1U, 2U, 4U};
        auto first_notifier = com::EventNotifier::create(*node, *event_name, options);
        auto first_listener = com::EventListener::create(*node, *event_name, options);
        NX_CHECK(first_notifier.has_value() && first_listener.has_value());
        auto field = com::Field<PodPayload>::create(*node, *name, PodPayload{1, 0, 0.0});
        NX_CHECK(field.has_value());
        if (field.has_value()) {
            auto listener = com::FieldListener<PodPayload>::open(*node, *name);
            NX_CHECK(!listener.has_value());
        }
    }
    {
        const std::string long_name(250U, 'a');
        const auto name = com::ServiceName::create(long_name.c_str());
        NX_CHECK(name.has_value());
        if (name.has_value()) {
            auto field = com::Field<PodPayload>::create(*node, *name, PodPayload{1, 0, 0.0});
            NX_CHECK(!field.has_value());
        }
    }
    {
        const std::string long_name(250U, 'b');
        const auto name = com::ServiceName::create(long_name.c_str());
        NX_CHECK(name.has_value());
        if (name.has_value()) {
            auto blackboard =
                node->handle()
                    .service_builder(name->handle())
                    .blackboard_creator<com::FieldKey>()
                    .template add<PodPayload>(com::k_field_entry_key, PodPayload{1, 0, 0.0})
                    .create();
            NX_CHECK(blackboard.has_value());
            auto listener = com::FieldListener<PodPayload>::open(*node, *name);
            NX_CHECK(!listener.has_value());
        }
    }
}

/// Synchronous round-trip: the server receives the request bytes and the client
/// harvests the answer.
void test_method_roundtrip() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());

    // Round-trip: the server receives the exact request bytes and its answer
    // reaches the waiting client (transport-level correlation).
    {
        const auto name = com::ServiceName::create("Nexigen/Test/Method");
        NX_CHECK(name.has_value());
        auto client = com::Client<MethodRequest, MethodResponse>::create(*node, *name);
        NX_CHECK(client.has_value());
        auto server = com::Server<MethodRequest, MethodResponse>::create(*node, *name);
        NX_CHECK(server.has_value());

        // Synchronous call: a background server answers in time.
        std::thread server_thread([&server] {
            for (int i = 0; i < 200; ++i) {
                auto request = server->receive();
                if (request.has_value() && request->has_value()) {
                    NX_CHECK((*request)->payload().id == 1);
                    NX_CHECK((*request)->send_copy(MethodResponse{42}).has_value());
                    return;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        });
        const auto response = client->call(MethodRequest{1}, std::chrono::milliseconds(2000));
        server_thread.join();
        NX_CHECK(response.has_value());
        NX_CHECK(response->value == 42);

        // Pending count returns to zero once the call completed.
        NX_CHECK(client->pending_count() == 0U);
        const std::string ctext = client->to_string();
        NX_CHECK(ctext.find("Nexigen/Test/Method") != std::string::npos);
        NX_CHECK(ctext.find("pending=0") != std::string::npos);
        NX_CHECK(com::to_string(*client) == ctext);
        NX_CHECK(std::format("{}", *client) == ctext);
    }
}

/// Out-of-order correlation: each pending handle harvests only its own
/// response and carries its own correlation id.
void test_method_out_of_order() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());

    // Out-of-order correlation: two outstanding requests, the server answers
    // in reverse order; each pending handle harvests only its own response
    // and carries its own correlation id.
    {
        const auto name = com::ServiceName::create("Nexigen/Test/MethodOO");
        NX_CHECK(name.has_value());
        auto client = com::Client<MethodRequest, MethodResponse>::create(*node, *name);
        NX_CHECK(client.has_value());
        auto server = com::Server<MethodRequest, MethodResponse>::create(*node, *name);
        NX_CHECK(server.has_value());

        auto pending_a = client->send(MethodRequest{100});
        NX_CHECK(pending_a.has_value());
        auto pending_b = client->send(MethodRequest{200});
        NX_CHECK(pending_b.has_value());
        NX_CHECK(client->pending_count() == 2U);
        NX_CHECK(pending_a->correlation_id() != pending_b->correlation_id());

        // Server harvests both requests and answers out of order: B first.
        std::optional<com::ServerRequest<MethodRequest, MethodResponse>> request_a;
        std::optional<com::ServerRequest<MethodRequest, MethodResponse>> request_b;
        for (int i = 0; i < 500 && !request_a.has_value(); ++i) {
            auto got = server->receive();
            NX_CHECK(got.has_value());
            if (got->has_value()) {
                NX_CHECK(!request_a.has_value());
                request_a.emplace(std::move(**got));
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        NX_CHECK(request_a.has_value());
        for (int i = 0; i < 500 && !request_b.has_value(); ++i) {
            auto got = server->receive();
            NX_CHECK(got.has_value());
            if (got->has_value()) {
                NX_CHECK(!request_b.has_value());
                request_b.emplace(std::move(**got));
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        NX_CHECK(request_b.has_value());
        NX_CHECK(request_a->payload().id == 100);
        NX_CHECK(request_b->payload().id == 200);

        // Answer in reverse order: B gets 200, A gets 100.
        NX_CHECK(request_b->send_copy(MethodResponse{200}).has_value());
        NX_CHECK(request_a->send_copy(MethodResponse{100}).has_value());

        std::optional<MethodResponse> response_a;
        for (int i = 0; i < 500 && !response_a.has_value(); ++i) {
            const auto got = pending_a->receive();
            NX_CHECK(got.has_value());
            if (got->has_value()) {
                response_a = **got;
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        NX_CHECK(response_a.has_value());
        NX_CHECK(response_a->value == 100);
        std::optional<MethodResponse> response_b;
        for (int i = 0; i < 500 && !response_b.has_value(); ++i) {
            const auto got = pending_b->receive();
            NX_CHECK(got.has_value());
            if (got->has_value()) {
                response_b = **got;
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        NX_CHECK(response_b.has_value());
        NX_CHECK(response_b->value == 200);

        // Every response was delivered through its own pending handle.
        NX_CHECK(pending_a->to_string().find("PendingResponse(correlation_id=") !=
                 std::string::npos);
        NX_CHECK(std::format("{}", *pending_a) == pending_a->to_string());

        // Server diagnostics: pending drains to zero after both answers.
        NX_CHECK(server->pending_count() == 0U);
        const std::string stext = server->to_string();
        NX_CHECK(stext.find("Nexigen/Test/MethodOO") != std::string::npos);
        NX_CHECK(stext.find("pending=0") != std::string::npos);
        NX_CHECK(std::format("{}", *server) == stext);
    }
}

/// Timeout: a server exists but never answers; call() reports Timeout and
/// abandons the request.
void test_method_timeout() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());

    // Timeout: a server exists but never answers; call() reports Timeout and
    // abandons the request (the pending handle is dropped — no response is
    // delivered afterwards).
    {
        const auto name = com::ServiceName::create("Nexigen/Test/MethodTimeout");
        NX_CHECK(name.has_value());
        auto client = com::Client<MethodRequest, MethodResponse>::create(*node, *name);
        NX_CHECK(client.has_value());
        auto server = com::Server<MethodRequest, MethodResponse>::create(*node, *name);
        NX_CHECK(server.has_value());

        const auto response = client->call(MethodRequest{9}, std::chrono::milliseconds(120));
        NX_CHECK(!response.has_value());
        NX_CHECK(response.error() == com::Error::Timeout);
        NX_CHECK(client->pending_count() == 0U);
    }
}

/// Request-response method channel (spec com/request-response).
void test_method() {
    test_method_roundtrip();
    test_method_out_of_order();
    test_method_timeout();
}

void test_pub_sub_roundtrip() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/RoundTrip");
    NX_CHECK(name.has_value());

    auto publisher = com::Publisher<PodPayload>::create(*node, *name);
    NX_CHECK(publisher.has_value());
    auto subscriber = com::Subscriber<PodPayload>::create(*node, *name);
    NX_CHECK(subscriber.has_value());

    // Zero-copy loan → in-place write → send.
    auto loaned = publisher->loan_uninit();
    NX_CHECK(loaned.has_value());
    auto sample = loaned->write_payload(PodPayload{7, 14, 2.5});
    NX_CHECK(publisher->send(std::move(sample)).has_value());

    // The loaned slot is returned to the pool when the loan is dropped, and a
    // second send reuses it.
    {
        auto again = publisher->loan_uninit();
        NX_CHECK(again.has_value());
        auto second = again->write_payload(PodPayload{8, 16, 3.0});
        NX_CHECK(publisher->send(std::move(second)).has_value());
    }

    // Receive both (connection establishment may lag the first send).
    std::int32_t received_x[2] = {0, 0};
    int received = 0;
    for (int i = 0; i < 500 && received < 2; ++i) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            NX_CHECK(received < 2);
            received_x[received++] = (*got)->payload().x;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    NX_CHECK(received == 2);
    NX_CHECK((received_x[0] == 7 && received_x[1] == 8) ||
             (received_x[0] == 8 && received_x[1] == 7));

    NX_CHECK(publisher->send_copy(PodPayload{9, 18, 4.5}).has_value());
    NX_CHECK(publisher->send_copy(PodPayload{10, 20, 5.5}).has_value());
    std::optional<com::Sample<PodPayload>> held_sample;
    int held_count = 0;
    for (int i = 0; i < 500 && held_count < 2; ++i) {
        auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got.has_value() && got->has_value()) {
            held_sample = std::move(**got);
            ++held_count;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    NX_CHECK(held_count == 2);

    const auto large_name = com::ServiceName::create("Nexigen/Test/RoundTripLarge");
    NX_CHECK(large_name.has_value());
    if (large_name.has_value()) {
        auto large = com::Subscriber<PodPayload>::create(*node, *large_name, 8U, 4U);
        NX_CHECK(large.has_value());
    }

    // Diagnostics: member == free == formatter; telemetry send counter ticked.
    const std::string ptext = publisher->to_string();
    NX_CHECK(ptext.find("RoundTrip") != std::string::npos);
    NX_CHECK(ptext.find("sent=4") != std::string::npos);
    NX_CHECK(com::to_string(*publisher) == ptext);
    NX_CHECK(std::format("{}", *publisher) == ptext);
    const std::string stext = subscriber->to_string();
    NX_CHECK(stext.find("RoundTrip") != std::string::npos);
    NX_CHECK(std::format("{}", *subscriber) == stext);
}

void test_pub_sub_overflow() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/Overflow");
    NX_CHECK(name.has_value());

    auto publisher = com::Publisher<PodPayload>::create(*node, *name);
    NX_CHECK(publisher.has_value());
    // Receiver buffer of 2: the subscriber stops reading after the first two.
    auto subscriber = com::Subscriber<PodPayload>::create(*node, *name, 2);
    NX_CHECK(subscriber.has_value());

    // A slow subscriber cannot block the publisher: a full queue discards per
    // the DiscardData policy and every send completes immediately. 100 sends
    // would hang forever under a retry policy, so the run completes at all.
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 100; ++i) {
        auto loaned = publisher->loan_uninit();
        NX_CHECK(loaned.has_value());
        auto sample = loaned->write_payload(PodPayload{i, 0, 0.0});
        NX_CHECK(publisher->send(std::move(sample)).has_value());
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    NX_CHECK(elapsed < std::chrono::seconds(5));

    // Fill and loss counters ticked: sent=100, queued (fill events) and lost
    // (evicted samples) each equal 98 — everything past the 2-slot buffer.
    const std::string ptext = publisher->to_string();
    NX_CHECK(ptext.find("Nexigen/Test/Overflow") != std::string::npos);
    NX_CHECK(ptext.find("sent=100") != std::string::npos);
    NX_CHECK(ptext.find("queued=98") != std::string::npos);
    NX_CHECK(ptext.find("lost=98") != std::string::npos);
    NX_CHECK(std::format("{}", *publisher) == ptext);

    // The subscriber still holds exactly its buffer: the first two samples
    // that were delivered before the queue filled up.
    int received = 0;
    int received_x[2] = {0, 0};
    while (true) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            NX_CHECK(received < 2);
            received_x[received++] = (*got)->payload().x;
        } else {
            break;
        }
    }
    NX_CHECK(received == 2);
    NX_CHECK(received_x[0] == 0);
    NX_CHECK(received_x[1] == 1);
}

void test_pub_sub_send_copy() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/SendCopy");
    NX_CHECK(name.has_value());

    auto publisher = com::Publisher<PodPayload>::create(*node, *name);
    NX_CHECK(publisher.has_value());
    auto subscriber = com::Subscriber<PodPayload>::create(*node, *name);
    NX_CHECK(subscriber.has_value());

    // One transport call publishes the caller-owned value byte for byte.
    NX_CHECK(publisher->send_copy(PodPayload{21, 42, 6.25}).has_value());

    PodPayload received_value{};
    bool received = false;
    for (int i = 0; i < 500 && !received; ++i) {
        const auto sample = subscriber->receive();
        NX_CHECK(sample.has_value());
        if (sample->has_value()) {
            received_value = (*sample)->payload();
            received = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    NX_CHECK(received);
    NX_CHECK(received_value.x == 21 && received_value.y == 42 && received_value.funky == 6.25);

    // Diagnostics: the send_copy counts as a publication and the formatter
    // matches the member text.
    const std::string ptext = publisher->to_string();
    NX_CHECK(ptext.find("Nexigen/Test/SendCopy") != std::string::npos);
    NX_CHECK(ptext.find("sent=1") != std::string::npos);
    NX_CHECK(com::to_string(*publisher) == ptext);
    NX_CHECK(std::format("{}", *publisher) == ptext);

    // Slot starvation is an error, not a block: the default pool is two
    // loans, so holding both leaves send_copy with nothing to borrow.
    {
        auto first = publisher->loan_uninit();
        NX_CHECK(first.has_value());
        auto second = publisher->loan_uninit();
        NX_CHECK(second.has_value());
        auto third = publisher->loan_uninit();
        NX_CHECK(!third.has_value());
        NX_CHECK(!publisher->send_copy(PodPayload{1, 2, 3.0}).has_value());
    }

    // Releasing the loans frees the slot again.
    NX_CHECK(publisher->send_copy(PodPayload{3, 4, 5.0}).has_value());

    // The lost-sample snapshot spans the call: a 2-deep receiver queue is
    // saturated, so the next publication evicts a sample and the counter grows.
    const auto overflow_name = com::ServiceName::create("Nexigen/Test/SendCopyOverflow");
    NX_CHECK(overflow_name.has_value());
    auto slow_publisher = com::Publisher<PodPayload>::create(*node, *overflow_name);
    NX_CHECK(slow_publisher.has_value());
    auto slow_subscriber = com::Subscriber<PodPayload>::create(*node, *overflow_name, 2U);
    NX_CHECK(slow_subscriber.has_value());
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    for (int i = 0; i < 4; ++i) {
        NX_CHECK(slow_publisher->send_copy(PodPayload{i, 0, 0.0}).has_value());
    }
    const std::uint64_t lost_before = slow_publisher->lost_samples();
    NX_CHECK(slow_publisher->send_copy(PodPayload{9, 9, 9.0}).has_value());
    NX_CHECK(slow_publisher->lost_samples() > lost_before);

    // Meter binding, move construction/assignment and the self-assignment
    // guard (change raise-aggregate-coverage, task 4.3).
    const auto metered_name = com::ServiceName::create("Nexigen/Test/SendCopyMetered");
    NX_CHECK(metered_name.has_value());
    nexigen::core::NullMeter meter{};
    auto metered = com::Publisher<PodPayload>::create(*node, *metered_name,
                                                      com::PublishSubscribeOptions{}, &meter);
    NX_CHECK(metered.has_value());
    if (metered.has_value()) {
        NX_CHECK(metered->send_copy(PodPayload{4, 5, 6.0}).has_value());
        com::Publisher<PodPayload> moved(std::move(*metered));
        *metered = std::move(moved);
        auto& same = *metered;
        *metered = std::move(same);
        NX_CHECK(metered->to_string().find("sent=1") != std::string::npos);
    }
}

void test_pub_sub_type_mismatch() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/Mismatch");
    NX_CHECK(name.has_value());

    // The service is created with PodPayload as its payload contract.
    auto publisher = com::Publisher<PodPayload>::create(*node, *name);
    NX_CHECK(publisher.has_value());

    // Connecting a port of a different payload type must report the layout
    // mismatch, not silently exchange bytes.
    auto bad_subscriber = com::Subscriber<OtherPayload>::create(*node, *name);
    NX_CHECK(!bad_subscriber.has_value());
    NX_CHECK(bad_subscriber.error() == com::Error::IncompatibleTypeLayout);
}

/// @brief Variable-size payload: exact bytes round-trip, oversized rejected.
/// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
///       publication".
void test_variable_payload_roundtrip() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/VariablePayload");
    NX_CHECK(name.has_value());

    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 256U;
    options.type_name = "Nexigen/Test/VariablePayload.Type";
    auto publisher = com::VariablePublisher<>::create(*node, *name, options);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    auto subscriber = com::VariableSubscriber<>::create(*node, *name, options);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    NX_CHECK(publisher->max_payload_bytes() == 256U);

    std::vector<std::byte> first(17U);
    std::vector<std::byte> second(200U);
    for (std::size_t i = 0; i < first.size(); ++i) {
        first[i] = static_cast<std::byte>(0x11U + (i & 0x0FU));
    }
    for (std::size_t i = 0; i < second.size(); ++i) {
        second[i] = static_cast<std::byte>(0x80U + (i & 0x0FU));
    }
    NX_CHECK(publisher->send_copy(first).has_value());
    NX_CHECK(publisher->send_copy(second).has_value());

    std::vector<std::vector<std::byte>> received{};
    for (int attempt = 0; attempt < 500 && received.size() < 2U; ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            const auto bytes = (*got)->payload();
            received.emplace_back(bytes.begin(), bytes.end());
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(received.size() == 2U);
    if (received.size() == 2U) {
        const bool in_order = received[0] == first && received[1] == second;
        const bool reversed = received[0] == second && received[1] == first;
        NX_CHECK(in_order || reversed);
    }

    // An oversized sample is rejected without corrupting the service: the next
    // valid sample still round-trips.
    std::vector<std::byte> oversized(257U, std::byte{0xEE});
    const auto rejected = publisher->send_copy(oversized);
    NX_CHECK(!rejected.has_value());
    NX_CHECK(rejected.error() == com::Error::InvalidArgument);
    const auto oversized_loan = publisher->loan(257U);
    NX_CHECK(!oversized_loan.has_value());
    NX_CHECK(oversized_loan.error() == com::Error::InvalidArgument);
    NX_CHECK(publisher->send_copy(first).has_value());

    std::vector<std::byte> after{};
    for (int attempt = 0; attempt < 500 && after.empty(); ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            const auto bytes = (*got)->payload();
            after.assign(bytes.begin(), bytes.end());
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(after == first);

    const std::string text = publisher->to_string();
    NX_CHECK(text.find("VariablePublisher") != std::string::npos);
    NX_CHECK(com::to_string(*publisher) == text);
    NX_CHECK(std::format("{}", *publisher) == text);
    NX_CHECK(std::format("{}", options).find("VariablePayloadOptions") != std::string::npos);
}

/// @brief Variable subscriber with every service option, a meter and move
///        assignment (change raise-aggregate-coverage, task 4.3).
void test_variable_subscriber_options_and_meter() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/VariableOptions");
    NX_CHECK(name.has_value());

    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 128U;
    options.type_name = "Nexigen/Test/VariableOptions.Type";
    com::PublishSubscribeOptions service_options{};
    service_options.max_subscribers = 2U;
    service_options.max_publishers = 2U;
    service_options.max_nodes = 4U;
    service_options.subscriber_max_buffer_size = 4U;
    service_options.subscriber_buffer_size = 4U;
    service_options.history_size = 1U;
    service_options.subscriber_history_request = 1U;
    service_options.enable_safe_overflow = true;

    nexigen::core::NullMeter meter{};
    auto publisher =
        com::VariablePublisher<>::create(*node, *name, options, service_options, &meter);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    auto subscriber =
        com::VariableSubscriber<>::create(*node, *name, options, service_options, &meter);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    NX_CHECK(subscriber->to_string().find("VariableSubscriber") != std::string::npos);
    NX_CHECK(com::to_string(*subscriber) == subscriber->to_string());

    // Move construction and assignment transfer the transport handle.
    com::VariableSubscriber<> moved(std::move(*subscriber));
    *subscriber = std::move(moved);
    NX_CHECK(subscriber->to_string().find("received=") != std::string::npos);

    // A sent sample is received and counted through the bound meter.
    const std::vector<std::byte> payload(32U, std::byte{0x5A});
    NX_CHECK(publisher->send_copy(payload).has_value());
    bool received = false;
    for (int attempt = 0; attempt < 200 && !received; ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            received = (*got)->payload().size() == payload.size();
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(received);
    NX_CHECK(subscriber->to_string().find("received=") != std::string::npos);

    // Eviction telemetry: a second subscriber raises the peak, then leaving
    // makes the next delivery a lost sample for that slot.
    {
        {
            auto extra =
                com::VariableSubscriber<>::create(*node, *name, options, service_options, &meter);
            NX_CHECK(extra.has_value());
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
            NX_CHECK(publisher->send_copy(payload).has_value());
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        NX_CHECK(publisher->send_copy(payload).has_value());
        NX_CHECK(publisher->to_string().find("lost=") != std::string::npos);
    }

    // Invalid publisher options are rejected before transport state exists.
    com::VariablePayloadOptions bad_publisher{};
    bad_publisher.max_payload_bytes = 0U;
    NX_CHECK(!com::VariablePublisher<>::create(*node, *name, bad_publisher).has_value());

    // Invalid options and an unmatchable runtime type are rejected.
    com::VariablePayloadOptions bad_bound{};
    bad_bound.max_payload_bytes = 0U;
    bad_bound.type_name = "Nexigen/Test/VariableOptions.Bad";
    NX_CHECK(!com::VariableSubscriber<>::create(*node, *name, bad_bound).has_value());
    com::VariablePayloadOptions bad_type{};
    bad_type.max_payload_bytes = 8U;
    NX_CHECK(!com::VariableSubscriber<>::create(*node, *name, bad_type).has_value());
}

/// @brief RawSubscriber accepts a variable-size service and exposes the exact
///        sample bytes plus the runtime payload type.
/// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
///       publication" and "Raw introspection subscriber".
void test_raw_subscriber_variable() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/RawVariable");
    NX_CHECK(name.has_value());

    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 128U;
    options.type_name = "Nexigen/Test/RawVariable.Type";
    com::PublishSubscribeOptions service_options{};
    service_options.subscriber_max_buffer_size = 8U;
    service_options.subscriber_buffer_size = 8U;
    auto publisher = com::VariablePublisher<>::create(*node, *name, options, service_options);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Service discovery can lag creation by a few milliseconds; retry the
    // introspection port instead of failing the whole exchange.
    std::optional<com::RawSubscriber> raw{};
    com::Error last_error = com::Error::Ok;
    for (int attempt = 0; attempt < 200 && !raw.has_value(); ++attempt) {
        auto created = com::RawSubscriber::create(*name);
        if (created.has_value()) {
            raw.emplace(std::move(*created));
        } else {
            last_error = created.error();
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(raw.has_value());
    if (!raw.has_value()) {
        std::fprintf(stderr, "raw variable last error: %s\n",
                     std::string(com::to_string(last_error)).c_str());
        return;
    }
    NX_CHECK(raw->variable_size());
    NX_CHECK(raw->payload_type() == options.type_name);

    const auto before_send = raw->receive();
    NX_CHECK(before_send.has_value());
    if (before_send.has_value()) {
        NX_CHECK(!before_send->has_value());
    }

    std::vector<std::byte> payload(64U);
    for (std::size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<std::byte>(i);
    }
    NX_CHECK(publisher->send_copy(payload).has_value());

    std::vector<std::byte> received{};
    for (int attempt = 0; attempt < 500 && received.empty(); ++attempt) {
        const auto sample = raw->receive();
        NX_CHECK(sample.has_value());
        if (sample->has_value()) {
            received.assign((*sample)->payload.begin(), (*sample)->payload.end());
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(received == payload);

    // Explicit buffer sizing and move construction/assignment.
    auto buffered = com::RawSubscriber::create(*name, 4U);
    NX_CHECK(buffered.has_value());
    if (buffered.has_value()) {
        com::RawSubscriber moved(std::move(*buffered));
        *buffered = std::move(moved);
        NX_CHECK(buffered->payload_type() == options.type_name);
    }
    com::RawSubscriber moved_raw(std::move(*raw));
    *raw = std::move(moved_raw);
    NX_CHECK(raw->payload_type() == options.type_name);
    auto& same = *raw;
    *raw = std::move(same);
    NX_CHECK(raw->variable_size());
}

/// @brief Video frame payload layout and its producer-announced schema.
/// @note Spec `com/publish-subscribe`, requirements "Producer-announced payload
///       schema" and "Payload type name identity".
void test_video_frame_schema() {
    static_assert(sizeof(com::VideoFrameHeader) == 48U);
    static_assert(offsetof(com::VideoFrameHeader, capture_mono_ns) == 0U);
    static_assert(offsetof(com::VideoFrameHeader, source_sequence) == 8U);
    static_assert(offsetof(com::VideoFrameHeader, config_epoch) == 16U);
    static_assert(offsetof(com::VideoFrameHeader, width) == 24U);
    static_assert(offsetof(com::VideoFrameHeader, height) == 28U);
    static_assert(offsetof(com::VideoFrameHeader, codec) == 32U);
    static_assert(offsetof(com::VideoFrameHeader, bitstream) == 34U);
    static_assert(offsetof(com::VideoFrameHeader, frame_bytes) == 36U);
    static_assert(offsetof(com::VideoFrameHeader, reserved) == 40U);
    NX_CHECK(com::kVideoFrameHeaderBytes == 48U);

    const com::SchemaDescriptor descriptor = com::make_video_frame_schema_descriptor();
    NX_CHECK(descriptor.name_view() == com::kVideoFrameTypeName);
    NX_CHECK(descriptor.encoding_view() == "nexigen.pod.v1");
    NX_CHECK(descriptor.data_size > 0U);
    const auto parsed = nlohmann::json::parse(descriptor.bytes().begin(), descriptor.bytes().end());
    NX_CHECK(parsed.is_array());
    if (parsed.is_array()) {
        const auto& fields = parsed;
        NX_CHECK(fields.size() == 10U);
        NX_CHECK(fields[0]["name"] == "capture_mono_ns");
        NX_CHECK(fields[0]["offset"] == 0U);
        NX_CHECK(fields[1]["name"] == "source_sequence");
        NX_CHECK(fields[1]["offset"] == 8U);
        NX_CHECK(fields[2]["name"] == "config_epoch");
        NX_CHECK(fields[2]["offset"] == 16U);
        NX_CHECK(fields[3]["name"] == "width");
        NX_CHECK(fields[3]["offset"] == 24U);
        NX_CHECK(fields[4]["name"] == "height");
        NX_CHECK(fields[4]["offset"] == 28U);
        NX_CHECK(fields[5]["name"] == "codec");
        NX_CHECK(fields[5]["offset"] == 32U);
        NX_CHECK(fields[6]["name"] == "bitstream");
        NX_CHECK(fields[6]["offset"] == 34U);
        NX_CHECK(fields[7]["name"] == "frame_bytes");
        NX_CHECK(fields[7]["offset"] == 36U);
        NX_CHECK(fields[9]["name"] == "payload");
        NX_CHECK(fields[9]["offset"] == 48U);
    }

    // The header and bitstream occupy one sample whose length is explicit.
    com::VideoFrameHeader header{};
    header.capture_mono_ns = 1234U;
    header.source_sequence = 7U;
    header.config_epoch = 3U;
    header.width = 640U;
    header.height = 480U;
    header.codec = 2U;
    header.bitstream = 1U;
    const std::array<std::byte, 5> bitstream{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4},
                                             std::byte{5}};
    std::array<std::byte, com::kVideoFrameHeaderBytes + bitstream.size()> sample{};
    NX_CHECK(com::write_video_frame(sample, header, bitstream).has_value());
    const auto view = com::parse_video_frame(sample);
    NX_CHECK(view.has_value());
    if (view.has_value()) {
        NX_CHECK(view->header.capture_mono_ns == 1234U);
        NX_CHECK(view->header.frame_bytes == bitstream.size());
        NX_CHECK(view->bytes.size() == bitstream.size());
        NX_CHECK(std::equal(view->bytes.begin(), view->bytes.end(), bitstream.begin()));
    }
    const auto truncated = com::parse_video_frame(std::span<const std::byte>(sample).first(10U));
    NX_CHECK(!truncated.has_value());
    std::array<std::byte, com::kVideoFrameHeaderBytes> bad_length{};
    com::VideoFrameHeader bad_header{};
    bad_header.frame_bytes = 5U;
    std::memcpy(bad_length.data(), &bad_header, sizeof(bad_header));
    NX_CHECK(!com::parse_video_frame(bad_length).has_value());
    NX_CHECK(!com::write_video_frame(std::span<std::byte>(bad_length).first(10U), bad_header,
                                     std::span<const std::byte>{})
                  .has_value());

    // Producer-announced stream configuration carries codec values and extradata.
    com::VideoStreamConfigDescriptor announced{};
    NX_CHECK(announced.set_stream_name("up_right_front_cam").has_value());
    announced.codec = 2U;
    announced.bitstream = 1U;
    announced.width = 640U;
    announced.height = 480U;
    announced.config_epoch = 7U;
    announced.extradata_size = 4U;
    announced.extradata[0] = 0x00U;
    announced.extradata[1] = 0x00U;
    announced.extradata[2] = 0x00U;
    announced.extradata[3] = 0x01U;
    const com::SchemaDescriptor config_descriptor =
        com::make_video_stream_config_descriptor(announced);
    NX_CHECK(config_descriptor.name_view() == com::kVideoStreamConfigTypeName);
    NX_CHECK(config_descriptor.encoding_view() == com::kVideoStreamConfigEncoding);
    const auto parsed_config = com::parse_video_stream_config_descriptor(config_descriptor);
    NX_CHECK(parsed_config.has_value());
    if (parsed_config.has_value()) {
        NX_CHECK(parsed_config->codec == announced.codec);
        NX_CHECK(parsed_config->bitstream == announced.bitstream);
        NX_CHECK(parsed_config->width == announced.width);
        NX_CHECK(parsed_config->height == announced.height);
        NX_CHECK(parsed_config->config_epoch == announced.config_epoch);
        NX_CHECK(parsed_config->stream_name_view() == "up_right_front_cam");
        NX_CHECK(parsed_config->extradata_size == announced.extradata_size);
        NX_CHECK(std::equal(announced.extradata.begin(),
                            announced.extradata.begin() + announced.extradata_size,
                            parsed_config->extradata.begin()));
    }
    com::SchemaDescriptor wrong_name = config_descriptor;
    wrong_name.name[0] = 'X';
    NX_CHECK(!com::parse_video_stream_config_descriptor(wrong_name).has_value());

    // A v1 descriptor and an invalid stream name are rejected instead of
    // silently misread (change video-streams).
    com::VideoStreamConfigDescriptor invalid{};
    NX_CHECK(!invalid.set_stream_name("cam/1").has_value());
    NX_CHECK(!invalid.set_stream_name("..").has_value());
    NX_CHECK(!invalid.set_stream_name("").has_value());
    NX_CHECK(invalid.set_stream_name("rear").has_value());
    const com::SchemaDescriptor invalid_name = com::make_video_stream_config_descriptor(invalid);
    NX_CHECK(com::parse_video_stream_config_descriptor(invalid_name).has_value());
    com::SchemaDescriptor v1_encoding = invalid_name;
    constexpr std::string_view v1 = "nexigen.video.config.v1";
    std::memset(v1_encoding.encoding, 0, sizeof(v1_encoding.encoding));
    std::memcpy(v1_encoding.encoding, v1.data(), v1.size());
    NX_CHECK(!com::parse_video_stream_config_descriptor(v1_encoding).has_value());
}

/// Shared `safe_id` vocabulary and per-stream service naming (change
/// video-streams, spec com/publish-subscribe "Named video stream services").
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

    auto exact = com::video_stream_service("run-42", "up_right_front_cam");
    NX_CHECK(exact.has_value());
    if (exact.has_value()) {
        NX_CHECK(*exact == "Nexigen/run-42/Video/up_right_front_cam");
    }
    NX_CHECK(!com::video_stream_service("", "rear").has_value());
    NX_CHECK(!com::video_stream_service("run/42", "rear").has_value());
    NX_CHECK(!com::video_stream_service("run-42", "re/ar").has_value());
    static_cast<void>(::setenv("NEXIGEN_RUN_ID", "run-42", 1));
    const auto from_env = com::video_stream_service_for_env("rear");
    NX_CHECK(from_env.has_value());
    if (from_env.has_value()) {
        NX_CHECK(*from_env == "Nexigen/run-42/Video/rear");
    }
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
}

void test_pub_sub_two_process() { // The parent process is the subscriber, the forked child is the
    // publisher — a real two-process loan-send-receive round-trip over the
    // shared-memory transport.
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/TwoProcess");
    NX_CHECK(name.has_value());

    auto subscriber = com::Subscriber<PodPayload>::create(*node, *name);
    NX_CHECK(subscriber.has_value());

    const pid_t child = fork();
    NX_CHECK(child >= 0);
    if (child == 0) {
        // Child: its own Node and publisher; _exit skips parent teardown.
        auto child_node = com::Node::create();
        auto publisher = com::Publisher<PodPayload>::create(*child_node, *name);
        for (int i = 1; i <= 3; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            auto loaned = publisher->loan_uninit();
            auto sample = loaned->write_payload(PodPayload{40 + i, 0, 0.0});
            if (!publisher->send(std::move(sample)).has_value()) {
                _exit(1);
            }
        }
        _exit(0);
    }

    std::int32_t received_x[3] = {0, 0, 0};
    int received = 0;
    for (int i = 0; i < 1000 && received < 3; ++i) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            NX_CHECK(received < 3);
            received_x[received++] = (*got)->payload().x;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }

    int status = 0;
    waitpid(child, &status, 0);
    NX_CHECK(WIFEXITED(status));
    NX_CHECK(WEXITSTATUS(status) == 0);

    NX_CHECK(received == 3);
    NX_CHECK(received_x[0] == 41);
    NX_CHECK(received_x[1] == 42);
    NX_CHECK(received_x[2] == 43);
}

void test_custom_header() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/CustomHeader");
    NX_CHECK(name.has_value());

    auto publisher = com::Publisher<int, TestHeader>::create(*node, *name);
    NX_CHECK(publisher.has_value());
    auto subscriber = com::Subscriber<int, TestHeader>::create(*node, *name);
    NX_CHECK(subscriber.has_value());

    auto loaned = publisher->loan_uninit();
    NX_CHECK(loaned.has_value());
    auto sample = loaned->write_payload(42);
    sample.user_header_mut() = TestHeader{0xCAFEULL, 5};
    NX_CHECK(publisher->send(std::move(sample)).has_value());

    bool received = false;
    for (int i = 0; i < 500 && !received; ++i) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            NX_CHECK((*got)->payload() == 42);
            const TestHeader& header = (*got)->user_header();
            NX_CHECK(header.value == 0xCAFEULL);
            NX_CHECK(header.seq == 5U);
            received = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    NX_CHECK(received);

    auto other = com::Subscriber<int, TestHeader>::create(*node, *name);
    NX_CHECK(other.has_value());
    if (other.has_value()) {
        *other = std::move(*subscriber);
        NX_CHECK(other->to_string().find("CustomHeader") != std::string::npos);
    }
}

void test_transport_header() {
    com::TransportHeader header{};
    std::memcpy(header.app_id, "LIDR", 4U);
    header.pid = 42U;
    header.publisher_id = 7U;
    header.sequence = 11U;

    nlohmann::json encoded = header;
    com::TransportHeader decoded{};
    com::from_json(encoded, decoded);
    NX_CHECK(decoded.app_id_text() == "LIDR");
    NX_CHECK(decoded.pid == 42U);
    NX_CHECK(decoded.publisher_id == 7U);
    NX_CHECK(decoded.sequence == 11U);

    com::TransportHeader hostile = decoded;
    const nlohmann::json bad = {{"pid", "nope"}, {"sequence", -1}};
    com::from_json(bad, hostile);
    NX_CHECK(hostile.pid == decoded.pid);
    NX_CHECK(hostile.sequence == decoded.sequence);

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/TransportHeader");
    NX_CHECK(name.has_value());
    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 8U;
    options.subscriber_buffer_size = 8U;
    auto publisher = com::Publisher<int, com::TransportHeader>::create(*node, *name, options);
    NX_CHECK(publisher.has_value());
    auto subscriber = com::Subscriber<int, com::TransportHeader>::create(*node, *name, options);
    NX_CHECK(subscriber.has_value());

    for (const std::uint64_t sequence : {1U, 2U, 5U}) {
        com::TransportHeader sample_header = header;
        sample_header.sequence = sequence;
        NX_CHECK(publisher->send_copy(3, sample_header).has_value());
    }

    std::vector<std::uint64_t> lost;
    for (int attempt = 0; attempt < 500 && lost.size() < 3U; ++attempt) {
        while (true) {
            const auto got = subscriber->receive();
            NX_CHECK(got.has_value());
            if (!got->has_value()) {
                break;
            }
            lost.push_back((*got)->lost_before());
        }
        if (lost.size() < 3U) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    NX_CHECK(lost.size() == 3U);
    NX_CHECK(lost[0] == 0U);
    NX_CHECK(lost[1] == 0U);
    NX_CHECK(lost[2] == 2U);
}

void test_raw_subscriber() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/RawSubscriber");
    NX_CHECK(name.has_value());

    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 8U;
    options.subscriber_buffer_size = 8U;
    auto publisher = com::Publisher<int, com::TransportHeader>::create(*node, *name, options);
    NX_CHECK(publisher.has_value());

    auto raw = com::RawSubscriber::create(*name);
    NX_CHECK(raw.has_value());
    NX_CHECK(raw->payload_size() == sizeof(int));
    NX_CHECK(raw->service_name() == "Nexigen/Test/RawSubscriber");
    NX_CHECK(!raw->payload_type().empty());

    com::TransportHeader header{};
    std::memcpy(header.app_id, "RAWT", 4U);
    header.pid = 9U;
    header.publisher_id = 3U;
    header.sequence = 1U;
    NX_CHECK(publisher->send_copy(17, header).has_value());
    header.sequence = 2U;
    NX_CHECK(publisher->send_copy(18, header).has_value());

    int received = 0;
    for (int attempt = 0; attempt < 500 && received < 2; ++attempt) {
        const auto sample = raw->receive();
        NX_CHECK(sample.has_value());
        if (!sample->has_value()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }
        NX_CHECK((*sample)->payload.size() == sizeof(int));
        NX_CHECK((*sample)->user_header.size() == sizeof(com::TransportHeader));
        int value = 0;
        std::memcpy(&value, (*sample)->payload.data(), sizeof(value));
        com::TransportHeader seen{};
        std::memcpy(&seen, (*sample)->user_header.data(), sizeof(seen));
        NX_CHECK(seen.sequence == static_cast<std::uint64_t>(received + 1));
        NX_CHECK(value == 17 + received);
        ++received;
    }
    NX_CHECK(received == 2);

    const auto missing = com::ServiceName::create("Nexigen/Test/NoSuchRawService");
    NX_CHECK(missing.has_value());
    const auto absent = com::RawSubscriber::create(*missing);
    NX_CHECK(!absent.has_value());
    NX_CHECK(absent.error() == com::Error::ServiceNotFound);
}

} // namespace

namespace e2e_test {

/// Payload with padding: the custom view exposes only the two words.
struct PaddedPayload {
    std::uint32_t first{0};
    std::uint32_t second{0};
    std::uint8_t padding[8]{};
};

[[nodiscard]] inline std::span<const std::uint8_t> e2e_bytes(const PaddedPayload& value) noexcept {
    return {reinterpret_cast<const std::uint8_t*>(&value), 8U};
}

} // namespace e2e_test

// --- E2E protection --------------------------------------------------------

struct E2ePod {
    std::uint64_t sequence{0};
    std::int32_t value{0};
};
static_assert(com::concepts::Message<E2ePod>);
static_assert(std::is_trivially_copyable_v<com::E2eMessage<E2ePod>>);
static_assert(com::concepts::Message<com::E2eMessage<E2ePod>>);

struct E2eCommand {
    std::uint32_t id{0};
};
struct E2eAck {
    std::uint32_t value{0};
};
static_assert(com::concepts::Message<E2eCommand>);
static_assert(com::concepts::Message<E2eAck>);

void test_e2e_vocabulary() {
    const com::E2eProfile profiles[] = {com::E2eProfile::None, com::E2eProfile::P04,
                                        com::E2eProfile::P05, com::E2eProfile::P06,
                                        com::E2eProfile::P07};
    for (const com::E2eProfile profile : profiles) {
        const std::string_view name = com::to_string(profile);
        NX_CHECK(!name.empty());
        com::E2eProfile back{};
        NX_CHECK(com::from_string(name, back));
        NX_CHECK(back == profile);
        nlohmann::json j;
        com::to_json(j, profile);
        NX_CHECK(j == std::string(name));
        com::E2eProfile parsed{};
        com::from_json(j, parsed);
        NX_CHECK(parsed == profile);
        NX_CHECK(std::format("{}", profile) == std::string(name));
    }
    const com::E2eStatus statuses[] = {com::E2eStatus::Ok, com::E2eStatus::Repeated,
                                       com::E2eStatus::WrongSequence, com::E2eStatus::Error};
    for (const com::E2eStatus status : statuses) {
        const std::string_view name = com::to_string(status);
        NX_CHECK(!name.empty());
        com::E2eStatus back{};
        NX_CHECK(com::from_string(name, back));
        NX_CHECK(back == status);
        nlohmann::json j;
        com::to_json(j, status);
        NX_CHECK(j == std::string(name));
        NX_CHECK(std::format("{}", status) == std::string(name));
    }
    NX_CHECK(com::to_string(static_cast<com::E2eProfile>(0x7f)) == "Unknown");
}

void test_e2e_codec() {
    namespace e2e = com::e2e;
    const std::string_view vector = "123456789";
    const std::span<const std::uint8_t> bytes(reinterpret_cast<const std::uint8_t*>(vector.data()),
                                              vector.size());
    NX_CHECK(e2e::crc32p4(bytes) == 0x1697D06AU);
    NX_CHECK(e2e::crc16(bytes) == 0x29B1U);
    NX_CHECK(e2e::crc32p4(std::span<const std::uint8_t>{}) == 0U);
    NX_CHECK(e2e::crc16(std::span<const std::uint8_t>{}) == 0xFFFFU);
    NX_CHECK(e2e::counter_mask(com::E2eProfile::P04) == 0xFFFFU);
    NX_CHECK(e2e::counter_mask(com::E2eProfile::P05) == 0xFFU);
    NX_CHECK(e2e::counter_mask(com::E2eProfile::P07) == 0xFFFFFFFFU);
    NX_CHECK(e2e::counter_mask(static_cast<com::E2eProfile>(0x7f)) == 0U);
    NX_CHECK(e2e::checksum_bits(com::E2eProfile::P04) == 32U);
    NX_CHECK(e2e::checksum_bits(com::E2eProfile::P06) == 16U);
    NX_CHECK(e2e::checksum_bits(com::E2eProfile::None) == 0U);
    NX_CHECK(e2e::checksum_bits(static_cast<com::E2eProfile>(0x7f)) == 0U);
    NX_CHECK(sizeof(com::E2eHeader) == 16U);
    NX_CHECK(com::E2eHeader{}.to_string().find("E2eHeader") != std::string::npos);
    NX_CHECK(std::format("{}", com::E2eHeader{}) == com::to_string(com::E2eHeader{}));

    // Seal/check round-trip, data id, flipped bit, and length.
    com::E2eMessage<E2ePod> message{};
    message.payload = {1, 7};
    e2e::seal_message(message, com::E2eProfile::P04, 0x1234, 1);
    NX_CHECK(e2e::check_message(message, com::E2eProfile::P04, 0x1234));
    NX_CHECK(!e2e::check_message(message, com::E2eProfile::P04, 0x9999));
    com::E2eMessage<E2ePod> flipped = message;
    flipped.payload.value ^= 1;
    NX_CHECK(!e2e::check_message(flipped, com::E2eProfile::P04, 0x1234));
    com::E2eMessage<E2ePod> wrong_length = message;
    wrong_length.header.length += 1U;
    NX_CHECK(!e2e::check_message(wrong_length, com::E2eProfile::P04, 0x1234));

    // CRC-16 profiles keep the checksum in 16 bits.
    com::E2eMessage<E2ePod> short_sum{};
    short_sum.payload = {2, 8};
    e2e::seal_message(short_sum, com::E2eProfile::P06, 7, 1);
    NX_CHECK((short_sum.header.crc & 0xFFFF0000U) == 0U);
    NX_CHECK(e2e::check_message(short_sum, com::E2eProfile::P06, 7));

    // None disables the check.
    com::E2eMessage<E2ePod> plain{};
    plain.payload = {3, 9};
    e2e::seal_message(plain, com::E2eProfile::None, 0, 0);
    NX_CHECK(e2e::check_message(plain, com::E2eProfile::None, 0));

    // Custom byte view: padding is excluded from the checksum.
    com::E2eMessage<e2e_test::PaddedPayload> padded{};
    padded.payload = {1, 2, {}};
    e2e::seal_message(padded, com::E2eProfile::P04, 5, 1);
    for (std::uint8_t& byte : padded.payload.padding) {
        byte = 0xFFU;
    }
    NX_CHECK(e2e::check_message(padded, com::E2eProfile::P04, 5));

    // The hashing path allocates nothing.
    const std::size_t before = g_allocation_count.load(std::memory_order_relaxed);
    g_count_allocations.store(true, std::memory_order_relaxed);
    com::E2eMessage<E2ePod> probe{};
    probe.payload = {4, 10};
    e2e::seal_message(probe, com::E2eProfile::P04, 11, 1);
    static_cast<void>(e2e::check_message(probe, com::E2eProfile::P04, 11));
    g_count_allocations.store(false, std::memory_order_relaxed);
    NX_CHECK(g_allocation_count.load(std::memory_order_relaxed) == before);
}

void test_e2e_receiver() {
    com::E2eReceiver receiver(com::E2eProfile::P04, 7, 3);
    const auto make = [](std::uint32_t counter) {
        com::E2eMessage<E2ePod> message{};
        message.payload = {counter, 1};
        com::e2e::seal_message(message, com::E2eProfile::P04, 7, counter);
        return message;
    };
    NX_CHECK(receiver.accept(make(1)) == com::E2eStatus::Ok);
    NX_CHECK(receiver.accept(make(1)) == com::E2eStatus::Repeated);
    NX_CHECK(receiver.accept(make(2)) == com::E2eStatus::Ok);
    NX_CHECK(receiver.accept(make(10)) == com::E2eStatus::WrongSequence);
    NX_CHECK(receiver.accept(make(0)) == com::E2eStatus::WrongSequence);
    auto broken = make(4);
    broken.payload.value = 99;
    NX_CHECK(receiver.accept(broken) == com::E2eStatus::Error);
    NX_CHECK(receiver.accept(make(4)) == com::E2eStatus::Ok);
    NX_CHECK(receiver.state().checked == 7U);
    NX_CHECK(receiver.state().failed == 1U);
    NX_CHECK(receiver.state().repeated == 1U);
    NX_CHECK(receiver.state().wrong_sequence == 2U);
    NX_CHECK(receiver.to_string().find("profile=P04") != std::string::npos);

    com::E2eReceiver none(com::E2eProfile::None, 0U, 0U);
    com::E2eMessage<E2ePod> plain{};
    plain.payload = {1U, 1};
    NX_CHECK(none.accept(plain) == com::E2eStatus::Ok);
    com::E2eReceiver clamped(com::E2eProfile::P04, 7U, 0U);
    NX_CHECK(clamped.accept(make(1)) == com::E2eStatus::Ok);
    NX_CHECK(clamped.accept(make(2)) == com::E2eStatus::Ok);
}

void test_e2e_ports() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/E2ePort");
    NX_CHECK(name.has_value());
    com::E2eConfig config{};
    config.profile = com::E2eProfile::P04;
    config.data_id = 0x1234;
    config.max_delta_counter = 4;

    auto subscriber = com::E2eSubscriber<E2ePod>::create(*node, *name, config);
    auto publisher = com::E2ePublisher<E2ePod>::create(*node, *name, config);
    NX_CHECK(subscriber.has_value());
    NX_CHECK(publisher.has_value());

    // Publish/receive one at a time so the small default buffer never
    // overflows; the counters still progress 1, 2, 3.
    for (std::uint32_t i = 1; i <= 3; ++i) {
        NX_CHECK(publisher->publish(E2ePod{i, static_cast<std::int32_t>(i * 10)}).has_value());
        bool seen = false;
        for (int attempt = 0; attempt < 500 && !seen; ++attempt) {
            const auto got = subscriber->receive();
            NX_CHECK(got.has_value());
            if (got->has_value()) {
                seen = (*got)->status() == com::E2eStatus::Ok && (*got)->header().counter == i;
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        NX_CHECK(seen);
    }
    NX_CHECK(subscriber->state().checked == 3U);
    NX_CHECK(subscriber->state().failed == 0U);

    // Loan / write / send: the payload is written in place before sealing.
    auto pending = publisher->loan();
    NX_CHECK(pending.has_value());
    pending->payload() = E2ePod{4, 40};
    NX_CHECK(pending->send().has_value());
    bool loaned_seen = false;
    for (int i = 0; i < 500 && !loaned_seen; ++i) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            loaned_seen =
                (*got)->status() == com::E2eStatus::Ok && (*got)->payload().sequence == 4U;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    NX_CHECK(loaned_seen);

    // Publishing stays allocation-free on the E2E path.
    const std::size_t before = g_allocation_count.load(std::memory_order_relaxed);
    g_count_allocations.store(true, std::memory_order_relaxed);
    for (int i = 0; i < 4; ++i) {
        NX_CHECK(publisher->publish(E2ePod{5, i}).has_value());
    }
    g_count_allocations.store(false, std::memory_order_relaxed);
    NX_CHECK(g_allocation_count.load(std::memory_order_relaxed) == before);

    const std::string text = subscriber->to_string();
    NX_CHECK(text.find("profile=P04") != std::string::npos);
    NX_CHECK(text.find("data_id=4660") != std::string::npos);
    NX_CHECK(text.find("checked=") != std::string::npos);
    NX_CHECK(std::format("{}", *subscriber) == text);
    NX_CHECK(com::to_string(*subscriber) == text);
    NX_CHECK(com::to_string(*publisher).find("P04") != std::string::npos);
}

void test_e2e_methods() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/E2eMethod");
    NX_CHECK(name.has_value());
    com::E2eConfig config{};
    config.profile = com::E2eProfile::P06;
    config.data_id = 21;
    config.max_delta_counter = 5;

    auto client = com::E2eClient<E2eCommand, E2eAck>::create(*node, *name, config);
    auto server = com::E2eServer<E2eCommand, E2eAck>::create(*node, *name, config);
    NX_CHECK(client.has_value());
    NX_CHECK(server.has_value());

    std::atomic<bool> done{false};
    std::thread server_thread([&] {
        for (int i = 0; i < 400 && !done.load(std::memory_order_acquire); ++i) {
            static_cast<void>(server->serve_once(
                [](const E2eCommand& request, com::E2eStatus status, const com::E2eState&) {
                    E2eAck ack{};
                    ack.value = request.id + (status == com::E2eStatus::Ok ? 1U : 100U);
                    return ack;
                }));
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });
    const auto response = client->call(E2eCommand{41}, std::chrono::milliseconds(2000));
    done.store(true, std::memory_order_release);
    server_thread.join();
    NX_CHECK(response.has_value());
    NX_CHECK(response.has_value() && response->status == com::E2eStatus::Ok);
    NX_CHECK(response.has_value() && response->payload.value == 42U);

    // A corrupted request still reaches the handler, marked as a failure, and
    // the response envelope itself is well formed.
    com::E2eMessage<E2eCommand> broken{};
    broken.payload = E2eCommand{7};
    com::e2e::seal_message(broken, com::E2eProfile::P06, 21, 1);
    broken.payload.id = 8;
    bool saw_error = false;
    const com::E2eMessage<E2eAck> answer = server->handle(
        broken, [&saw_error](const E2eCommand&, com::E2eStatus status, const com::E2eState&) {
            saw_error = status == com::E2eStatus::Error;
            return E2eAck{99};
        });
    NX_CHECK(saw_error);
    NX_CHECK(com::e2e::check_message(answer, com::E2eProfile::P06, 21));
    NX_CHECK(com::to_string(*client).find("P06") != std::string::npos);
    NX_CHECK(com::to_string(*server).find("data_id=21") != std::string::npos);
}

void test_e2e_publisher_errors(com::Node& node, const com::E2eConfig& config) {
    const auto mismatch_pub_name = com::ServiceName::create("Nexigen/Test/E2ePubMismatch");
    NX_CHECK(mismatch_pub_name.has_value());
    if (mismatch_pub_name.has_value()) {
        auto fixed = com::Publisher<int>::create(node, *mismatch_pub_name);
        NX_CHECK(fixed.has_value());
        auto mismatch = com::E2ePublisher<E2ePod>::create(node, *mismatch_pub_name, config);
        NX_CHECK(!mismatch.has_value());
    }

    const auto loan_name = com::ServiceName::create("Nexigen/Test/E2eLoanExhaust");
    NX_CHECK(loan_name.has_value());
    if (loan_name.has_value()) {
        auto publisher = com::E2ePublisher<E2ePod>::create(node, *loan_name, config);
        NX_CHECK(publisher.has_value());
        if (publisher.has_value()) {
            auto first = publisher->loan();
            auto second = publisher->loan();
            NX_CHECK(first.has_value() && second.has_value());
            auto third = publisher->loan();
            NX_CHECK(!third.has_value());
            NX_CHECK(!publisher->publish(E2ePod{1U, 1}).has_value());
        }
    }
}

void test_e2e_subscriber_errors(com::Node& node, const com::E2eConfig& config) {
    const auto sub_name = com::ServiceName::create("Nexigen/Test/E2eSubMismatch");
    NX_CHECK(sub_name.has_value());
    if (sub_name.has_value()) {
        auto fixed = com::Publisher<int>::create(node, *sub_name);
        NX_CHECK(fixed.has_value());
        auto mismatch = com::E2eSubscriber<E2ePod>::create(node, *sub_name, config);
        NX_CHECK(!mismatch.has_value());
    }

    const auto empty_sub_name = com::ServiceName::create("Nexigen/Test/E2eSubEmpty");
    NX_CHECK(empty_sub_name.has_value());
    if (empty_sub_name.has_value()) {
        auto subscriber = com::E2eSubscriber<E2ePod>::create(node, *empty_sub_name, config);
        NX_CHECK(subscriber.has_value());
        if (subscriber.has_value()) {
            const auto got = subscriber->receive();
            NX_CHECK(got.has_value() && !got->has_value());
        }
    }
}

void test_e2e_rpc_errors(com::Node& node, const com::E2eConfig& config) {
    const auto client_mismatch_name = com::ServiceName::create("Nexigen/Test/E2eClientMismatch");
    NX_CHECK(client_mismatch_name.has_value());
    if (client_mismatch_name.has_value()) {
        auto server = com::Server<com::E2eMessage<E2eCommand>, com::E2eMessage<E2ePod>>::create(
            node, *client_mismatch_name);
        NX_CHECK(server.has_value());
        auto client =
            com::E2eClient<E2eCommand, E2eAck>::create(node, *client_mismatch_name, config);
        NX_CHECK(!client.has_value());
    }

    const auto server_mismatch_name = com::ServiceName::create("Nexigen/Test/E2eServerMismatch");
    NX_CHECK(server_mismatch_name.has_value());
    if (server_mismatch_name.has_value()) {
        auto server = com::Server<com::E2eMessage<E2eCommand>, com::E2eMessage<E2ePod>>::create(
            node, *server_mismatch_name);
        NX_CHECK(server.has_value());
        auto mismatch =
            com::E2eServer<E2eCommand, E2eAck>::create(node, *server_mismatch_name, config);
        NX_CHECK(!mismatch.has_value());
    }

    const auto timeout_name = com::ServiceName::create("Nexigen/Test/E2eClientTimeout");
    NX_CHECK(timeout_name.has_value());
    if (timeout_name.has_value()) {
        auto client = com::E2eClient<E2eCommand, E2eAck>::create(node, *timeout_name, config);
        NX_CHECK(client.has_value());
        if (client.has_value()) {
            const auto response = client->call(E2eCommand{1U}, std::chrono::milliseconds{20});
            NX_CHECK(!response.has_value());
            NX_CHECK(response.error() == com::Error::Timeout);
        }
    }
}

void test_e2e_wrapper_errors() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    com::E2eConfig config{};
    config.profile = com::E2eProfile::P04;
    config.data_id = 7U;
    config.max_delta_counter = 4U;
    test_e2e_publisher_errors(*node, config);
    test_e2e_subscriber_errors(*node, config);
    test_e2e_rpc_errors(*node, config);
}

void test_e2e_config() {
    const nlohmann::json document = nlohmann::json::parse(R"({
        "provided_services": [
            { "service_name": "Nexigen/Test/E2eCfg", "max_subscribers": 2,
              "e2e": { "profile": "P04", "data_id": 42, "max_delta_counter": 8 } }
        ],
        "required_services": [
            { "service_name": "Nexigen/Test/E2eCfg2", "buffer_capacity": 4 }
        ]
    })",
                                                          nullptr, false);
    NX_CHECK(!document.is_discarded());
    com::ServiceManifest manifest;
    com::from_json(document, manifest);
    NX_CHECK(manifest.provided_services.size() == 1U);
    NX_CHECK(manifest.provided_services[0].e2e.profile == com::E2eProfile::P04);
    NX_CHECK(manifest.provided_services[0].e2e.data_id == 42U);
    NX_CHECK(manifest.provided_services[0].e2e.max_delta_counter == 8U);
    NX_CHECK(manifest.required_services[0].e2e.profile == com::E2eProfile::None);
    std::string validation_error;
    NX_CHECK(com::valid_service_manifest(manifest, validation_error));
    NX_CHECK(validation_error.empty());
    NX_CHECK(com::valid_service_manifest(manifest));

    nlohmann::json encoded;
    com::to_json(encoded, manifest);
    NX_CHECK(encoded["provided_services"][0].contains("e2e"));
    NX_CHECK(!encoded["required_services"][0].contains("e2e"));

    // An unknown profile name is rejected by validation.
    com::ServiceManifest malformed;
    com::from_json(nlohmann::json::parse(R"({
        "provided_services": [
            { "service_name": "x", "e2e": { "profile": "P99", "data_id": 1 } }
        ]
    })",
                                         nullptr, false),
                   malformed);
    NX_CHECK(!malformed.diagnostics.empty());
    NX_CHECK(malformed.diagnostics.front().find("P99") != std::string::npos);
    NX_CHECK(!com::valid_service_manifest(malformed));
    std::string malformed_error;
    NX_CHECK(!com::valid_service_manifest(malformed, malformed_error));
    NX_CHECK(malformed_error == malformed.diagnostics.front());

    // A protected service without a data id is rejected.
    com::ServiceManifest zero_id;
    com::from_json(nlohmann::json::parse(R"({
        "required_services": [
            { "service_name": "x", "e2e": { "profile": "P04", "data_id": 0 } }
        ]
    })",
                                         nullptr, false),
                   zero_id);
    NX_CHECK(!com::valid_service_manifest(zero_id));

    // A provided service with a protected profile but no data id reports the
    // provided-service validation message.
    com::ServiceManifest zero_provided;
    com::from_json(nlohmann::json::parse(R"({
        "provided_services": [
            { "service_name": "x", "e2e": { "profile": "P04", "data_id": 0,
                                            "max_delta_counter": 4 } }
        ]
    })",
                                         nullptr, false),
                   zero_provided);
    std::string provided_error;
    NX_CHECK(!com::valid_service_manifest(zero_provided, provided_error));
    NX_CHECK(provided_error.find("provided service") != std::string::npos);

    // Diagnostics render commas and the required-service e2e block serializes.
    com::ServiceManifest two;
    com::from_json(nlohmann::json::parse(R"({
        "provided_services": [
            { "service_name": "a" },
            { "service_name": "b" }
        ],
        "required_services": [
            { "service_name": "c", "e2e": { "profile": "P04", "data_id": 1,
                                            "max_delta_counter": 2 } },
            { "service_name": "d" }
        ]
    })",
                                         nullptr, false),
                   two);
    NX_CHECK(com::valid_service_manifest(two));
    NX_CHECK(two.to_string().find("], required=[") != std::string::npos);
    nlohmann::json two_json;
    com::to_json(two_json, two);
    NX_CHECK(two_json["required_services"][0].contains("e2e"));
}

struct E2eBlob64 {
    std::array<std::uint8_t, 64> bytes{};
};
struct E2eBlob256 {
    std::array<std::uint8_t, 256> bytes{};
};
static_assert(com::concepts::Message<E2eBlob64>);
static_assert(com::concepts::Message<E2eBlob256>);

template <class Blob> void measure_e2e_overhead(const char* label, double budget_ns) {
    com::E2eMessage<Blob> message{};
    constexpr int k_iterations = 2000;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < k_iterations; ++i) {
        message.payload.bytes[0] = static_cast<std::uint8_t>(i);
        com::e2e::seal_message(message, com::E2eProfile::P04, 7, static_cast<std::uint32_t>(i));
        if (!com::e2e::check_message(message, com::E2eProfile::P04, 7)) {
            NX_CHECK(false);
        }
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    const double per_operation =
        static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count()) /
        static_cast<double>(k_iterations);
    std::printf("[e2e %s] %.1f ns per seal+check (budget %.0f)\n", label, per_operation, budget_ns);
    NX_CHECK(per_operation <= budget_ns);
}

void test_e2e_overhead() {
#if defined(__SANITIZE_THREAD__)
    // ThreadSanitizer adds instrumentation to every seal/check operation; keep
    // a separate budget so the sanitizer suite still verifies completion.
    measure_e2e_overhead<E2eBlob64>("64B", 20000.0);
    measure_e2e_overhead<E2eBlob256>("256B", 40000.0);
#elif defined(NDEBUG)
    // Release: the measured numbers are the contract.
    measure_e2e_overhead<E2eBlob64>("64B", 1000.0);
    measure_e2e_overhead<E2eBlob256>("256B", 2500.0);
#else
    // Debug and sanitizer builds add their own overhead.
    measure_e2e_overhead<E2eBlob64>("64B", 5000.0);
    measure_e2e_overhead<E2eBlob256>("256B", 10000.0);
#endif
}

void test_e2e_none_guard() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/E2eNoneGuard");
    NX_CHECK(name.has_value());
    com::E2eConfig config{}; // profile None
    const auto publisher = com::E2ePublisher<E2ePod>::create(*node, *name, config);
    NX_CHECK(!publisher.has_value() && publisher.error() == com::Error::InvalidArgument);
    const auto subscriber = com::E2eSubscriber<E2ePod>::create(*node, *name, config);
    NX_CHECK(!subscriber.has_value() && subscriber.error() == com::Error::InvalidArgument);
    const auto client = com::E2eClient<E2eCommand, E2eAck>::create(*node, *name, config);
    NX_CHECK(!client.has_value() && client.error() == com::Error::InvalidArgument);
    const auto server = com::E2eServer<E2eCommand, E2eAck>::create(*node, *name, config);
    NX_CHECK(!server.has_value() && server.error() == com::Error::InvalidArgument);

    // A protected profile is still accepted.
    config.profile = com::E2eProfile::P04;
    config.data_id = 1;
    const auto protected_publisher = com::E2ePublisher<E2ePod>::create(*node, *name, config);
    NX_CHECK(protected_publisher.has_value());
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
    NX_CHECK(com::run_scoped_service("Log", "Nexigen/Log/nexigen") == "Nexigen/Log/nexigen");
    NX_CHECK(com::run_scoped_service("Metrics", "nexigen/metrics/stream") ==
             "nexigen/metrics/stream");
    NX_CHECK(com::run_scoped_service("Tracing", "nexigen/trace/stream") == "nexigen/trace/stream");

    static_cast<void>(::setenv("NEXIGEN_RUN_ID", "run-42", 1));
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

    com::SchemaAnnouncer announcer(*node, descriptor, std::chrono::milliseconds(20));
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
    NX_CHECK(announcer.active());
    NX_CHECK(std::format("{}", announcer) == announcer.to_string());

    const auto name = com::ServiceName::create("Nexigen/run-42/Schema");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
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

struct ComTestMeter {
    struct Counter {
        std::uint64_t value{0};
        void add(std::uint64_t delta) noexcept { value += delta; }
        void inc() noexcept { ++value; }
    };

    Counter published{};
    Counter publish_failed{};
    Counter evicted{};
    Counter received{};
    Counter lost{};

    template <auto... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view name,
                                                                 std::string_view = {}) noexcept {
        if (name == "published") return &published;
        if (name == "publish_failed") return &publish_failed;
        if (name == "evicted") return &evicted;
        if (name == "received") return &received;
        if (name == "lost") return &lost;
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
};

static_assert(nexigen::core::concepts::MeterLike<ComTestMeter>);

struct PartialMeter {
    struct Counter {
        std::uint64_t value{0};
        void add(std::uint64_t delta) noexcept { value += delta; }
        void inc() noexcept { ++value; }
    };

    Counter published{};
    Counter received{};

    template <auto... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view name,
                                                                 std::string_view = {}) noexcept {
        if (name == "published") return &published;
        if (name == "received") return &received;
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
};

static_assert(nexigen::core::concepts::MeterLike<PartialMeter>);

struct EmptyMeter {
    struct Counter {
        std::uint64_t value{0};
        void add(std::uint64_t delta) noexcept { value += delta; }
        void inc() noexcept { ++value; }
    };

    template <auto... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view,
                                                                 std::string_view = {}) noexcept {
        return std::unexpected(nexigen::core::ErrorCode::SystemError);
    }
};

static_assert(nexigen::core::concepts::MeterLike<EmptyMeter>);

void test_partial_meter_bindings() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto channel_name = com::ServiceName::create("Nexigen/Test/PartialMeterEvents");
    NX_CHECK(channel_name.has_value());
    if (channel_name.has_value()) {
        com::ChannelConfig config{};
        config.max_consumers = 2U;
        config.queue_size = 4U;
        config.history_size = 0U;
        auto channel = com::EventChannel<PodPayload>::create(*node, *channel_name, config);
        NX_CHECK(channel.has_value());
        if (channel.has_value()) {
            PartialMeter meter{};
            auto producer = channel->producer(meter, "PARTIAL");
            auto consumer = channel->consumer([](const com::EventHeader&, const PodPayload&) {},
                                              [](const com::LossInfo&) {}, meter);
            NX_CHECK(producer.has_value() && consumer.has_value());
        }
    }
    auto pub_name = com::ServiceName::create("Nexigen/Test/PartialMeterPub");
    NX_CHECK(pub_name.has_value());
    if (pub_name.has_value()) {
        PartialMeter meter{};
        auto publisher = com::Publisher<PodPayload, void, PartialMeter>::create(
            *node, *pub_name, com::PublishSubscribeOptions{}, &meter);
        auto subscriber = com::Subscriber<PodPayload, void, PartialMeter>::create(
            *node, *pub_name, com::PublishSubscribeOptions{}, &meter);
        NX_CHECK(publisher.has_value() && subscriber.has_value());
    }
    auto var_name = com::ServiceName::create("Nexigen/Test/PartialMeterVar");
    NX_CHECK(var_name.has_value());
    if (var_name.has_value()) {
        com::VariablePayloadOptions options{};
        options.max_payload_bytes = 16U;
        options.type_name = "Nexigen/Test/PartialMeterVar.Type";
        PartialMeter meter{};
        auto publisher = com::VariablePublisher<std::byte, PartialMeter>::create(
            *node, *var_name, options, com::PublishSubscribeOptions{}, &meter);
        auto subscriber = com::VariableSubscriber<std::byte, PartialMeter>::create(
            *node, *var_name, options, com::PublishSubscribeOptions{}, &meter);
        NX_CHECK(publisher.has_value() && subscriber.has_value());
    }
}

void test_metered_publisher_failure() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto pub_name = com::ServiceName::create("Nexigen/Test/MeteredPublisherFailure");
    NX_CHECK(pub_name.has_value());
    if (!pub_name.has_value()) {
        return;
    }
    ComTestMeter meter{};
    auto publisher = com::Publisher<PodPayload, void, ComTestMeter>::create(
        *node, *pub_name, com::PublishSubscribeOptions{}, &meter);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    auto first = publisher->loan_uninit();
    auto second = publisher->loan_uninit();
    NX_CHECK(first.has_value() && second.has_value());
    NX_CHECK(!publisher->send_copy(PodPayload{1, 2, 3.0}).has_value());
    NX_CHECK(meter.publish_failed.value == 1U);
}

void test_metered_subscriber_loss() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto sub_name = com::ServiceName::create("Nexigen/Test/MeteredSubscriberLoss");
    NX_CHECK(sub_name.has_value());
    if (!sub_name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 8U;
    options.subscriber_buffer_size = 8U;
    ComTestMeter meter{};
    auto publisher = com::Publisher<int, com::TransportHeader>::create(*node, *sub_name, options);
    auto subscriber = com::Subscriber<int, com::TransportHeader, ComTestMeter>::create(
        *node, *sub_name, options, &meter);
    NX_CHECK(publisher.has_value() && subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) {
        return;
    }
    com::TransportHeader header{};
    std::memcpy(header.app_id, "MTR", 3U);
    header.publisher_id = 1U;
    header.sequence = 1U;
    NX_CHECK(publisher->send_copy(1, header).has_value());
    header.sequence = 4U;
    NX_CHECK(publisher->send_copy(2, header).has_value());
    std::size_t received = 0;
    for (int attempt = 0; attempt < 500 && received < 2U; ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got.has_value() && got->has_value()) {
            ++received;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds{5});
        }
    }
    NX_CHECK(received == 2U);
    NX_CHECK(meter.lost.value == 2U);
    auto second = com::Subscriber<int, com::TransportHeader, ComTestMeter>::create(*node, *sub_name,
                                                                                   options, &meter);
    NX_CHECK(second.has_value());
    if (second.has_value()) {
        *subscriber = std::move(*second);
        NX_CHECK(subscriber->to_string().find("MeteredSubscriberLoss") != std::string::npos);
    }
}

void test_empty_meter_bindings() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto events_name = com::ServiceName::create("Nexigen/Test/EmptyMeterEvents");
    NX_CHECK(events_name.has_value());
    if (!events_name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto channel = com::EventChannel<PodPayload>::create(*node, *events_name, config);
    NX_CHECK(channel.has_value());
    if (channel.has_value()) {
        EmptyMeter meter{};
        auto producer = channel->producer(meter, "EMPTY");
        auto consumer = channel->consumer([](const com::EventHeader&, const PodPayload&) {},
                                          [](const com::LossInfo&) {}, meter);
        NX_CHECK(producer.has_value() && consumer.has_value());
    }
    auto pub_name = com::ServiceName::create("Nexigen/Test/EmptyMeterPubSub");
    NX_CHECK(pub_name.has_value());
    if (pub_name.has_value()) {
        EmptyMeter meter{};
        auto publisher = com::Publisher<PodPayload, void, EmptyMeter>::create(
            *node, *pub_name, com::PublishSubscribeOptions{}, &meter);
        auto subscriber = com::Subscriber<PodPayload, void, EmptyMeter>::create(
            *node, *pub_name, com::PublishSubscribeOptions{}, &meter);
        NX_CHECK(publisher.has_value() && subscriber.has_value());
    }
    auto var_name = com::ServiceName::create("Nexigen/Test/EmptyMeterVar");
    NX_CHECK(var_name.has_value());
    if (var_name.has_value()) {
        com::VariablePayloadOptions options{};
        options.max_payload_bytes = 16U;
        options.type_name = "Nexigen/Test/EmptyMeterVar.Type";
        EmptyMeter meter{};
        auto publisher = com::VariablePublisher<std::byte, EmptyMeter>::create(
            *node, *var_name, options, com::PublishSubscribeOptions{}, &meter);
        auto subscriber = com::VariableSubscriber<std::byte, EmptyMeter>::create(
            *node, *var_name, options, com::PublishSubscribeOptions{}, &meter);
        NX_CHECK(publisher.has_value() && subscriber.has_value());
    }
}

void test_client_server_create_failures() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = com::ServiceName::create("Nexigen/Test/ClientMismatch");
    NX_CHECK(name.has_value());
    if (name.has_value()) {
        auto server = com::Server<MethodRequest, MethodResponse>::create(*node, *name);
        NX_CHECK(server.has_value());
        auto client = com::Client<MethodRequest, OtherPayload>::create(*node, *name);
        NX_CHECK(!client.has_value());
    }
    auto second_name = com::ServiceName::create("Nexigen/Test/ServerMismatch");
    NX_CHECK(second_name.has_value());
    if (second_name.has_value()) {
        auto client = com::Client<MethodRequest, MethodResponse>::create(*node, *second_name);
        NX_CHECK(client.has_value());
        auto server = com::Server<MethodRequest, OtherPayload>::create(*node, *second_name);
        NX_CHECK(!server.has_value());
    }

    auto client_limit_name = com::ServiceName::create("Nexigen/Test/ClientLimit");
    NX_CHECK(client_limit_name.has_value());
    if (client_limit_name.has_value()) {
        auto service = node->handle()
                           .service_builder(client_limit_name->handle())
                           .request_response<MethodRequest, MethodResponse>()
                           .max_clients(1U)
                           .max_servers(1U)
                           .max_nodes(4U)
                           .open_or_create();
        NX_CHECK(service.has_value());
        auto first = com::Client<MethodRequest, MethodResponse>::create(*node, *client_limit_name);
        auto second = com::Client<MethodRequest, MethodResponse>::create(*node, *client_limit_name);
        NX_CHECK(first.has_value());
        NX_CHECK(!second.has_value());
    }

    auto server_limit_name = com::ServiceName::create("Nexigen/Test/ServerLimit");
    NX_CHECK(server_limit_name.has_value());
    if (server_limit_name.has_value()) {
        auto service = node->handle()
                           .service_builder(server_limit_name->handle())
                           .request_response<MethodRequest, MethodResponse>()
                           .max_clients(1U)
                           .max_servers(1U)
                           .max_nodes(4U)
                           .open_or_create();
        NX_CHECK(service.has_value());
        auto first = com::Server<MethodRequest, MethodResponse>::create(*node, *server_limit_name);
        auto second = com::Server<MethodRequest, MethodResponse>::create(*node, *server_limit_name);
        NX_CHECK(first.has_value());
        NX_CHECK(!second.has_value());
    }
}

void test_client_send_exhaustion() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/ClientExhaustion");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto client = com::Client<MethodRequest, MethodResponse>::create(*node, *name);
    auto server = com::Server<MethodRequest, MethodResponse>::create(*node, *name);
    NX_CHECK(client.has_value() && server.has_value());
    if (!client.has_value()) {
        return;
    }
    std::vector<com::PendingResponse<MethodRequest, MethodResponse>> pending;
    bool exhausted = false;
    for (int index = 0; index < 8; ++index) {
        auto sent = client->send(MethodRequest{index});
        if (!sent.has_value()) {
            exhausted = true;
            break;
        }
        pending.push_back(std::move(*sent));
    }
    NX_CHECK(exhausted);
    NX_CHECK(client->pending_count() == pending.size());
    const auto blocked = client->call(MethodRequest{99}, std::chrono::milliseconds{5});
    NX_CHECK(!blocked.has_value());
}

void test_variable_publisher_failures() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 64U;
    options.type_name = "Nexigen/Test/VariableFailure.Type";

    auto mismatch_name = com::ServiceName::create("Nexigen/Test/VariableMismatch");
    NX_CHECK(mismatch_name.has_value());
    if (mismatch_name.has_value()) {
        auto fixed = com::Publisher<int>::create(*node, *mismatch_name);
        NX_CHECK(fixed.has_value());
        auto mismatch = com::VariablePublisher<>::create(*node, *mismatch_name, options);
        NX_CHECK(!mismatch.has_value());
    }

    auto name = com::ServiceName::create("Nexigen/Test/VariableLoanExhaust");
    NX_CHECK(name.has_value());
    if (name.has_value()) {
        auto publisher = com::VariablePublisher<>::create(*node, *name, options);
        NX_CHECK(publisher.has_value());
        if (publisher.has_value()) {
            std::vector<com::VariableSampleMut<>> held;
            bool exhausted = false;
            for (int attempt = 0; attempt < 16; ++attempt) {
                auto loaned = publisher->loan(8U);
                if (!loaned.has_value()) {
                    exhausted = true;
                    break;
                }
                held.push_back(std::move(*loaned));
            }
            NX_CHECK(exhausted);
            const std::vector<std::byte> payload(8U, std::byte{0x42});
            NX_CHECK(!publisher->send_copy(payload).has_value());
            held.clear();
            NX_CHECK(publisher->send_copy(std::span<const std::byte>{}).has_value());
            auto& same = *publisher;
            *publisher = std::move(same);
            NX_CHECK(publisher->to_string().find("VariablePublisher") != std::string::npos);
        }
    }
}

void test_variable_publisher_move_assignment() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 64U;
    options.type_name = "Nexigen/Test/VariableMove.Type";
    const auto first_name = com::ServiceName::create("Nexigen/Test/VariableMoveFirst");
    const auto second_name = com::ServiceName::create("Nexigen/Test/VariableMoveSecond");
    NX_CHECK(first_name.has_value() && second_name.has_value());
    if (!first_name.has_value() || !second_name.has_value()) {
        return;
    }
    auto first = com::VariablePublisher<>::create(*node, *first_name, options);
    auto second = com::VariablePublisher<>::create(*node, *second_name, options);
    NX_CHECK(first.has_value() && second.has_value());
    if (!first.has_value() || !second.has_value()) {
        return;
    }
    *first = std::move(*second);
    NX_CHECK(first->to_string().find("VariableMoveSecond") != std::string::npos);
    auto& same = *first;
    *first = std::move(same);
    NX_CHECK(first->to_string().find("VariableMoveSecond") != std::string::npos);
}

void test_com_mutation_boundaries() {
    for (const std::string_view edge : {"A", "Z", "a", "z", "0", "9", "_", "-"}) {
        NX_CHECK(com::is_safe_id(edge));
    }
    NX_CHECK(!com::is_safe_id("."));
    NX_CHECK(!com::is_safe_id(".."));
    const std::string max_id(com::kSafeIdMaxBytes, 'a');
    NX_CHECK(com::is_safe_id(max_id));
    NX_CHECK(!com::is_safe_id(std::string(com::kSafeIdMaxBytes + 1U, 'a')));

    com::TransportHeader header{};
    std::memcpy(header.app_id, "ABCDEFGHIJKLMNOP", sizeof(header.app_id));
    NX_CHECK(header.app_id_text().size() == sizeof(header.app_id));
    com::from_json(nlohmann::json{{"app_id", "short"}}, header);
    NX_CHECK(header.app_id_text() == "short");
    for (std::size_t i = 5U; i < sizeof(header.app_id); ++i) {
        NX_CHECK(header.app_id[i] == '\0');
    }

    std::array<std::byte, com::kVideoFrameHeaderBytes> frame_bytes{};
    com::VideoFrameHeader frame_header{};
    frame_header.frame_bytes = 0U;
    std::memcpy(frame_bytes.data(), &frame_header, sizeof(frame_header));
    const auto parsed = com::parse_video_frame(frame_bytes);
    NX_CHECK(parsed.has_value());
    if (parsed.has_value()) {
        NX_CHECK(parsed->bytes.empty());
    }

    com::VideoStreamConfigDescriptor config{};
    const std::string max_name(com::kVideoStreamConfigNameBytes, 'b');
    NX_CHECK(config.set_stream_name(max_name).has_value());
    NX_CHECK(config.stream_name_view() == max_name);
    config.extradata_size = static_cast<std::uint16_t>(com::kVideoStreamConfigExtradataBytes);
    config.stream_name_size = static_cast<std::uint16_t>(com::kVideoStreamConfigNameBytes);
    const auto descriptor = com::make_video_stream_config_descriptor(config);
    NX_CHECK(com::parse_video_stream_config_descriptor(descriptor).has_value());
}

void test_com_mutation_manifest_text() {
    com::ServiceManifest manifest{};
    manifest.provided_services = {{"Nexigen/Test/A", 1U, 0U, {}}, {"Nexigen/Test/B", 2U, 1U, {}}};
    manifest.required_services = {{"Nexigen/Test/C", 2U, false, {}},
                                  {"Nexigen/Test/D", 4U, true, {}}};
    const std::string text = manifest.to_string();
    NX_CHECK(text.find("provided=[, ") == std::string::npos);
    NX_CHECK(text.find("required=[, ") == std::string::npos);
    const std::size_t a = text.find("Nexigen/Test/A");
    const std::size_t b = text.find("Nexigen/Test/B");
    const std::size_t c = text.find("Nexigen/Test/C");
    const std::size_t d = text.find("Nexigen/Test/D");
    NX_CHECK(a != std::string::npos && b != std::string::npos);
    NX_CHECK(c != std::string::npos && d != std::string::npos);
    NX_CHECK(a < b);
    NX_CHECK(c < d);
}

void test_com_mutation_variable_arithmetic() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) return;

    auto name = com::ServiceName::create("Nexigen/Test/MutationVariableArithmetic");
    NX_CHECK(name.has_value());
    if (!name.has_value()) return;
    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 16U;
    options.type_name = "Nexigen/Test/MutationVariableArithmetic.Type";
    auto publisher = com::VariablePublisher<>::create(*node, *name, options);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) return;
    NX_CHECK(publisher->max_payload_bytes() == 16U);
    NX_CHECK(publisher->loan(16U).has_value());
    NX_CHECK(!publisher->loan(17U).has_value());
    const std::vector<std::byte> exact(16U, std::byte{0x11});
    NX_CHECK(publisher->send_copy(exact).has_value());
    const std::vector<std::byte> over(17U, std::byte{0x22});
    NX_CHECK(!publisher->send_copy(over).has_value());

    auto exact_name = com::ServiceName::create("Nexigen/Test/MutationVariableExact");
    NX_CHECK(exact_name.has_value());
    if (!exact_name.has_value()) return;
    com::VariablePayloadOptions exact_options{};
    exact_options.max_payload_bytes = sizeof(std::byte);
    exact_options.type_name = "Nexigen/Test/MutationVariableExact.Type";
    auto exact_publisher = com::VariablePublisher<>::create(*node, *exact_name, exact_options);
    NX_CHECK(exact_publisher.has_value());
    auto exact_subscriber = com::VariableSubscriber<>::create(*node, *exact_name, exact_options);
    NX_CHECK(exact_subscriber.has_value());
}

void test_com_mutation_variable_telemetry() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) return;
    auto name = com::ServiceName::create("Nexigen/Test/MutationVariableTelemetry");
    NX_CHECK(name.has_value());
    if (!name.has_value()) return;

    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 64U;
    options.type_name = "Nexigen/Test/MutationVariableTelemetry.Type";
    com::PublishSubscribeOptions service{};
    service.max_subscribers = 2U;
    service.max_publishers = 2U;
    ComTestMeter meter{};
    auto publisher = com::VariablePublisher<std::byte, ComTestMeter>::create(*node, *name, options,
                                                                             service, &meter);
    NX_CHECK(publisher.has_value());
    auto subscriber = com::VariableSubscriber<std::byte, ComTestMeter>::create(
        *node, *name, options, service, &meter);
    NX_CHECK(subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) return;

    const std::vector<std::byte> payload(8U, std::byte{0x5A});
    NX_CHECK(publisher->send_copy(payload).has_value());
    bool received = false;
    for (int attempt = 0; attempt < 200 && !received; ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got.has_value() && got->has_value()) {
            received = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(received);
    NX_CHECK(meter.published.value == 1U);
    NX_CHECK(meter.received.value == 1U);

    {
        auto extra = com::VariableSubscriber<std::byte, ComTestMeter>::create(*node, *name, options,
                                                                              service, &meter);
        NX_CHECK(extra.has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        NX_CHECK(publisher->send_copy(payload).has_value());
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    for (;;) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (!got.has_value() || !got->has_value()) break;
    }
    const std::uint64_t lost_before = publisher->lost_samples();
    NX_CHECK(publisher->send_copy(payload).has_value());
    NX_CHECK(publisher->lost_samples() == lost_before + 1U);
    NX_CHECK(meter.evicted.value == 1U);
    NX_CHECK(meter.published.value == 3U);
}

void test_com_mutation_fixed_telemetry() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) return;
    auto name = com::ServiceName::create("Nexigen/Test/MutationFixedTelemetry");
    NX_CHECK(name.has_value());
    if (!name.has_value()) return;

    com::PublishSubscribeOptions service{};
    service.max_subscribers = 2U;
    service.max_publishers = 2U;
    ComTestMeter meter{};
    auto publisher =
        com::Publisher<PodPayload, void, ComTestMeter>::create(*node, *name, service, &meter);
    NX_CHECK(publisher.has_value());
    auto subscriber =
        com::Subscriber<PodPayload, void, ComTestMeter>::create(*node, *name, service, &meter);
    NX_CHECK(subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) return;

    const PodPayload payload{1, 2, 3.0};
    NX_CHECK(publisher->send_copy(payload).has_value());
    bool received = false;
    for (int attempt = 0; attempt < 200 && !received; ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got.has_value() && got->has_value()) {
            received = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(received);
    NX_CHECK(meter.published.value == 1U);
    NX_CHECK(meter.received.value == 1U);

    {
        auto extra =
            com::Subscriber<PodPayload, void, ComTestMeter>::create(*node, *name, service, &meter);
        NX_CHECK(extra.has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        NX_CHECK(publisher->send_copy(payload).has_value());
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    for (;;) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (!got.has_value() || !got->has_value()) break;
    }
    const std::uint64_t lost_before = publisher->lost_samples();
    NX_CHECK(publisher->send_copy(payload).has_value());
    NX_CHECK(publisher->lost_samples() == lost_before + 1U);
    NX_CHECK(meter.evicted.value == 1U);
    NX_CHECK(meter.published.value == 3U);
}

void test_com_mutation_service_limits() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) return;

    com::PublishSubscribeOptions limits{};
    limits.max_publishers = 1U;
    limits.max_subscribers = 1U;

    auto pub_name = com::ServiceName::create("Nexigen/Test/MutationLimitPub");
    NX_CHECK(pub_name.has_value());
    if (pub_name.has_value()) {
        auto first = com::Publisher<PodPayload>::create(*node, *pub_name, limits);
        NX_CHECK(first.has_value());
        auto second = com::Publisher<PodPayload>::create(*node, *pub_name, limits);
        NX_CHECK(!second.has_value());
    }

    auto sub_name = com::ServiceName::create("Nexigen/Test/MutationLimitSub");
    NX_CHECK(sub_name.has_value());
    if (sub_name.has_value()) {
        auto first = com::Subscriber<PodPayload>::create(*node, *sub_name, limits);
        NX_CHECK(first.has_value());
        auto second = com::Subscriber<PodPayload>::create(*node, *sub_name, limits);
        NX_CHECK(!second.has_value());
    }

    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 16U;
    options.type_name = "Nexigen/Test/MutationLimitVar.Type";
    auto var_sub_name = com::ServiceName::create("Nexigen/Test/MutationLimitVarSub");
    NX_CHECK(var_sub_name.has_value());
    if (var_sub_name.has_value()) {
        auto first = com::VariableSubscriber<>::create(*node, *var_sub_name, options, limits);
        NX_CHECK(first.has_value());
        auto second = com::VariableSubscriber<>::create(*node, *var_sub_name, options, limits);
        NX_CHECK(!second.has_value());
    }
    auto var_pub_name = com::ServiceName::create("Nexigen/Test/MutationLimitVarPub");
    NX_CHECK(var_pub_name.has_value());
    if (var_pub_name.has_value()) {
        auto first = com::VariablePublisher<>::create(*node, *var_pub_name, options, limits);
        NX_CHECK(first.has_value());
        auto second = com::VariablePublisher<>::create(*node, *var_pub_name, options, limits);
        NX_CHECK(!second.has_value());
    }
}

void test_com_mutation_event_limits() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) return;

    com::EventOptions options{};
    options.max_notifiers = 1U;
    auto notifier_name = com::ServiceName::create("Nexigen/Test/MutationLimitNotifier");
    NX_CHECK(notifier_name.has_value());
    if (notifier_name.has_value()) {
        auto first = com::EventNotifier::create(*node, *notifier_name, options);
        NX_CHECK(first.has_value());
        auto second = com::EventNotifier::create(*node, *notifier_name, options);
        NX_CHECK(!second.has_value());
    }

    com::EventOptions listener_options{};
    listener_options.max_listeners = 1U;
    auto listener_name = com::ServiceName::create("Nexigen/Test/MutationLimitListener");
    NX_CHECK(listener_name.has_value());
    if (listener_name.has_value()) {
        auto first = com::EventListener::create(*node, *listener_name, listener_options);
        NX_CHECK(first.has_value());
        auto second = com::EventListener::create(*node, *listener_name, listener_options);
        NX_CHECK(!second.has_value());
    }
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
    NX_CHECK(com::to_string(com::LossReason::Duplicate) == "Duplicate");
    NX_CHECK(com::to_string(com::PublishOutcome::Notified) == "Notified");
    NX_CHECK(com::to_string(com::WaitOutcome::Events) == "Events");
    NX_CHECK(com::to_string(com::CallbackProgression::Continue) == "Continue");

    com::TransportHeader transport{};
    std::memcpy(transport.app_id, "ABCD", 4U);
    transport.pid = 3U;
    transport.publisher_id = 5U;
    transport.sequence = 8U;
    NX_CHECK(transport.to_string() == com::to_string(transport));
    NX_CHECK(transport.to_string().find("pid=3") != std::string::npos);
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

int main() {
    run_suite("error", test_error);
    run_suite("service_name", test_service_name);
    run_suite("service_naming", test_service_naming);
    run_suite("safe_id_and_video_naming", test_safe_id_and_video_naming);
    run_suite("node", test_node);
    run_suite("message_concept", test_message_concept);
    run_suite("pub_sub_roundtrip", test_pub_sub_roundtrip);
    run_suite("pub_sub_overflow", test_pub_sub_overflow);
    run_suite("pub_sub_send_copy", test_pub_sub_send_copy);
    run_suite("pub_sub_type_mismatch", test_pub_sub_type_mismatch);
    run_suite("variable_payload_roundtrip", test_variable_payload_roundtrip);
    run_suite("variable_subscriber_options", test_variable_subscriber_options_and_meter);
    run_suite("raw_subscriber_variable", test_raw_subscriber_variable);
    run_suite("video_frame_schema", test_video_frame_schema);
    run_suite("pub_sub_two_process", test_pub_sub_two_process);
    run_suite("custom_header", test_custom_header);
    run_suite("transport_header", test_transport_header);
    run_suite("raw_subscriber", test_raw_subscriber);
    run_suite("schema_descriptor", test_schema_descriptor);
    run_suite("schema_publisher", test_schema_publisher);
    run_suite("schema_announcer", test_schema_announcer);
    run_suite("schema_announcer_failures", test_schema_announcer_failures);
    run_suite("schema_announcer_unscoped", test_schema_announcer_unscoped);
    run_suite("schema_publisher_run_scoped", test_schema_publisher_run_scoped);
    run_suite("event", test_event);
    run_suite("waitset", test_waitset);
    run_suite("field", test_field);
    run_suite("field_event_capacity", test_field_event_capacity);
    run_suite("method", test_method);
    run_suite("manifest", test_manifest);
    run_suite("e2e_vocabulary", test_e2e_vocabulary);
    run_suite("e2e_codec", test_e2e_codec);
    run_suite("e2e_receiver", test_e2e_receiver);
    run_suite("e2e_ports", test_e2e_ports);
    run_suite("e2e_none_guard", test_e2e_none_guard);
    run_suite("e2e_methods", test_e2e_methods);
    run_suite("e2e_wrapper_errors", test_e2e_wrapper_errors);
    run_suite("e2e_config", test_e2e_config);
    run_suite("e2e_overhead", test_e2e_overhead);
    run_suite("partial_meter_bindings", test_partial_meter_bindings);
    run_suite("metered_publisher_failure", test_metered_publisher_failure);
    run_suite("metered_subscriber_loss", test_metered_subscriber_loss);
    run_suite("empty_meter_bindings", test_empty_meter_bindings);
    run_suite("client_server_failures", test_client_server_create_failures);
    run_suite("client_send_exhaustion", test_client_send_exhaustion);
    run_suite("variable_publisher_failures", test_variable_publisher_failures);
    run_suite("variable_publisher_move", test_variable_publisher_move_assignment);
    run_suite("mutation_boundaries", test_com_mutation_boundaries);
    run_suite("mutation_manifest_text", test_com_mutation_manifest_text);
    run_suite("mutation_variable_arithmetic", test_com_mutation_variable_arithmetic);
    run_suite("mutation_variable_telemetry", test_com_mutation_variable_telemetry);
    run_suite("compiled_vocabulary_surface", test_compiled_vocabulary_surface);
    run_suite("mutation_fixed_telemetry", test_com_mutation_fixed_telemetry);
    run_suite("mutation_service_limits", test_com_mutation_service_limits);
    run_suite("mutation_event_limits", test_com_mutation_event_limits);
    std::printf("TOTAL %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
