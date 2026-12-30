// nexigen::com — the Field pattern (change add-com-module;
// change com-transport-backend-seam; spec com/field).
//
// A Field is a service-owned variable of type T combining Get (read the
// current value), Set (update it) and Notify (event on change), backed by two
// services:
//   * a blackboard named <name> that holds the single entry;
//   * a companion event service named <name>/Event through which the writer
//     wakes field listeners on every update — no polling.
//
// Single-writer contract: exactly one process owns the field (Field::create);
// other processes obtain reader-only handles (FieldListener::open).
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/event/event_id.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/transport_backend.hpp>

namespace nexigen::com {

namespace detail {

/// @brief Raw byte-cell wire representation for over-aligned payloads.
template <concepts::Message T> struct alignas(1) FieldCell {
    std::array<std::byte, sizeof(T)> bytes{}; ///< Unaligned storage for one `T` payload.
};

static_assert(std::is_trivially_copyable_v<FieldCell<int>>);

/// @brief Wire type stored in the blackboard for `T`.
template <concepts::Message T>
using FieldWire = std::conditional_t<(alignof(T) <= 8U), T, FieldCell<T>>;

/// @brief Convert a payload into its blackboard wire value.
template <concepts::Message T>
[[nodiscard]] inline FieldWire<T> field_to_wire(const T& value) noexcept {
    if constexpr (alignof(T) <= 8U) {
        return value;
    } else {
        FieldCell<T> cell{};
        std::memcpy(cell.bytes.data(), &value, sizeof(T));
        return cell;
    }
}

/// @brief Convert a blackboard wire value back into a payload.
template <concepts::Message T>
[[nodiscard]] inline T field_from_wire(const FieldWire<T>& wire) noexcept {
    if constexpr (alignof(T) <= 8U) {
        return wire;
    } else {
        T value{};
        std::memcpy(&value, wire.bytes.data(), sizeof(T));
        return value;
    }
}

} // namespace detail

/// @brief Fixed blackboard key of the Field pattern.
///
/// @note Spec `com/field`, requirements "Field get-set-notify" and "Last value
///       on connect".
struct FieldKey {
    std::uint32_t entry{0}; ///< Entry index; always `0` for a field.
    /// @brief Compare two keys by their entry index.
    bool operator==(const FieldKey&) const noexcept = default;
};

/// @brief The one and only entry key a Field service carries.
inline constexpr FieldKey k_field_entry_key{0};

/// @brief Suffix appended to the field service name for the notify channel.
inline constexpr std::string_view k_field_event_suffix = "/Event";

/// @brief Key equality callback passed to the backend blackboard creator/opener.
[[nodiscard]] inline bool field_key_equal(const void* lhs, const void* rhs) noexcept {
    return *static_cast<const FieldKey*>(lhs) == *static_cast<const FieldKey*>(rhs);
}

/// @brief Single-writer side of a field.
///
/// @tparam T Payload type; constrained by `com::concepts::Message`.
/// @note Implements `com/field`: "Field get-set-notify", "Last value on
///       connect", "Field is owned by one writer", and "Field diagnostics".
template <concepts::Message T> class Field {
public:
    /// @brief Create the field service with an initial value and become its writer.
    [[nodiscard]] static Result<Field> create(Node& node, const ServiceName& name,
                                              T initial) noexcept {
        using Wire = detail::FieldWire<T>;
        Wire wire = detail::field_to_wire(initial);
        backend::BlackboardWriterHandle writer = nullptr;
        backend::BlackboardEntryMutHandle entry = nullptr;
        std::uint64_t entry_id = 0;
        const Error error = backend::field_create(
            node.backend_handle(), name.backend_handle(), &k_field_entry_key,
            backend::wire_type_name<FieldKey>(), sizeof(FieldKey), alignof(FieldKey),
            &field_key_equal, &wire, backend::wire_type_name<Wire>(), sizeof(Wire), alignof(Wire),
            &writer, &entry, &entry_id);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        const std::string event_name = name.to_string() + std::string(k_field_event_suffix);
        const auto event_service = ServiceName::create(event_name.c_str());
        if (!event_service) {
            release_handles(entry, writer);
            return std::unexpected(event_service.error());
        }
        auto notifier = EventNotifier::create(node, *event_service);
        if (!notifier) {
            release_handles(entry, writer);
            return std::unexpected(notifier.error());
        }
        return Field{name, writer, entry, std::move(*notifier), entry_id, std::move(initial)};
    }

    /// @brief Copying is disabled: the field owns the writer handles.
    Field(const Field&) = delete;

    /// @brief Copy assignment is disabled: the field owns the writer handles.
    Field& operator=(const Field&) = delete;

    /// @brief Move-construct a field, transferring the writer handles.
    Field(Field&& other) noexcept
        : service_name_(std::move(other.service_name_)),
          writer_(std::exchange(other.writer_, nullptr)),
          entry_(std::exchange(other.entry_, nullptr)), notifier_(std::move(other.notifier_)),
          entry_id_(other.entry_id_), last_value_(std::move(other.last_value_)) {
        update_count_.store(other.update_count_.load(std::memory_order_relaxed),
                            std::memory_order_relaxed);
    }

    /// @brief Move-assign a field, transferring the writer handles.
    Field& operator=(Field&& other) noexcept {
        if (this != &other) {
            release();
            service_name_ = std::move(other.service_name_);
            writer_ = std::exchange(other.writer_, nullptr);
            entry_ = std::exchange(other.entry_, nullptr);
            notifier_ = std::move(other.notifier_);
            entry_id_ = other.entry_id_;
            last_value_ = std::move(other.last_value_);
            update_count_.store(other.update_count_.load(std::memory_order_relaxed),
                                std::memory_order_relaxed);
        }
        return *this;
    }

    /// @brief Release the owned writer handles.
    ~Field() { release(); }

    /// @brief The last value this writer has published.
    [[nodiscard]] T get() const noexcept { return last_value_; }

    /// @brief Update the shared value and notify every field listener.
    [[nodiscard]] Status set(T value) noexcept {
        const detail::FieldWire<T> wire = detail::field_to_wire(value);
        backend::field_entry_update(entry_, &wire, sizeof(wire), alignof(decltype(wire)));
        last_value_ = std::move(value);
        update_count_.fetch_add(1, std::memory_order_relaxed);
        return notifier_.notify_with(EventId{entry_id_});
    }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const {
        return std::format("Field(service={}, updates={})", service_name_.to_string(),
                           update_count_.load(std::memory_order_relaxed));
    }

private:
    Field(ServiceName name, backend::BlackboardWriterHandle writer,
          backend::BlackboardEntryMutHandle entry, EventNotifier notifier, std::uint64_t entry_id,
          T initial) noexcept
        : service_name_(std::move(name)), writer_(writer), entry_(entry),
          notifier_(std::move(notifier)), entry_id_(entry_id), last_value_(std::move(initial)) {}

    static void release_handles(backend::BlackboardEntryMutHandle entry,
                                backend::BlackboardWriterHandle writer) noexcept {
        if (entry != nullptr) {
            backend::field_entry_mut_drop(entry);
        }
        if (writer != nullptr) {
            backend::field_writer_drop(writer);
        }
    }

    void release() noexcept {
        release_handles(entry_, writer_);
        entry_ = nullptr;
        writer_ = nullptr;
    }

    ServiceName service_name_;
    backend::BlackboardWriterHandle writer_{nullptr};
    backend::BlackboardEntryMutHandle entry_{nullptr};
    EventNotifier notifier_;
    std::uint64_t entry_id_{0};
    T last_value_{};
    std::atomic<std::uint64_t> update_count_{0};
};

/// @brief Free helper mirroring `Field::to_string()`.
template <concepts::Message T> [[nodiscard]] inline std::string to_string(const Field<T>& field) {
    return field.to_string();
}

/// @brief Reader-only side of a field.
///
/// @tparam T Payload type; constrained by `com::concepts::Message`.
/// @note Implements `com/field`: "Field get-set-notify", "Last value on
///       connect", "Field is owned by one writer", and "Field diagnostics".
template <concepts::Message T> class FieldListener {
public:
    /// @brief Open the field service for reading and listening.
    [[nodiscard]] static Result<FieldListener> open(Node& node, const ServiceName& name) noexcept {
        using Wire = detail::FieldWire<T>;
        backend::BlackboardReaderHandle reader = nullptr;
        backend::BlackboardEntryHandle entry = nullptr;
        const Error error = backend::field_listener_open(
            node.backend_handle(), name.backend_handle(), &k_field_entry_key,
            backend::wire_type_name<FieldKey>(), sizeof(FieldKey), alignof(FieldKey),
            &field_key_equal, backend::wire_type_name<Wire>(), sizeof(Wire), alignof(Wire), &reader,
            &entry);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        const std::string event_name = name.to_string() + std::string(k_field_event_suffix);
        const auto event_service = ServiceName::create(event_name.c_str());
        if (!event_service) {
            release_handles(entry, reader);
            return std::unexpected(event_service.error());
        }
        auto listener = EventListener::create(node, *event_service);
        if (!listener) {
            release_handles(entry, reader);
            return std::unexpected(listener.error());
        }
        return FieldListener{name, reader, entry, std::move(*listener)};
    }

    /// @brief Copying is disabled: the listener owns the reader handles.
    FieldListener(const FieldListener&) = delete;

    /// @brief Copy assignment is disabled: the listener owns the reader
    ///        handles.
    FieldListener& operator=(const FieldListener&) = delete;

    /// @brief Move-construct a listener, transferring the reader handles.
    FieldListener(FieldListener&& other) noexcept
        : service_name_(std::move(other.service_name_)),
          reader_(std::exchange(other.reader_, nullptr)),
          entry_(std::exchange(other.entry_, nullptr)), listener_(std::move(other.listener_)) {}

    /// @brief Move-assign a listener, transferring the reader handles.
    FieldListener& operator=(FieldListener&& other) noexcept {
        if (this != &other) {
            release();
            service_name_ = std::move(other.service_name_);
            reader_ = std::exchange(other.reader_, nullptr);
            entry_ = std::exchange(other.entry_, nullptr);
            listener_ = std::move(other.listener_);
        }
        return *this;
    }

    /// @brief Release the owned reader handles.
    ~FieldListener() { release(); }

    /// @brief The current value of the field.
    [[nodiscard]] T get() const noexcept {
        using Wire = detail::FieldWire<T>;
        Wire wire{};
        backend::field_entry_get(entry_, &wire, sizeof(Wire), alignof(Wire));
        return detail::field_from_wire<T>(wire);
    }

    /// @brief Block until the writer updates the field.
    [[nodiscard]] Status wait_for_update() noexcept {
        return listener_.blocking_wait([](nexigen::com::EventId) {});
    }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const {
        return std::format("FieldListener(service={})", service_name_.to_string());
    }

private:
    FieldListener(ServiceName name, backend::BlackboardReaderHandle reader,
                  backend::BlackboardEntryHandle entry, EventListener listener) noexcept
        : service_name_(std::move(name)), reader_(reader), entry_(entry),
          listener_(std::move(listener)) {}

    static void release_handles(backend::BlackboardEntryHandle entry,
                                backend::BlackboardReaderHandle reader) noexcept {
        if (entry != nullptr) {
            backend::field_entry_drop(entry);
        }
        if (reader != nullptr) {
            backend::field_reader_drop(reader);
        }
    }

    void release() noexcept {
        release_handles(entry_, reader_);
        entry_ = nullptr;
        reader_ = nullptr;
    }

    ServiceName service_name_;
    backend::BlackboardReaderHandle reader_{nullptr};
    backend::BlackboardEntryHandle entry_{nullptr};
    EventListener listener_;
};

/// @brief Free helper mirroring `FieldListener::to_string()`.
template <concepts::Message T>
[[nodiscard]] inline std::string to_string(const FieldListener<T>& listener) {
    return listener.to_string();
}

} // namespace nexigen::com

/// @brief Formats a `Field` as its diagnostic string.
template <nexigen::com::concepts::Message T>
struct std::formatter<nexigen::com::Field<T>> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::com::Field<T>& field, Ctx& ctx) const {
        const std::string text = field.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief Formats a `FieldListener` as its diagnostic string.
template <nexigen::com::concepts::Message T>
struct std::formatter<nexigen::com::FieldListener<T>> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::com::FieldListener<T>& listener, Ctx& ctx) const {
        const std::string text = listener.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
