// nexigen::com — mutable view of a loaned bounded variable-size sample (change
// video-as-com-stream; spec com/publish-subscribe "Variable-size payload
// publication").
#pragma once

#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <type_traits>
#include <utility>

#include <iox2/iceoryx2.hpp>

#include <nexigen/com/concepts/bounded_payload_concept.hpp>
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
    VariableSampleMut(VariableSampleMut&&) noexcept = default;

    /// @brief Move-assign a loan view, transferring ownership.
    /// @return `*this`.
    VariableSampleMut& operator=(VariableSampleMut&&) noexcept = default;

    /// @brief The writable payload slice.
    /// @return Span with exactly the loaned element count.
    /// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
    ///       publication": the slot is written in place, without a copy.
    [[nodiscard]] std::span<T> payload() noexcept {
        auto slice = inner_.payload_mut();
        return std::span<T>(reinterpret_cast<T*>(slice.data()), slice.number_of_elements());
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

    /// @brief The underlying transport handle.
    /// @return Mutable reference to the wrapped uninitialized sample.
    /// @note Module-internal surface only.
    [[nodiscard]] iox2::SampleMutUninit<iox2::ServiceType::Ipc,
                                        iox2::bb::Slice<iox2::CustomPayloadMarker>, void>&
    handle() noexcept {
        return inner_;
    }

private:
    template <concepts::BoundedPayload TP, core::concepts::MeterLike MP>
    friend class VariablePublisher;

    /// @brief Adopt a loaned transport sample.
    /// @param inner Transport sample returned by the publisher.
    explicit VariableSampleMut(
        iox2::SampleMutUninit<iox2::ServiceType::Ipc, iox2::bb::Slice<iox2::CustomPayloadMarker>,
                              void>
            inner) noexcept
        : inner_(std::move(inner)) {}

    iox2::SampleMutUninit<iox2::ServiceType::Ipc, iox2::bb::Slice<iox2::CustomPayloadMarker>,
                          void>
        inner_; ///< Owned loan.
};

/// @brief Free helper mirroring `VariableSampleMut::to_string()`.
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
    /// @brief Write the loan diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param sample Sample to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx> auto format(nexigen::com::VariableSampleMut<T>& sample, Ctx& ctx) const {
        const std::string text = sample.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
