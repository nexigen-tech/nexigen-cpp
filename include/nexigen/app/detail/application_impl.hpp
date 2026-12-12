/// @file
/// @brief Compiled application runtime body for `Application<Policy>`.
///
/// The public `nexigen/app/application.hpp` declares the facade; this header
/// owns the runtime state, and `src/app/application.cpp` owns the member
/// definitions. The library compiles the definitions once per built-in policy
/// (`src/app/application_<policy>.cpp`). A user-defined policy includes
/// `nexigen/app/detail/application_impl_definitions.hpp`, which brings this
/// header and the member definitions, in the translation unit that instantiates
/// `Application<Policy>`; omitting it leaves the facade members undefined.
///
/// @note Spec `app/compile-surface`, requirement "The application header
///       declares the facade and does not define the runtime".
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <functional>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nexigen/app/app_settings.hpp>
#include <nexigen/app/application.hpp>
#include <nexigen/app/application_events.hpp>
#include <nexigen/app/application_templates.hpp>
#include <nexigen/app/command_line.hpp>
#include <nexigen/app/embedded_time_base.hpp>
#include <nexigen/app/sigpipe_guard.hpp>
#include <nexigen/app/supervision_channels.hpp>
#include <nexigen/app/telemetry_core.hpp>
#include <nexigen/com/pubsub/client.hpp>
#include <nexigen/com/event/event_consumer_set.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/contracts/application_state.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/contracts/trigger_request.hpp>
#include <nexigen/contracts/trigger_response.hpp>
#include <nexigen/metrics/counter.hpp>
#include <nexigen/metrics/explicit_histogram.hpp>
#include <nexigen/metrics/gauge.hpp>
#include <nexigen/metrics/meter.hpp>
#include <nexigen/phm/health_state.hpp>
#include <nexigen/phm/supervised_entity.hpp>

namespace nexigen::app::detail {

/// @brief Result of the cold-path settings bootstrap.
struct LoadedSettings {
    Settings settings{};        ///< Merged settings handed to TelemetryCore.
    bool help_requested{false}; ///< `--help` short-circuited creation.
};

/// @brief Parse the command line and build or load the settings aggregate.
///
/// Compiled in `src/app/application.cpp`; shared by every policy instantiation.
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

/// @brief Runtime body and state behind one `Application<Policy>`.
///
/// @tparam Policy Stateless TelemetryCore policy.
template <class Policy> class ApplicationImpl {
public:
    /// @brief Store the creation inputs; `initialize` performs the setup.
    ///
    /// @param app_name Fallback application name.
    /// @param mode Requested time-base ownership.
    ApplicationImpl(std::string app_name, TimeBaseMode mode) noexcept
        : app_name_(std::move(app_name)), mode_(mode) {}

    /// @brief Perform the whole cold-path bootstrap.
    ///
    /// @param argc Argument count from `main`.
    /// @param argv Argument vector from `main`.
    /// @return Success, or the failure that stops `create`.
    [[nodiscard]] core::Result<void, ApplicationCreateError>
    initialize(int argc, const char* const argv[]) noexcept {
        auto loaded = load_or_default_settings(argc, argv, app_name_);
        if (!loaded) {
            return std::unexpected(loaded.error());
        }
        help_requested_ = loaded->help_requested;
        if (help_requested_) {
            return {};
        }
        Settings& settings = loaded->settings;
        if (settings.app_id.empty()) {
            return std::unexpected(ApplicationCreateError{
                core::ErrorCode::InvalidArgument,
                "app: --app-id is required (or launch through the suite manifest)\n"});
        }
        app_id_ = settings.app_id;
        if (settings.app_name.empty()) {
            settings.app_name = app_name_;
        } else {
            app_name_ = settings.app_name;
        }

        if (mode_ == TimeBaseMode::Embedded) {
            embedded_ = std::make_unique<detail::EmbeddedTimeBase>(app_name_);
            if (!embedded_->is_open()) {
                return std::unexpected(
                    ApplicationCreateError{core::ErrorCode::SystemError,
                                           "app: embedded time base could not be created\n"});
            }
            settings.chrono.segment_name = embedded_->name();
        }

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

        auto infra = make_telemetry_core<Policy>();
        if (!infra) {
            return std::unexpected(ApplicationCreateError{core::ErrorCode::SystemError,
                                                          "app: make_telemetry_core failed\n"});
        }
        infra_ = std::move(*infra);
        if (auto status = infra_->initialize(settings); !status) {
            return std::unexpected(ApplicationCreateError{
                status.error(), "app: TelemetryCore::initialize failed: " +
                                    std::string(core::to_string(status.error())) + "\n"});
        }

        consumer_set_.emplace(*node_);
        if (!*consumer_set_) {
            return std::unexpected(ApplicationCreateError{
                core::ErrorCode::SystemError, "app: event consumer set could not be created\n"});
        }
        if (auto status = create_supervision(settings); !status) {
            return std::unexpected(status.error());
        }
        return {};
    }

    /// @brief Whether `--help` short-circuited creation.
    [[nodiscard]] bool help_requested() const noexcept { return help_requested_; }

    /// @brief Run the blocking input loop.
    [[nodiscard]] core::Result<StopReason> run() noexcept {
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
            auto waited = consumer_set_->wait_for(std::chrono::milliseconds{100});
            if (!waited) {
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

    /// @brief Run `step` under the TelemetryCore stop-observation loop.
    [[nodiscard]] core::Result<StopReason> run_cycle(std::function<bool()> step) noexcept {
        return infra_->run(std::move(step));
    }

    /// @brief Whether optional supervision was constructed.
    [[nodiscard]] bool supervised() const noexcept { return supervised_entity_.has_value(); }

    /// @brief Report one checkpoint id on the PHM channel.
    [[nodiscard]] com::Status report_checkpoint(std::uint32_t checkpoint_id) noexcept {
        if (!supervised_entity_) {
            return std::unexpected(com::Error::InvalidState);
        }
        return supervised_entity_->report_checkpoint(checkpoint_id);
    }

    /// @brief Report one health state on the PHM channel.
    [[nodiscard]] com::Status report_health(phm::HealthState state) noexcept {
        if (!supervised_entity_) {
            return std::unexpected(com::Error::InvalidState);
        }
        return supervised_entity_->report_health(state);
    }

    /// @brief Report EM readiness on the derived channel.
    [[nodiscard]] com::Status report_ready() noexcept {
        if (!readiness_reporter_) {
            return std::unexpected(com::Error::InvalidState);
        }
        return readiness_reporter_->report(nexigen::contracts::AppState::Running);
    }

    /// @brief Read the current SM Function Group state without blocking.
    [[nodiscard]] com::Result<nexigen::contracts::GroupStatePayload> group_state() const noexcept {
        if (!group_state_reader_) {
            return std::unexpected(com::Error::InvalidState);
        }
        return group_state_reader_->get();
    }

    /// @brief Send one SM trigger request and return the arbitration response.
    [[nodiscard]] com::Result<nexigen::contracts::TriggerResponse>
    trigger(std::string_view target_state, std::string_view requester_id,
            std::chrono::milliseconds timeout = std::chrono::milliseconds{100}) noexcept {
        if (!trigger_client_) {
            return std::unexpected(com::Error::InvalidState);
        }
        nexigen::contracts::TriggerRequest request{};
        if (!fill_name(request.function_group, channels_.function_group) ||
            !fill_name(request.target_state, target_state) ||
            !fill_name(request.requester_id, requester_id)) {
            return std::unexpected(com::Error::InvalidArgument);
        }
        return trigger_client_->call(request, timeout);
    }

    /// @brief Drain telemetry and restore process-global state (idempotent).
    [[nodiscard]] core::Status shutdown() noexcept {
        if (shutdown_done_) {
            return {};
        }
        shutdown_done_ = true;
        core::Status status{};
        if (infra_) {
            status = infra_->shutdown();
        }
        trigger_client_.reset();
        group_state_reader_.reset();
        readiness_reporter_.reset();
        supervised_entity_.reset();
        if (sigpipe_) {
            sigpipe_->restore();
        }
        return status;
    }

    /// @brief Create a counter under the app meter.
    [[nodiscard]] typename Application<Policy>::Counter* counter(std::string_view name,
                                                                 std::string_view unit) noexcept {
        if (!ensure_meter()) {
            return nullptr;
        }
        auto created =
            meter_->template create_counter<metrics::ConcurrencyPolicy::MultiThreaded,
                                            metrics::AccessPolicy::Readable,
                                            metrics::ResetPolicy::ResetOnRead>(name, unit);
        if (!created) {
            record_failure(name, core::to_string(created.error()));
            return nullptr;
        }
        return *created;
    }

    /// @brief Create an integer gauge under the app meter.
    [[nodiscard]] typename Application<Policy>::Gauge* gauge(std::string_view name,
                                                             std::string_view unit) noexcept {
        if (!ensure_meter()) {
            return nullptr;
        }
        auto created =
            meter_->template create_gauge<std::int64_t, metrics::ConcurrencyPolicy::MultiThreaded,
                                          metrics::AccessPolicy::Readable,
                                          metrics::ResetPolicy::ResetOnRead>(name, unit);
        if (!created) {
            record_failure(name, core::to_string(created.error()));
            return nullptr;
        }
        return *created;
    }

    /// @brief Create an explicit-bucket histogram under the app meter.
    [[nodiscard]] typename Application<Policy>::Histogram*
    histogram(std::string_view name, std::span<const double> bounds,
              std::string_view unit) noexcept {
        if (!ensure_meter()) {
            return nullptr;
        }
        auto created =
            meter_->template create_explicit_histogram<metrics::ConcurrencyPolicy::MultiThreaded,
                                                       metrics::AccessPolicy::Readable,
                                                       metrics::ResetPolicy::ResetOnRead>(
                name, bounds, unit);
        if (!created) {
            record_failure(name, core::to_string(created.error()));
            return nullptr;
        }
        return *created;
    }

    /// @brief The application's transport node.
    [[nodiscard]] com::Node& node() noexcept { return *node_; }

    /// @brief Application logger handle.
    [[nodiscard]] core::Result<typename Policy::Logger*> logger() noexcept {
        return infra_->logger();
    }

    /// @brief Application tracer handle for one scope.
    [[nodiscard]] core::Result<nexigen::tracing::Tracer<256U, 8U>*>
    tracer_for(std::string_view scope) noexcept {
        return infra_->tracer_for(scope);
    }

    /// @brief Collected cold-path declaration failures.
    [[nodiscard]] std::span<const core::SettingsDiagnostic> diagnostics() const noexcept {
        return diagnostics_;
    }

    /// @brief Render the runtime for diagnostics.
    [[nodiscard]] std::string to_string() const {
        return std::format("Application(name={}, mode={}, initialized={}, diagnostics={})",
                           app_name_, app::to_string(mode_), infra_ != nullptr,
                           diagnostics_.size());
    }

    /// @brief Number of attached input subscriptions.
    [[nodiscard]] std::size_t subscription_count() const noexcept { return subscriptions_.size(); }

    /// @brief Channel limits shared by inputs and outputs.
    [[nodiscard]] const com::ChannelConfig& channel_config() const noexcept { return config_; }

    /// @brief Canonical identity text used on producer headers.
    [[nodiscard]] std::string_view identity_text() const noexcept { return app_id_.text(); }

    /// @brief Retain one cold-path declaration failure.
    void record_failure(std::string_view field, std::string_view message) {
        diagnostics_.push_back(core::SettingsDiagnostic{core::SettingsSource::Computed,
                                                        std::string(field), std::string(message)});
    }

    /// @brief Attach one consumer to the application WaitSet.
    [[nodiscard]] bool attach_input(com::IEventConsumer& consumer,
                                    std::string_view service) noexcept {
        if (!consumer_set_) {
            record_failure(service, "event consumer set is not initialized");
            return false;
        }
        if (auto attached = consumer_set_->attach(consumer); !attached) {
            record_failure(service, "event consumer could not be attached");
            return false;
        }
        return true;
    }

    /// @brief Log one transport-loss report through the infrastructure logger.
    void log_input_loss(const com::LossInfo& loss) noexcept {
        if (infra_) {
            if (auto logger = infra_->logger(); logger) {
                (*logger)->warning("input loss count={}", loss.lost_count);
            }
        }
    }

    /// @brief Store one type-erased input attachment.
    void store_input(std::unique_ptr<detail::InputAttachment> input) noexcept {
        subscriptions_.push_back(std::move(input));
    }

    /// @brief Store one type-erased output attachment.
    void store_output(std::unique_ptr<detail::OutputAttachment> output) noexcept {
        outputs_.push_back(std::move(output));
    }

    /// @brief Whether the runtime infrastructure exists.
    [[nodiscard]] bool initialized() const noexcept { return infra_ != nullptr; }

    /// @brief Whether `shutdown()` already ran.
    [[nodiscard]] bool shutdown_done() const noexcept { return shutdown_done_; }

    /// @brief Whether any declaration recorded a diagnostic.
    [[nodiscard]] bool has_diagnostics() const noexcept { return !diagnostics_.empty(); }

    /// @brief Drain every attached input once.
    [[nodiscard]] bool drain_inputs() noexcept {
        if (!consumer_set_) {
            return true;
        }
        return static_cast<bool>(consumer_set_->drain_all());
    }

private:
    /// @brief Copy a bounded name into a fixed SM request buffer.
    template <std::size_t N>
    [[nodiscard]] static bool fill_name(char (&destination)[N], std::string_view text) noexcept {
        if (text.size() >= N) {
            return false;
        }
        for (std::size_t index = 0; index < text.size(); ++index) {
            destination[index] = text[index];
        }
        destination[text.size()] = '\0';
        return true;
    }

    /// @brief Map a transport failure onto the application's error vocabulary.
    [[nodiscard]] static ApplicationCreateError transport_error(com::Error error) noexcept {
        return ApplicationCreateError::from_transport(error);
    }

    /// @brief Open the optional PHM, EM, and SM supervision handles.
    [[nodiscard]] core::Result<void, ApplicationCreateError>
    create_supervision(const Settings& settings) noexcept {
        const char* const environment_group = std::getenv("NEXIGEN_FUNCTION_GROUP");
        channels_ = resolve_supervision_channels(settings.supervision, app_id_.text(), app_name_,
                                                 environment_group == nullptr
                                                     ? std::string_view{}
                                                     : std::string_view{environment_group});
        if (!channels_.enabled) {
            return {};
        }

        auto checkpoint = com::ServiceName::create(channels_.checkpoint_service.c_str());
        if (!checkpoint) {
            return std::unexpected(transport_error(checkpoint.error()));
        }
        auto health = com::ServiceName::create(channels_.health_service.c_str());
        if (!health) {
            return std::unexpected(transport_error(health.error()));
        }

        std::optional<phm::ClaimConfig> claim{};
        if (channels_.claim_enabled) {
            auto claim_channel = com::ServiceName::create(channels_.claim_channel.c_str());
            if (!claim_channel) {
                return std::unexpected(transport_error(claim_channel.error()));
            }
            auto claim_event = com::ServiceName::create(channels_.claim_event.c_str());
            if (!claim_event) {
                return std::unexpected(transport_error(claim_event.error()));
            }
            claim.emplace(phm::ClaimConfig{*claim_channel, *claim_event, channels_.claim_interval});
        }

        auto entity = phm::SupervisedEntity::create(*node_, app_name_, *checkpoint, *health, claim);
        if (!entity) {
            return std::unexpected(transport_error(entity.error()));
        }
        supervised_entity_.emplace(std::move(*entity));

        auto reporter = nexigen::contracts::ApplicationStateReporter::create(*node_, app_name_);
        if (!reporter) {
            return std::unexpected(transport_error(reporter.error()));
        }
        readiness_reporter_.emplace(std::move(*reporter));

        auto group_name = com::ServiceName::create(channels_.group_state_service.c_str());
        if (!group_name) {
            return std::unexpected(transport_error(group_name.error()));
        }
        auto reader =
            com::FieldListener<nexigen::contracts::GroupStatePayload>::open(*node_, *group_name);
        if (!reader) {
            return std::unexpected(transport_error(reader.error()));
        }
        group_state_reader_.emplace(std::move(*reader));

        auto trigger_name = com::ServiceName::create(channels_.trigger_service.c_str());
        if (!trigger_name) {
            return std::unexpected(transport_error(trigger_name.error()));
        }
        auto client =
            com::Client<nexigen::contracts::TriggerRequest,
                        nexigen::contracts::TriggerResponse>::create(*node_, *trigger_name);
        if (!client) {
            return std::unexpected(transport_error(client.error()));
        }
        trigger_client_.emplace(std::move(*client));
        return {};
    }

    /// @brief Create the app meter lazily on the first instrument request.
    [[nodiscard]] bool ensure_meter() noexcept {
        if (meter_ != nullptr) {
            return true;
        }
        auto meter = infra_->meter(app_name_, "1.0");
        if (!meter) {
            record_failure("meter", core::to_string(meter.error()));
            return false;
        }
        meter_ = *meter;
        return true;
    }

    std::string app_name_{}; ///< Effective long application name.
    core::AppId app_id_{};   ///< Required canonical identity for headers and telemetry.
    TimeBaseMode mode_{TimeBaseMode::External};            ///< Selected time-base ownership.
    std::unique_ptr<detail::EmbeddedTimeBase> embedded_{}; ///< Local base in Embedded mode.
    std::unique_ptr<com::Node> node_{};              ///< One transport node for input and outputs.
    std::unique_ptr<TelemetryCore<Policy>> infra_{}; ///< Telemetry/runtime owner.
    metrics::Meter* meter_{nullptr};                 ///< Lazily created app meter.
    std::vector<std::unique_ptr<detail::InputAttachment>> subscriptions_{}; ///< Type-erased inputs.
    std::optional<com::EventConsumerSet<Application<Policy>::max_subscriptions>>
        consumer_set_{};             ///< Input WaitSet.
    SupervisionChannels channels_{}; ///< Resolved supervision service names.
    std::optional<phm::SupervisedEntity> supervised_entity_{}; ///< PHM checkpoint/health handle.
    std::optional<nexigen::contracts::ApplicationStateReporter>
        readiness_reporter_{}; ///< EM readiness.
    std::optional<com::FieldListener<nexigen::contracts::GroupStatePayload>>
        group_state_reader_{}; ///< SM state.
    std::optional<
        com::Client<nexigen::contracts::TriggerRequest, nexigen::contracts::TriggerResponse>>
        trigger_client_{}; ///< SM.
    std::vector<std::unique_ptr<detail::OutputAttachment>>
        outputs_{};                                       ///< Type-erased output ports.
    std::vector<core::SettingsDiagnostic> diagnostics_{}; ///< Retained cold-path failures.
    std::unique_ptr<detail::SigpipeGuard> sigpipe_{};     ///< Process-global SIGPIPE guard.
    bool help_requested_{false};                          ///< `--help` short-circuited `create`.
    bool shutdown_done_{false};                           ///< Idempotence bit for `shutdown()`.
    com::ChannelConfig config_{}; ///< Channel limits shared by input and outputs.
};

} // namespace nexigen::app::detail
