// nexigen::com — read-only view of a shared-memory sample (change
// add-com-module; change add-trace-propagation adds the custom header H;
// change com-transport-backend-seam; spec com/publish-subscribe "Subscriber
// receive").
//
// Sample<T, H> is the subscriber-side handle to the very bytes the publisher
// wrote: a read-only RAII view over one transport-owned slot, exposed as raw
// payload and user-header pointers. Dropping it returns the slot to the pool.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <type_traits>
#include <utility>

#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/transport_backend.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>

namespace nexigen::com {

/// @brief Forward declaration of the subscriber that produces `Sample` views.
template <concepts::Message T, typename H, core::concepts::MeterLike M> class Subscriber;

/// @brief Read-only view of one received payload plus an optional custom header.
///
/// `Sample` is the subscriber-side handle to the very bytes the publisher
/// wrote: a read-only RAII view over one shared-memory slot, with no copy and
/// no serialization involved. Dropping the sample returns the slot to the
/// pool, which lowers the producer's queue fill level.
///
/// The view is move-only, mirrors the transport handle, and must not outlive
/// the `Subscriber` that produced it.
///
/// @tparam T Payload type; constrained by `com::concepts::Message`, i.e.
///         `std::is_trivially_copyable_v<T>`.
/// @tparam H Optional custom header type attached by the publisher; `void`
///         (the default) means no header, otherwise `H` must also satisfy
///         `com::concepts::Message`.
/// @note Spec `com/publish-subscribe`, requirement "Subscriber receive" and
///       "Zero-copy publication".
template <concepts::Message T, typename H = void> class Sample {
    static_assert(std::is_void_v<H> || concepts::Message<H>,
                  "the custom header must satisfy com::concepts::Message");

public:
    /// @brief Copying is disabled: the view owns the slot borrow.
    Sample(const Sample&) = delete;

    /// @brief Copy assignment is disabled: the view owns the slot borrow.
    Sample& operator=(const Sample&) = delete;

    /// @brief Move-construct a view, transferring the slot borrow.
    ///
    /// The moved-from view no longer releases the slot on destruction.
    Sample(Sample&& other) noexcept
        : handle_(std::exchange(other.handle_, nullptr)), payload_(other.payload_),
          user_header_(other.user_header_), lost_before_(other.lost_before_) {
        other.payload_ = nullptr;
        other.user_header_ = nullptr;
    }

    /// @brief Move-assign a view, transferring the slot borrow.
    ///
    /// The destination's previous slot borrow is released first.
    /// @return `*this`.
    Sample& operator=(Sample&& other) noexcept {
        if (this != &other) {
            release();
            handle_ = std::exchange(other.handle_, nullptr);
            payload_ = std::exchange(other.payload_, nullptr);
            user_header_ = std::exchange(other.user_header_, nullptr);
            lost_before_ = other.lost_before_;
        }
        return *this;
    }

    /// @brief Release the borrowed slot.
    ~Sample() { release(); }

    /// @brief The payload the publisher wrote.
    ///
    /// @return Const reference into the shared-memory slot; valid until the
    ///         sample is dropped.
    /// @note Spec `com/publish-subscribe`, requirement "Subscriber receive":
    ///       the returned reference is the producer's bytes, never a copy.
    [[nodiscard]] const T& payload() const noexcept { return *static_cast<const T*>(payload_); }

    /// @brief The custom header the publisher attached to this sample.
    ///
    /// @tparam U Effective header type; defaults to `H` and only participates
    ///         when `H` is not `void`.
    /// @return Const reference into the shared-memory slot; valid until the
    ///         sample is dropped.
    /// @note Spec `com/publish-subscribe`, requirement "Zero-copy
    ///       publication": the header travels beside the payload on the same
    ///       loaned slot.
    template <typename U = H, typename = std::enable_if_t<!std::is_void_v<U>>>
    [[nodiscard]] const U& user_header() const noexcept {
        return *static_cast<const U*>(user_header_);
    }

    /// @brief Samples missed by this subscriber before this one.
    ///
    /// Non-zero only when the publisher attached a `TransportHeader`; the
    /// subscriber compares sequences per publisher id.
    ///
    /// @return Number of missed samples, or `0` on the first sample or when no
    ///         header is used.
    [[nodiscard]] std::uint64_t lost_before() const noexcept { return lost_before_; }

    /// @brief Render the cold-path diagnostic string.
    ///
    /// @return The constant marker `Sample()`.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    [[nodiscard]] std::string to_string() const { return "Sample()"; }

    /// @brief Backend sample handle for the private transport seam.
    /// @return Opaque backend sample handle.
    [[nodiscard]] backend::SampleHandle backend_handle() const noexcept { return handle_; }

private:
    template <concepts::Message TP, typename HP, core::concepts::MeterLike MP>
    friend class Subscriber;

    /// @brief Adopt a received backend sample.
    ///
    /// @param handle Backend sample handle.
    /// @param payload Raw payload pointer in the shared slot.
    /// @param user_header Raw user-header pointer, or null when absent.
    /// @param lost_before Missed samples reported by the sequence tracker.
    explicit Sample(backend::SampleHandle handle, const void* payload, const void* user_header,
                    std::uint64_t lost_before = 0) noexcept
        : handle_(handle), payload_(payload), user_header_(user_header), lost_before_(lost_before) {
    }

    /// @brief Release the backend sample handle.
    void release() noexcept {
        if (handle_ != nullptr) {
            backend::sample_drop(handle_);
            handle_ = nullptr;
        }
    }

    backend::SampleHandle handle_{nullptr}; ///< Owned backend sample handle.
    const void* payload_{nullptr};          ///< Borrowed payload bytes.
    const void* user_header_{nullptr};      ///< Borrowed user-header bytes.
    std::uint64_t lost_before_{0};          ///< Missed before this sample.
};

/// @brief Free helper mirroring `Sample::to_string()`.
///
/// @tparam T Payload type; constrained by `com::concepts::Message`.
/// @tparam H Optional custom header type; `void` means no header.
/// @param sample Sample to render.
/// @return The diagnostic string.
/// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
template <concepts::Message T, typename H = void>
[[nodiscard]] inline std::string to_string(const Sample<T, H>& sample) {
    return sample.to_string();
}

} // namespace nexigen::com
