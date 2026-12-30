// nexigen::com — non-production stub backend (change
// com-transport-backend-seam; spec com/transport-backend "Stub backend proves
// the seam without becoming production IPC").
//
// Compiled only for the explicit `NEXIGEN_COM_BACKEND=stub` selection. It
// exports every backend symbol without iceoryx2, implements the documented
// in-process seam-smoke subset (vocabulary, service-name validation, node
// identity and structured errors), and fails every unsupported transport call
// closed. It is single-threaded, uses no shared memory, threads, atomics or
// latency claim, and is never selected by default.
#include <nexigen/com/transport_backend.hpp>

#include <cstdint>
#include <cstring>
#include <string>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/raw_subscriber.hpp>

namespace nexigen::com::backend {
namespace {

unsigned char kStubNodeSentinel = 0U;

[[nodiscard]] Error unsupported_transport() noexcept {
    return Error::CreationFailed;
}

[[nodiscard]] std::string* as_name(ServiceNameHandle handle) noexcept {
    return static_cast<std::string*>(handle);
}

} // namespace

// ---------------------------------------------------------------------------
// Node, service name and service inspection
// ---------------------------------------------------------------------------

Error node_create(NodeHandle* out) noexcept {
    if (out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = &kStubNodeSentinel;
    return Error::Ok;
}

void node_drop(NodeHandle /*handle*/) noexcept {}

std::size_t node_name_copy(NodeHandle handle, char* out, std::size_t capacity) noexcept {
    const char* name = handle != nullptr ? "stub" : "";
    const std::size_t length = std::strlen(name);
    if (out != nullptr && capacity > 0U) {
        const std::size_t copy = length < capacity - 1U ? length : capacity - 1U;
        if (copy > 0U) {
            std::memcpy(out, name, copy);
        }
        out[copy] = '\0';
    }
    return length;
}

Error service_name_create(const char* text, std::size_t length, ServiceNameHandle* out) noexcept {
    if (text == nullptr || out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    if (length == 0U || length > 255U || (length >= 7U && std::memcmp(text, "iox2://", 7U) == 0)) {
        return Error::InvalidArgument;
    }
    auto* name = new std::string(text, length);
    *out = name;
    return Error::Ok;
}

void service_name_drop(ServiceNameHandle handle) noexcept {
    delete as_name(handle);
}

Error service_name_clone(ServiceNameHandle source, ServiceNameHandle* out) noexcept {
    if (source == nullptr || out == nullptr) {
        return Error::InvalidArgument;
    }
    auto* copy = new std::string(*as_name(source));
    *out = copy;
    return Error::Ok;
}

std::size_t service_name_copy(ServiceNameHandle handle, char* out, std::size_t capacity) noexcept {
    const std::string* name = as_name(handle);
    if (name == nullptr) {
        if (out != nullptr && capacity > 0U) {
            out[0] = '\0';
        }
        return 0U;
    }
    if (out != nullptr && capacity > 0U) {
        const std::size_t copy = name->size() < capacity ? name->size() : capacity;
        if (copy > 0U) {
            std::memcpy(out, name->data(), copy);
        }
    }
    return name->size();
}

bool service_name_equal(ServiceNameHandle lhs, ServiceNameHandle rhs) noexcept {
    if (lhs == nullptr || rhs == nullptr) {
        return lhs == rhs;
    }
    return *as_name(lhs) == *as_name(rhs);
}

bool query_pub_sub_service_shape(NodeHandle /*node*/, const char* /*service_name*/,
                                 std::uint64_t* /*max_subscribers*/,
                                 std::uint64_t* /*max_publishers*/, std::uint64_t* /*max_nodes*/,
                                 std::uint64_t* /*buffer_depth*/, std::uint64_t* /*history*/,
                                 bool* /*safe_overflow*/) noexcept {
    return false;
}

// ---------------------------------------------------------------------------
// Publish-subscribe
// ---------------------------------------------------------------------------

Error pub_sub_publisher_create(NodeHandle, ServiceNameHandle, bool, const char*, std::size_t,
                               std::size_t, const char*, std::size_t, std::size_t, std::uint64_t,
                               std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t, bool,
                               std::uint64_t, PublisherHandle* out) noexcept {
    if (out != nullptr) {
        *out = nullptr;
    }
    return unsupported_transport();
}

void publisher_drop(PublisherHandle /*handle*/) noexcept {}

Error pub_sub_subscriber_create(NodeHandle, ServiceNameHandle, bool, const char*, std::size_t,
                                std::size_t, const char*, std::size_t, std::size_t, std::uint64_t,
                                std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t, bool,
                                std::uint64_t, std::uint64_t, SubscriberHandle* out) noexcept {
    if (out != nullptr) {
        *out = nullptr;
    }
    return unsupported_transport();
}

void subscriber_drop(SubscriberHandle /*handle*/) noexcept {}

Error pub_sub_loan(PublisherHandle, std::uint64_t, SampleMutHandle* handle, void** payload,
                   void** user_header, std::uint64_t* elements) noexcept {
    if (handle != nullptr) {
        *handle = nullptr;
    }
    if (payload != nullptr) {
        *payload = nullptr;
    }
    if (user_header != nullptr) {
        *user_header = nullptr;
    }
    if (elements != nullptr) {
        *elements = 0U;
    }
    return unsupported_transport();
}

void sample_mut_drop(SampleMutHandle /*handle*/) noexcept {}

Error pub_sub_send(PublisherHandle, SampleMutHandle, std::uint64_t* recipients) noexcept {
    if (recipients != nullptr) {
        *recipients = 0U;
    }
    return unsupported_transport();
}

Error pub_sub_send_copy(PublisherHandle, const void*, std::size_t,
                        std::uint64_t* recipients) noexcept {
    if (recipients != nullptr) {
        *recipients = 0U;
    }
    return unsupported_transport();
}

Error pub_sub_receive(SubscriberHandle, SampleHandle* handle, const void** payload,
                      const void** user_header, std::uint64_t* payload_bytes,
                      std::uint64_t* elements) noexcept {
    if (handle != nullptr) {
        *handle = nullptr;
    }
    if (payload != nullptr) {
        *payload = nullptr;
    }
    if (user_header != nullptr) {
        *user_header = nullptr;
    }
    if (payload_bytes != nullptr) {
        *payload_bytes = 0U;
    }
    if (elements != nullptr) {
        *elements = 0U;
    }
    return unsupported_transport();
}

void sample_drop(SampleHandle /*handle*/) noexcept {}

// ---------------------------------------------------------------------------
// Event notification and WaitSet
// ---------------------------------------------------------------------------

Error event_notifier_create(NodeHandle, ServiceNameHandle, std::uint64_t, std::uint64_t,
                            std::uint64_t, EventNotifierHandle* out) noexcept {
    if (out != nullptr) {
        *out = nullptr;
    }
    return unsupported_transport();
}

void event_notifier_drop(EventNotifierHandle /*handle*/) noexcept {}

Error event_notifier_notify(EventNotifierHandle, bool, std::uint64_t) noexcept {
    return unsupported_transport();
}

Error event_listener_create(NodeHandle, ServiceNameHandle, std::uint64_t, std::uint64_t,
                            std::uint64_t, EventListenerHandle* out) noexcept {
    if (out != nullptr) {
        *out = nullptr;
    }
    return unsupported_transport();
}

void event_listener_drop(EventListenerHandle /*handle*/) noexcept {}

Error event_listener_try_wait(EventListenerHandle, EventCallback, void*,
                              std::uint64_t* activations) noexcept {
    if (activations != nullptr) {
        *activations = 0U;
    }
    return unsupported_transport();
}

Error event_listener_blocking_wait(EventListenerHandle, EventCallback, void*,
                                   std::uint64_t* activations) noexcept {
    if (activations != nullptr) {
        *activations = 0U;
    }
    return unsupported_transport();
}

Error wait_set_create(bool, WaitSetHandle* out) noexcept {
    if (out != nullptr) {
        *out = nullptr;
    }
    return unsupported_transport();
}

void wait_set_drop(WaitSetHandle /*handle*/) noexcept {}

std::uint64_t wait_set_capacity(WaitSetHandle) noexcept {
    return 0U;
}
std::uint64_t wait_set_len(WaitSetHandle) noexcept {
    return 0U;
}
bool wait_set_is_empty(WaitSetHandle) noexcept {
    return true;
}

Error wait_set_attach_notification(WaitSetHandle, EventListenerHandle,
                                   WaitSetGuardHandle* out) noexcept {
    if (out != nullptr) {
        *out = nullptr;
    }
    return unsupported_transport();
}

Error wait_set_attach_deadline(WaitSetHandle, EventListenerHandle, std::uint64_t,
                               WaitSetGuardHandle* out) noexcept {
    if (out != nullptr) {
        *out = nullptr;
    }
    return unsupported_transport();
}

Error wait_set_attach_interval(WaitSetHandle, std::uint64_t, WaitSetGuardHandle* out) noexcept {
    if (out != nullptr) {
        *out = nullptr;
    }
    return unsupported_transport();
}

void wait_set_guard_drop(WaitSetGuardHandle /*handle*/) noexcept {}

Error wait_set_attachment_id_from_guard(WaitSetGuardHandle,
                                        WaitSetAttachmentIdHandle* out) noexcept {
    if (out != nullptr) {
        *out = nullptr;
    }
    return unsupported_transport();
}

void wait_set_attachment_id_drop(WaitSetAttachmentIdHandle /*handle*/) noexcept {}
bool wait_set_attachment_id_has_event_from(WaitSetAttachmentIdHandle, WaitSetGuardHandle) noexcept {
    return false;
}
bool wait_set_attachment_id_has_missed_deadline(WaitSetAttachmentIdHandle,
                                                WaitSetGuardHandle) noexcept {
    return false;
}
std::size_t wait_set_attachment_id_hash(WaitSetAttachmentIdHandle) noexcept {
    return 0U;
}

Error wait_set_wait_and_process(WaitSetHandle, WaitSetCallback, void*) noexcept {
    return unsupported_transport();
}

Error wait_set_wait_and_process_once(WaitSetHandle, WaitSetCallback, void*) noexcept {
    return unsupported_transport();
}

Error wait_set_wait_and_process_once_with_timeout(WaitSetHandle, WaitSetCallback, void*,
                                                  std::uint64_t) noexcept {
    return unsupported_transport();
}

// ---------------------------------------------------------------------------
// Request-response (Method)
// ---------------------------------------------------------------------------

Error request_response_client_create(NodeHandle, ServiceNameHandle, const char*, std::size_t,
                                     std::size_t, const char*, std::size_t, std::size_t,
                                     ClientHandle* out) noexcept {
    if (out != nullptr) {
        *out = nullptr;
    }
    return unsupported_transport();
}

void client_drop(ClientHandle /*handle*/) noexcept {}

Error client_send_copy(ClientHandle, const void*, std::size_t,
                       PendingResponseHandle* out) noexcept {
    if (out != nullptr) {
        *out = nullptr;
    }
    return unsupported_transport();
}

Error pending_response_receive(PendingResponseHandle, void*, std::size_t,
                               bool* has_response) noexcept {
    if (has_response != nullptr) {
        *has_response = false;
    }
    return unsupported_transport();
}

void pending_response_drop(PendingResponseHandle /*handle*/) noexcept {}

Error request_response_server_create(NodeHandle, ServiceNameHandle, const char*, std::size_t,
                                     std::size_t, const char*, std::size_t, std::size_t,
                                     ServerHandle* out) noexcept {
    if (out != nullptr) {
        *out = nullptr;
    }
    return unsupported_transport();
}

void server_drop(ServerHandle /*handle*/) noexcept {}

Error server_receive(ServerHandle, ActiveRequestHandle* out, const void** payload) noexcept {
    if (out != nullptr) {
        *out = nullptr;
    }
    if (payload != nullptr) {
        *payload = nullptr;
    }
    return unsupported_transport();
}

void active_request_drop(ActiveRequestHandle /*handle*/) noexcept {}

Error active_request_send_copy(ActiveRequestHandle, const void*, std::size_t) noexcept {
    return unsupported_transport();
}

// ---------------------------------------------------------------------------
// Field / blackboard
// ---------------------------------------------------------------------------

Error field_create(NodeHandle, ServiceNameHandle, const void*, const char*, std::size_t,
                   std::size_t, KeyEqualFn, const void*, const char*, std::size_t, std::size_t,
                   BlackboardWriterHandle* out_writer, BlackboardEntryMutHandle* out_entry,
                   std::uint64_t* out_entry_id) noexcept {
    if (out_writer != nullptr) {
        *out_writer = nullptr;
    }
    if (out_entry != nullptr) {
        *out_entry = nullptr;
    }
    if (out_entry_id != nullptr) {
        *out_entry_id = 0U;
    }
    return unsupported_transport();
}

void field_writer_drop(BlackboardWriterHandle /*handle*/) noexcept {}
void field_entry_mut_drop(BlackboardEntryMutHandle /*handle*/) noexcept {}
void field_entry_update(BlackboardEntryMutHandle, const void*, std::size_t, std::size_t) noexcept {}

Error field_listener_open(NodeHandle, ServiceNameHandle, const void*, const char*, std::size_t,
                          std::size_t, KeyEqualFn, const char*, std::size_t, std::size_t,
                          BlackboardReaderHandle* out_reader,
                          BlackboardEntryHandle* out_entry) noexcept {
    if (out_reader != nullptr) {
        *out_reader = nullptr;
    }
    if (out_entry != nullptr) {
        *out_entry = nullptr;
    }
    return unsupported_transport();
}

void field_reader_drop(BlackboardReaderHandle /*handle*/) noexcept {}
void field_entry_drop(BlackboardEntryHandle /*handle*/) noexcept {}
void field_entry_get(BlackboardEntryHandle, void*, std::size_t, std::size_t) noexcept {}

} // namespace nexigen::com::backend

namespace nexigen::com {

Result<RawSubscriber> RawSubscriber::create(const ServiceName& /*name*/,
                                            std::uint64_t /*buffer_size*/) {
    return std::unexpected(Error::CreationFailed);
}

RawSubscriber::RawSubscriber(RawSubscriber&& other) noexcept
    : node_(other.node_), service_name_(other.service_name_), service_(other.service_),
      subscriber_(other.subscriber_), sample_(other.sample_), payload_size_(other.payload_size_),
      user_header_size_(other.user_header_size_), dynamic_payload_(other.dynamic_payload_),
      payload_type_(std::move(other.payload_type_)),
      service_name_text_(std::move(other.service_name_text_)) {
    other.node_ = nullptr;
    other.service_name_ = nullptr;
    other.service_ = nullptr;
    other.subscriber_ = nullptr;
    other.sample_ = nullptr;
}

RawSubscriber& RawSubscriber::operator=(RawSubscriber&& other) noexcept {
    if (this != &other) {
        node_ = other.node_;
        service_name_ = other.service_name_;
        service_ = other.service_;
        subscriber_ = other.subscriber_;
        sample_ = other.sample_;
        payload_size_ = other.payload_size_;
        user_header_size_ = other.user_header_size_;
        dynamic_payload_ = other.dynamic_payload_;
        payload_type_ = std::move(other.payload_type_);
        service_name_text_ = std::move(other.service_name_text_);
        other.node_ = nullptr;
        other.service_name_ = nullptr;
        other.service_ = nullptr;
        other.subscriber_ = nullptr;
        other.sample_ = nullptr;
    }
    return *this;
}

RawSubscriber::~RawSubscriber() = default;

Result<std::optional<RawSubscriber::Sample>> RawSubscriber::receive() noexcept {
    return std::unexpected(Error::CreationFailed);
}

} // namespace nexigen::com
