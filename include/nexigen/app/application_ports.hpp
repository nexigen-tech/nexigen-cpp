/// @file
/// @brief Type-erased attachment bases owned by the application runtime.
///
/// The public `Application` facade keeps its event templates in
/// `nexigen/app/application_events.hpp`; this header only declares the
/// polymorphic `detail::InputAttachment`/`detail::OutputAttachment` bases the
/// runtime state owns, so the core definitions support can complete the
/// attachment types without pulling the event transport templates into its
/// include closure.
///
/// @note Spec `app/compile-surface`, requirement "The application header
///       declares the facade and does not define the runtime".
#pragma once

namespace nexigen::com {
class IEventConsumer;
} // namespace nexigen::com

namespace nexigen::app::detail {

/// @brief Opaque base for one type-erased input subscription.
class InputAttachment {
public:
    /// @brief Virtual destructor for the type-erased owner.
    virtual ~InputAttachment() = default;

    /// @brief Consumer attachment used by the WaitSet.
    /// @return The stored consumer as the non-template interface.
    [[nodiscard]] virtual com::IEventConsumer& consumer() noexcept = 0;
};

/// @brief Opaque base for one optional output port.
class OutputAttachment {
public:
    /// @brief Virtual destructor for the type-erased owner.
    virtual ~OutputAttachment() = default;
};

} // namespace nexigen::app::detail
