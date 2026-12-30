// nexigen::com — mutable views of a loaned shared-memory slot (change
// add-com-module; change add-trace-propagation adds the custom header H;
// change com-transport-backend-seam; spec com/publish-subscribe "Zero-copy
// publication").
//
// SampleMutUninit<T, H> is the slot borrowed by loan_uninit() before the
// payload is written; write_payload(T) constructs the payload in place and
// returns the initialized SampleMut<T, H>; Publisher::send() hands it over.
// With H != void, user_header_mut() writes the custom header before send().
#pragma once

#include <format>
#include <new>
#include <string>
#include <type_traits>
#include <utility>

#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/transport_backend.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>

namespace nexigen::com {

/// @brief Forward declaration of the publisher that loans samples.
template <concepts::Message T, typename H, core::concepts::MeterLike M> class Publisher;

/// @brief Forward declaration of the uninitialized loan handle.
template <concepts::Message T, typename H> class SampleMutUninit;

/// @brief Initialized, writable view of one loaned slot, ready to send.
///
/// Produced by `SampleMutUninit::write_payload()`, which constructs the
/// payload in place inside the shared-memory slot. `payload()` and
/// `user_header_mut()` allow last-minute edits before `Publisher::send()`
/// hands the slot to the transport. Dropping the view without sending returns
/// the slot to the pool.
///
/// The view is move-only, owns the loan, and is confined to the publishing
/// thread; it must not outlive its `Publisher`.
///
/// @tparam T Payload type; constrained by `com::concepts::Message`.
/// @tparam H Optional custom header type; `void` (the default) means no
///         header.
/// @note Spec `com/publish-subscribe`, requirement "Zero-copy publication".
template <concepts::Message T, typename H = void> class SampleMut {
    static_assert(std::is_void_v<H> || concepts::Message<H>,
                  "the custom header must satisfy com::concepts::Message");

public:
    /// @brief Copying is disabled: the view owns the loan.
    SampleMut(const SampleMut&) = delete;

    /// @brief Copy assignment is disabled: the view owns the loan.
    SampleMut& operator=(const SampleMut&) = delete;

    /// @brief Move-construct a view, transferring the loan.
    SampleMut(SampleMut&& other) noexcept
        : handle_(std::exchange(other.handle_, nullptr)),
          payload_(std::exchange(other.payload_, nullptr)),
          user_header_(std::exchange(other.user_header_, nullptr)) {}

    /// @brief Move-assign a view, transferring the loan.
    /// @return `*this`.
    SampleMut& operator=(SampleMut&& other) noexcept {
        if (this != &other) {
            release();
            handle_ = std::exchange(other.handle_, nullptr);
            payload_ = std::exchange(other.payload_, nullptr);
            user_header_ = std::exchange(other.user_header_, nullptr);
        }
        return *this;
    }

    /// @brief Release an unsent loan.
    ~SampleMut() { release(); }

    /// @brief Mutable payload access before send.
    ///
    /// @return Mutable reference to the slot; writes land in shared memory
    ///         directly and are visible to subscribers after `send()`.
    [[nodiscard]] T& payload() noexcept { return *static_cast<T*>(payload_); }

    /// @brief Const payload access before send.
    ///
    /// @return Const reference to the slot's current contents.
    [[nodiscard]] const T& payload() const noexcept { return *static_cast<const T*>(payload_); }

    /// @brief Mutable custom-header access before send.
    ///
    /// @tparam U Effective header type; defaults to `H` and only participates
    ///         when `H` is not `void`.
    /// @return Mutable reference to the header that `send()` attaches.
    template <typename U = H, typename = std::enable_if_t<!std::is_void_v<U>>>
    [[nodiscard]] U& user_header_mut() noexcept {
        return *static_cast<U*>(user_header_);
    }

    /// @brief Backend sample handle for the private transport seam.
    /// @return Opaque backend sample handle.
    [[nodiscard]] backend::SampleMutHandle backend_handle() const noexcept { return handle_; }

private:
    template <concepts::Message TP, typename HP, core::concepts::MeterLike MP>
    friend class Publisher;
    friend class SampleMutUninit<T, H>;

    /// @brief Adopt an initialized backend sample.
    explicit SampleMut(backend::SampleMutHandle handle, void* payload, void* user_header) noexcept
        : handle_(handle), payload_(payload), user_header_(user_header) {}

    /// @brief Release the backend loan handle.
    void release() noexcept {
        if (handle_ != nullptr) {
            backend::sample_mut_drop(handle_);
            handle_ = nullptr;
        }
        payload_ = nullptr;
        user_header_ = nullptr;
    }

    backend::SampleMutHandle handle_{nullptr}; ///< Owned backend loan handle.
    void* payload_{nullptr};                   ///< Borrowed writable payload bytes.
    void* user_header_{nullptr};               ///< Borrowed writable header bytes.
};

/// @brief Uninitialized loaned slot: construct the payload with `write_payload`.
///
/// Returned by `Publisher::loan_uninit()`. The slot is raw shared memory, so
/// the payload must be constructed exactly once before it can be sent; the
/// handle itself is not otherwise usable.
///
/// The handle is move-only, holds one exclusive loan, and is confined to the
/// publishing thread. Dropping it without writing returns the slot to the
/// pool without exhausting it.
///
/// @tparam T Payload type; constrained by `com::concepts::Message`.
/// @tparam H Optional custom header type; `void` (the default) means no
///         header.
/// @note Spec `com/publish-subscribe`, requirements "Zero-copy publication"
///       and "Loan without send returns the slot".
template <concepts::Message T, typename H = void> class SampleMutUninit {
    static_assert(std::is_void_v<H> || concepts::Message<H>,
                  "the custom header must satisfy com::concepts::Message");

public:
    /// @brief Copying is disabled: the handle owns the loan.
    SampleMutUninit(const SampleMutUninit&) = delete;

    /// @brief Copy assignment is disabled: the handle owns the loan.
    SampleMutUninit& operator=(const SampleMutUninit&) = delete;

    /// @brief Move-construct a loan, transferring slot ownership.
    SampleMutUninit(SampleMutUninit&& other) noexcept
        : handle_(std::exchange(other.handle_, nullptr)),
          payload_(std::exchange(other.payload_, nullptr)),
          user_header_(std::exchange(other.user_header_, nullptr)) {}

    /// @brief Move-assign a loan, transferring slot ownership.
    /// @return `*this`.
    SampleMutUninit& operator=(SampleMutUninit&& other) noexcept {
        if (this != &other) {
            release();
            handle_ = std::exchange(other.handle_, nullptr);
            payload_ = std::exchange(other.payload_, nullptr);
            user_header_ = std::exchange(other.user_header_, nullptr);
        }
        return *this;
    }

    /// @brief Release an unwritten loan.
    ~SampleMutUninit() { release(); }

    /// @brief Construct the payload in place and produce the sendable sample.
    ///
    /// @param value Payload value moved into the shared-memory slot; no
    ///        serialization or intermediate buffer is involved.
    /// @return The initialized `SampleMut<T, H>`, ready for `Publisher::send()`.
    [[nodiscard]] SampleMut<T, H> write_payload(T value) noexcept {
        new (payload_) T(std::move(value));
        SampleMut<T, H> result{std::exchange(handle_, nullptr), payload_, user_header_};
        payload_ = nullptr;
        user_header_ = nullptr;
        return result;
    }

private:
    template <concepts::Message TP, typename HP, core::concepts::MeterLike MP>
    friend class Publisher;

    /// @brief Adopt a backend loan.
    explicit SampleMutUninit(backend::SampleMutHandle handle, void* payload,
                             void* user_header) noexcept
        : handle_(handle), payload_(payload), user_header_(user_header) {}

    /// @brief Release the backend loan handle.
    void release() noexcept {
        if (handle_ != nullptr) {
            backend::sample_mut_drop(handle_);
            handle_ = nullptr;
        }
        payload_ = nullptr;
        user_header_ = nullptr;
    }

    backend::SampleMutHandle handle_{nullptr}; ///< Owned backend loan handle.
    void* payload_{nullptr};                   ///< Borrowed writable payload bytes.
    void* user_header_{nullptr};               ///< Borrowed writable header bytes.
};

} // namespace nexigen::com
