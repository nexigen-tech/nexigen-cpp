/// @file
/// @brief Definitions-support header for `Application<Policy>`.
///
/// A policy that is not built in includes this header in the one translation
/// unit that instantiates `Application<CustomPolicy>`. The member bodies are
/// members of the class template, so they must be visible in the instantiating
/// translation unit; they cannot be delivered as a separately compiled object.
/// The built-in policies reach the same bodies through
/// `src/app/application.cpp`, which includes this header.
///
/// This header, `application_impl.hpp` and `application_supervision.hpp` are
/// installed as COM-gated definitions support, not as public API;
/// `telemetry_core_impl.hpp` provides the TelemetryCore definitions in both
/// COM modes.
///
/// @note Spec `app/compile-surface`, requirement "A user-defined policy is
///       supported through a documented definitions header".
#pragma once

#include <nexigen/app/application_templates.hpp>
#include <nexigen/app/detail/application_impl.hpp>
#include <nexigen/app/detail/telemetry_core_impl.hpp>

namespace nexigen::app {

// --- Application facade definitions ----------------------------------------

template <class Policy>
core::Result<std::unique_ptr<Application<Policy>>, ApplicationCreateError>
Application<Policy>::create(int argc, const char* const argv[], std::string_view app_name,
                            TimeBaseMode mode) noexcept {
    std::unique_ptr<Application> app{new (std::nothrow) Application{}};
    if (!app) {
        return std::unexpected(ApplicationCreateError{core::ErrorCode::SystemError,
                                                      "app: application allocation failed\n"});
    }
    auto impl = std::make_unique<detail::ApplicationImpl<Policy>>(std::string(app_name), mode);
    if (auto status = impl->initialize(argc, argv); !status) {
        return std::unexpected(status.error());
    }
    if (impl->help_requested()) {
        return std::unique_ptr<Application>{};
    }
    app->impl_ = std::move(impl);
    return app;
}

template <class Policy> Application<Policy>::~Application() {
    static_cast<void>(shutdown());
}

template <class Policy> core::Result<StopReason> Application<Policy>::run() noexcept {
    return impl_ ? impl_->run() : std::unexpected(core::ErrorCode::NotInitialized);
}

template <class Policy> bool Application<Policy>::supervised() const noexcept {
    return impl_ && impl_->supervised();
}

template <class Policy>
com::Status Application<Policy>::report_checkpoint(std::uint32_t checkpoint_id) noexcept {
    return impl_ ? impl_->report_checkpoint(checkpoint_id)
                 : std::unexpected(com::Error::InvalidState);
}

template <class Policy>
com::Status Application<Policy>::report_health(phm::HealthState state) noexcept {
    return impl_ ? impl_->report_health(state) : std::unexpected(com::Error::InvalidState);
}

template <class Policy> com::Status Application<Policy>::report_ready() noexcept {
    return impl_ ? impl_->report_ready() : std::unexpected(com::Error::InvalidState);
}

template <class Policy>
com::Result<nexigen::contracts::GroupStatePayload>
Application<Policy>::group_state() const noexcept {
    return impl_ ? impl_->group_state() : std::unexpected(com::Error::InvalidState);
}

template <class Policy>
com::Result<nexigen::contracts::TriggerResponse>
Application<Policy>::trigger(std::string_view target_state, std::string_view requester_id,
                             std::chrono::milliseconds timeout) noexcept {
    return impl_ ? impl_->trigger(target_state, requester_id, timeout)
                 : std::unexpected(com::Error::InvalidState);
}

template <class Policy> core::Status Application<Policy>::shutdown() noexcept {
    return impl_ ? impl_->shutdown() : core::Status{};
}

template <class Policy>
typename Application<Policy>::Counter*
Application<Policy>::counter(std::string_view name, std::string_view unit) noexcept {
    return impl_ ? impl_->counter(name, unit) : nullptr;
}

template <class Policy>
typename Application<Policy>::Gauge* Application<Policy>::gauge(std::string_view name,
                                                                std::string_view unit) noexcept {
    return impl_ ? impl_->gauge(name, unit) : nullptr;
}

template <class Policy>
typename Application<Policy>::Histogram*
Application<Policy>::histogram(std::string_view name, std::span<const double> bounds,
                               std::string_view unit) noexcept {
    return impl_ ? impl_->histogram(name, bounds, unit) : nullptr;
}

template <class Policy> com::Node& Application<Policy>::node() noexcept {
    return impl_->node();
}

template <class Policy> core::Result<void*> Application<Policy>::logger_erased() noexcept {
    auto logger = impl_->logger();
    if (!logger) {
        return std::unexpected(logger.error());
    }
    return static_cast<void*>(*logger);
}

template <class Policy>
core::Result<nexigen::tracing::Tracer<256U, 8U>*>
Application<Policy>::tracer_for(std::string_view scope) noexcept {
    return impl_->tracer_for(scope);
}

template <class Policy>
std::span<const core::SettingsDiagnostic> Application<Policy>::diagnostics() const noexcept {
    return impl_ ? impl_->diagnostics() : std::span<const core::SettingsDiagnostic>{};
}

template <class Policy> std::string Application<Policy>::to_string() const {
    return impl_ ? impl_->to_string() : std::string{"Application(initialized=false)"};
}

template <class Policy> std::size_t Application<Policy>::subscription_count() const noexcept {
    return impl_ ? impl_->subscription_count() : 0U;
}

template <class Policy>
const com::ChannelConfig& Application<Policy>::channel_config() const noexcept {
    return impl_->channel_config();
}

template <class Policy> std::string_view Application<Policy>::identity_text() const noexcept {
    return impl_->identity_text();
}

template <class Policy>
void Application<Policy>::record_failure(std::string_view field,
                                         std::string_view message) noexcept {
    if (impl_) {
        impl_->record_failure(field, message);
    }
}

template <class Policy>
bool Application<Policy>::attach_input(com::IEventConsumer& consumer,
                                       std::string_view service) noexcept {
    return impl_ && impl_->attach_input(consumer, service);
}

template <class Policy>
void Application<Policy>::log_input_loss(const com::LossInfo& loss) noexcept {
    if (impl_) {
        impl_->log_input_loss(loss);
    }
}

template <class Policy>
void Application<Policy>::store_input(std::unique_ptr<detail::InputAttachment> input) noexcept {
    if (impl_) {
        impl_->store_input(std::move(input));
    }
}

template <class Policy>
void Application<Policy>::store_output(std::unique_ptr<detail::OutputAttachment> output) noexcept {
    if (impl_) {
        impl_->store_output(std::move(output));
    }
}

template <class Policy> bool Application<Policy>::initialized() const noexcept {
    return impl_ && impl_->initialized();
}

template <class Policy> bool Application<Policy>::shutdown_done() const noexcept {
    return !impl_ || impl_->shutdown_done();
}

template <class Policy> bool Application<Policy>::has_diagnostics() const noexcept {
    return impl_ && impl_->has_diagnostics();
}

template <class Policy> bool Application<Policy>::drain_inputs() noexcept {
    return impl_ && impl_->drain_inputs();
}

template <class Policy>
core::Result<StopReason> Application<Policy>::run_cycle(std::function<bool()> step) noexcept {
    return impl_ ? impl_->run_cycle(std::move(step))
                 : std::unexpected(core::ErrorCode::NotInitialized);
}

} // namespace nexigen::app
