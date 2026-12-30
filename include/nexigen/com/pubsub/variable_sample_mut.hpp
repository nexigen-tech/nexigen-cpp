// nexigen::com — mutable view of a loaned bounded variable-size sample (change
// video-as-com-stream; change com-transport-backend-seam; spec
// com/publish-subscribe "Variable-size payload publication").
#pragma once

#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <type_traits>
#include <utility>

#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/transport_backend.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>

namespace nexigen::com {

/// @brief Mutable view of one loaned bounded variable-size slot.
///
/// The publisher loans a slot with an explicit element count; the caller writes
/// the payload in place and hands the sample back to the publisher for sending.
/// Dropping the value without sending returns the slot to the pool.
///
/// @tparam T Trivially-copyable element type; defaults to `std::byte`.
/// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
///       publication".
template <concepts::BoundedPayload T = std::byte> class VariableSampleMut {
public:
    /// @brief Element type of the loaned payload.
    using value_type = T;

    /// @brief Copying is disabled: the view owns the loan.
    VariableSampleMut(const VariableSampleMut&) = delete;

    /// @brief Copy assignment is disabled: the view owns the loan.
    VariableSampleMut& operator=(const VariableSampleMut&) = delete;

    /// @brief Move-construct a loan view, transferring ownership.
    VariableSampleMut(VariableSampleMut&& other) noexcept
        : handle_(std::exchange(other.handle_, nullptr)),
          payload_(std::exchange(other.payload_, nullptr)), elements_(other.elements_) {}

    /// @brief Move-assign a loan view, transferring ownership.
    /// @return `*this`.
    VariableSampleMut& operator=(VariableSampleMut&& other) noexcept {
        if (this != &other) {
            release();
            handle_ = std::exchange(other.handle_, nullptr);
            payload_ = std::exchange(other.payload_, nullptr);
            elements_ = other.elements_;
        }
        return *this;
    }

    /// @brief Release an unsent loan.
    ~VariableSampleMut() { release(); }

    /// @brief The writable payload slice.
    /// @return Span with exactly the loaned element count.
    [[nodiscard]] std::span<T> payload() noexcept {
        return std::span<T>(static_cast<T*>(payload_), elements_);
    }

    /// @brief Number of loaned payload elements.
    /// @return The explicit element count requested at loan time.
    [[nodiscard]] std::size_t size() noexcept { return payload().size(); }

    /// @brief The loaned length in bytes.
    /// @return `size() * sizeof(T)`.
    [[nodiscard]] std::size_t size_bytes() noexcept { return size() * sizeof(T); }

    /// @brief Render the cold-path diagnostic string.
    /// @return `VariableSampleMut(bytes=...)`.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    [[nodiscard]] std::string to_string() {
        return std::format("VariableSampleMut(bytes={})", size_bytes());
    }

    /// @brief Backend sample handle for the private transport seam.
    /// @return Opaque backend loan handle.
    [[nodiscard]] backend::SampleMutHandle backend_handle() const noexcept { return handle_; }

private:
    template <concepts::BoundedPayload TP, core::concepts::MeterLike MP>
    friend class VariablePublisher;

    /// @brief Adopt a loaned backend sample.
    explicit VariableSampleMut(backend::SampleMutHandle handle, void* payload,
                               std::size_t elements) noexcept
        : handle_(handle), payload_(payload), elements_(elements) {}

    /// @brief Release the backend loan handle.
    void release() noexcept {
        if (handle_ != nullptr) {
            backend::sample_mut_drop(handle_);
            handle_ = nullptr;
        }
        payload_ = nullptr;
    }

    backend::SampleMutHandle handle_{nullptr}; ///< Owned backend loan handle.
    void* payload_{nullptr};                   ///< Borrowed writable bytes.
    std::size_t elements_{0};                  ///< Exposed element count.
};

/// @brief Free helper mirroring `VariableSampleMut::to_string()`.
///
/// @tparam T Element type.
/// @param sample Sample to render.
/// @return The diagnostic string.
/// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
template <concepts::BoundedPayload T = std::byte>
[[nodiscard]] inline std::string to_string(VariableSampleMut<T>& sample) {
    return sample.to_string();
}

} // namespace nexigen::com

/// @brief Formats a loaned variable-size sample as its diagnostic string.
/// @tparam T Element type.
/// @note Mandate 11 (universal `std::formatter`); allocates, so cold path only.
template <nexigen::com::concepts::BoundedPayload T>
struct std::formatter<nexigen::com::VariableSampleMut<T>> : std::formatter<std::string_view> {
    template <class Ctx> auto format(nexigen::com::VariableSampleMut<T>& sample, Ctx& ctx) const {
        const std::string text = sample.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
