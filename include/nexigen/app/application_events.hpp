/// @file
/// @brief Event input/output member definitions for `Application<Policy>`.
///
/// `nexigen/app/application.hpp` declares the whole facade without pulling the
/// event transport into its include closure. A translation unit that calls
/// `subscribe`, `subscribe_with_config` or `publish` also includes this header;
/// the built-in examples and tools do. A user-defined policy gets it through
/// `nexigen/app/detail/application_impl.hpp` (pulled in by the definitions
/// header).
///
/// @note Spec `app/compile-surface`, requirement "The application header
///       declares the facade and does not define the runtime".
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_templates.hpp>
#include <nexigen/app/application_ports.hpp>
#include <nexigen/com/event/event_channel.hpp>
#include <nexigen/com/event/event_header.hpp>
#include <nexigen/com/pubsub/loss_info.hpp>
#include <nexigen/com/pubsub/service_name.hpp>

namespace nexigen::app {

template <class Policy>
template <class T, class Callback>
    requires com::concepts::EventPayload<T>
bool Application<Policy>::subscribe(std::string_view service, Callback&& callback) noexcept {
    return subscribe_with_config<T>(service, std::forward<Callback>(callback), channel_config());
}

template <class Policy>
template <class T, class Callback>
    requires com::concepts::EventPayload<T>
bool Application<Policy>::subscribe_with_config(std::string_view service, Callback&& callback,
                                                const com::ChannelConfig& config) noexcept {
    using EventCb = std::function<void(const com::EventHeader&, const T&)>;
    using LossCb = std::function<void(const com::LossInfo&)>;
    EventCb on_event = [cb = std::forward<Callback>(callback)](const com::EventHeader& header,
                                                               const T& payload) mutable {
        if constexpr (std::is_invocable_v<Callback&, const com::EventHeader&, const T&>) {
            cb(header, payload);
        } else {
            cb(payload);
        }
    };
    LossCb on_loss = [this](const com::LossInfo& loss) { log_input_loss(loss); };
    return add_input<T>(service, std::move(on_event), std::move(on_loss), config);
}

template <class Policy>
template <class T, class Callback, class OnLoss>
    requires com::concepts::EventPayload<T>
bool Application<Policy>::subscribe_with_config(std::string_view service, Callback&& callback,
                                                OnLoss&& on_loss,
                                                const com::ChannelConfig& config) noexcept {
    using EventCb = std::function<void(const com::EventHeader&, const T&)>;
    using LossCb = std::function<void(const com::LossInfo&)>;
    EventCb on_event = [cb = std::forward<Callback>(callback)](const com::EventHeader& header,
                                                               const T& payload) mutable {
        if constexpr (std::is_invocable_v<Callback&, const com::EventHeader&, const T&>) {
            cb(header, payload);
        } else {
            cb(payload);
        }
    };
    LossCb loss = [cb = std::forward<OnLoss>(on_loss)](const com::LossInfo& info) mutable {
        cb(info);
    };
    return add_input<T>(service, std::move(on_event), std::move(loss), config);
}

template <class Policy>
template <class T, class Callback, class OnLoss>
    requires com::concepts::EventPayload<T>
bool Application<Policy>::subscribe(std::string_view service, Callback&& callback,
                                    OnLoss&& on_loss) noexcept {
    return subscribe_with_config<T>(service, std::forward<Callback>(callback),
                                    std::forward<OnLoss>(on_loss), channel_config());
}

template <class Policy>
template <class T>
    requires com::concepts::EventPayload<T>
com::EventProducer<T>* Application<Policy>::publish(std::string_view service) noexcept {
    return publish<T>(service, channel_config());
}

template <class Policy>
template <class T>
    requires com::concepts::EventPayload<T>
com::EventProducer<T>* Application<Policy>::publish(std::string_view service,
                                                    const com::ChannelConfig& config) noexcept {
    auto name = com::ServiceName::create(std::string(service).c_str());
    if (!name) {
        record_failure(service, "invalid service name");
        return nullptr;
    }
    auto channel = com::EventChannel<T>::create(node(), *name, config);
    if (!channel) {
        record_failure(service, "event channel could not be created");
        return nullptr;
    }
    auto producer = channel->producer(identity_text());
    if (!producer) {
        record_failure(service, std::string("event producer: ") +
                                    std::string(com::to_string(producer.error())));
        return nullptr;
    }
    auto port = std::make_unique<detail::OutputPort<T>>(std::move(*channel), std::move(*producer));
    auto* borrowed = &port->producer();
    store_output(std::move(port));
    return borrowed;
}

template <class Policy>
template <class T, class OnEvent, class OnLoss>
bool Application<Policy>::add_input(std::string_view service, OnEvent&& on_event, OnLoss&& on_loss,
                                    const com::ChannelConfig& config) noexcept {
    if (subscription_count() >= max_subscriptions) {
        record_failure(service, "subscription limit of 16 reached");
        return false;
    }
    auto name = com::ServiceName::create(std::string(service).c_str());
    if (!name) {
        record_failure(service, "invalid service name");
        return false;
    }
    auto channel = com::EventChannel<T>::create(node(), *name, config);
    if (!channel) {
        record_failure(service, "event channel could not be created");
        return false;
    }
    using EventCb = std::remove_cvref_t<OnEvent>;
    using LossCb = std::remove_cvref_t<OnLoss>;
    auto consumer =
        channel->consumer(std::forward<OnEvent>(on_event), std::forward<OnLoss>(on_loss));
    if (!consumer) {
        record_failure(service, "event consumer could not be created");
        return false;
    }
    auto subscription = std::make_unique<detail::InputSubscription<T, EventCb, LossCb>>(
        std::move(*channel), std::move(*consumer));
    if (!attach_input(subscription->consumer(), service)) {
        return false;
    }
    store_input(std::move(subscription));
    return true;
}

} // namespace nexigen::app
