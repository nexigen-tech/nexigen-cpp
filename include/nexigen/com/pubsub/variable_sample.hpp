// nexigen::com — read-only view of a bounded variable-size sample (change
// video-as-com-stream; spec com/publish-subscribe "Variable-size payload
// publication").
//
// VariableSample owns the transport slot borrow for one sample whose element
// count was decided by the publisher. The payload span is the exact bytes the
// producer wrote: no padding and no fixed-size reinterpretation.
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

/// @brief Read-only view of one bounded variable-size payload sample.
///
/// The view borrows one shared-memory slot and is valid until it is dropped or
/// the producing subscriber receives again. The element count is the sample's
/// actual length, so callers never observe the declared maximum or padding.
///
/// @tparam T Trivially-copyable element type; defaults to `std::byte`.
/// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
///       publication".
template <concepts::BoundedPayload T = std::byte> class VariableSample {
public:
    /// @brief Element type of the borrowed payload.
    using value_type = T;

    /// @brief Copying is disabled: the view owns the slot borrow.
    VariableSample(const VariableSample&) = delete;

    /// @brief Copy assignment is disabled: the view owns the slot borrow.
    VariableSample& operator=(const VariableSample&) = delete;

    /// @brief Move-construct a view, transferring the slot borrow.
    VariableSample(VariableSample&&) noexcept = default;

    /// @brief Move-assign a view, transferring the slot borrow.
    /// @return `*this`.
    VariableSample& operator=(VariableSample&&) noexcept = default;

    /// @brief The exact payload the publisher wrote.
    /// @return Span over the shared-memory slot; valid until the sample drops.
    /// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
    ///       publication": the span length is the sample's explicit length.
    [[nodiscard]] std::span<const T> payload() const noexcept {
        auto slice = inner_.payload();
        return std::span<const T>(reinterpret_cast<const T*>(slice.data()),
                                  slice.number_of_elements());
    }

    /// @brief Number of payload elements in this sample.
    /// @return The sample's explicit element count.
    [[nodiscard]] std::size_t size() const noexcept { return payload().size(); }

    /// @brief The sample's length in bytes.
    /// @return `size() * sizeof(T)`.
    [[nodiscard]] std::size_t size_bytes() const noexcept { return size() * sizeof(T); }

    /// @brief Render the cold-path diagnostic string.
    /// @return `VariableSample(bytes=...)`.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    [[nodiscard]] std::string to_string() const {
        return std::format("VariableSample(bytes={})", size_bytes());
    }

    /// @brief The underlying transport handle.
    /// @return Mutable reference to the wrapped `iox2::Sample`.
    /// @note Module-internal surface only.
    [[nodiscard]] iox2::Sample<iox2::ServiceType::Ipc, iox2::bb::Slice<iox2::CustomPayloadMarker>,
                               void>&
    handle() noexcept {
        return inner_;
    }

private:
    template <concepts::BoundedPayload TP, core::concepts::MeterLike MP>
    friend class VariableSubscriber;

    /// @brief Adopt a received transport sample.
    /// @param inner Transport sample returned by the subscriber.
    explicit VariableSample(
        iox2::Sample<iox2::ServiceType::Ipc, iox2::bb::Slice<iox2::CustomPayloadMarker>, void>
            inner) noexcept
        : inner_(std::move(inner)) {}

    iox2::Sample<iox2::ServiceType::Ipc, iox2::bb::Slice<iox2::CustomPayloadMarker>, void>
        inner_; ///< Owned slot borrow.
};

/// @brief Free helper mirroring `VariableSample::to_string()`.
/// @tparam T Element type.
/// @param sample Sample to render.
/// @return The diagnostic string.
/// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
template <concepts::BoundedPayload T = std::byte>
[[nodiscard]] inline std::string to_string(const VariableSample<T>& sample) {
    return sample.to_string();
}

} // namespace nexigen::com

/// @brief Formats a variable-size sample as its diagnostic string.
/// @tparam T Element type.
/// @note Mandate 11 (universal `std::formatter`); allocates, so cold path only.
template <nexigen::com::concepts::BoundedPayload T>
struct std::formatter<nexigen::com::VariableSample<T>> : std::formatter<std::string_view> {
    /// @brief Write the sample diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param sample Sample to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::com::VariableSample<T>& sample, Ctx& ctx) const {
        const std::string text = sample.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
