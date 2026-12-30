// nexigen::com — private iceoryx2 backend implementation (change
// com-transport-backend-seam; spec com/transport-backend).
//
// Compiled only for the default `NEXIGEN_COM_BACKEND=iceoryx2` selection. All
// transport mechanics (type-erased C-API descriptors, raw sample pointers,
// waitset callbacks, error mapping) live here; public facade headers never
// include or name the transport.
#include <nexigen/com/transport_backend.hpp>

#include <cstdlib>
#include <cstring>
#include <functional>
#include <limits>
#include <new>
#include <string>

#include <iox2/iceoryx2.hpp>
#include <iox2/iceoryx2.h>

#include <nexigen/com/pubsub/node.hpp>

#include "error_mapping.hpp"

namespace nexigen::com::backend {
namespace {

template <typename Enum> [[nodiscard]] Error map_status(int status) noexcept {
    if (status == IOX2_OK) {
        return Error::Ok;
    }
    return detail::map_error(iox2::bb::into<Enum>(status));
}

template <typename Handle> [[nodiscard]] Handle as_handle(void* raw) noexcept {
    return static_cast<Handle>(raw);
}

template <typename Handle> [[nodiscard]] void* as_opaque(Handle handle) noexcept {
    return static_cast<void*>(handle);
}

template <typename Handle> [[nodiscard]] Handle* as_handle_ref(void* raw) noexcept {
    return reinterpret_cast<Handle*>(raw);
}

// ---------------------------------------------------------------------------
// Service builder helpers
// ---------------------------------------------------------------------------

// iceoryx2 validates type details only after the service builder has been
// created and has no public drop entry point; mirror its ASCII/TypeName/Layout
// checks before allocating a builder so rejected descriptors fail closed
// without leaking the builder (and its shared-node reference).
constexpr std::size_t kMaxTypeNameLength = 256U;

[[nodiscard]] bool valid_type_name(const char* name) noexcept {
    if (name == nullptr) {
        return false;
    }
    const std::size_t length = std::strlen(name);
    if (length > kMaxTypeNameLength) {
        return false;
    }
    for (std::size_t index = 0U; index < length; ++index) {
        const auto byte = static_cast<unsigned char>(name[index]);
        if (byte == 0U || byte >= 128U) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool valid_type_layout(std::size_t size, std::size_t alignment) noexcept {
    if (alignment == 0U || (alignment & (alignment - 1U)) != 0U) {
        return false;
    }
    constexpr std::size_t max_size =
        static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max());
    return size <= max_size - (alignment - 1U);
}

[[nodiscard]] bool valid_type_details(const char* name, std::size_t size,
                                      std::size_t alignment) noexcept {
    return valid_type_name(name) && valid_type_layout(size, alignment);
}

struct PubSubServiceConfig {
    bool dynamic_payload{false};
    const char* payload_type_name{nullptr};
    std::size_t payload_size{0};
    std::size_t payload_alignment{1};
    const char* user_header_type_name{nullptr};
    std::size_t user_header_size{0};
    std::size_t user_header_alignment{1};
    std::uint64_t max_subscribers{0};
    std::uint64_t max_publishers{0};
    std::uint64_t max_nodes{0};
    std::uint64_t subscriber_max_buffer_size{0};
    std::uint64_t history_size{0};
    bool enable_safe_overflow{false};
};

[[nodiscard]] Error configure_pub_sub_builder(iox2_service_builder_pub_sub_h& builder,
                                              const PubSubServiceConfig& config) noexcept {
    const enum iox2_type_variant_e variant =
        config.dynamic_payload ? iox2_type_variant_e_DYNAMIC : iox2_type_variant_e_FIXED_SIZE;
    int status = iox2_service_builder_pub_sub_set_payload_type_details(
        &builder, variant, config.payload_type_name, std::strlen(config.payload_type_name),
        config.payload_size, config.payload_alignment);
    if (status != IOX2_OK) {
        return Error::CreationFailed;
    }
    status = iox2_service_builder_pub_sub_set_user_header_type_details(
        &builder, iox2_type_variant_e_FIXED_SIZE, config.user_header_type_name,
        std::strlen(config.user_header_type_name), config.user_header_size,
        config.user_header_alignment);
    if (status != IOX2_OK) {
        return Error::CreationFailed;
    }
    if (config.max_subscribers > 0U) {
        iox2_service_builder_pub_sub_set_max_subscribers(&builder, config.max_subscribers);
    }
    if (config.max_publishers > 0U) {
        iox2_service_builder_pub_sub_set_max_publishers(&builder, config.max_publishers);
    }
    if (config.max_nodes > 0U) {
        iox2_service_builder_pub_sub_set_max_nodes(&builder, config.max_nodes);
    }
    if (config.subscriber_max_buffer_size > 0U) {
        iox2_service_builder_pub_sub_set_subscriber_max_buffer_size(
            &builder, config.subscriber_max_buffer_size);
    }
    if (config.history_size > 0U) {
        iox2_service_builder_pub_sub_set_history_size(&builder, config.history_size);
    }
    iox2_service_builder_pub_sub_set_enable_safe_overflow(&builder, config.enable_safe_overflow);
    return Error::Ok;
}

[[nodiscard]] Error open_pub_sub_service(void* node_raw, void* name_raw,
                                         const PubSubServiceConfig& config,
                                         iox2_port_factory_pub_sub_h* service_out) noexcept {
    if (!valid_type_details(config.payload_type_name, config.payload_size,
                            config.payload_alignment) ||
        !valid_type_details(config.user_header_type_name, config.user_header_size,
                            config.user_header_alignment)) {
        return Error::CreationFailed;
    }
    iox2_node_h node = as_handle<iox2_node_h>(node_raw);
    iox2_service_name_h name = as_handle<iox2_service_name_h>(name_raw);
    iox2_service_builder_h builder =
        iox2_node_service_builder(&node, nullptr, iox2_cast_service_name_ptr(name));
    iox2_service_builder_pub_sub_h pub_sub = iox2_service_builder_pub_sub(builder);
    const Error configure_error = configure_pub_sub_builder(pub_sub, config);
    if (configure_error != Error::Ok) {
        return configure_error;
    }
    iox2_port_factory_pub_sub_h service = nullptr;
    const int status = iox2_service_builder_pub_sub_open_or_create(pub_sub, nullptr, &service);
    if (status != IOX2_OK) {
        return map_status<iox2::PublishSubscribeOpenOrCreateError>(status);
    }
    *service_out = service;
    return Error::Ok;
}

[[nodiscard]] PubSubServiceConfig
make_pub_sub_config(bool dynamic_payload, const char* payload_type_name, std::size_t payload_size,
                    std::size_t payload_alignment, const char* user_header_type_name,
                    std::size_t user_header_size, std::size_t user_header_alignment,
                    std::uint64_t max_subscribers, std::uint64_t max_publishers,
                    std::uint64_t max_nodes, std::uint64_t subscriber_max_buffer_size,
                    std::uint64_t history_size, bool enable_safe_overflow) noexcept {
    PubSubServiceConfig config{};
    config.dynamic_payload = dynamic_payload;
    config.payload_type_name = payload_type_name;
    config.payload_size = payload_size;
    config.payload_alignment = payload_alignment;
    config.user_header_type_name = user_header_type_name;
    config.user_header_size = user_header_size;
    config.user_header_alignment = user_header_alignment;
    config.max_subscribers = max_subscribers;
    config.max_publishers = max_publishers;
    config.max_nodes = max_nodes;
    config.subscriber_max_buffer_size = subscriber_max_buffer_size;
    config.history_size = history_size;
    config.enable_safe_overflow = enable_safe_overflow;
    return config;
}

// ---------------------------------------------------------------------------
// Event builder helpers
// ---------------------------------------------------------------------------

[[nodiscard]] Error open_event_service(void* node_raw, void* name_raw, std::uint64_t max_listeners,
                                       std::uint64_t max_notifiers, std::uint64_t max_nodes,
                                       iox2_port_factory_event_h* service_out) noexcept {
    iox2_node_h node = as_handle<iox2_node_h>(node_raw);
    iox2_service_name_h name = as_handle<iox2_service_name_h>(name_raw);
    iox2_service_builder_h builder =
        iox2_node_service_builder(&node, nullptr, iox2_cast_service_name_ptr(name));
    iox2_service_builder_event_h event_builder = iox2_service_builder_event(builder);
    if (max_listeners > 0U) {
        iox2_service_builder_event_set_max_listeners(&event_builder, max_listeners);
    }
    if (max_notifiers > 0U) {
        iox2_service_builder_event_set_max_notifiers(&event_builder, max_notifiers);
    }
    if (max_nodes > 0U) {
        iox2_service_builder_event_set_max_nodes(&event_builder, max_nodes);
    }
    iox2_port_factory_event_h service = nullptr;
    const int status = iox2_service_builder_event_open_or_create(event_builder, nullptr, &service);
    if (status != IOX2_OK) {
        return map_status<iox2::EventOpenOrCreateError>(status);
    }
    *service_out = service;
    return Error::Ok;
}

// ---------------------------------------------------------------------------
// WaitSet / listener callbacks
// ---------------------------------------------------------------------------

struct EventListenerContext {
    EventCallback callback;
    void* context;
};

void listener_callback(const iox2_event_id_t* event_id, std::uint64_t /*count*/, void* context) {
    auto* ctx = static_cast<EventListenerContext*>(context);
    ctx->callback(ctx->context, static_cast<std::uint64_t>(event_id->value));
}

struct WaitSetContext {
    WaitSetCallback callback;
    void* context;
};

enum iox2_callback_progression_e waitset_callback(iox2_waitset_attachment_id_h attachment_id,
                                                  void* context) {
    auto* ctx = static_cast<WaitSetContext*>(context);
    const bool keep_going = ctx->callback(ctx->context, as_opaque(attachment_id));
    return keep_going ? iox2_callback_progression_e_CONTINUE : iox2_callback_progression_e_STOP;
}

void split_millis(std::uint64_t millis, std::uint64_t& seconds, std::uint32_t& nanos) noexcept {
    seconds = millis / 1000U;
    nanos = static_cast<std::uint32_t>((millis % 1000U) * 1'000'000U);
}

// ---------------------------------------------------------------------------
// Blackboard helpers
// ---------------------------------------------------------------------------

void blackboard_value_release(void* value) {
    std::free(value);
}

[[nodiscard]] Error create_blackboard_writer(void* node_raw, void* name_raw, const void* key,
                                             const char* key_type_name, std::size_t key_size,
                                             std::size_t key_alignment, KeyEqualFn key_equal,
                                             const void* initial_value, const char* value_type_name,
                                             std::size_t value_size, std::size_t value_alignment,
                                             iox2_port_factory_blackboard_h* service_out,
                                             iox2_writer_h* writer_out,
                                             iox2_entry_handle_mut_h* entry_out) noexcept {
    if (!valid_type_details(key_type_name, key_size, key_alignment) ||
        !valid_type_details(value_type_name, value_size, value_alignment)) {
        return Error::CreationFailed;
    }
    iox2_node_h node = as_handle<iox2_node_h>(node_raw);
    iox2_service_name_h name = as_handle<iox2_service_name_h>(name_raw);
    iox2_service_builder_h builder =
        iox2_node_service_builder(&node, nullptr, iox2_cast_service_name_ptr(name));
    iox2_service_builder_blackboard_creator_h creator =
        iox2_service_builder_blackboard_creator(builder);
    int status = iox2_service_builder_blackboard_creator_set_key_type_details(
        &creator, key_type_name, std::strlen(key_type_name), key_size, key_alignment);
    if (status != IOX2_OK) {
        return Error::CreationFailed;
    }
    iox2_service_builder_blackboard_creator_set_key_eq_comparison_function(&creator, key_equal);

    void* value_copy = std::malloc(value_size == 0U ? 1U : value_size);
    if (value_copy == nullptr) {
        return Error::CreationFailed;
    }
    std::memcpy(value_copy, initial_value, value_size);
    iox2_service_builder_blackboard_creator_add(
        &creator, key, value_copy, &blackboard_value_release, value_type_name,
        std::strlen(value_type_name), value_size, value_alignment);

    iox2_port_factory_blackboard_h service = nullptr;
    status = iox2_service_builder_blackboard_create(creator, nullptr, &service);
    if (status != IOX2_OK) {
        return map_status<iox2::BlackboardCreateError>(status);
    }
    iox2_port_factory_writer_builder_h writer_builder =
        iox2_port_factory_blackboard_writer_builder(&service, nullptr);
    iox2_writer_h writer = nullptr;
    status = iox2_port_factory_writer_builder_create(writer_builder, nullptr, &writer);
    if (status != IOX2_OK) {
        iox2_port_factory_blackboard_drop(service);
        return map_status<iox2::WriterCreateError>(status);
    }
    iox2_entry_handle_mut_h entry = nullptr;
    status = iox2_writer_entry(&writer, nullptr, &entry, key, value_type_name,
                               std::strlen(value_type_name), value_size, value_alignment);
    if (status != IOX2_OK) {
        iox2_writer_drop(writer);
        iox2_port_factory_blackboard_drop(service);
        return map_status<iox2::EntryHandleMutError>(status);
    }
    *service_out = service;
    *writer_out = writer;
    *entry_out = entry;
    return Error::Ok;
}

} // namespace

// ---------------------------------------------------------------------------
// Node, service name and service inspection
// ---------------------------------------------------------------------------

Error node_create(NodeHandle* out) noexcept {
    if (out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    iox2_node_builder_h builder = iox2_node_builder_new(nullptr);
    iox2_node_h node = nullptr;
    const int status = iox2_node_builder_create(builder, nullptr, iox2_service_type_e_IPC, &node);
    if (status != IOX2_OK) {
        return map_status<iox2::NodeCreationFailure>(status);
    }
    *out = as_opaque(node);
    return Error::Ok;
}

void node_drop(NodeHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_node_drop(as_handle<iox2_node_h>(handle));
    }
}

std::size_t node_name_copy(NodeHandle handle, char* out, std::size_t capacity) noexcept {
    if (handle == nullptr) {
        if (out != nullptr && capacity > 0U) {
            out[0] = '\0';
        }
        return 0U;
    }
    iox2_node_h node = as_handle<iox2_node_h>(handle);
    iox2_node_name_ptr name = iox2_node_name(&node);
    std::size_t length = 0;
    const char* chars = iox2_node_name_as_chars(name, &length);
    if (out != nullptr && capacity > 0U) {
        const std::size_t copy = length < capacity - 1U ? length : capacity - 1U;
        if (copy > 0U) {
            std::memcpy(out, chars, copy);
        }
        out[copy] = '\0';
    }
    return length;
}

Error service_name_create(const char* text, std::size_t length, ServiceNameHandle* out) noexcept {
    if (out == nullptr || text == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    if (length == 0U || length > 255U) {
        return Error::InvalidArgument;
    }
    iox2_service_name_h handle = nullptr;
    const int status = iox2_service_name_new(nullptr, text, length, &handle);
    if (status != IOX2_OK) {
        return map_status<iox2::bb::SemanticStringError>(status);
    }
    *out = as_opaque(handle);
    return Error::Ok;
}

void service_name_drop(ServiceNameHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_service_name_drop(as_handle<iox2_service_name_h>(handle));
    }
}

Error service_name_clone(ServiceNameHandle source, ServiceNameHandle* out) noexcept {
    if (source == nullptr || out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    iox2_service_name_h src = as_handle<iox2_service_name_h>(source);
    std::size_t length = 0;
    const char* chars = iox2_service_name_as_chars(iox2_cast_service_name_ptr(src), &length);
    iox2_service_name_h handle = nullptr;
    const int status = iox2_service_name_new(nullptr, chars, length, &handle);
    if (status != IOX2_OK) {
        return map_status<iox2::bb::SemanticStringError>(status);
    }
    *out = as_opaque(handle);
    return Error::Ok;
}

std::size_t service_name_copy(ServiceNameHandle handle, char* out, std::size_t capacity) noexcept {
    if (handle == nullptr) {
        if (out != nullptr && capacity > 0U) {
            out[0] = '\0';
        }
        return 0U;
    }
    iox2_service_name_h name = as_handle<iox2_service_name_h>(handle);
    std::size_t length = 0;
    const char* chars = iox2_service_name_as_chars(iox2_cast_service_name_ptr(name), &length);
    if (out != nullptr && capacity > 0U) {
        const std::size_t copy = length < capacity ? length : capacity;
        if (copy > 0U) {
            std::memcpy(out, chars, copy);
        }
    }
    return length;
}

bool service_name_equal(ServiceNameHandle lhs, ServiceNameHandle rhs) noexcept {
    if (lhs == nullptr || rhs == nullptr) {
        return lhs == rhs;
    }
    iox2_service_name_h left = as_handle<iox2_service_name_h>(lhs);
    iox2_service_name_h right = as_handle<iox2_service_name_h>(rhs);
    std::size_t left_len = 0;
    std::size_t right_len = 0;
    const char* left_chars =
        iox2_service_name_as_chars(iox2_cast_service_name_ptr(left), &left_len);
    const char* right_chars =
        iox2_service_name_as_chars(iox2_cast_service_name_ptr(right), &right_len);
    return left_len == right_len && std::memcmp(left_chars, right_chars, left_len) == 0;
}

bool query_pub_sub_service_shape(NodeHandle node_handle, const char* service_name_text,
                                 std::uint64_t* max_subscribers, std::uint64_t* max_publishers,
                                 std::uint64_t* max_nodes, std::uint64_t* buffer_depth,
                                 std::uint64_t* history, bool* safe_overflow) noexcept {
    if (node_handle == nullptr || service_name_text == nullptr) {
        return false;
    }
    const std::size_t name_length = std::strlen(service_name_text);
    if (name_length == 0U || name_length > 255U) {
        return false;
    }
    iox2_service_name_h name = nullptr;
    if (iox2_service_name_new(nullptr, service_name_text, name_length, &name) != IOX2_OK) {
        return false;
    }
    iox2_node_h node = as_handle<iox2_node_h>(node_handle);
    iox2_config_ptr config = iox2_node_config(&node);
    iox2_static_config_t details{};
    bool exists = false;
    const int status =
        iox2_service_details(iox2_service_type_e_IPC, iox2_cast_service_name_ptr(name), config,
                             iox2_messaging_pattern_e_PUBLISH_SUBSCRIBE, &details, &exists);
    iox2_service_name_drop(name);
    if (status != IOX2_OK || !exists) {
        return false;
    }
    const auto& shape = details.details.publish_subscribe;
    *max_subscribers = static_cast<std::uint64_t>(shape.max_subscribers);
    *max_publishers = static_cast<std::uint64_t>(shape.max_publishers);
    *max_nodes = static_cast<std::uint64_t>(shape.max_nodes);
    *buffer_depth = static_cast<std::uint64_t>(shape.subscriber_max_buffer_size);
    *history = static_cast<std::uint64_t>(shape.history_size);
    *safe_overflow = shape.enable_safe_overflow;
    if (details.attributes != nullptr) {
        iox2_attribute_set_drop(details.attributes);
    }
    return true;
}

// ---------------------------------------------------------------------------
// Publish-subscribe
// ---------------------------------------------------------------------------

Error pub_sub_publisher_create(NodeHandle node_handle, ServiceNameHandle name_handle,
                               bool dynamic_payload, const char* payload_type_name,
                               std::size_t payload_size, std::size_t payload_alignment,
                               const char* user_header_type_name, std::size_t user_header_size,
                               std::size_t user_header_alignment, std::uint64_t max_subscribers,
                               std::uint64_t max_publishers, std::uint64_t max_nodes,
                               std::uint64_t subscriber_max_buffer_size, std::uint64_t history_size,
                               bool enable_safe_overflow, std::uint64_t initial_max_slice_len,
                               PublisherHandle* out) noexcept {
    if (out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    const PubSubServiceConfig config = make_pub_sub_config(
        dynamic_payload, payload_type_name, payload_size, payload_alignment, user_header_type_name,
        user_header_size, user_header_alignment, max_subscribers, max_publishers, max_nodes,
        subscriber_max_buffer_size, history_size, enable_safe_overflow);
    iox2_port_factory_pub_sub_h service = nullptr;
    const Error service_error = open_pub_sub_service(node_handle, name_handle, config, &service);
    if (service_error != Error::Ok) {
        return service_error;
    }
    iox2_port_factory_publisher_builder_h builder =
        iox2_port_factory_pub_sub_publisher_builder(&service, nullptr);
    if (initial_max_slice_len > 0U) {
        iox2_port_factory_publisher_builder_set_initial_max_slice_len(&builder,
                                                                      initial_max_slice_len);
    }
    iox2_port_factory_publisher_builder_backpressure_strategy(
        &builder, iox2_backpressure_strategy_e_DISCARD_DATA);
    iox2_publisher_h publisher = nullptr;
    const int status = iox2_port_factory_publisher_builder_create(builder, nullptr, &publisher);
    iox2_port_factory_pub_sub_drop(service);
    if (status != IOX2_OK) {
        return map_status<iox2::PublisherCreateError>(status);
    }
    *out = as_opaque(publisher);
    return Error::Ok;
}

void publisher_drop(PublisherHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_publisher_drop(as_handle<iox2_publisher_h>(handle));
    }
}

Error pub_sub_subscriber_create(
    NodeHandle node_handle, ServiceNameHandle name_handle, bool dynamic_payload,
    const char* payload_type_name, std::size_t payload_size, std::size_t payload_alignment,
    const char* user_header_type_name, std::size_t user_header_size,
    std::size_t user_header_alignment, std::uint64_t max_subscribers, std::uint64_t max_publishers,
    std::uint64_t max_nodes, std::uint64_t subscriber_max_buffer_size, std::uint64_t history_size,
    bool enable_safe_overflow, std::uint64_t subscriber_buffer_size,
    std::uint64_t subscriber_history_request, SubscriberHandle* out) noexcept {
    if (out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    const PubSubServiceConfig config = make_pub_sub_config(
        dynamic_payload, payload_type_name, payload_size, payload_alignment, user_header_type_name,
        user_header_size, user_header_alignment, max_subscribers, max_publishers, max_nodes,
        subscriber_max_buffer_size, history_size, enable_safe_overflow);
    iox2_port_factory_pub_sub_h service = nullptr;
    const Error service_error = open_pub_sub_service(node_handle, name_handle, config, &service);
    if (service_error != Error::Ok) {
        return service_error;
    }
    iox2_port_factory_subscriber_builder_h builder =
        iox2_port_factory_pub_sub_subscriber_builder(&service, nullptr);
    if (subscriber_buffer_size > 0U) {
        iox2_port_factory_subscriber_builder_set_buffer_size(&builder, subscriber_buffer_size);
    }
    if (subscriber_history_request > 0U) {
        iox2_port_factory_subscriber_builder_set_history_request(&builder,
                                                                 subscriber_history_request);
    }
    iox2_subscriber_h subscriber = nullptr;
    const int status = iox2_port_factory_subscriber_builder_create(builder, nullptr, &subscriber);
    iox2_port_factory_pub_sub_drop(service);
    if (status != IOX2_OK) {
        return map_status<iox2::SubscriberCreateError>(status);
    }
    *out = as_opaque(subscriber);
    return Error::Ok;
}

void subscriber_drop(SubscriberHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_subscriber_drop(as_handle<iox2_subscriber_h>(handle));
    }
}

Error pub_sub_loan(PublisherHandle publisher_handle, std::uint64_t number_of_elements,
                   SampleMutHandle* handle_out, void** payload_out, void** user_header_out,
                   std::uint64_t* elements_out) noexcept {
    if (publisher_handle == nullptr || handle_out == nullptr || payload_out == nullptr ||
        user_header_out == nullptr || elements_out == nullptr) {
        return Error::InvalidArgument;
    }
    iox2_publisher_h publisher = as_handle<iox2_publisher_h>(publisher_handle);
    iox2_sample_mut_h sample = nullptr;
    const int status = iox2_publisher_loan_slice_uninit(
        &publisher, nullptr, &sample, static_cast<std::size_t>(number_of_elements));
    if (status != IOX2_OK) {
        return map_status<iox2::LoanError>(status);
    }
    void* payload = nullptr;
    void* header = nullptr;
    std::size_t elements = 0;
    iox2_sample_mut_payload_mut(&sample, &payload, &elements);
    iox2_sample_mut_user_header_mut(&sample, &header);
    *handle_out = as_opaque(sample);
    *payload_out = payload;
    *user_header_out = header;
    *elements_out = static_cast<std::uint64_t>(elements);
    return Error::Ok;
}

void sample_mut_drop(SampleMutHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_sample_mut_drop(as_handle<iox2_sample_mut_h>(handle));
    }
}

Error pub_sub_send(PublisherHandle /*publisher*/, SampleMutHandle sample_handle,
                   std::uint64_t* recipients) noexcept {
    if (sample_handle == nullptr) {
        return Error::InvalidArgument;
    }
    std::size_t delivered = 0;
    const int status =
        iox2_sample_mut_send(as_handle<iox2_sample_mut_h>(sample_handle), &delivered);
    if (status != IOX2_OK) {
        return map_status<iox2::SendError>(status);
    }
    if (recipients != nullptr) {
        *recipients = static_cast<std::uint64_t>(delivered);
    }
    return Error::Ok;
}

Error pub_sub_send_copy(PublisherHandle publisher_handle, const void* payload,
                        std::size_t payload_size, std::uint64_t* recipients) noexcept {
    if (publisher_handle == nullptr || payload == nullptr) {
        return Error::InvalidArgument;
    }
    iox2_publisher_h publisher = as_handle<iox2_publisher_h>(publisher_handle);
    std::size_t delivered = 0;
    const int status = iox2_publisher_send_copy(&publisher, payload, payload_size, &delivered);
    if (status != IOX2_OK) {
        return map_status<iox2::SendError>(status);
    }
    if (recipients != nullptr) {
        *recipients = static_cast<std::uint64_t>(delivered);
    }
    return Error::Ok;
}

Error pub_sub_receive(SubscriberHandle subscriber_handle, SampleHandle* handle_out,
                      const void** payload_out, const void** user_header_out,
                      std::uint64_t* payload_bytes_out, std::uint64_t* elements_out) noexcept {
    if (subscriber_handle == nullptr || handle_out == nullptr) {
        return Error::InvalidArgument;
    }
    *handle_out = nullptr;
    iox2_subscriber_h subscriber = as_handle<iox2_subscriber_h>(subscriber_handle);
    iox2_sample_h sample = nullptr;
    const int status = iox2_subscriber_receive(&subscriber, nullptr, &sample);
    if (status != IOX2_OK) {
        return map_status<iox2::ReceiveError>(status);
    }
    if (sample == nullptr) {
        return Error::Ok;
    }
    const void* payload = nullptr;
    std::size_t elements = 0;
    iox2_sample_payload(&sample, &payload, &elements);
    const void* header = nullptr;
    iox2_sample_user_header(&sample, &header);
    const std::size_t bytes = iox2_sample_payload_number_of_bytes(&sample);
    *handle_out = as_opaque(sample);
    if (payload_out != nullptr) {
        *payload_out = payload;
    }
    if (user_header_out != nullptr) {
        *user_header_out = header;
    }
    if (payload_bytes_out != nullptr) {
        *payload_bytes_out = static_cast<std::uint64_t>(bytes);
    }
    if (elements_out != nullptr) {
        *elements_out = static_cast<std::uint64_t>(elements);
    }
    return Error::Ok;
}

void sample_drop(SampleHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_sample_drop(as_handle<iox2_sample_h>(handle));
    }
}

// ---------------------------------------------------------------------------
// Event notification
// ---------------------------------------------------------------------------

Error event_notifier_create(NodeHandle node_handle, ServiceNameHandle name_handle,
                            std::uint64_t max_listeners, std::uint64_t max_notifiers,
                            std::uint64_t max_nodes, EventNotifierHandle* out) noexcept {
    if (out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    iox2_port_factory_event_h service = nullptr;
    const Error service_error = open_event_service(node_handle, name_handle, max_listeners,
                                                   max_notifiers, max_nodes, &service);
    if (service_error != Error::Ok) {
        return service_error;
    }
    iox2_port_factory_notifier_builder_h builder =
        iox2_port_factory_event_notifier_builder(&service, nullptr);
    iox2_notifier_h notifier = nullptr;
    const int status = iox2_port_factory_notifier_builder_create(builder, nullptr, &notifier);
    iox2_port_factory_event_drop(service);
    if (status != IOX2_OK) {
        return map_status<iox2::NotifierCreateError>(status);
    }
    *out = as_opaque(notifier);
    return Error::Ok;
}

void event_notifier_drop(EventNotifierHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_notifier_drop(as_handle<iox2_notifier_h>(handle));
    }
}

Error event_notifier_notify(EventNotifierHandle handle, bool custom_event_id,
                            std::uint64_t event_id) noexcept {
    if (handle == nullptr) {
        return Error::InvalidArgument;
    }
    iox2_notifier_h notifier = as_handle<iox2_notifier_h>(handle);
    int status = IOX2_OK;
    if (custom_event_id) {
        iox2_event_id_t id{};
        id.value = static_cast<c_size_t>(event_id);
        status = iox2_notifier_notify_with_custom_event_id(&notifier, &id, nullptr);
    } else {
        status = iox2_notifier_notify(&notifier, nullptr);
    }
    return map_status<iox2::NotifierNotifyError>(status);
}

Error event_listener_create(NodeHandle node_handle, ServiceNameHandle name_handle,
                            std::uint64_t max_listeners, std::uint64_t max_notifiers,
                            std::uint64_t max_nodes, EventListenerHandle* out) noexcept {
    if (out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    iox2_port_factory_event_h service = nullptr;
    const Error service_error = open_event_service(node_handle, name_handle, max_listeners,
                                                   max_notifiers, max_nodes, &service);
    if (service_error != Error::Ok) {
        return service_error;
    }
    iox2_port_factory_listener_builder_h builder =
        iox2_port_factory_event_listener_builder(&service, nullptr);
    iox2_listener_h listener = nullptr;
    const int status = iox2_port_factory_listener_builder_create(builder, nullptr, &listener);
    iox2_port_factory_event_drop(service);
    if (status != IOX2_OK) {
        return map_status<iox2::ListenerCreateError>(status);
    }
    *out = as_opaque(listener);
    return Error::Ok;
}

void event_listener_drop(EventListenerHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_listener_drop(as_handle<iox2_listener_h>(handle));
    }
}

Error event_listener_try_wait(EventListenerHandle handle, EventCallback callback, void* context,
                              std::uint64_t* activations) noexcept {
    if (handle == nullptr || callback == nullptr || activations == nullptr) {
        return Error::InvalidArgument;
    }
    iox2_listener_h listener = as_handle<iox2_listener_h>(handle);
    EventListenerContext ctx{callback, context};
    std::uint64_t count = 0;
    const int status = iox2_listener_try_wait(&listener, &count, &listener_callback, &ctx);
    if (status != IOX2_OK) {
        return map_status<iox2::ListenerWaitError>(status);
    }
    *activations = static_cast<std::uint64_t>(count);
    return Error::Ok;
}

Error event_listener_blocking_wait(EventListenerHandle handle, EventCallback callback,
                                   void* context, std::uint64_t* activations) noexcept {
    if (handle == nullptr || callback == nullptr) {
        return Error::InvalidArgument;
    }
    iox2_listener_h listener = as_handle<iox2_listener_h>(handle);
    EventListenerContext ctx{callback, context};
    std::uint64_t count = 0;
    const int status = iox2_listener_blocking_wait(&listener, &count, &listener_callback, &ctx);
    if (status != IOX2_OK) {
        return map_status<iox2::ListenerWaitError>(status);
    }
    if (activations != nullptr) {
        *activations = static_cast<std::uint64_t>(count);
    }
    return Error::Ok;
}

// ---------------------------------------------------------------------------
// WaitSet
// ---------------------------------------------------------------------------

Error wait_set_create(bool disable_signal_handling, WaitSetHandle* out) noexcept {
    if (out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    iox2_waitset_builder_h builder = nullptr;
    iox2_waitset_builder_new(nullptr, &builder);
    if (disable_signal_handling) {
        iox2_waitset_builder_set_signal_handling_mode(&builder,
                                                      iox2_signal_handling_mode_e_DISABLED);
    }
    iox2_waitset_h waitset = nullptr;
    const int status =
        iox2_waitset_builder_create(builder, iox2_service_type_e_IPC, nullptr, &waitset);
    if (status != IOX2_OK) {
        return map_status<iox2::WaitSetCreateError>(status);
    }
    *out = as_opaque(waitset);
    return Error::Ok;
}

void wait_set_drop(WaitSetHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_waitset_drop(as_handle<iox2_waitset_h>(handle));
    }
}

std::uint64_t wait_set_capacity(WaitSetHandle handle) noexcept {
    if (handle == nullptr) {
        return 0U;
    }
    iox2_waitset_h waitset = as_handle<iox2_waitset_h>(handle);
    return iox2_waitset_capacity(&waitset);
}

std::uint64_t wait_set_len(WaitSetHandle handle) noexcept {
    if (handle == nullptr) {
        return 0U;
    }
    iox2_waitset_h waitset = as_handle<iox2_waitset_h>(handle);
    return iox2_waitset_len(&waitset);
}

bool wait_set_is_empty(WaitSetHandle handle) noexcept {
    if (handle == nullptr) {
        return true;
    }
    iox2_waitset_h waitset = as_handle<iox2_waitset_h>(handle);
    return iox2_waitset_is_empty(&waitset);
}

Error wait_set_attach_notification(WaitSetHandle handle, EventListenerHandle listener_handle,
                                   WaitSetGuardHandle* out) noexcept {
    if (handle == nullptr || listener_handle == nullptr || out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    iox2_waitset_h waitset = as_handle<iox2_waitset_h>(handle);
    iox2_listener_h listener = as_handle<iox2_listener_h>(listener_handle);
    iox2_waitset_guard_h guard = nullptr;
    const int status = iox2_waitset_attach_notification(
        &waitset, iox2_listener_get_file_descriptor(&listener), nullptr, &guard);
    if (status != IOX2_OK) {
        return map_status<iox2::WaitSetAttachmentError>(status);
    }
    *out = as_opaque(guard);
    return Error::Ok;
}

Error wait_set_attach_deadline(WaitSetHandle handle, EventListenerHandle listener_handle,
                               std::uint64_t timeout_ms, WaitSetGuardHandle* out) noexcept {
    if (handle == nullptr || listener_handle == nullptr || out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    std::uint64_t seconds = 0;
    std::uint32_t nanos = 0;
    split_millis(timeout_ms, seconds, nanos);
    iox2_waitset_h waitset = as_handle<iox2_waitset_h>(handle);
    iox2_listener_h listener = as_handle<iox2_listener_h>(listener_handle);
    iox2_waitset_guard_h guard = nullptr;
    const int status = iox2_waitset_attach_deadline(
        &waitset, iox2_listener_get_file_descriptor(&listener), seconds, nanos, nullptr, &guard);
    if (status != IOX2_OK) {
        return map_status<iox2::WaitSetAttachmentError>(status);
    }
    *out = as_opaque(guard);
    return Error::Ok;
}

Error wait_set_attach_interval(WaitSetHandle handle, std::uint64_t interval_ms,
                               WaitSetGuardHandle* out) noexcept {
    if (handle == nullptr || out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    std::uint64_t seconds = 0;
    std::uint32_t nanos = 0;
    split_millis(interval_ms, seconds, nanos);
    iox2_waitset_h waitset = as_handle<iox2_waitset_h>(handle);
    iox2_waitset_guard_h guard = nullptr;
    const int status = iox2_waitset_attach_interval(&waitset, seconds, nanos, nullptr, &guard);
    if (status != IOX2_OK) {
        return map_status<iox2::WaitSetAttachmentError>(status);
    }
    *out = as_opaque(guard);
    return Error::Ok;
}

void wait_set_guard_drop(WaitSetGuardHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_waitset_guard_drop(as_handle<iox2_waitset_guard_h>(handle));
    }
}

Error wait_set_attachment_id_from_guard(WaitSetGuardHandle guard_handle,
                                        WaitSetAttachmentIdHandle* out) noexcept {
    if (guard_handle == nullptr || out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    iox2_waitset_guard_h guard = as_handle<iox2_waitset_guard_h>(guard_handle);
    iox2_waitset_attachment_id_h id = nullptr;
    iox2_waitset_attachment_id_from_guard(&guard, nullptr, &id);
    *out = as_opaque(id);
    return Error::Ok;
}

void wait_set_attachment_id_drop(WaitSetAttachmentIdHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_waitset_attachment_id_drop(as_handle<iox2_waitset_attachment_id_h>(handle));
    }
}

bool wait_set_attachment_id_has_event_from(WaitSetAttachmentIdHandle id_handle,
                                           WaitSetGuardHandle guard_handle) noexcept {
    if (id_handle == nullptr || guard_handle == nullptr) {
        return false;
    }
    iox2_waitset_attachment_id_h id = as_handle<iox2_waitset_attachment_id_h>(id_handle);
    iox2_waitset_guard_h guard = as_handle<iox2_waitset_guard_h>(guard_handle);
    return iox2_waitset_attachment_id_has_event_from(&id, &guard);
}

bool wait_set_attachment_id_has_missed_deadline(WaitSetAttachmentIdHandle id_handle,
                                                WaitSetGuardHandle guard_handle) noexcept {
    if (id_handle == nullptr || guard_handle == nullptr) {
        return false;
    }
    iox2_waitset_attachment_id_h id = as_handle<iox2_waitset_attachment_id_h>(id_handle);
    iox2_waitset_guard_h guard = as_handle<iox2_waitset_guard_h>(guard_handle);
    return iox2_waitset_attachment_id_has_missed_deadline(&id, &guard);
}

std::size_t wait_set_attachment_id_hash(WaitSetAttachmentIdHandle id_handle) noexcept {
    if (id_handle == nullptr) {
        return 0U;
    }
    iox2_waitset_attachment_id_h id = as_handle<iox2_waitset_attachment_id_h>(id_handle);
    const std::size_t len = iox2_waitset_attachment_id_debug_len(&id);
    std::string debug(len + 1U, '\0');
    static_cast<void>(iox2_waitset_attachment_id_debug(&id, debug.data(), len));
    return std::hash<std::string>{}(debug);
}

Error wait_set_wait_and_process(WaitSetHandle handle, WaitSetCallback callback,
                                void* context) noexcept {
    if (handle == nullptr || callback == nullptr) {
        return Error::InvalidArgument;
    }
    iox2_waitset_h waitset = as_handle<iox2_waitset_h>(handle);
    WaitSetContext ctx{callback, context};
    iox2_waitset_run_result_e result = iox2_waitset_run_result_e_STOP_REQUEST;
    const int status = iox2_waitset_wait_and_process(&waitset, &waitset_callback, &ctx, &result);
    if (status != IOX2_OK) {
        const Error error = map_status<iox2::WaitSetRunError>(status);
        return error == Error::Ok ? Error::Ok : error;
    }
    return Error::Ok;
}

Error wait_set_wait_and_process_once(WaitSetHandle handle, WaitSetCallback callback,
                                     void* context) noexcept {
    if (handle == nullptr || callback == nullptr) {
        return Error::InvalidArgument;
    }
    iox2_waitset_h waitset = as_handle<iox2_waitset_h>(handle);
    WaitSetContext ctx{callback, context};
    iox2_waitset_run_result_e result = iox2_waitset_run_result_e_STOP_REQUEST;
    const int status =
        iox2_waitset_wait_and_process_once(&waitset, &waitset_callback, &ctx, &result);
    if (status != IOX2_OK) {
        const Error error = map_status<iox2::WaitSetRunError>(status);
        return error == Error::Ok ? Error::Ok : error;
    }
    return Error::Ok;
}

Error wait_set_wait_and_process_once_with_timeout(WaitSetHandle handle, WaitSetCallback callback,
                                                  void* context,
                                                  std::uint64_t timeout_ms) noexcept {
    if (handle == nullptr || callback == nullptr) {
        return Error::InvalidArgument;
    }
    std::uint64_t seconds = 0;
    std::uint32_t nanos = 0;
    split_millis(timeout_ms, seconds, nanos);
    iox2_waitset_h waitset = as_handle<iox2_waitset_h>(handle);
    WaitSetContext ctx{callback, context};
    iox2_waitset_run_result_e result = iox2_waitset_run_result_e_STOP_REQUEST;
    const int status = iox2_waitset_wait_and_process_once_with_timeout(
        &waitset, &waitset_callback, &ctx, seconds, nanos, &result);
    if (status != IOX2_OK) {
        const Error error = map_status<iox2::WaitSetRunError>(status);
        return error == Error::Ok ? Error::Ok : error;
    }
    return Error::Ok;
}

// ---------------------------------------------------------------------------
// Request-response (Method)
// ---------------------------------------------------------------------------

namespace {

[[nodiscard]] Error configure_request_response_builder(
    iox2_service_builder_request_response_h& builder, const char* request_type_name,
    std::size_t request_size, std::size_t request_alignment, const char* response_type_name,
    std::size_t response_size, std::size_t response_alignment) noexcept {
    const char* void_name = "()";
    int status = iox2_service_builder_request_response_set_request_header_type_details(
        &builder, iox2_type_variant_e_FIXED_SIZE, void_name, std::strlen(void_name), 0U, 1U);
    if (status != IOX2_OK) {
        return Error::CreationFailed;
    }
    status = iox2_service_builder_request_response_set_response_header_type_details(
        &builder, iox2_type_variant_e_FIXED_SIZE, void_name, std::strlen(void_name), 0U, 1U);
    if (status != IOX2_OK) {
        return Error::CreationFailed;
    }
    status = iox2_service_builder_request_response_set_request_payload_type_details(
        &builder, iox2_type_variant_e_FIXED_SIZE, request_type_name, std::strlen(request_type_name),
        request_size, request_alignment);
    if (status != IOX2_OK) {
        return Error::CreationFailed;
    }
    status = iox2_service_builder_request_response_set_response_payload_type_details(
        &builder, iox2_type_variant_e_FIXED_SIZE, response_type_name,
        std::strlen(response_type_name), response_size, response_alignment);
    if (status != IOX2_OK) {
        return Error::CreationFailed;
    }
    return Error::Ok;
}

[[nodiscard]] Error
open_request_response_service(NodeHandle node_handle, ServiceNameHandle name_handle,
                              const char* request_type_name, std::size_t request_size,
                              std::size_t request_alignment, const char* response_type_name,
                              std::size_t response_size, std::size_t response_alignment,
                              iox2_port_factory_request_response_h* service_out) noexcept {
    if (!valid_type_details(request_type_name, request_size, request_alignment) ||
        !valid_type_details(response_type_name, response_size, response_alignment)) {
        return Error::CreationFailed;
    }
    iox2_node_h node = as_handle<iox2_node_h>(node_handle);
    iox2_service_name_h name = as_handle<iox2_service_name_h>(name_handle);
    iox2_service_builder_h builder =
        iox2_node_service_builder(&node, nullptr, iox2_cast_service_name_ptr(name));
    iox2_service_builder_request_response_h rr = iox2_service_builder_request_response(builder);
    const Error configure_error =
        configure_request_response_builder(rr, request_type_name, request_size, request_alignment,
                                           response_type_name, response_size, response_alignment);
    if (configure_error != Error::Ok) {
        return configure_error;
    }
    iox2_port_factory_request_response_h service = nullptr;
    const int status = iox2_service_builder_request_response_open_or_create(rr, nullptr, &service);
    if (status != IOX2_OK) {
        return map_status<iox2::RequestResponseOpenOrCreateError>(status);
    }
    *service_out = service;
    return Error::Ok;
}

} // namespace

Error request_response_client_create(NodeHandle node_handle, ServiceNameHandle name_handle,
                                     const char* request_type_name, std::size_t request_size,
                                     std::size_t request_alignment, const char* response_type_name,
                                     std::size_t response_size, std::size_t response_alignment,
                                     ClientHandle* out) noexcept {
    if (out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    iox2_port_factory_request_response_h service = nullptr;
    const Error service_error = open_request_response_service(
        node_handle, name_handle, request_type_name, request_size, request_alignment,
        response_type_name, response_size, response_alignment, &service);
    if (service_error != Error::Ok) {
        return service_error;
    }
    iox2_port_factory_client_builder_h builder =
        iox2_port_factory_request_response_client_builder(&service, nullptr);
    iox2_client_h client = nullptr;
    const int status = iox2_port_factory_client_builder_create(builder, nullptr, &client);
    iox2_port_factory_request_response_drop(service);
    if (status != IOX2_OK) {
        return map_status<iox2::ClientCreateError>(status);
    }
    *out = as_opaque(client);
    return Error::Ok;
}

void client_drop(ClientHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_client_drop(as_handle<iox2_client_h>(handle));
    }
}

Error client_send_copy(ClientHandle client_handle, const void* request, std::size_t request_size,
                       PendingResponseHandle* out) noexcept {
    if (client_handle == nullptr || request == nullptr || out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    iox2_client_h client = as_handle<iox2_client_h>(client_handle);
    iox2_pending_response_h pending = nullptr;
    const int status = iox2_client_send_copy(&client, request, request_size, 1U, nullptr, &pending);
    if (status != IOX2_OK) {
        return map_status<iox2::RequestSendError>(status);
    }
    *out = as_opaque(pending);
    return Error::Ok;
}

Error pending_response_receive(PendingResponseHandle pending_handle, void* response,
                               std::size_t response_size, bool* has_response) noexcept {
    if (pending_handle == nullptr || response == nullptr || has_response == nullptr) {
        return Error::InvalidArgument;
    }
    *has_response = false;
    iox2_pending_response_h pending = as_handle<iox2_pending_response_h>(pending_handle);
    iox2_response_h raw_response = nullptr;
    const int status = iox2_pending_response_receive(&pending, nullptr, &raw_response);
    if (status != IOX2_OK) {
        return map_status<iox2::ReceiveError>(status);
    }
    if (raw_response == nullptr) {
        return Error::Ok;
    }
    const void* payload = nullptr;
    iox2_response_payload(&raw_response, &payload, nullptr);
    if (payload != nullptr) {
        std::memcpy(response, payload, response_size);
        *has_response = true;
    }
    iox2_response_drop(raw_response);
    return Error::Ok;
}

void pending_response_drop(PendingResponseHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_pending_response_drop(as_handle<iox2_pending_response_h>(handle));
    }
}

Error request_response_server_create(NodeHandle node_handle, ServiceNameHandle name_handle,
                                     const char* request_type_name, std::size_t request_size,
                                     std::size_t request_alignment, const char* response_type_name,
                                     std::size_t response_size, std::size_t response_alignment,
                                     ServerHandle* out) noexcept {
    if (out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    iox2_port_factory_request_response_h service = nullptr;
    const Error service_error = open_request_response_service(
        node_handle, name_handle, request_type_name, request_size, request_alignment,
        response_type_name, response_size, response_alignment, &service);
    if (service_error != Error::Ok) {
        return service_error;
    }
    iox2_port_factory_server_builder_h builder =
        iox2_port_factory_request_response_server_builder(&service, nullptr);
    iox2_server_h server = nullptr;
    const int status = iox2_port_factory_server_builder_create(builder, nullptr, &server);
    iox2_port_factory_request_response_drop(service);
    if (status != IOX2_OK) {
        return map_status<iox2::ServerCreateError>(status);
    }
    *out = as_opaque(server);
    return Error::Ok;
}

void server_drop(ServerHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_server_drop(as_handle<iox2_server_h>(handle));
    }
}

Error server_receive(ServerHandle server_handle, ActiveRequestHandle* out,
                     const void** payload_out) noexcept {
    if (server_handle == nullptr || out == nullptr || payload_out == nullptr) {
        return Error::InvalidArgument;
    }
    *out = nullptr;
    iox2_server_h server = as_handle<iox2_server_h>(server_handle);
    iox2_active_request_h active = nullptr;
    const int status = iox2_server_receive(&server, nullptr, &active);
    if (status != IOX2_OK) {
        return map_status<iox2::ReceiveError>(status);
    }
    if (active == nullptr) {
        return Error::Ok;
    }
    const void* payload = nullptr;
    iox2_active_request_payload(&active, &payload, nullptr);
    *out = as_opaque(active);
    *payload_out = payload;
    return Error::Ok;
}

void active_request_drop(ActiveRequestHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_active_request_drop(as_handle<iox2_active_request_h>(handle));
    }
}

Error active_request_send_copy(ActiveRequestHandle request_handle, const void* response,
                               std::size_t response_size) noexcept {
    if (request_handle == nullptr || response == nullptr) {
        return Error::InvalidArgument;
    }
    iox2_active_request_h request = as_handle<iox2_active_request_h>(request_handle);
    const int status = iox2_active_request_send_copy(&request, response, response_size, 1U);
    if (status != IOX2_OK) {
        return map_status<iox2::SendError>(status);
    }
    return Error::Ok;
}

// ---------------------------------------------------------------------------
// Field / blackboard
// ---------------------------------------------------------------------------

Error field_create(NodeHandle node_handle, ServiceNameHandle name_handle, const void* key,
                   const char* key_type_name, std::size_t key_size, std::size_t key_alignment,
                   KeyEqualFn key_equal, const void* initial_value, const char* value_type_name,
                   std::size_t value_size, std::size_t value_alignment,
                   BlackboardWriterHandle* out_writer, BlackboardEntryMutHandle* out_entry,
                   std::uint64_t* out_entry_id) noexcept {
    if (out_writer == nullptr || out_entry == nullptr || out_entry_id == nullptr) {
        return Error::InvalidArgument;
    }
    *out_writer = nullptr;
    *out_entry = nullptr;
    iox2_port_factory_blackboard_h service = nullptr;
    iox2_writer_h writer = nullptr;
    iox2_entry_handle_mut_h entry = nullptr;
    const Error error = create_blackboard_writer(
        node_handle, name_handle, key, key_type_name, key_size, key_alignment, key_equal,
        initial_value, value_type_name, value_size, value_alignment, &service, &writer, &entry);
    if (error != Error::Ok) {
        return error;
    }
    iox2_event_id_t entry_id{};
    iox2_entry_handle_mut_entry_id(&entry, &entry_id);
    iox2_port_factory_blackboard_drop(service);
    *out_writer = as_opaque(writer);
    *out_entry = as_opaque(entry);
    *out_entry_id = static_cast<std::uint64_t>(entry_id.value);
    return Error::Ok;
}

void field_writer_drop(BlackboardWriterHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_writer_drop(as_handle<iox2_writer_h>(handle));
    }
}

void field_entry_mut_drop(BlackboardEntryMutHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_entry_handle_mut_drop(as_handle<iox2_entry_handle_mut_h>(handle));
    }
}

void field_entry_update(BlackboardEntryMutHandle handle, const void* value, std::size_t value_size,
                        std::size_t value_alignment) noexcept {
    if (handle == nullptr || value == nullptr) {
        return;
    }
    iox2_entry_handle_mut_h entry = as_handle<iox2_entry_handle_mut_h>(handle);
    iox2_entry_handle_mut_update_with_copy(&entry, const_cast<void*>(value), value_size,
                                           value_alignment);
}

Error field_listener_open(NodeHandle node_handle, ServiceNameHandle name_handle, const void* key,
                          const char* key_type_name, std::size_t key_size,
                          std::size_t key_alignment, KeyEqualFn key_equal,
                          const char* value_type_name, std::size_t value_size,
                          std::size_t value_alignment, BlackboardReaderHandle* out_reader,
                          BlackboardEntryHandle* out_entry) noexcept {
    if (out_reader == nullptr || out_entry == nullptr) {
        return Error::InvalidArgument;
    }
    *out_reader = nullptr;
    *out_entry = nullptr;
    if (!valid_type_details(key_type_name, key_size, key_alignment) ||
        !valid_type_details(value_type_name, value_size, value_alignment)) {
        return Error::CreationFailed;
    }
    iox2_node_h node = as_handle<iox2_node_h>(node_handle);
    iox2_service_name_h name = as_handle<iox2_service_name_h>(name_handle);
    iox2_service_builder_h builder =
        iox2_node_service_builder(&node, nullptr, iox2_cast_service_name_ptr(name));
    iox2_service_builder_blackboard_opener_h opener =
        iox2_service_builder_blackboard_opener(builder);
    int status = iox2_service_builder_blackboard_opener_set_key_type_details(
        &opener, key_type_name, std::strlen(key_type_name), key_size, key_alignment);
    if (status != IOX2_OK) {
        return Error::CreationFailed;
    }
    iox2_service_builder_blackboard_opener_set_key_eq_comparison_function(&opener, key_equal);
    iox2_port_factory_blackboard_h service = nullptr;
    status = iox2_service_builder_blackboard_open(opener, nullptr, &service);
    if (status != IOX2_OK) {
        return map_status<iox2::BlackboardOpenError>(status);
    }
    iox2_port_factory_reader_builder_h reader_builder =
        iox2_port_factory_blackboard_reader_builder(&service, nullptr);
    iox2_reader_h reader = nullptr;
    status = iox2_port_factory_reader_builder_create(reader_builder, nullptr, &reader);
    if (status != IOX2_OK) {
        iox2_port_factory_blackboard_drop(service);
        return map_status<iox2::ReaderCreateError>(status);
    }
    iox2_entry_handle_h entry = nullptr;
    status = iox2_reader_entry(&reader, nullptr, &entry, key, value_type_name,
                               std::strlen(value_type_name), value_size, value_alignment);
    if (status != IOX2_OK) {
        iox2_reader_drop(reader);
        iox2_port_factory_blackboard_drop(service);
        return map_status<iox2::EntryHandleError>(status);
    }
    iox2_port_factory_blackboard_drop(service);
    *out_reader = as_opaque(reader);
    *out_entry = as_opaque(entry);
    return Error::Ok;
}

void field_reader_drop(BlackboardReaderHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_reader_drop(as_handle<iox2_reader_h>(handle));
    }
}

void field_entry_drop(BlackboardEntryHandle handle) noexcept {
    if (handle != nullptr) {
        iox2_entry_handle_drop(as_handle<iox2_entry_handle_h>(handle));
    }
}

void field_entry_get(BlackboardEntryHandle handle, void* value, std::size_t value_size,
                     std::size_t value_alignment) noexcept {
    if (handle == nullptr || value == nullptr) {
        return;
    }
    iox2_entry_handle_h entry = as_handle<iox2_entry_handle_h>(handle);
    iox2_entry_handle_get(&entry, value, value_size, value_alignment, nullptr);
}

} // namespace nexigen::com::backend
