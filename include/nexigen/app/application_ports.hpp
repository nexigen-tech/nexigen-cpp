/// @file
/// @brief Typed input/output attachment owners used by the application facade.
///
/// The public `Application` facade keeps its event templates in its own header,
/// but the concrete owner of one channel plus consumer/producer lives here so
/// the compiled implementation and the facade share one definition.
///
/// @note Spec `app/compile-surface`, requirement "The application header
///       declares the facade and does not define the runtime".
#pragma once

#include <utility>

#include <nexigen/com/event/event_channel.hpp>
#include <nexigen/com/event/event_consumer.hpp>
#include <nexigen/com/event/event_producer.hpp>
#include <nexigen/com/event/i_event_consumer.hpp>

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

/// @brief Concrete owner of one event channel and consumer.
///
/// @tparam T Trivially copyable payload type.
/// @tparam OnEvent Callback type invoked with the header and payload.
/// @tparam OnLoss Callback type invoked when the consumer reports loss.
template <class T, class OnEvent, class OnLoss>
class InputSubscription final : public InputAttachment {
public:
    /// @brief Store the channel and consumer that must share a lifetime.
    ///
    /// @param channel Event channel owning the service identity.
    /// @param consumer Consumer attached to the Application WaitSet.
    InputSubscription(com::EventChannel<T> channel, com::EventConsumer<T, OnEvent, OnLoss> consumer)
        : channel_(std::move(channel)), consumer_(std::move(consumer)) {}

    /// @brief Consumer attachment used by the WaitSet.
    /// @return The stored consumer as the non-template interface.
    [[nodiscard]] com::IEventConsumer& consumer() noexcept override { return consumer_; }

private:
    com::EventChannel<T> channel_; ///< Keeps the service identity alive with the consumer.
    com::EventConsumer<T, OnEvent, OnLoss> consumer_; ///< Owns the callbacks.
};

/// @brief Opaque base for one optional output port.
class OutputAttachment {
public:
    /// @brief Virtual destructor for the type-erased owner.
    virtual ~OutputAttachment() = default;
};

/// @brief Concrete owner of one output channel and producer.
///
/// @tparam T Trivially copyable payload type.
template <class T> class OutputPort final : public OutputAttachment {
public:
    /// @brief Store the channel and producer that must share a lifetime.
    ///
    /// @param channel Event channel owning the service identity.
    /// @param producer Producer borrowed by the caller through `publish()`.
    OutputPort(com::EventChannel<T> channel, com::EventProducer<T> producer)
        : channel_(std::move(channel)), producer_(std::move(producer)) {}

    /// @brief Producer handle returned to the application.
    /// @return The stored producer; the reference stays valid with this port.
    [[nodiscard]] com::EventProducer<T>& producer() noexcept { return producer_; }

private:
    com::EventChannel<T> channel_;   ///< Keeps the service alive with the producer.
    com::EventProducer<T> producer_; ///< Borrowed producer returned to the caller.
};

} // namespace nexigen::app::detail
