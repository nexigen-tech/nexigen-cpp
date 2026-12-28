/// @file
/// @brief Core definitions-support header for `Application<Policy>`.
///
/// A policy that is not built in includes this header in the one translation
/// unit that instantiates `Application<CustomPolicy>`. It brings the
/// `ApplicationImpl` declaration surface, the runtime state, the TelemetryCore
/// definitions support and the core lifecycle/supervision/node/logger/tracer/
/// diagnostics/bookkeeping member definitions. Instrument definitions live in
/// `application_instruments_definitions.hpp` and event definitions stay in the
/// public `nexigen/app/application_events.hpp`; a custom policy includes those
/// optional headers only when it uses their members.
///
/// The built-in policies reach the same bodies through `src/app/application.cpp`,
/// which includes this header plus the optional definitions headers.
///
/// @note COM-only and installed as definitions support, not public API.
/// @note Spec `app/compile-surface`, requirement "A user-defined policy is
///       supported through a documented definitions unit".
#pragma once

#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/app/app_settings.hpp>
#include <nexigen/app/application_templates.hpp>
#include <nexigen/app/detail/application_impl_state.hpp>
#include <nexigen/app/detail/telemetry_core_impl.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/phm/health_state.hpp>

namespace nexigen::app::detail {

/// @brief Save/ignore/restore the process-wide SIGPIPE disposition.
///
/// The guard is cold path only and non-copyable. `restore()` is idempotent;
/// the destructor restores if the owner did not.
///
/// @note Spec `app/runtime`, requirement "Graceful signals and exit codes".
class SigpipeGuard {
public:
    /// @brief Install `SIG_IGN` for SIGPIPE.
    SigpipeGuard() noexcept {
        struct sigaction ignored{};
        ignored.sa_handler = SIG_IGN;
        sigemptyset(&ignored.sa_mask);
        ignored.sa_flags = 0;
        if (::sigaction(SIGPIPE, &ignored, &previous_) == 0) {
            armed_ = true;
        }
    }

    /// @brief Restore the previous disposition.
    ~SigpipeGuard() { restore(); }

    /// @brief Deleted: the guard owns one process-global disposition slot.
    SigpipeGuard(const SigpipeGuard&) = delete;
    /// @brief Deleted: copying would double-restore the disposition.
    SigpipeGuard& operator=(const SigpipeGuard&) = delete;
    /// @brief Deleted: the saved `sigaction` must stay at a stable address.
    SigpipeGuard(SigpipeGuard&&) = delete;
    /// @brief Deleted: the saved `sigaction` must stay at a stable address.
    SigpipeGuard& operator=(SigpipeGuard&&) = delete;

    /// @brief Whether SIGPIPE was successfully ignored.
    /// @return `true` when the constructor installed `SIG_IGN` and the previous
    ///         disposition is saved for `restore()`.
    [[nodiscard]] bool armed() const noexcept { return armed_; }

    /// @brief Restore the previous disposition; safe to call repeatedly.
    void restore() noexcept {
        if (!armed_) {
            return;
        }
        static_cast<void>(::sigaction(SIGPIPE, &previous_, nullptr));
        armed_ = false;
    }

private:
    struct sigaction previous_{};
    bool armed_{false};
};

/// @brief Result of the cold-path settings bootstrap.
struct LoadedSettings {
    Settings settings{};        ///< Merged settings handed to TelemetryCore.
    bool help_requested{false}; ///< `--help` short-circuited creation.
    /// Validated immutable settings produced before TelemetryCore/supervision.
    std::shared_ptr<const ValidatedAppSettings> validated_settings{};
};

/// @brief Parse the command line and build or load the settings aggregate.
///
/// Compiled in `src/app/settings_bootstrap.cpp`; shared by every policy
/// instantiation.
///
/// @param argc Argument count from `main`.
/// @param argv Argument vector from `main`.
/// @param app_name Fallback application name.
/// @return The settings (or the help flag), or the failure cause as text.
[[nodiscard]] core::Result<LoadedSettings, ApplicationCreateError>
load_or_default_settings(int argc, const char* const argv[], std::string_view app_name) noexcept;

/// @brief Render every subsystem diagnostic as operator-facing lines.
///
/// @param settings Settings aggregate carrying the findings.
/// @return One `app: settings diagnostic ...` line per finding.
[[nodiscard]] std::string format_settings_diagnostics(const Settings& settings);

/// @brief Print the identity-only usage text to stdout (cold path).
void print_usage() noexcept;

// --- ApplicationImplState core bodies --------------------------------------

[[nodiscard]] inline std::optional<ApplicationCreateError>
resolve_application_name(Settings& settings, std::string& app_name) noexcept {
    if (settings.app_name().empty()) {
        Settings::Builder builder(settings);
        builder.set_app_name(app_name);
        auto updated = builder.build();
        if (updated) {
            settings = std::move(*updated);
        }
    } else {
        app_name = settings.app_name();
    }
    if (app_name.size() > 128U) {
        return ApplicationCreateError::from_transport(com::Error::InvalidArgument,
                                                      "app: application name exceeds 128 bytes\n");
    }
    return std::nullopt;
}

/// @brief Republish the application settings with the embedded segment name.
inline void apply_embedded_chrono_segment(Settings& settings, std::string_view segment) noexcept {
    chrono::Settings::Builder chrono_builder(settings.chrono());
    chrono_builder.set_segment_name(std::string(segment));
    auto updated_chrono = chrono_builder.build();
    if (!updated_chrono) {
        return;
    }
    Settings::Builder app_builder(settings);
    app_builder.set_chrono(std::move(*updated_chrono));
    auto updated = app_builder.build();
    if (updated) {
        settings = std::move(*updated);
    }
}

template <class Policy> ApplicationImplState<Policy>::~ApplicationImplState() = default;

template <class Policy>
core::Result<void, ApplicationCreateError>
ApplicationImplState<Policy>::initialize(int argc, const char* const argv[]) noexcept {
    auto loaded = load_or_default_settings(argc, argv, app_name_);
    if (!loaded) {
        return std::unexpected(loaded.error());
    }
    help_requested_ = loaded->help_requested;
    if (help_requested_) {
        return {};
    }
    Settings& settings = loaded->settings;
    if (settings.app_id().empty()) {
        return std::unexpected(ApplicationCreateError{
            core::ErrorCode::InvalidArgument,
            "app: --app-id is required (or launch through the suite manifest)\n"});
    }
    const ApplicationRunScopeCheck run_scope = application_run_scope_from_env();
    if (!run_scope.valid) {
        return std::unexpected(ApplicationCreateError{core::ErrorCode::InvalidArgument,
                                                      "app: invalid NEXIGEN_RUN_ID\n"});
    }
    const std::string_view run_id = run_scope.run_id;
    app_id_ = settings.app_id();
    if (auto error = resolve_application_name(settings, app_name_); error) {
        return std::unexpected(*error);
    }

    if (mode_ == TimeBaseMode::Embedded) {
        if (!embedded_.initialize(app_name_)) {
            return std::unexpected(ApplicationCreateError{
                core::ErrorCode::SystemError, "app: embedded time base could not be created\n"});
        }
        apply_embedded_chrono_segment(settings, embedded_.name());
    }

    const ValidatedAppSettings& validated_settings = *loaded->validated_settings;

    sigpipe_ = std::make_unique<detail::SigpipeGuard>();
    if (!sigpipe_->armed()) {
        return std::unexpected(ApplicationCreateError{
            core::ErrorCode::SystemError, "app: SIGPIPE disposition could not be installed\n"});
    }

    auto node = com::Node::create();
    if (!node) {
        return std::unexpected(ApplicationCreateError{core::ErrorCode::SystemError,
                                                      "app: com::Node::create failed\n"});
    }
    node_ = std::make_unique<com::Node>(std::move(*node));

    create_early_lifecycle_reporter(run_id);

    auto infra = make_telemetry_core<Policy>();
    if (!infra) {
        publish_failed_phase("make_telemetry_core failed");
        return std::unexpected(ApplicationCreateError{core::ErrorCode::SystemError,
                                                      "app: make_telemetry_core failed\n"});
    }
    infra_ = std::move(*infra);
    if (auto status = infra_->initialize(settings); !status) {
        const std::string detail =
            "TelemetryCore::initialize failed: " + std::string(core::to_string(status.error()));
        publish_failed_phase(detail);
        return std::unexpected(ApplicationCreateError{
            status.error(), "app: TelemetryCore::initialize failed: " +
                                std::string(core::to_string(status.error())) + "\n"});
    }

    if (!consumer_set_.initialize(*node_)) {
        publish_failed_phase("event consumer set could not be created");
        return std::unexpected(ApplicationCreateError{
            core::ErrorCode::SystemError, "app: event consumer set could not be created\n"});
    }
    if (auto status = supervision_.initialize(*node_, validated_settings.supervision(), run_id,
                                              app_id_.text(), app_name_);
        !status) {
        publish_failed_phase("supervision initialization failed");
        return std::unexpected(status.error());
    }
    return {};
}

template <class Policy> core::Result<StopReason> ApplicationImplState<Policy>::run() noexcept {
    if (!initialized() || shutdown_done_) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (!diagnostics_.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    bool wait_failed = false;
    const StopReason reason = infra_->run([&]() -> bool {
        if (!drain_inputs()) {
            wait_failed = true;
            return false;
        }
        if (!consumer_set_.wait_for(std::chrono::milliseconds{100})) {
            wait_failed = true;
            return false;
        }
        return true;
    });
    if (wait_failed) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return reason;
}

template <class Policy>
core::Result<StopReason>
ApplicationImplState<Policy>::run_cycle(std::function<bool()> step) noexcept {
    return infra_->run(std::move(step));
}

template <class Policy> core::Status ApplicationImplState<Policy>::shutdown() noexcept {
    if (shutdown_done_) {
        return {};
    }
    shutdown_done_ = true;
    if (lifecycle_reporter_.has_value()) {
        static_cast<void>(lifecycle_reporter_->publish(contracts::ApplicationPhase::Terminating));
    }
    core::Status status{};
    if (infra_) {
        status = infra_->shutdown();
    }
    supervision_.shutdown();
    if (lifecycle_reporter_.has_value()) {
        static_cast<void>(lifecycle_reporter_->publish(contracts::ApplicationPhase::Terminated));
    }
    if (sigpipe_) {
        sigpipe_->restore();
    }
    return status;
}

template <class Policy> com::Node& ApplicationImplState<Policy>::node() noexcept {
    return *node_;
}

template <class Policy>
core::Result<typename Policy::Logger*> ApplicationImplState<Policy>::logger() noexcept {
    return infra_->logger();
}

template <class Policy>
core::Result<nexigen::tracing::Tracer<256U, 8U>*>
ApplicationImplState<Policy>::tracer_for(std::string_view scope) noexcept {
    return infra_->tracer_for(scope);
}

template <class Policy>
bool ApplicationImplState<Policy>::attach_input(com::IEventConsumer& consumer,
                                                std::string_view service) noexcept {
    if (!consumer_set_.valid()) {
        record_failure(service, "event consumer set is not initialized");
        return false;
    }
    if (!consumer_set_.attach(consumer)) {
        record_failure(service, "event consumer could not be attached");
        return false;
    }
    return true;
}

template <class Policy>
void ApplicationImplState<Policy>::log_input_loss(const com::LossInfo& loss) noexcept {
    if (infra_) {
        if (auto logger = infra_->logger(); logger) {
            (*logger)->warning("input loss count={}", loss_count(loss));
        }
    }
}

template <class Policy>
void ApplicationImplState<Policy>::store_input(
    std::unique_ptr<detail::InputAttachment> input) noexcept {
    subscriptions_.push_back(std::move(input));
}

template <class Policy>
void ApplicationImplState<Policy>::store_output(
    std::unique_ptr<detail::OutputAttachment> output) noexcept {
    outputs_.push_back(std::move(output));
}

} // namespace nexigen::app::detail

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

template <class Policy> com::Status Application<Policy>::report_initialized() noexcept {
    return impl_ ? impl_->report_initialized() : std::unexpected(com::Error::InvalidState);
}

template <class Policy>
com::Status Application<Policy>::report_failed(std::string_view detail) noexcept {
    return impl_ ? impl_->report_failed(detail) : std::unexpected(com::Error::InvalidState);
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
