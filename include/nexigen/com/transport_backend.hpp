// nexigen::com — transport-neutral facade ABI and private backend SPI
// (change com-transport-backend-seam; spec com/transport-backend).
//
// This installed header is the only transport seam visible to the public
// facade. It declares opaque pointer handles and transport-neutral entry
// declarations in `nexigen::com::backend`; it intentionally includes no
// transport header. One backend (selected at configure time through
// `NEXIGEN_COM_BACKEND`) implements every declaration below in a private
// compiled unit under `src/com/backend/`.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <typeinfo> // NX_ALLOW_RTTI COM wire identity

namespace nexigen::com {
/// @brief Forward declaration of the COM error vocabulary (defined in
/// com/pubsub/error.hpp).
enum class Error : std::uint8_t;
} // namespace nexigen::com

namespace nexigen::com::backend {

/// @brief Opaque handles owned by the selected backend.
using NodeHandle = void*;
using ServiceNameHandle = void*;
using WaitSetHandle = void*;
using WaitSetGuardHandle = void*;
using WaitSetAttachmentIdHandle = void*;
using EventNotifierHandle = void*;
using EventListenerHandle = void*;
using PublisherHandle = void*;
using SubscriberHandle = void*;
using SampleHandle = void*;
using SampleMutHandle = void*;
using ClientHandle = void*;
using ServerHandle = void*;
using PendingResponseHandle = void*;
using ActiveRequestHandle = void*;
using BlackboardWriterHandle = void*;
using BlackboardEntryMutHandle = void*;
using BlackboardReaderHandle = void*;
using BlackboardEntryHandle = void*;

/// @brief Key equality callback for blackboard services.
using KeyEqualFn = bool (*)(const void*, const void*);

/// @brief Event listener activation callback (one call per unique event id).
using EventCallback = void (*)(void* context, std::uint64_t event_id);

/// @brief WaitSet activation callback; `false` stops the wait loop.
using WaitSetCallback = bool (*)(void* context, WaitSetAttachmentIdHandle attachment_id);

/// @brief Wire type identity helper matching the legacy transport naming.
///
/// Preserves `T::IOX2_TYPE_NAME`, the native `u8`..`f64` spellings, the
/// `void -> "()"` mapping and the `__cxx__abi__<typeid(T).name()>` fallback so
/// raw-service interoperability and layout checks stay byte-compatible.
///
/// @tparam T Payload, user-header or request/response type being described.
/// @return NUL-terminated wire type name with static or cached lifetime.
template <typename T> [[nodiscard]] inline const char* wire_type_name() noexcept {
    if constexpr (std::is_same_v<T, void>) {
        return "()";
    } else if constexpr (requires { T::IOX2_TYPE_NAME; }) {
        return T::IOX2_TYPE_NAME;
    } else if constexpr (std::is_same_v<T, std::uint8_t>) {
        return "u8";
    } else if constexpr (std::is_same_v<T, std::uint16_t>) {
        return "u16";
    } else if constexpr (std::is_same_v<T, std::uint32_t>) {
        return "u32";
    } else if constexpr (std::is_same_v<T, std::uint64_t>) {
        return "u64";
    } else if constexpr (std::is_same_v<T, std::int8_t>) {
        return "i8";
    } else if constexpr (std::is_same_v<T, std::int16_t>) {
        return "i16";
    } else if constexpr (std::is_same_v<T, std::int32_t>) {
        return "i32";
    } else if constexpr (std::is_same_v<T, std::int64_t>) {
        return "i64";
    } else if constexpr (std::is_same_v<T, float>) {
        return "f32";
    } else if constexpr (std::is_same_v<T, double>) {
        return "f64";
    } else {
#if defined(__GXX_RTTI) || (defined(__clang__) && __has_feature(cxx_rtti))
        static const std::string type_name =
            std::string("__cxx__abi__") + typeid(T).name(); // NX_ALLOW_RTTI COM wire identity
        return type_name.c_str();
#else
        // COM-free builds compile the installed headers without RTTI; the
        // transport seam is never called there.
        return "__cxx__abi__unavailable";
#endif
    }
}

/// @brief Type-size helper mapping `void` to the legacy empty-header layout.
///
/// @tparam T Type whose wire layout is queried.
/// @return `sizeof(T)`, or 0 for `void`.
template <typename T> [[nodiscard]] consteval std::size_t wire_type_size() noexcept {
    if constexpr (std::is_void_v<T>) {
        return 0U;
    } else {
        return sizeof(T);
    }
}

/// @brief Alignment helper mapping `void` to the legacy empty-header layout.
///
/// @tparam T Type whose wire alignment is queried.
/// @return `alignof(T)`, or 1 for `void`.
template <typename T> [[nodiscard]] consteval std::size_t wire_type_alignment() noexcept {
    if constexpr (std::is_void_v<T>) {
        return 1U;
    } else {
        return alignof(T);
    }
}

// ---------------------------------------------------------------------------
// Node, service name and service inspection
// ---------------------------------------------------------------------------

/// @brief Create a transport node and write its opaque handle.
/// @param out Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error node_create(NodeHandle* out) noexcept;
/// @brief Release an owned node handle (null is a no-op).
/// @param handle Backend argument for the operation.
void node_drop(NodeHandle handle) noexcept;
/// @brief Copy the node diagnostic name into a caller buffer.
/// @param handle Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @param capacity Backend argument for the operation.
/// @return Number of bytes/elements or the hash value.
std::size_t node_name_copy(NodeHandle handle, char* out, std::size_t capacity) noexcept;

/// @brief Validate text and create an opaque transport service name.
/// @param text Backend argument for the operation.
/// @param length Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error service_name_create(const char* text, std::size_t length,
                                        ServiceNameHandle* out) noexcept;
/// @brief Release an owned service-name handle.
/// @param handle Backend argument for the operation.
void service_name_drop(ServiceNameHandle handle) noexcept;
/// @brief Clone an owned service-name handle.
/// @param source Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error service_name_clone(ServiceNameHandle source, ServiceNameHandle* out) noexcept;
/// @brief Copy service-name text into a caller buffer.
/// @param handle Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @param capacity Backend argument for the operation.
/// @return Number of bytes/elements or the hash value.
std::size_t service_name_copy(ServiceNameHandle handle, char* out, std::size_t capacity) noexcept;
/// @brief Compare two opaque service names by text.
/// @param lhs Backend argument for the operation.
/// @param rhs Backend argument for the operation.
/// @return `true` when the query succeeds.
[[nodiscard]] bool service_name_equal(ServiceNameHandle lhs, ServiceNameHandle rhs) noexcept;

/// @brief Query an existing publish-subscribe service static shape.
/// @param node Backend argument for the operation.
/// @param service_name Backend argument for the operation.
/// @param max_subscribers Backend argument for the operation.
/// @param max_publishers Backend argument for the operation.
/// @param max_nodes Backend argument for the operation.
/// @param buffer_depth Backend argument for the operation.
/// @param history Backend argument for the operation.
/// @param safe_overflow Backend argument for the operation.
/// @return `true` when the query succeeds.
[[nodiscard]] bool query_pub_sub_service_shape(NodeHandle node, const char* service_name,
                                               std::uint64_t* max_subscribers,
                                               std::uint64_t* max_publishers,
                                               std::uint64_t* max_nodes,
                                               std::uint64_t* buffer_depth, std::uint64_t* history,
                                               bool* safe_overflow) noexcept;

// ---------------------------------------------------------------------------
// Publish-subscribe
// ---------------------------------------------------------------------------

/// @brief Create or open a publisher service endpoint.
/// @param node Backend argument for the operation.
/// @param name Backend argument for the operation.
/// @param dynamic_payload Backend argument for the operation.
/// @param payload_type_name Backend argument for the operation.
/// @param payload_size Backend argument for the operation.
/// @param payload_alignment Backend argument for the operation.
/// @param user_header_type_name Backend argument for the operation.
/// @param user_header_size Backend argument for the operation.
/// @param user_header_alignment Backend argument for the operation.
/// @param max_subscribers Backend argument for the operation.
/// @param max_publishers Backend argument for the operation.
/// @param max_nodes Backend argument for the operation.
/// @param subscriber_max_buffer_size Backend argument for the operation.
/// @param history_size Backend argument for the operation.
/// @param enable_safe_overflow Backend argument for the operation.
/// @param initial_max_slice_len Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error pub_sub_publisher_create(
    NodeHandle node, ServiceNameHandle name, bool dynamic_payload, const char* payload_type_name,
    std::size_t payload_size, std::size_t payload_alignment, const char* user_header_type_name,
    std::size_t user_header_size, std::size_t user_header_alignment, std::uint64_t max_subscribers,
    std::uint64_t max_publishers, std::uint64_t max_nodes, std::uint64_t subscriber_max_buffer_size,
    std::uint64_t history_size, bool enable_safe_overflow, std::uint64_t initial_max_slice_len,
    PublisherHandle* out) noexcept;
/// @brief Release an owned publisher handle.
/// @param handle Backend argument for the operation.
void publisher_drop(PublisherHandle handle) noexcept;

/// @brief Create or open a subscriber service endpoint.
/// @param node Backend argument for the operation.
/// @param name Backend argument for the operation.
/// @param dynamic_payload Backend argument for the operation.
/// @param payload_type_name Backend argument for the operation.
/// @param payload_size Backend argument for the operation.
/// @param payload_alignment Backend argument for the operation.
/// @param user_header_type_name Backend argument for the operation.
/// @param user_header_size Backend argument for the operation.
/// @param user_header_alignment Backend argument for the operation.
/// @param max_subscribers Backend argument for the operation.
/// @param max_publishers Backend argument for the operation.
/// @param max_nodes Backend argument for the operation.
/// @param subscriber_max_buffer_size Backend argument for the operation.
/// @param history_size Backend argument for the operation.
/// @param enable_safe_overflow Backend argument for the operation.
/// @param subscriber_buffer_size Backend argument for the operation.
/// @param subscriber_history_request Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error pub_sub_subscriber_create(
    NodeHandle node, ServiceNameHandle name, bool dynamic_payload, const char* payload_type_name,
    std::size_t payload_size, std::size_t payload_alignment, const char* user_header_type_name,
    std::size_t user_header_size, std::size_t user_header_alignment, std::uint64_t max_subscribers,
    std::uint64_t max_publishers, std::uint64_t max_nodes, std::uint64_t subscriber_max_buffer_size,
    std::uint64_t history_size, bool enable_safe_overflow, std::uint64_t subscriber_buffer_size,
    std::uint64_t subscriber_history_request, SubscriberHandle* out) noexcept;
/// @brief Release an owned subscriber handle.
/// @param handle Backend argument for the operation.
void subscriber_drop(SubscriberHandle handle) noexcept;

/// @brief Loan one uninitialized sample slot and expose its raw buffers.
/// @param publisher Backend argument for the operation.
/// @param number_of_elements Backend argument for the operation.
/// @param handle Backend argument for the operation.
/// @param payload Backend argument for the operation.
/// @param user_header Backend argument for the operation.
/// @param elements Backend argument for the operation.
/// @return `com::Error::Ok` on success or a structured backend error.
[[nodiscard]] Error pub_sub_loan(PublisherHandle publisher, std::uint64_t number_of_elements,
                                 SampleMutHandle* handle, void** payload, void** user_header,
                                 std::uint64_t* elements) noexcept;
/// @brief Drop an unsent loaned sample slot.
/// @param handle Backend argument for the operation.
void sample_mut_drop(SampleMutHandle handle) noexcept;
/// @brief Send a loaned sample, consuming its handle.
/// @param publisher Backend argument for the operation.
/// @param sample Backend argument for the operation.
/// @param recipients Backend argument for the operation.
/// @return `com::Error::Ok` on success or a structured backend error.
[[nodiscard]] Error pub_sub_send(PublisherHandle publisher, SampleMutHandle sample,
                                 std::uint64_t* recipients) noexcept;
/// @brief Copy a fixed payload into one sample and send it.
/// @param publisher Backend argument for the operation.
/// @param payload Backend argument for the operation.
/// @param payload_size Backend argument for the operation.
/// @param recipients Backend argument for the operation.
/// @return Number of bytes/elements or the hash value.
[[nodiscard]] Error pub_sub_send_copy(PublisherHandle publisher, const void* payload,
                                      std::size_t payload_size, std::uint64_t* recipients) noexcept;
/// @brief Receive the next available sample into raw views.
/// @param subscriber Backend argument for the operation.
/// @param handle Backend argument for the operation.
/// @param payload Backend argument for the operation.
/// @param user_header Backend argument for the operation.
/// @param payload_bytes Backend argument for the operation.
/// @param elements Backend argument for the operation.
/// @return `com::Error::Ok` on success or a structured backend error.
[[nodiscard]] Error pub_sub_receive(SubscriberHandle subscriber, SampleHandle* handle,
                                    const void** payload, const void** user_header,
                                    std::uint64_t* payload_bytes, std::uint64_t* elements) noexcept;
/// @brief Release a received sample handle.
/// @param handle Backend argument for the operation.
void sample_drop(SampleHandle handle) noexcept;

// ---------------------------------------------------------------------------
// Event notification
// ---------------------------------------------------------------------------

/// @brief Create or open an event notifier endpoint.
/// @param node Backend argument for the operation.
/// @param name Backend argument for the operation.
/// @param max_listeners Backend argument for the operation.
/// @param max_notifiers Backend argument for the operation.
/// @param max_nodes Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error event_notifier_create(NodeHandle node, ServiceNameHandle name,
                                          std::uint64_t max_listeners, std::uint64_t max_notifiers,
                                          std::uint64_t max_nodes,
                                          EventNotifierHandle* out) noexcept;
/// @brief Release an owned event notifier handle.
/// @param handle Backend argument for the operation.
void event_notifier_drop(EventNotifierHandle handle) noexcept;
/// @brief Notify listeners with the default or a custom event id.
/// @param handle Backend argument for the operation.
/// @param custom_event_id Backend argument for the operation.
/// @param event_id Backend argument for the operation.
/// @return `com::Error::Ok` on success or a structured backend error.
[[nodiscard]] Error event_notifier_notify(EventNotifierHandle handle, bool custom_event_id,
                                          std::uint64_t event_id) noexcept;

/// @brief Create or open an event listener endpoint.
/// @param node Backend argument for the operation.
/// @param name Backend argument for the operation.
/// @param max_listeners Backend argument for the operation.
/// @param max_notifiers Backend argument for the operation.
/// @param max_nodes Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error event_listener_create(NodeHandle node, ServiceNameHandle name,
                                          std::uint64_t max_listeners, std::uint64_t max_notifiers,
                                          std::uint64_t max_nodes,
                                          EventListenerHandle* out) noexcept;
/// @brief Release an owned event listener handle.
/// @param handle Backend argument for the operation.
void event_listener_drop(EventListenerHandle handle) noexcept;
/// @brief Try to consume pending listener activations.
/// @param handle Backend argument for the operation.
/// @param callback Backend argument for the operation.
/// @param context Backend argument for the operation.
/// @param activations Backend argument for the operation.
/// @return `com::Error::Ok` on success or a structured backend error.
[[nodiscard]] Error event_listener_try_wait(EventListenerHandle handle, EventCallback callback,
                                            void* context, std::uint64_t* activations) noexcept;
/// @brief Block until listener activations arrive.
/// @param handle Backend argument for the operation.
/// @param callback Backend argument for the operation.
/// @param context Backend argument for the operation.
/// @param activations Backend argument for the operation.
/// @return `com::Error::Ok` on success or a structured backend error.
[[nodiscard]] Error event_listener_blocking_wait(EventListenerHandle handle, EventCallback callback,
                                                 void* context,
                                                 std::uint64_t* activations) noexcept;

// ---------------------------------------------------------------------------
// WaitSet
// ---------------------------------------------------------------------------

/// @brief Create a backend wait set, optionally disabling signal handling.
/// @param disable_signal_handling Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error wait_set_create(bool disable_signal_handling, WaitSetHandle* out) noexcept;
/// @brief Release an owned wait-set handle.
/// @param handle Backend argument for the operation.
void wait_set_drop(WaitSetHandle handle) noexcept;
std::uint64_t wait_set_capacity(WaitSetHandle handle) noexcept;
std::uint64_t wait_set_len(WaitSetHandle handle) noexcept;
/// @brief Report whether the wait set has no attachments.
/// @param handle Backend argument for the operation.
/// @return `true` when the query succeeds.
bool wait_set_is_empty(WaitSetHandle handle) noexcept;
/// @brief Attach an event listener notification source and return its guard.
/// @param handle Backend argument for the operation.
/// @param listener Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error wait_set_attach_notification(WaitSetHandle handle, EventListenerHandle listener,
                                                 WaitSetGuardHandle* out) noexcept;
/// @brief Attach an event listener deadline source and return its guard.
/// @param handle Backend argument for the operation.
/// @param listener Backend argument for the operation.
/// @param timeout_ms Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error wait_set_attach_deadline(WaitSetHandle handle, EventListenerHandle listener,
                                             std::uint64_t timeout_ms,
                                             WaitSetGuardHandle* out) noexcept;
/// @brief Attach a periodic interval source and return its guard.
/// @param handle Backend argument for the operation.
/// @param interval_ms Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error wait_set_attach_interval(WaitSetHandle handle, std::uint64_t interval_ms,
                                             WaitSetGuardHandle* out) noexcept;
/// @brief Detach and release an owned wait-set guard.
/// @param handle Backend argument for the operation.
void wait_set_guard_drop(WaitSetGuardHandle handle) noexcept;
/// @brief Create an opaque attachment id for a guard.
/// @param guard Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @return `com::Error::Ok` on success or a structured backend error.
[[nodiscard]] Error wait_set_attachment_id_from_guard(WaitSetGuardHandle guard,
                                                      WaitSetAttachmentIdHandle* out) noexcept;
/// @brief Release an owned wait-set attachment id.
/// @param handle Backend argument for the operation.
void wait_set_attachment_id_drop(WaitSetAttachmentIdHandle handle) noexcept;
/// @brief Check whether an attachment id fired for a guard.
/// @param id Backend argument for the operation.
/// @param guard Backend argument for the operation.
/// @return `true` when the query succeeds.
[[nodiscard]] bool wait_set_attachment_id_has_event_from(WaitSetAttachmentIdHandle id,
                                                         WaitSetGuardHandle guard) noexcept;
/// @brief Check whether a guard deadline was missed.
/// @param id Backend argument for the operation.
/// @param guard Backend argument for the operation.
/// @return `true` when the query succeeds.
[[nodiscard]] bool wait_set_attachment_id_has_missed_deadline(WaitSetAttachmentIdHandle id,
                                                              WaitSetGuardHandle guard) noexcept;
/// @brief Hash an opaque attachment id.
/// @param id Backend argument for the operation.
/// @return Number of bytes/elements or the hash value.
std::size_t wait_set_attachment_id_hash(WaitSetAttachmentIdHandle id) noexcept;
/// @brief Block in the wait set and dispatch all fired sources.
/// @param handle Backend argument for the operation.
/// @param callback Backend argument for the operation.
/// @param context Backend argument for the operation.
/// @return `Error::Ok` after dispatch, or a mapped backend error.
[[nodiscard]] Error wait_set_wait_and_process(WaitSetHandle handle, WaitSetCallback callback,
                                              void* context) noexcept;
/// @brief Process one wait-set dispatch cycle.
/// @param handle Backend argument for the operation.
/// @param callback Backend argument for the operation.
/// @param context Backend argument for the operation.
/// @return `Error::Ok` after dispatch, or a mapped backend error.
[[nodiscard]] Error wait_set_wait_and_process_once(WaitSetHandle handle, WaitSetCallback callback,
                                                   void* context) noexcept;
/// @brief Process one wait-set cycle with a timeout.
/// @param handle Backend argument for the operation.
/// @param callback Backend argument for the operation.
/// @param context Backend argument for the operation.
/// @param timeout_ms Backend argument for the operation.
/// @return `Error::Ok` after dispatch, or a mapped backend error.
[[nodiscard]] Error wait_set_wait_and_process_once_with_timeout(WaitSetHandle handle,
                                                                WaitSetCallback callback,
                                                                void* context,
                                                                std::uint64_t timeout_ms) noexcept;

// ---------------------------------------------------------------------------
// Request-response (Method)
// ---------------------------------------------------------------------------

/// @brief Create or open a request-response client endpoint.
/// @param node Backend argument for the operation.
/// @param name Backend argument for the operation.
/// @param request_type_name Backend argument for the operation.
/// @param request_size Backend argument for the operation.
/// @param request_alignment Backend argument for the operation.
/// @param response_type_name Backend argument for the operation.
/// @param response_size Backend argument for the operation.
/// @param response_alignment Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error request_response_client_create(
    NodeHandle node, ServiceNameHandle name, const char* request_type_name,
    std::size_t request_size, std::size_t request_alignment, const char* response_type_name,
    std::size_t response_size, std::size_t response_alignment, ClientHandle* out) noexcept;
/// @brief Release an owned client handle.
/// @param handle Backend argument for the operation.
void client_drop(ClientHandle handle) noexcept;
/// @brief Copy and send a request, returning a pending response handle.
/// @param client Backend argument for the operation.
/// @param request Backend argument for the operation.
/// @param request_size Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @return Number of bytes/elements or the hash value.
[[nodiscard]] Error client_send_copy(ClientHandle client, const void* request,
                                     std::size_t request_size, PendingResponseHandle* out) noexcept;
/// @brief Try to receive a pending response payload.
/// @param pending Backend argument for the operation.
/// @param response Backend argument for the operation.
/// @param response_size Backend argument for the operation.
/// @param has_response Backend argument for the operation.
/// @return `com::Error::Ok` on success or a structured backend error.
[[nodiscard]] Error pending_response_receive(PendingResponseHandle pending, void* response,
                                             std::size_t response_size,
                                             bool* has_response) noexcept;
/// @brief Release an owned pending response handle.
/// @param handle Backend argument for the operation.
void pending_response_drop(PendingResponseHandle handle) noexcept;

/// @brief Create or open a request-response server endpoint.
/// @param node Backend argument for the operation.
/// @param name Backend argument for the operation.
/// @param request_type_name Backend argument for the operation.
/// @param request_size Backend argument for the operation.
/// @param request_alignment Backend argument for the operation.
/// @param response_type_name Backend argument for the operation.
/// @param response_size Backend argument for the operation.
/// @param response_alignment Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error request_response_server_create(
    NodeHandle node, ServiceNameHandle name, const char* request_type_name,
    std::size_t request_size, std::size_t request_alignment, const char* response_type_name,
    std::size_t response_size, std::size_t response_alignment, ServerHandle* out) noexcept;
/// @brief Release an owned server handle.
/// @param handle Backend argument for the operation.
void server_drop(ServerHandle handle) noexcept;
/// @brief Receive the next active server request.
/// @param server Backend argument for the operation.
/// @param out Backend argument for the operation.
/// @param payload Backend argument for the operation.
/// @return `com::Error::Ok` on success or a structured backend error.
[[nodiscard]] Error server_receive(ServerHandle server, ActiveRequestHandle* out,
                                   const void** payload) noexcept;
/// @brief Release an owned active request handle.
/// @param handle Backend argument for the operation.
void active_request_drop(ActiveRequestHandle handle) noexcept;
/// @brief Copy a response into an active request.
/// @param request Backend argument for the operation.
/// @param response Backend argument for the operation.
/// @param response_size Backend argument for the operation.
/// @return Number of bytes/elements or the hash value.
[[nodiscard]] Error active_request_send_copy(ActiveRequestHandle request, const void* response,
                                             std::size_t response_size) noexcept;

// ---------------------------------------------------------------------------
// Field / blackboard
// ---------------------------------------------------------------------------

/// @brief Create a blackboard field writer and initial entry.
/// @param node Backend argument for the operation.
/// @param name Backend argument for the operation.
/// @param key Backend argument for the operation.
/// @param key_type_name Backend argument for the operation.
/// @param key_size Backend argument for the operation.
/// @param key_alignment Backend argument for the operation.
/// @param key_equal Backend argument for the operation.
/// @param initial_value Backend argument for the operation.
/// @param value_type_name Backend argument for the operation.
/// @param value_size Backend argument for the operation.
/// @param value_alignment Backend argument for the operation.
/// @param out_writer Backend argument for the operation.
/// @param out_entry Backend argument for the operation.
/// @param out_entry_id Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error
field_create(NodeHandle node, ServiceNameHandle name, const void* key, const char* key_type_name,
             std::size_t key_size, std::size_t key_alignment, KeyEqualFn key_equal,
             const void* initial_value, const char* value_type_name, std::size_t value_size,
             std::size_t value_alignment, BlackboardWriterHandle* out_writer,
             BlackboardEntryMutHandle* out_entry, std::uint64_t* out_entry_id) noexcept;
/// @brief Release an owned blackboard writer handle.
/// @param handle Backend argument for the operation.
void field_writer_drop(BlackboardWriterHandle handle) noexcept;
/// @brief Release an owned mutable blackboard entry handle.
/// @param handle Backend argument for the operation.
void field_entry_mut_drop(BlackboardEntryMutHandle handle) noexcept;
/// @brief Update a mutable blackboard entry value.
/// @param handle Backend argument for the operation.
/// @param value Backend argument for the operation.
/// @param value_size Backend argument for the operation.
/// @param value_alignment Backend argument for the operation.
/// @return `com::Error::Ok` on success or a structured backend error.
void field_entry_update(BlackboardEntryMutHandle handle, const void* value, std::size_t value_size,
                        std::size_t value_alignment) noexcept;
/// @brief Open a reader and blackboard entry for a field.
/// @param node Backend argument for the operation.
/// @param name Backend argument for the operation.
/// @param key Backend argument for the operation.
/// @param key_type_name Backend argument for the operation.
/// @param key_size Backend argument for the operation.
/// @param key_alignment Backend argument for the operation.
/// @param key_equal Backend argument for the operation.
/// @param value_type_name Backend argument for the operation.
/// @param value_size Backend argument for the operation.
/// @param value_alignment Backend argument for the operation.
/// @param out_reader Backend argument for the operation.
/// @param out_entry Backend argument for the operation.
/// @return `Error::Ok` on success, or a structured `com::Error` mapped by the backend.
[[nodiscard]] Error field_listener_open(NodeHandle node, ServiceNameHandle name, const void* key,
                                        const char* key_type_name, std::size_t key_size,
                                        std::size_t key_alignment, KeyEqualFn key_equal,
                                        const char* value_type_name, std::size_t value_size,
                                        std::size_t value_alignment,
                                        BlackboardReaderHandle* out_reader,
                                        BlackboardEntryHandle* out_entry) noexcept;
/// @brief Release an owned blackboard reader handle.
/// @param handle Backend argument for the operation.
void field_reader_drop(BlackboardReaderHandle handle) noexcept;
/// @brief Release an owned blackboard entry handle.
/// @param handle Backend argument for the operation.
void field_entry_drop(BlackboardEntryHandle handle) noexcept;
/// @brief Copy the current blackboard entry value.
/// @param handle Backend argument for the operation.
/// @param value Backend argument for the operation.
/// @param value_size Backend argument for the operation.
/// @param value_alignment Backend argument for the operation.
/// @return `com::Error::Ok` on success or a structured backend error.
void field_entry_get(BlackboardEntryHandle handle, void* value, std::size_t value_size,
                     std::size_t value_alignment) noexcept;

} // namespace nexigen::com::backend
