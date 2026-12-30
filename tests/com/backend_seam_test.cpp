// Transport backend seam validation and facade boundary tests
// (change com-transport-backend-seam; spec com/transport-backend).
#include "com_failures_test_support.hpp"

#include <nexigen/com/transport_backend.hpp>

#include <chrono>
#include <cstring>
#include <string>
#include <utility>

namespace backend = nexigen::com::backend;

namespace {

bool seam_key_equal(const void* lhs, const void* rhs) {
    return *static_cast<const int*>(lhs) == *static_cast<const int*>(rhs);
}

void seam_event_callback(void*, std::uint64_t) {}

bool seam_waitset_callback(void*, backend::WaitSetAttachmentIdHandle) {
    return false;
}

backend::ServiceNameHandle make_seam_name(const char* text) {
    backend::ServiceNameHandle name = nullptr;
    if (backend::service_name_create(text, std::strlen(text), &name) != nexigen::com::Error::Ok) {
        return nullptr;
    }
    return name;
}

backend::NodeHandle make_seam_node() {
    backend::NodeHandle node = nullptr;
    if (backend::node_create(&node) != nexigen::com::Error::Ok) {
        return nullptr;
    }
    return node;
}

void direct_node_name_validation() {
    using nexigen::com::Error;
    NX_CHECK(backend::node_create(nullptr) == Error::InvalidArgument);
    backend::node_drop(nullptr);
    char buffer[8]{};
    NX_CHECK(backend::node_name_copy(nullptr, nullptr, 0U) == 0U);
    NX_CHECK(backend::node_name_copy(nullptr, &buffer[0], 0U) == 0U);
    NX_CHECK(backend::node_name_copy(nullptr, nullptr, 4U) == 0U);
    NX_CHECK(backend::node_name_copy(nullptr, &buffer[0], 4U) == 0U);
    NX_CHECK(buffer[0] == '\0');

    backend::NodeHandle node = make_seam_node();
    NX_CHECK(node != nullptr);
    if (node == nullptr) {
        return;
    }
    NX_CHECK(backend::node_name_copy(node, nullptr, 4U) == 0U);
    NX_CHECK(backend::node_name_copy(node, &buffer[0], 0U) == 0U);
    NX_CHECK(backend::node_name_copy(node, &buffer[0], 1U) == 0U);
    NX_CHECK(buffer[0] == '\0');
    NX_CHECK(backend::node_name_copy(node, &buffer[0], sizeof(buffer)) == 0U);
    NX_CHECK(buffer[sizeof(buffer) - 1U] == '\0');

    backend::ServiceNameHandle handle = nullptr;
    NX_CHECK(backend::service_name_create(nullptr, 4U, &handle) == Error::InvalidArgument);
    NX_CHECK(backend::service_name_create("abc", 3U, nullptr) == Error::InvalidArgument);
    NX_CHECK(backend::service_name_create("", 0U, &handle) == Error::InvalidArgument);
    std::string too_long(256U, 'a');
    NX_CHECK(backend::service_name_create(too_long.c_str(), too_long.size(), &handle) ==
             Error::InvalidArgument);
    NX_CHECK(backend::service_name_create("iox2://bad", 11U, &handle) == Error::InvalidArgument);
    backend::service_name_drop(nullptr);

    backend::ServiceNameHandle alpha = make_seam_name("Nexigen/Test/BackendSeamAlpha");
    backend::ServiceNameHandle same_length = make_seam_name("Nexigen/Test/BackendSeamAlphb");
    backend::ServiceNameHandle different = make_seam_name("Nexigen/Test/BackendSeam");
    NX_CHECK(alpha != nullptr && same_length != nullptr && different != nullptr);
    if (alpha == nullptr || same_length == nullptr || different == nullptr) {
        backend::service_name_drop(alpha);
        backend::service_name_drop(same_length);
        backend::service_name_drop(different);
        backend::node_drop(node);
        return;
    }
    NX_CHECK(backend::service_name_clone(nullptr, &handle) == Error::InvalidArgument);
    NX_CHECK(backend::service_name_clone(alpha, nullptr) == Error::InvalidArgument);
    backend::ServiceNameHandle cloned = nullptr;
    NX_CHECK(backend::service_name_clone(alpha, &cloned) == Error::Ok);
    NX_CHECK(backend::service_name_copy(nullptr, nullptr, 0U) == 0U);
    NX_CHECK(backend::service_name_copy(nullptr, &buffer[0], 0U) == 0U);
    NX_CHECK(backend::service_name_copy(nullptr, nullptr, 4U) == 0U);
    NX_CHECK(backend::service_name_copy(nullptr, &buffer[0], 4U) == 0U);
    NX_CHECK(backend::service_name_copy(alpha, nullptr, 0U) > 0U);
    NX_CHECK(backend::service_name_copy(alpha, nullptr, 4U) > 0U);
    NX_CHECK(backend::service_name_copy(alpha, &buffer[0], 0U) > 0U);
    NX_CHECK(backend::service_name_copy(alpha, &buffer[0], 1U) > 0U);
    char full[128]{};
    NX_CHECK(backend::service_name_copy(alpha, &full[0], sizeof(full)) > 0U);
    NX_CHECK(backend::service_name_equal(nullptr, nullptr));
    NX_CHECK(!backend::service_name_equal(alpha, nullptr));
    NX_CHECK(!backend::service_name_equal(nullptr, alpha));
    NX_CHECK(backend::service_name_equal(alpha, cloned));
    NX_CHECK(!backend::service_name_equal(alpha, same_length));
    NX_CHECK(!backend::service_name_equal(alpha, different));

    std::uint64_t a = 0;
    std::uint64_t b = 0;
    std::uint64_t c = 0;
    std::uint64_t d = 0;
    std::uint64_t e = 0;
    bool f = false;
    NX_CHECK(
        !backend::query_pub_sub_service_shape(nullptr, "Nexigen/Test/Q", &a, &b, &c, &d, &e, &f));
    NX_CHECK(!backend::query_pub_sub_service_shape(node, nullptr, &a, &b, &c, &d, &e, &f));
    NX_CHECK(!backend::query_pub_sub_service_shape(node, "", &a, &b, &c, &d, &e, &f));
    NX_CHECK(!backend::query_pub_sub_service_shape(node, too_long.c_str(), &a, &b, &c, &d, &e, &f));
    NX_CHECK(!backend::query_pub_sub_service_shape(node, "iox2://bad", &a, &b, &c, &d, &e, &f));
    NX_CHECK(!backend::query_pub_sub_service_shape(node, "Nexigen/Test/NoSuchBackendSeamService",
                                                   &a, &b, &c, &d, &e, &f));
    backend::service_name_drop(cloned);
    backend::service_name_drop(different);
    backend::service_name_drop(same_length);
    backend::service_name_drop(alpha);
    backend::node_drop(node);
}

void direct_pub_sub_validation() {
    using nexigen::com::Error;
    backend::NodeHandle node = make_seam_node();
    backend::ServiceNameHandle name = make_seam_name("Nexigen/Test/BackendSeamPubSub");
    NX_CHECK(node != nullptr && name != nullptr);
    if (node == nullptr || name == nullptr) {
        backend::node_drop(node);
        backend::service_name_drop(name);
        return;
    }
    const char* payload_name = backend::wire_type_name<PodPayload>();
    const char* void_name = backend::wire_type_name<void>();
    backend::PublisherHandle publisher = nullptr;
    backend::SubscriberHandle subscriber = nullptr;
    NX_CHECK(backend::pub_sub_publisher_create(node, name, false, payload_name, sizeof(PodPayload),
                                               alignof(PodPayload), void_name, 0U, 1U, 0U, 0U, 0U,
                                               0U, 0U, false, 0U,
                                               nullptr) == Error::InvalidArgument);
    NX_CHECK(backend::pub_sub_publisher_create(node, name, false, payload_name, sizeof(PodPayload),
                                               alignof(PodPayload), void_name, 0U, 1U, 0U, 0U, 0U,
                                               0U, 0U, false, 0U, &publisher) == Error::Ok);
    NX_CHECK(backend::pub_sub_subscriber_create(node, name, false, payload_name, sizeof(PodPayload),
                                                alignof(PodPayload), void_name, 0U, 1U, 0U, 0U, 0U,
                                                0U, 0U, false, 0U, 0U,
                                                nullptr) == Error::InvalidArgument);
    NX_CHECK(backend::pub_sub_subscriber_create(node, name, false, payload_name, sizeof(PodPayload),
                                                alignof(PodPayload), void_name, 0U, 1U, 0U, 0U, 0U,
                                                0U, 0U, false, 0U, 0U, &subscriber) == Error::Ok);
    NX_CHECK(publisher != nullptr && subscriber != nullptr);
    if (publisher == nullptr || subscriber == nullptr) {
        backend::publisher_drop(publisher);
        backend::subscriber_drop(subscriber);
        backend::service_name_drop(name);
        backend::node_drop(node);
        return;
    }
    backend::publisher_drop(nullptr);
    backend::subscriber_drop(nullptr);
    backend::sample_mut_drop(nullptr);
    backend::sample_drop(nullptr);

    backend::SampleMutHandle sample = nullptr;
    void* payload = nullptr;
    void* header = nullptr;
    std::uint64_t elements = 0;
    NX_CHECK(backend::pub_sub_loan(nullptr, 1U, &sample, &payload, &header, &elements) ==
             Error::InvalidArgument);
    NX_CHECK(backend::pub_sub_loan(publisher, 1U, nullptr, &payload, &header, &elements) ==
             Error::InvalidArgument);
    NX_CHECK(backend::pub_sub_loan(publisher, 1U, &sample, nullptr, &header, &elements) ==
             Error::InvalidArgument);
    NX_CHECK(backend::pub_sub_loan(publisher, 1U, &sample, &payload, nullptr, &elements) ==
             Error::InvalidArgument);
    NX_CHECK(backend::pub_sub_loan(publisher, 1U, &sample, &payload, &header, nullptr) ==
             Error::InvalidArgument);
    NX_CHECK(backend::pub_sub_loan(publisher, 1U, &sample, &payload, &header, &elements) ==
             Error::Ok);
    NX_CHECK(sample != nullptr && payload != nullptr && header != nullptr && elements == 1U);
    if (sample != nullptr) {
        PodPayload value{1, 2, 3.0};
        std::memcpy(payload, &value, sizeof(value));
        NX_CHECK(backend::pub_sub_send(publisher, nullptr, nullptr) == Error::InvalidArgument);
        NX_CHECK(backend::pub_sub_send(publisher, sample, nullptr) == Error::Ok);
        sample = nullptr;
    }
    NX_CHECK(backend::pub_sub_send_copy(nullptr, &payload, sizeof(PodPayload), nullptr) ==
             Error::InvalidArgument);
    NX_CHECK(backend::pub_sub_send_copy(publisher, nullptr, sizeof(PodPayload), nullptr) ==
             Error::InvalidArgument);
    PodPayload value{4, 5, 6.0};
    std::uint64_t delivered = 0;
    NX_CHECK(backend::pub_sub_send_copy(publisher, &value, sizeof(value), nullptr) == Error::Ok);
    NX_CHECK(backend::pub_sub_send_copy(publisher, &value, sizeof(value), &delivered) == Error::Ok);
    NX_CHECK(backend::pub_sub_receive(nullptr, &sample, nullptr, nullptr, nullptr, nullptr) ==
             Error::InvalidArgument);
    NX_CHECK(backend::pub_sub_receive(subscriber, nullptr, nullptr, nullptr, nullptr, nullptr) ==
             Error::InvalidArgument);
    backend::SampleHandle received = nullptr;
    for (int attempt = 0; attempt < 200 && received == nullptr; ++attempt) {
        NX_CHECK(backend::pub_sub_receive(subscriber, &received, nullptr, nullptr, nullptr,
                                          nullptr) == Error::Ok);
        if (received == nullptr) {
            static_cast<void>(
                backend::pub_sub_send_copy(publisher, &value, sizeof(value), nullptr));
            ::usleep(1000);
        }
    }
    if (received != nullptr) {
        backend::sample_drop(received);
    }
    backend::sample_drop(nullptr);
    backend::sample_mut_drop(nullptr);
    backend::publisher_drop(publisher);
    backend::subscriber_drop(subscriber);
    backend::service_name_drop(name);
    backend::node_drop(node);
}

void direct_builder_validation() {
    using nexigen::com::Error;
    backend::NodeHandle node = make_seam_node();
    backend::ServiceNameHandle name = make_seam_name("Nexigen/Test/BackendSeamBuilders");
    NX_CHECK(node != nullptr && name != nullptr);
    if (node == nullptr || name == nullptr) {
        backend::node_drop(node);
        backend::service_name_drop(name);
        return;
    }
    const char* payload_name = backend::wire_type_name<PodPayload>();
    const char* void_name = backend::wire_type_name<void>();
    const std::string invalid_type("\xFF", 1U);
    backend::PublisherHandle publisher = nullptr;
    NX_CHECK(backend::pub_sub_publisher_create(node, name, false, invalid_type.c_str(),
                                               sizeof(PodPayload), alignof(PodPayload), void_name,
                                               0U, 1U, 0U, 0U, 0U, 0U, 0U, false, 0U,
                                               &publisher) == Error::CreationFailed);
    NX_CHECK(backend::pub_sub_publisher_create(node, name, false, payload_name, sizeof(PodPayload),
                                               alignof(PodPayload), invalid_type.c_str(), 1U, 1U,
                                               0U, 0U, 0U, 0U, 0U, false, 0U,
                                               &publisher) == Error::CreationFailed);
    const char* request_name = backend::wire_type_name<MethodRequest>();
    const char* response_name = backend::wire_type_name<MethodResponse>();
    backend::ClientHandle client = nullptr;
    backend::ServerHandle server = nullptr;
    NX_CHECK(backend::request_response_client_create(
                 node, name, invalid_type.c_str(), sizeof(MethodRequest), alignof(MethodRequest),
                 response_name, sizeof(MethodResponse), alignof(MethodResponse),
                 &client) == Error::CreationFailed);
    NX_CHECK(backend::request_response_client_create(
                 node, name, request_name, sizeof(MethodRequest), alignof(MethodRequest),
                 invalid_type.c_str(), sizeof(MethodResponse), alignof(MethodResponse),
                 &client) == Error::CreationFailed);
    NX_CHECK(backend::request_response_server_create(
                 node, name, invalid_type.c_str(), sizeof(MethodRequest), alignof(MethodRequest),
                 response_name, sizeof(MethodResponse), alignof(MethodResponse),
                 &server) == Error::CreationFailed);
    const int key = 7;
    const int initial = 9;
    std::uint64_t id = 0;
    backend::BlackboardWriterHandle writer = nullptr;
    backend::BlackboardEntryMutHandle entry_mut = nullptr;
    backend::BlackboardReaderHandle reader = nullptr;
    backend::BlackboardEntryHandle entry = nullptr;
    NX_CHECK(backend::field_create(node, name, &key, invalid_type.c_str(), sizeof(key),
                                   alignof(int), &seam_key_equal, &initial, "int", sizeof(initial),
                                   alignof(int), &writer, &entry_mut,
                                   &id) == Error::CreationFailed);
    NX_CHECK(backend::field_listener_open(node, name, &key, invalid_type.c_str(), sizeof(key),
                                          alignof(int), &seam_key_equal, "int", sizeof(initial),
                                          alignof(int), &reader, &entry) == Error::CreationFailed);
    backend::service_name_drop(name);
    backend::node_drop(node);
}

void direct_event_validation() {
    using nexigen::com::Error;
    backend::NodeHandle node = make_seam_node();
    backend::ServiceNameHandle name = make_seam_name("Nexigen/Test/BackendSeamEvent");
    NX_CHECK(node != nullptr && name != nullptr);
    if (node == nullptr || name == nullptr) {
        backend::node_drop(node);
        backend::service_name_drop(name);
        return;
    }
    backend::EventNotifierHandle notifier = nullptr;
    backend::EventListenerHandle listener = nullptr;
    NX_CHECK(backend::event_notifier_create(node, name, 0U, 0U, 0U, nullptr) ==
             Error::InvalidArgument);
    NX_CHECK(backend::event_notifier_create(node, name, 0U, 0U, 0U, &notifier) == Error::Ok);
    NX_CHECK(backend::event_listener_create(node, name, 0U, 0U, 0U, nullptr) ==
             Error::InvalidArgument);
    NX_CHECK(backend::event_listener_create(node, name, 0U, 0U, 0U, &listener) == Error::Ok);
    NX_CHECK(notifier != nullptr && listener != nullptr);
    if (notifier != nullptr && listener != nullptr) {
        backend::event_notifier_drop(nullptr);
        backend::event_listener_drop(nullptr);
        NX_CHECK(backend::event_notifier_notify(nullptr, false, 0U) == Error::InvalidArgument);
        std::uint64_t activations = 0;
        void* context = nullptr;
        NX_CHECK(backend::event_listener_try_wait(nullptr, &seam_event_callback, context,
                                                  &activations) == Error::InvalidArgument);
        NX_CHECK(backend::event_listener_try_wait(listener, nullptr, context, &activations) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::event_listener_try_wait(listener, &seam_event_callback, context,
                                                  nullptr) == Error::InvalidArgument);
        NX_CHECK(backend::event_listener_try_wait(listener, &seam_event_callback, context,
                                                  &activations) == Error::Ok);
        NX_CHECK(backend::event_listener_blocking_wait(nullptr, &seam_event_callback, context,
                                                       &activations) == Error::InvalidArgument);
        NX_CHECK(backend::event_listener_blocking_wait(listener, nullptr, context, &activations) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::event_listener_blocking_wait(listener, nullptr, context, nullptr) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::event_notifier_notify(notifier, true, 7U) == Error::Ok);
        NX_CHECK(backend::event_listener_blocking_wait(listener, &seam_event_callback, context,
                                                       nullptr) == Error::Ok);
        static_cast<void>(backend::event_notifier_notify(notifier, false, 0U));
        static_cast<void>(backend::event_listener_try_wait(listener, &seam_event_callback, context,
                                                           &activations));
        backend::event_notifier_drop(notifier);
        backend::event_listener_drop(listener);
    }
    backend::service_name_drop(name);
    backend::node_drop(node);
}

void direct_waitset_properties_validation() {
    using nexigen::com::Error;
    backend::WaitSetHandle waitset = nullptr;
    backend::WaitSetHandle second = nullptr;
    NX_CHECK(backend::wait_set_create(false, nullptr) == Error::InvalidArgument);
    NX_CHECK(backend::wait_set_create(false, &waitset) == Error::Ok);
    NX_CHECK(backend::wait_set_create(true, &second) == Error::Ok);
    backend::wait_set_drop(nullptr);
    NX_CHECK(waitset != nullptr && second != nullptr);
    if (waitset != nullptr) {
        NX_CHECK(backend::wait_set_capacity(nullptr) == 0U);
        NX_CHECK(backend::wait_set_len(nullptr) == 0U);
        NX_CHECK(backend::wait_set_is_empty(nullptr));
        NX_CHECK(backend::wait_set_capacity(waitset) > 0U);
        NX_CHECK(backend::wait_set_len(waitset) == 0U);
        NX_CHECK(backend::wait_set_is_empty(waitset));
    }
    backend::wait_set_drop(second);
    backend::wait_set_drop(waitset);
}

void direct_waitset_attach_validation() {
    using nexigen::com::Error;
    backend::NodeHandle node = make_seam_node();
    backend::ServiceNameHandle event_name = make_seam_name("Nexigen/Test/BackendSeamWaitEvent");
    NX_CHECK(node != nullptr && event_name != nullptr);
    if (node == nullptr || event_name == nullptr) {
        backend::service_name_drop(event_name);
        backend::node_drop(node);
        return;
    }
    backend::EventListenerHandle listener = nullptr;
    NX_CHECK(backend::event_listener_create(node, event_name, 0U, 0U, 0U, &listener) == Error::Ok);
    backend::WaitSetHandle waitset = nullptr;
    backend::WaitSetHandle second = nullptr;
    NX_CHECK(backend::wait_set_create(false, &waitset) == Error::Ok);
    NX_CHECK(backend::wait_set_create(true, &second) == Error::Ok);
    if (listener != nullptr && waitset != nullptr && second != nullptr) {
        backend::WaitSetGuardHandle guard = nullptr;
        NX_CHECK(backend::wait_set_attach_notification(nullptr, listener, &guard) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::wait_set_attach_notification(waitset, nullptr, &guard) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::wait_set_attach_notification(waitset, listener, nullptr) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::wait_set_attach_deadline(nullptr, listener, 1U, &guard) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::wait_set_attach_deadline(waitset, nullptr, 1U, &guard) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::wait_set_attach_deadline(waitset, listener, 1U, nullptr) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::wait_set_attach_interval(nullptr, 1U, &guard) == Error::InvalidArgument);
        NX_CHECK(backend::wait_set_attach_interval(waitset, 1U, nullptr) == Error::InvalidArgument);
        NX_CHECK(backend::wait_set_attach_notification(waitset, listener, &guard) == Error::Ok);
        backend::WaitSetGuardHandle duplicate = nullptr;
        const Error duplicate_error =
            backend::wait_set_attach_notification(waitset, listener, &duplicate);
        if (duplicate_error == Error::Ok) {
            backend::wait_set_guard_drop(duplicate);
        }
        NX_CHECK(duplicate_error != Error::Ok);
        const Error deadline_duplicate =
            backend::wait_set_attach_deadline(waitset, listener, 1000U, &duplicate);
        if (deadline_duplicate == Error::Ok) {
            backend::wait_set_guard_drop(duplicate);
        }
        NX_CHECK(deadline_duplicate != Error::Ok);
        backend::wait_set_guard_drop(nullptr);
        backend::WaitSetGuardHandle interval = nullptr;
        if (backend::wait_set_attach_interval(second, 1000U, &interval) == Error::Ok) {
            backend::wait_set_guard_drop(interval);
        }
        backend::WaitSetAttachmentIdHandle id = nullptr;
        NX_CHECK(backend::wait_set_attachment_id_from_guard(nullptr, &id) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::wait_set_attachment_id_from_guard(waitset, nullptr) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::wait_set_attachment_id_from_guard(guard, nullptr) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::wait_set_attachment_id_from_guard(guard, &id) == Error::Ok);
        NX_CHECK(id != nullptr);
        if (id != nullptr) {
            NX_CHECK(backend::wait_set_attachment_id_has_event_from(nullptr, guard) == false);
            NX_CHECK(backend::wait_set_attachment_id_has_event_from(id, nullptr) == false);
            NX_CHECK(backend::wait_set_attachment_id_has_missed_deadline(nullptr, guard) == false);
            NX_CHECK(backend::wait_set_attachment_id_has_missed_deadline(id, nullptr) == false);
            static_cast<void>(backend::wait_set_attachment_id_has_event_from(id, guard));
            static_cast<void>(backend::wait_set_attachment_id_has_missed_deadline(id, guard));
            NX_CHECK(backend::wait_set_attachment_id_hash(id) ==
                     backend::wait_set_attachment_id_hash(id));
            backend::wait_set_attachment_id_drop(nullptr);
            backend::wait_set_attachment_id_drop(id);
        }
        NX_CHECK(backend::wait_set_attachment_id_hash(nullptr) == 0U);
        backend::wait_set_guard_drop(guard);
    }
    backend::event_listener_drop(listener);
    backend::wait_set_drop(second);
    backend::wait_set_drop(waitset);
    backend::service_name_drop(event_name);
    backend::node_drop(node);
}

void direct_waitset_wait_validation() {
    using nexigen::com::Error;
    backend::WaitSetHandle waitset = nullptr;
    NX_CHECK(backend::wait_set_create(true, &waitset) == Error::Ok);
    NX_CHECK(waitset != nullptr);
    if (waitset == nullptr) {
        return;
    }
    NX_CHECK(backend::wait_set_wait_and_process(nullptr, &seam_waitset_callback, nullptr) ==
             Error::InvalidArgument);
    NX_CHECK(backend::wait_set_wait_and_process(nullptr, nullptr, nullptr) ==
             Error::InvalidArgument);
    NX_CHECK(backend::wait_set_wait_and_process(waitset, nullptr, nullptr) ==
             Error::InvalidArgument);
    NX_CHECK(backend::wait_set_wait_and_process_once(nullptr, &seam_waitset_callback, nullptr) ==
             Error::InvalidArgument);
    NX_CHECK(backend::wait_set_wait_and_process_once(nullptr, nullptr, nullptr) ==
             Error::InvalidArgument);
    NX_CHECK(backend::wait_set_wait_and_process_once(waitset, nullptr, nullptr) ==
             Error::InvalidArgument);
    NX_CHECK(backend::wait_set_wait_and_process_once_with_timeout(
                 nullptr, &seam_waitset_callback, nullptr, 1U) == Error::InvalidArgument);
    NX_CHECK(backend::wait_set_wait_and_process_once_with_timeout(nullptr, nullptr, nullptr, 1U) ==
             Error::InvalidArgument);
    NX_CHECK(backend::wait_set_wait_and_process_once_with_timeout(waitset, nullptr, nullptr, 1U) ==
             Error::InvalidArgument);
    NX_CHECK(backend::wait_set_wait_and_process(waitset, &seam_waitset_callback, nullptr) !=
             Error::Ok);
    NX_CHECK(backend::wait_set_wait_and_process_once(waitset, &seam_waitset_callback, nullptr) !=
             Error::Ok);
    backend::wait_set_drop(waitset);
}

void direct_waitset_validation() {
    direct_waitset_properties_validation();
    direct_waitset_attach_validation();
    direct_waitset_wait_validation();
}

void direct_request_response_validation() {
    using nexigen::com::Error;
    backend::NodeHandle node = make_seam_node();
    backend::ServiceNameHandle name = make_seam_name("Nexigen/Test/BackendSeamMethod");
    NX_CHECK(node != nullptr && name != nullptr);
    if (node == nullptr || name == nullptr) {
        backend::node_drop(node);
        backend::service_name_drop(name);
        return;
    }
    const char* request_name = backend::wire_type_name<MethodRequest>();
    const char* response_name = backend::wire_type_name<MethodResponse>();
    backend::ClientHandle client = nullptr;
    backend::ServerHandle server = nullptr;
    NX_CHECK(backend::request_response_client_create(
                 node, name, request_name, sizeof(MethodRequest), alignof(MethodRequest),
                 response_name, sizeof(MethodResponse), alignof(MethodResponse),
                 nullptr) == Error::InvalidArgument);
    NX_CHECK(backend::request_response_server_create(
                 node, name, request_name, sizeof(MethodRequest), alignof(MethodRequest),
                 response_name, sizeof(MethodResponse), alignof(MethodResponse),
                 nullptr) == Error::InvalidArgument);
    NX_CHECK(backend::request_response_client_create(
                 node, name, request_name, sizeof(MethodRequest), alignof(MethodRequest),
                 response_name, sizeof(MethodResponse), alignof(MethodResponse),
                 &client) == Error::Ok);
    NX_CHECK(backend::request_response_server_create(
                 node, name, request_name, sizeof(MethodRequest), alignof(MethodRequest),
                 response_name, sizeof(MethodResponse), alignof(MethodResponse),
                 &server) == Error::Ok);
    NX_CHECK(client != nullptr && server != nullptr);
    if (client != nullptr && server != nullptr) {
        backend::client_drop(nullptr);
        backend::server_drop(nullptr);
        backend::pending_response_drop(nullptr);
        backend::active_request_drop(nullptr);
        MethodRequest request{1};
        MethodResponse response{2};
        backend::PendingResponseHandle pending = nullptr;
        NX_CHECK(backend::client_send_copy(nullptr, &request, sizeof(request), &pending) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::client_send_copy(client, nullptr, sizeof(request), &pending) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::client_send_copy(client, &request, sizeof(request), nullptr) ==
                 Error::InvalidArgument);
        bool has_response = false;
        NX_CHECK(backend::pending_response_receive(nullptr, &response, sizeof(response),
                                                   &has_response) == Error::InvalidArgument);
        NX_CHECK(backend::pending_response_receive(nullptr, nullptr, sizeof(response),
                                                   &has_response) == Error::InvalidArgument);
        NX_CHECK(backend::pending_response_receive(nullptr, &response, sizeof(response), nullptr) ==
                 Error::InvalidArgument);
        backend::ActiveRequestHandle active = nullptr;
        const void* payload = nullptr;
        NX_CHECK(backend::server_receive(nullptr, &active, &payload) == Error::InvalidArgument);
        NX_CHECK(backend::server_receive(server, nullptr, &payload) == Error::InvalidArgument);
        NX_CHECK(backend::server_receive(server, &active, nullptr) == Error::InvalidArgument);
        NX_CHECK(backend::active_request_send_copy(nullptr, &response, sizeof(response)) ==
                 Error::InvalidArgument);
        NX_CHECK(backend::active_request_send_copy(nullptr, nullptr, sizeof(response)) ==
                 Error::InvalidArgument);
        backend::client_drop(client);
        backend::server_drop(server);
    } else {
        backend::client_drop(client);
        backend::server_drop(server);
    }
    backend::service_name_drop(name);
    backend::node_drop(node);
}

void direct_field_validation() {
    using nexigen::com::Error;
    backend::NodeHandle node = make_seam_node();
    backend::ServiceNameHandle name = make_seam_name("Nexigen/Test/BackendSeamField");
    NX_CHECK(node != nullptr && name != nullptr);
    if (node == nullptr || name == nullptr) {
        backend::node_drop(node);
        backend::service_name_drop(name);
        return;
    }
    const int key = 7;
    const int initial = 9;
    std::uint64_t id = 0;
    backend::BlackboardWriterHandle writer = nullptr;
    backend::BlackboardEntryMutHandle entry_mut = nullptr;
    backend::BlackboardReaderHandle reader = nullptr;
    backend::BlackboardEntryHandle entry = nullptr;
    const char* int_name = backend::wire_type_name<int>();
    NX_CHECK(backend::field_create(node, name, &key, int_name, sizeof(key), alignof(int),
                                   &seam_key_equal, &initial, int_name, sizeof(initial),
                                   alignof(int), nullptr, &entry_mut,
                                   &id) == Error::InvalidArgument);
    NX_CHECK(backend::field_create(node, name, &key, int_name, sizeof(key), alignof(int),
                                   &seam_key_equal, &initial, int_name, sizeof(initial),
                                   alignof(int), &writer, nullptr, &id) == Error::InvalidArgument);
    NX_CHECK(backend::field_create(node, name, &key, int_name, sizeof(key), alignof(int),
                                   &seam_key_equal, &initial, int_name, sizeof(initial),
                                   alignof(int), &writer, &entry_mut,
                                   nullptr) == Error::InvalidArgument);
    NX_CHECK(backend::field_listener_open(node, name, &key, int_name, sizeof(key), alignof(int),
                                          &seam_key_equal, int_name, sizeof(initial), alignof(int),
                                          nullptr, &entry) == Error::InvalidArgument);
    NX_CHECK(backend::field_listener_open(node, name, &key, int_name, sizeof(key), alignof(int),
                                          &seam_key_equal, int_name, sizeof(initial), alignof(int),
                                          &reader, nullptr) == Error::InvalidArgument);
    backend::field_writer_drop(nullptr);
    backend::field_entry_mut_drop(nullptr);
    backend::field_reader_drop(nullptr);
    backend::field_entry_drop(nullptr);
    backend::field_entry_update(nullptr, &initial, sizeof(initial), alignof(int));
    backend::field_entry_update(nullptr, nullptr, sizeof(initial), alignof(int));
    int stored = initial;
    backend::field_entry_get(nullptr, &stored, sizeof(stored), alignof(int));
    backend::field_entry_get(nullptr, nullptr, sizeof(stored), alignof(int));
    backend::service_name_drop(name);
    backend::node_drop(node);
}

void direct_moved_from_raw_subscriber() {
    auto name = nexigen::com::ServiceName::create("Nexigen/Test/BackendSeamRawMoved");
    NX_CHECK(name.has_value());
    if (name.has_value()) {
        auto moved = std::move(*name);
        NX_CHECK(name->to_string().empty());
        auto raw = nexigen::com::RawSubscriber::create(*name);
        NX_CHECK(!raw.has_value());
    }
}

void public_service_name_edges() {
    auto null_name = nexigen::com::ServiceName::create(nullptr);
    NX_CHECK(!null_name.has_value());
    auto first = nexigen::com::ServiceName::create("Nexigen/Test/BackendSeamEdgeA");
    auto second = nexigen::com::ServiceName::create("Nexigen/Test/BackendSeamEdgeB");
    NX_CHECK(first.has_value() && second.has_value());
    if (!first.has_value() || !second.has_value()) {
        return;
    }
    *second = *first;
    NX_CHECK(*second == *first);
    nexigen::com::ServiceName moved = std::move(*first);
    NX_CHECK(first->to_string().empty());
    NX_CHECK(*first != *second);
    nexigen::com::ServiceName moved_second = std::move(*second);
    NX_CHECK(*first == *second);
    nexigen::com::ServiceName copied_null(*first);
    NX_CHECK(copied_null == *first);
    NX_CHECK(moved.to_string() == "Nexigen/Test/BackendSeamEdgeA");
    NX_CHECK(moved_second.to_string() == "Nexigen/Test/BackendSeamEdgeA");
}

void public_pubsub_moved_edges() {
    auto node = nexigen::com::Node::create();
    auto name = nexigen::com::ServiceName::create("Nexigen/Test/BackendSeamPubMoved");
    NX_CHECK(node.has_value() && name.has_value());
    if (!node.has_value() || !name.has_value()) {
        return;
    }
    ComTestMeter meter{};
    auto publisher = nexigen::com::Publisher<PodPayload, TestHeader, ComTestMeter>::create(
        *node, *name, nexigen::com::PublishSubscribeOptions{}, &meter);
    NX_CHECK(publisher.has_value());
    if (publisher.has_value()) {
        auto loan = publisher->loan_uninit();
        NX_CHECK(loan.has_value());
        if (loan.has_value()) {
            auto sample = loan->write_payload(PodPayload{1, 2, 3.0});
            auto stolen = std::move(sample);
            static_cast<void>(stolen);
            NX_CHECK(!publisher->send(std::move(sample)).has_value());
            NX_CHECK(meter.publish_failed.value >= 1U);
            auto moved = std::move(*publisher);
            NX_CHECK(!publisher->send_copy(PodPayload{4, 5, 6.0}, TestHeader{7U, 8U}).has_value());
            NX_CHECK(!publisher->send_copy(PodPayload{4, 5, 6.0}).has_value());
            NX_CHECK(moved.to_string().find("BackendSeamPubMoved") != std::string::npos);
        }
    }
    auto subscriber = nexigen::com::Subscriber<PodPayload, TestHeader>::create(*node, *name);
    NX_CHECK(subscriber.has_value());
    if (subscriber.has_value()) {
        auto moved_sub = std::move(*subscriber);
        NX_CHECK(moved_sub.to_string().find("BackendSeamPubMoved") != std::string::npos);
        NX_CHECK(!subscriber->receive().has_value());
    }
}

void public_variable_pubsub_moved_edges() {
    auto node = nexigen::com::Node::create();
    auto name = nexigen::com::ServiceName::create("Nexigen/Test/BackendSeamVarMoved");
    NX_CHECK(node.has_value() && name.has_value());
    if (!node.has_value() || !name.has_value()) {
        return;
    }
    nexigen::com::VariablePayloadOptions options{};
    options.max_payload_bytes = 16U;
    options.type_name = "Nexigen.Test.BackendSeamVarMoved";
    ComTestMeter meter{};
    auto publisher = nexigen::com::VariablePublisher<std::byte, ComTestMeter>::create(
        *node, *name, options, nexigen::com::PublishSubscribeOptions{}, &meter);
    NX_CHECK(publisher.has_value());
    if (publisher.has_value()) {
        auto loan = publisher->loan(1U);
        NX_CHECK(loan.has_value());
        if (loan.has_value()) {
            auto sample = std::move(*loan);
            auto stolen = std::move(sample);
            static_cast<void>(stolen);
            NX_CHECK(!publisher->send(std::move(sample)).has_value());
            NX_CHECK(meter.publish_failed.value >= 1U);
        }
    }
    auto subscriber = nexigen::com::VariableSubscriber<std::byte>::create(*node, *name, options);
    NX_CHECK(subscriber.has_value());
    if (subscriber.has_value()) {
        auto moved_sub = std::move(*subscriber);
        NX_CHECK(moved_sub.to_string().find("BackendSeamVarMoved") != std::string::npos);
        NX_CHECK(!subscriber->receive().has_value());
    }
}

void public_event_moved_edges() {
    auto node = nexigen::com::Node::create();
    auto name = nexigen::com::ServiceName::create("Nexigen/Test/BackendSeamEventMoved");
    auto other_name = nexigen::com::ServiceName::create("Nexigen/Test/BackendSeamEventMoved2");
    NX_CHECK(node.has_value() && name.has_value() && other_name.has_value());
    if (!node.has_value() || !name.has_value() || !other_name.has_value()) {
        return;
    }
    auto notifier = nexigen::com::EventNotifier::create(*node, *name);
    auto other_notifier = nexigen::com::EventNotifier::create(*node, *other_name);
    NX_CHECK(notifier.has_value() && other_notifier.has_value());
    if (notifier.has_value() && other_notifier.has_value()) {
        auto moved = std::move(*notifier);
        NX_CHECK(moved.to_string().find("BackendSeamEventMoved") != std::string::npos);
        NX_CHECK(!notifier->notify().has_value());
        NX_CHECK(!notifier->notify_with(nexigen::com::EventId{3U}).has_value());
        *notifier = std::move(*other_notifier);
        NX_CHECK(notifier->to_string().find("BackendSeamEventMoved2") != std::string::npos);
    }
    auto listener = nexigen::com::EventListener::create(*node, *name);
    auto other_listener = nexigen::com::EventListener::create(*node, *other_name);
    NX_CHECK(listener.has_value() && other_listener.has_value());
    if (listener.has_value() && other_listener.has_value()) {
        auto moved = std::move(*listener);
        NX_CHECK(moved.to_string().find("BackendSeamEventMoved") != std::string::npos);
        NX_CHECK(!listener->try_wait([](nexigen::com::EventId) {}).has_value());
        NX_CHECK(!listener->blocking_wait([](nexigen::com::EventId) {}).has_value());
        *listener = std::move(*other_listener);
        NX_CHECK(listener->to_string().find("BackendSeamEventMoved2") != std::string::npos);
    }
}

void public_waitset_moved_edges() {
    auto node = nexigen::com::Node::create();
    auto event_name = nexigen::com::ServiceName::create("Nexigen/Test/BackendSeamWsEdge");
    NX_CHECK(node.has_value() && event_name.has_value());
    if (!node.has_value() || !event_name.has_value()) {
        return;
    }
    auto listener = nexigen::com::EventListener::create(*node, *event_name);
    auto waitset = nexigen::com::WaitSet::create();
    NX_CHECK(listener.has_value() && waitset.has_value());
    if (listener.has_value() && waitset.has_value()) {
        auto first = waitset->attach_notification(*listener);
        auto second = waitset->attach_interval(std::chrono::milliseconds{1000});
        NX_CHECK(first.has_value() && second.has_value());
        if (first.has_value() && second.has_value()) {
            *first = std::move(*second);
        }
    }
    auto moved_waitset = nexigen::com::WaitSet::create();
    NX_CHECK(moved_waitset.has_value());
    if (moved_waitset.has_value()) {
        auto moved = std::move(*moved_waitset);
        NX_CHECK(moved.is_empty());
        NX_CHECK(!moved_waitset->attach_interval(std::chrono::milliseconds{10}).has_value());
    }
}

void public_field_listener_edges() {
    auto node = nexigen::com::Node::create();
    auto field_name = nexigen::com::ServiceName::create("Nexigen/Test/BackendSeamFieldEdge");
    NX_CHECK(node.has_value() && field_name.has_value());
    if (!node.has_value() || !field_name.has_value()) {
        return;
    }
    auto field = nexigen::com::Field<PodPayload>::create(*node, *field_name, PodPayload{1, 2, 3.0});
    auto first_listener = nexigen::com::FieldListener<PodPayload>::open(*node, *field_name);
    auto second_listener = nexigen::com::FieldListener<PodPayload>::open(*node, *field_name);
    NX_CHECK(field.has_value() && first_listener.has_value() && second_listener.has_value());
    if (first_listener.has_value() && second_listener.has_value()) {
        *first_listener = std::move(*second_listener);
        NX_CHECK(first_listener->to_string().find("BackendSeamFieldEdge") != std::string::npos);
    }
}

void public_method_and_consumer_edges() {
    auto node = nexigen::com::Node::create();
    auto method_name = nexigen::com::ServiceName::create("Nexigen/Test/BackendSeamMethodEdge");
    auto consumer_name = nexigen::com::ServiceName::create("Nexigen/Test/BackendSeamConsumerEdge");
    NX_CHECK(node.has_value() && method_name.has_value() && consumer_name.has_value());
    if (!node.has_value() || !method_name.has_value() || !consumer_name.has_value()) {
        return;
    }
    auto client = nexigen::com::Client<MethodRequest, MethodResponse>::create(*node, *method_name);
    auto server = nexigen::com::Server<MethodRequest, MethodResponse>::create(*node, *method_name);
    NX_CHECK(client.has_value() && server.has_value());
    if (client.has_value() && server.has_value()) {
        auto pending = client->send(MethodRequest{1});
        NX_CHECK(pending.has_value());
        if (pending.has_value()) {
            auto moved_pending = std::move(*pending);
            NX_CHECK(moved_pending.correlation_id() == 0U);
            NX_CHECK(!pending->receive().has_value());
        }
        auto moved_server = std::move(*server);
        NX_CHECK(moved_server.to_string().find("BackendSeamMethodEdge") != std::string::npos);
        NX_CHECK(!server->receive().has_value());
    }
    nexigen::com::ChannelConfig config{};
    config.max_consumers = 1U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto on_event = [](const nexigen::com::EventHeader&, const PodPayload&) {};
    auto on_loss = [](const nexigen::com::LossInfo&) {};
    auto consumer =
        nexigen::com::EventConsumer<PodPayload, decltype(on_event), decltype(on_loss)>::create(
            *node, *consumer_name, config, on_event, on_loss);
    NX_CHECK(consumer.has_value());
    if (consumer.has_value()) {
        auto moved_consumer = std::move(*consumer);
        static_cast<void>(moved_consumer);
        NX_CHECK(!consumer->drain().has_value());
        NX_CHECK(!consumer->consume_activation().has_value());
        NX_CHECK(!consumer->wait().has_value());
    }
}

} // namespace

void test_backend_seam_validation() {
    direct_node_name_validation();
    direct_pub_sub_validation();
    direct_builder_validation();
    direct_event_validation();
    direct_waitset_validation();
    direct_request_response_validation();
    direct_field_validation();
    direct_moved_from_raw_subscriber();
    public_service_name_edges();
    public_pubsub_moved_edges();
    public_variable_pubsub_moved_edges();
    public_event_moved_edges();
    public_waitset_moved_edges();
    public_field_listener_edges();
    public_method_and_consumer_edges();
}
