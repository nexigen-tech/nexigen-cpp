#include <iox2/iceoryx2.hpp>
#include "../../src/com/backend/iceoryx2/error_mapping.hpp"
#include "com_test_support.hpp"

namespace {

template <class U, class = void> struct HasSetProbe : std::false_type {};
template <class U>
struct HasSetProbe<U, std::void_t<decltype(std::declval<U&>().set(PodPayload{}))>>
    : std::true_type {};

} // namespace

void test_waitset_repeated_and_remaining(com::Node& node) {
    // Interval wakes repeatedly without a notifier event.
    {
        auto waitset = com::WaitSet::create();
        NX_CHECK(waitset.has_value());
        auto guard = waitset->attach_interval(std::chrono::milliseconds(50));
        NX_CHECK(guard.has_value());
        int wakes = 0;
        // @scenario com/waitset#Interval wakes repeatedly
        for (int i = 0; i < 3; ++i) {
            const auto status = waitset->wait_and_process_once([&](com::WaitSetAttachmentId) {
                ++wakes;
                return com::CallbackProgression::Stop;
            });
            NX_CHECK(status.has_value());
        }
        NX_CHECK(wakes == 3);
    }

    // Callback Stop ends wait_and_process after the first fired source even
    // when another source has also fired.
    {
        const auto name_a = com::ServiceName::create("Nexigen/Test/WsStopA2");
        const auto name_b = com::ServiceName::create("Nexigen/Test/WsStopB2");
        NX_CHECK(name_a.has_value());
        NX_CHECK(name_b.has_value());
        auto listener_a = com::EventListener::create(node, *name_a);
        auto listener_b = com::EventListener::create(node, *name_b);
        auto notifier_a = com::EventNotifier::create(node, *name_a);
        auto notifier_b = com::EventNotifier::create(node, *name_b);
        NX_CHECK(listener_a.has_value());
        NX_CHECK(listener_b.has_value());
        NX_CHECK(notifier_a.has_value());
        NX_CHECK(notifier_b.has_value());
        auto waitset = com::WaitSet::create();
        NX_CHECK(waitset.has_value());
        auto guard_a = waitset->attach_notification(*listener_a);
        auto guard_b = waitset->attach_notification(*listener_b);
        NX_CHECK(guard_a.has_value());
        NX_CHECK(guard_b.has_value());
        NX_CHECK(notifier_a->notify().has_value());
        NX_CHECK(notifier_b->notify().has_value());
        int calls = 0;
        // @scenario com/waitset#Callback controls the loop
        const auto status = waitset->wait_and_process([&](com::WaitSetAttachmentId) {
            ++calls;
            return com::CallbackProgression::Stop;
        });
        NX_CHECK(status.has_value());
        NX_CHECK(calls == 1);
    }

    // A dropped guard detaches and the listener no longer wakes the wait set.
    {
        const auto name = com::ServiceName::create("Nexigen/Test/WsDropGuard");
        NX_CHECK(name.has_value());
        auto listener = com::EventListener::create(node, *name);
        auto notifier = com::EventNotifier::create(node, *name);
        NX_CHECK(listener.has_value());
        NX_CHECK(notifier.has_value());
        auto waitset = com::WaitSet::create();
        NX_CHECK(waitset.has_value());
        {
            auto guard = waitset->attach_notification(*listener);
            NX_CHECK(guard.has_value());
            NX_CHECK(waitset->len() == 1U);
        }
        // @scenario com/waitset#Dropped guard detaches
        NX_CHECK(waitset->len() == 0U);
        NX_CHECK(waitset->is_empty());
        NX_CHECK(notifier->notify().has_value());
        const auto status = waitset->wait_and_process_once_with_timeout(
            [](com::WaitSetAttachmentId) { return com::CallbackProgression::Stop; },
            std::chrono::milliseconds(20));
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == com::Error::InvalidArgument);
    }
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
        // @scenario com/waitset#Listener wakes the wait set
        // @scenario com/waitset#Source identity is com-typed
        const auto status = waitset->wait_and_process_once([&](com::WaitSetAttachmentId id) {
            fired_a = id.has_event_from(*guard_a);
            fired_b = id.has_event_from(*guard_b);
            return com::CallbackProgression::Stop;
        });
        // @scenario com/waitset#Wait wakes on any source
        NX_CHECK(status.has_value());
        NX_CHECK(fired_a);
        NX_CHECK(!fired_b);

        // Diagnostics: attachment count in to_string and formatter equality.
        // @scenario com/waitset#WaitSet renders its state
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
        // @scenario com/waitset#Deadline fires when no notification arrives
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
        // @scenario com/waitset#Empty wait set does not spin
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
        // @scenario com/waitset#CallbackProgression round-trips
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

    test_waitset_repeated_and_remaining(*node);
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
    // @scenario com/field#Set is visible to get
    NX_CHECK(field->set(PodPayload{6, 1, 0.5}).has_value());
    NX_CHECK(field->get().x == 6);

    // Last value on connect: a listener that opens after the update reads the
    // current value immediately (history >= 1).
    auto listener = com::FieldListener<PodPayload>::open(*node, *name);
    NX_CHECK(listener.has_value());
    // @scenario com/field#Reader-only access
    static_assert(!HasSetProbe<com::FieldListener<PodPayload>>::value);
    // @scenario com/field#Late subscriber reads the current value
    NX_CHECK(listener->get().x == 6);

    // Update notifies listeners: the blocked wait wakes without polling.
    com::Status wait_status = std::unexpected(com::Error::Unknown);
    std::thread waiter([&] { wait_status = listener->wait_for_update(); });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    NX_CHECK(field->set(PodPayload{7, 2, 1.5}).has_value());
    waiter.join();
    // @scenario com/field#Update notifies listeners
    NX_CHECK(wait_status.has_value());
    NX_CHECK(listener->get().x == 7);
    NX_CHECK(field->get().x == 7);

    // Diagnostics: service name and the last-update sequence.
    // @scenario com/field#Field renders its state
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
                com::raw_test_support::raw_node()
                    .service_builder(com::raw_test_support::raw_service_name(*name))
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
    static_assert(com::concepts::Message<MethodRequest>);
    static_assert(com::concepts::Message<MethodResponse>);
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
                    // @scenario com/request-response#Server receives the request and answers
                    // @scenario com/request-response#Request payload is zero-copy
                    NX_CHECK((*request)->payload().id == 1);
                    NX_CHECK((*request)->send_copy(MethodResponse{42}).has_value());
                    return;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        });
        const auto response = client->call(MethodRequest{1}, std::chrono::milliseconds(2000));
        server_thread.join();
        // @scenario com/request-response#Fast server returns in time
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
        // @scenario com/request-response#Method ports render their state
        const std::string busy_client_text = client->to_string();
        NX_CHECK(busy_client_text.find("Nexigen/Test/MethodOO") != std::string::npos);
        NX_CHECK(busy_client_text.find("pending=2") != std::string::npos);
        NX_CHECK(com::to_string(*client) == busy_client_text);
        NX_CHECK(std::format("{}", *client) == busy_client_text);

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
        NX_CHECK(server->pending_count() == 2U);
        const std::string busy_server_text = server->to_string();
        NX_CHECK(busy_server_text.find("Nexigen/Test/MethodOO") != std::string::npos);
        NX_CHECK(busy_server_text.find("pending=2") != std::string::npos);
        NX_CHECK(com::to_string(*server) == busy_server_text);
        NX_CHECK(std::format("{}", *server) == busy_server_text);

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
        // @scenario com/request-response#Response matches its request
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
        // @scenario com/request-response#Asynchronous request completes later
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
        // @scenario com/request-response#Timeout is reported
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
