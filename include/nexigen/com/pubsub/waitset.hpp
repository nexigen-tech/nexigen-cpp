// nexigen::com — multiplexed kernel-level wait set (change add-com-waitset;
// change com-transport-backend-seam; spec com/waitset "Multiplexed blocking
// wait").
//
// Transport-neutral wrapper over the private compiled backend: attaches event
// listeners (optionally with a deadline or a periodic interval), blocks in the
// kernel until one fires, and dispatches the fired source to a callback whose
// signature uses only nexigen::com types.
#pragma once

#include <chrono>
#include <cstdint>
#include <format>
#include <string>
#include <type_traits>
#include <utility>

#include <nexigen/com/pubsub/callback_progression.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/wait_set_attachment_id.hpp>
#include <nexigen/com/pubsub/wait_set_guard.hpp>
#include <nexigen/com/transport_backend.hpp>

namespace nexigen::com {

/// @brief Multiplexes several attachments and blocks until one fires.
///
/// @note Implements `com/waitset`: "Multiplexed blocking wait", "Event
///       notification attachment", "Deadline attachment", "Interval
///       attachment", "Callback dispatch and source identity", and "WaitSet
///       diagnostics".
class WaitSet {
public:
    /// @brief Create a wait set on the local IPC transport.
    [[nodiscard]] static Result<WaitSet> create() noexcept { return create_impl(false); }

    /// @brief Create a wait set without transport-installed signal handlers.
    [[nodiscard]] static Result<WaitSet> create_without_signal_handling() noexcept {
        return create_impl(true);
    }

    /// @brief Copying is disabled: the wait set owns the transport handle.
    WaitSet(const WaitSet&) = delete;

    /// @brief Copy assignment is disabled: the wait set owns the transport
    ///        handle.
    WaitSet& operator=(const WaitSet&) = delete;

    /// @brief Move-construct a wait set, transferring the transport handle.
    WaitSet(WaitSet&& other) noexcept : handle_(std::exchange(other.handle_, nullptr)) {}

    /// @brief Move-assign a wait set, transferring the transport handle.
    WaitSet& operator=(WaitSet&& other) noexcept {
        if (this != &other) {
            release();
            handle_ = std::exchange(other.handle_, nullptr);
        }
        return *this;
    }

    /// @brief Release the owned transport handle.
    ~WaitSet() { release(); }

    /// @brief Attach an event listener; it fires when the paired notifier emits.
    [[nodiscard]] Result<WaitSetGuard> attach_notification(const EventListener& listener) noexcept {
        backend::WaitSetGuardHandle guard = nullptr;
        const Error error =
            backend::wait_set_attach_notification(handle_, listener.backend_handle(), &guard);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return WaitSetGuard{guard};
    }

    /// @brief Attach an event listener plus a deadline.
    [[nodiscard]] Result<WaitSetGuard>
    attach_deadline(const EventListener& listener, std::chrono::milliseconds deadline) noexcept {
        backend::WaitSetGuardHandle guard = nullptr;
        const Error error = backend::wait_set_attach_deadline(
            handle_, listener.backend_handle(), milliseconds_to_unsigned(deadline), &guard);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return WaitSetGuard{guard};
    }

    /// @brief Attach a periodic interval source.
    [[nodiscard]] Result<WaitSetGuard>
    attach_interval(std::chrono::milliseconds interval) noexcept {
        backend::WaitSetGuardHandle guard = nullptr;
        const Error error =
            backend::wait_set_attach_interval(handle_, milliseconds_to_unsigned(interval), &guard);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return WaitSetGuard{guard};
    }

    /// @brief Block until one source fires and process fired sources.
    template <class Callback> [[nodiscard]] Status wait_and_process(Callback&& callback) noexcept {
        const Error error = backend::wait_set_wait_and_process(
            handle_, &WaitSet::trampoline<Callback>, static_cast<void*>(&callback));
        return to_status(error);
    }

    /// @brief Block until one source fires and process a single activation.
    template <class Callback>
    [[nodiscard]] Status wait_and_process_once(Callback&& callback) noexcept {
        const Error error = backend::wait_set_wait_and_process_once(
            handle_, &WaitSet::trampoline<Callback>, static_cast<void*>(&callback));
        return to_status(error);
    }

    /// @brief Block until one source fires or `timeout` elapses.
    template <class Callback>
    [[nodiscard]] Status
    wait_and_process_once_with_timeout(Callback&& callback,
                                       std::chrono::milliseconds timeout) noexcept {
        const Error error = backend::wait_set_wait_and_process_once_with_timeout(
            handle_, &WaitSet::trampoline<Callback>, static_cast<void*>(&callback),
            milliseconds_to_unsigned(timeout));
        return to_status(error);
    }

    /// @brief Maximum number of attachments this wait set can hold.
    [[nodiscard]] std::uint64_t capacity() const noexcept {
        return backend::wait_set_capacity(handle_);
    }

    /// @brief Current number of attachments.
    [[nodiscard]] std::uint64_t len() const noexcept { return backend::wait_set_len(handle_); }

    /// @brief True when nothing is attached.
    [[nodiscard]] bool is_empty() const noexcept { return backend::wait_set_is_empty(handle_); }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const {
        return std::format("WaitSet(attachments={})", len());
    }

private:
    template <class Callback>
    static bool trampoline(void* context, backend::WaitSetAttachmentIdHandle id) {
        using Fn = std::remove_reference_t<Callback>;
        const CallbackProgression progression =
            (*static_cast<Fn*>(context))(WaitSetAttachmentId{id});
        return progression != CallbackProgression::Stop;
    }

    static Result<WaitSet> create_impl(bool disable_signal_handling) noexcept {
        backend::WaitSetHandle handle = nullptr;
        const Error error = backend::wait_set_create(disable_signal_handling, &handle);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return WaitSet{handle};
    }

    [[nodiscard]] static std::uint64_t
    milliseconds_to_unsigned(std::chrono::milliseconds value) noexcept {
        return value.count() > 0 ? static_cast<std::uint64_t>(value.count()) : 0U;
    }

    static Status to_status(Error error) noexcept {
        if (error == Error::Ok) {
            return {};
        }
        return std::unexpected(error);
    }

    explicit WaitSet(backend::WaitSetHandle handle) noexcept : handle_(handle) {}

    void release() noexcept {
        if (handle_ != nullptr) {
            backend::wait_set_drop(handle_);
            handle_ = nullptr;
        }
    }

    backend::WaitSetHandle handle_{nullptr}; ///< Owned backend wait-set handle.
};

/// @brief Free helper mirroring `WaitSet::to_string()`.
[[nodiscard]] inline std::string to_string(const WaitSet& waitset) {
    return waitset.to_string();
}

} // namespace nexigen::com

/// @brief Formats a `WaitSet` as its diagnostic string.
template <> struct std::formatter<nexigen::com::WaitSet> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::com::WaitSet& waitset, Ctx& ctx) const {
        const std::string text = waitset.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
