// nexigen::com — event notification (change add-com-module;
// change com-transport-backend-seam; spec com/publish-subscribe "Event
// notification on publish").
//
// Transport-neutral wrappers over the private compiled backend: the notifier
// emits a lightweight wake-up (optionally carrying an EventId); the listener
// blocks until a notification arrives — no busy polling.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <type_traits>
#include <utility>

#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/event/event_id.hpp>
#include <nexigen/com/pubsub/channel_config.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/transport_backend.hpp>

namespace nexigen::com {

/// @brief Emits event notifications for one service.
///
/// Pairs with `EventListener`: the notifier emits a lightweight wake-up (with
/// the default event id or an application-supplied `EventId`) and the listener
/// thread wakes in the kernel, without busy polling.
///
/// @note Spec `com/publish-subscribe`, requirement "Event notification on
///       publish"; `com/service-management`, requirement
///       "Protocol-independent boundary".
class EventNotifier {
public:
    /// @brief Open or create the event service on `node` and create the notifier.
    [[nodiscard]] static Result<EventNotifier> create(Node& node,
                                                      const ServiceName& name) noexcept {
        return create(node, name, EventOptions{});
    }

    /// @brief Open or create the event service with optional limits.
    [[nodiscard]] static Result<EventNotifier> create(Node& node, const ServiceName& name,
                                                      const EventOptions& options) noexcept {
        backend::EventNotifierHandle handle = nullptr;
        const Error error = backend::event_notifier_create(
            node.backend_handle(), name.backend_handle(), options.max_listeners,
            options.max_notifiers, options.max_nodes, &handle);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return EventNotifier{name, handle};
    }

    /// @brief Copying is disabled: the notifier owns the transport handle.
    EventNotifier(const EventNotifier&) = delete;

    /// @brief Copy assignment is disabled: the notifier owns the transport
    ///        handle.
    EventNotifier& operator=(const EventNotifier&) = delete;

    /// @brief Move-construct a notifier, transferring the transport handle.
    EventNotifier(EventNotifier&& other) noexcept
        : service_name_(std::move(other.service_name_)),
          handle_(std::exchange(other.handle_, nullptr)) {}

    /// @brief Move-assign a notifier, transferring the transport handle.
    EventNotifier& operator=(EventNotifier&& other) noexcept {
        if (this != &other) {
            release();
            service_name_ = std::move(other.service_name_);
            handle_ = std::exchange(other.handle_, nullptr);
        }
        return *this;
    }

    /// @brief Release the owned transport handle.
    ~EventNotifier() { release(); }

    /// @brief Notify all listeners with the default event id.
    [[nodiscard]] Status notify() noexcept {
        const Error error = backend::event_notifier_notify(handle_, false, 0U);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return {};
    }

    /// @brief Notify all listeners with an application-defined event id.
    [[nodiscard]] Status notify_with(EventId id) noexcept {
        const Error error = backend::event_notifier_notify(handle_, true, id.as_value());
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return {};
    }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const {
        return std::format("EventNotifier(service={})", service_name_.to_string());
    }

private:
    EventNotifier(ServiceName name, backend::EventNotifierHandle handle) noexcept
        : service_name_(std::move(name)), handle_(handle) {}

    void release() noexcept {
        if (handle_ != nullptr) {
            backend::event_notifier_drop(handle_);
            handle_ = nullptr;
        }
    }

    ServiceName service_name_;
    backend::EventNotifierHandle handle_{nullptr};
};

/// @brief Free helper mirroring `EventNotifier::to_string()`.
[[nodiscard]] inline std::string to_string(const EventNotifier& notifier) {
    return notifier.to_string();
}

/// @brief Receives event notifications for one service.
///
/// @note Spec `com/publish-subscribe`, requirement "Event notification on
///       publish"; spec `com/waitset`, requirement "Event notification
///       attachment".
class EventListener {
public:
    /// @brief Open or create the event service on `node` and create the listener.
    [[nodiscard]] static Result<EventListener> create(Node& node,
                                                      const ServiceName& name) noexcept {
        return create(node, name, EventOptions{});
    }

    /// @brief Open or create the event service with optional limits.
    [[nodiscard]] static Result<EventListener> create(Node& node, const ServiceName& name,
                                                      const EventOptions& options) noexcept {
        backend::EventListenerHandle handle = nullptr;
        const Error error = backend::event_listener_create(
            node.backend_handle(), name.backend_handle(), options.max_listeners,
            options.max_notifiers, options.max_nodes, &handle);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return EventListener{name, handle};
    }

    /// @brief Copying is disabled: the listener owns the transport handle.
    EventListener(const EventListener&) = delete;

    /// @brief Copy assignment is disabled: the listener owns the transport
    ///        handle.
    EventListener& operator=(const EventListener&) = delete;

    /// @brief Move-construct a listener, transferring the transport handle.
    EventListener(EventListener&& other) noexcept
        : service_name_(std::move(other.service_name_)),
          handle_(std::exchange(other.handle_, nullptr)) {}

    /// @brief Move-assign a listener, transferring the transport handle.
    EventListener& operator=(EventListener&& other) noexcept {
        if (this != &other) {
            release();
            service_name_ = std::move(other.service_name_);
            handle_ = std::exchange(other.handle_, nullptr);
        }
        return *this;
    }

    /// @brief Release the owned transport handle.
    ~EventListener() { release(); }

    /// @brief Block until one notification batch arrives.
    template <class Callback> [[nodiscard]] Status blocking_wait(Callback&& callback) noexcept {
        std::uint64_t activations = 0;
        const Error error =
            backend::event_listener_blocking_wait(handle_, &EventListener::trampoline<Callback>,
                                                  static_cast<void*>(&callback), &activations);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return {};
    }

    /// @brief Drain activations that are already pending.
    template <class Callback>
    [[nodiscard]] Result<std::uint64_t> try_wait(Callback&& callback) noexcept {
        std::uint64_t activations = 0;
        const Error error =
            backend::event_listener_try_wait(handle_, &EventListener::trampoline<Callback>,
                                             static_cast<void*>(&callback), &activations);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return activations;
    }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const {
        return std::format("EventListener(service={})", service_name_.to_string());
    }

    /// @brief Backend handle for the private transport seam.
    /// @return Opaque backend listener handle.
    [[nodiscard]] backend::EventListenerHandle backend_handle() const noexcept { return handle_; }

private:
    template <class Callback> static void trampoline(void* context, std::uint64_t event_id) {
        using Fn = std::remove_reference_t<Callback>;
        (*static_cast<Fn*>(context))(EventId{event_id});
    }

    EventListener(ServiceName name, backend::EventListenerHandle handle) noexcept
        : service_name_(std::move(name)), handle_(handle) {}

    void release() noexcept {
        if (handle_ != nullptr) {
            backend::event_listener_drop(handle_);
            handle_ = nullptr;
        }
    }

    ServiceName service_name_;
    backend::EventListenerHandle handle_{nullptr};
};

/// @brief Free helper mirroring `EventListener::to_string()`.
[[nodiscard]] inline std::string to_string(const EventListener& listener) {
    return listener.to_string();
}

} // namespace nexigen::com

/// @brief Formats an `EventNotifier` as its diagnostic string.
template <> struct std::formatter<nexigen::com::EventNotifier> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::com::EventNotifier& notifier, Ctx& ctx) const {
        const std::string text = notifier.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief Formats an `EventListener` as its diagnostic string.
template <> struct std::formatter<nexigen::com::EventListener> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::com::EventListener& listener, Ctx& ctx) const {
        const std::string text = listener.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
