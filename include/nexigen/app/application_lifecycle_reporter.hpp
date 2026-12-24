// nexigen::app — early application lifecycle phase reporter (change
// platform-status-snapshots; spec app/application-phase).
//
// Created after `com::Node` and before `TelemetryCore::initialize`, so phase
// reports reach the EM before telemetry workers start. Reporting is
// best-effort: channel or publication failures never block startup, and the
// EM remains the sole owner of process lifecycle, exit classification and
// restart policy.
#pragma once

#include <cstdint>
#include <cstring>
#include <ctime>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include <unistd.h>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/contracts/application_lifecycle_event.hpp>
#include <nexigen/contracts/application_phase.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/core/app_id.hpp>

namespace nexigen::app {

/// @brief Publishes explicit application lifecycle phase events to the EM.
///
/// Owns one typed `com::Publisher<contracts::ApplicationLifecycleEvent>` and its companion
/// `com::EventNotifier` on `Nexigen/<run_id>/EM/State/<app>` (standalone:
/// `Nexigen/EM/State/<app>`). Each accepted publication increments the private
/// sequence and stamps `CLOCK_MONOTONIC_RAW`; no timer or heartbeat thread is
/// created. Calls must be serialized on the application's owning thread.
///
/// @note Spec `app/application-phase`, requirement "Early lifecycle reporter
///       precedes telemetry initialization".
/// @warning Must not outlive the `com::Node` it was created on.
class ApplicationLifecycleReporter {
public:
    /// @brief Create the reporter for an explicit run scope and publish `Created`.
    ///
    /// @param node Node that owns the transport membership; must outlive the
    ///        reporter.
    /// @param run_id Validated suite run id; empty selects standalone naming.
    /// @param app_id Canonical application identity carried by every event.
    /// @param app_name Application name used for the service and event payload.
    /// @return The reporter, or a mapped `com::Error` when the service name,
    ///         publisher, companion event or initial `Created` publication
    ///         fails.
    /// @note Spec `app/application-phase`, requirement "Early lifecycle
    ///       reporter precedes telemetry initialization".
    [[nodiscard]] static com::Result<ApplicationLifecycleReporter>
    create(com::Node& node, std::string_view run_id, std::string_view app_id,
           std::string_view app_name) noexcept {
        auto parsed_id = core::AppId::create(app_id);
        if (!parsed_id) {
            return std::unexpected(com::Error::InvalidArgument);
        }
        return create(node, run_id, *parsed_id, app_name);
    }

    /// @brief Create the reporter with an already parsed application identity.
    ///
    /// @param node Node that owns the transport membership.
    /// @param run_id Validated suite run id; empty selects standalone naming.
    /// @param app_id Canonical application identity.
    /// @param app_name Application name.
    /// @return The reporter, or a mapped `com::Error`.
    [[nodiscard]] static com::Result<ApplicationLifecycleReporter>
    create(com::Node& node, std::string_view run_id, const core::AppId& app_id,
           std::string_view app_name) noexcept {
        if (app_name.empty() || app_name.size() > contracts::kApplicationLifecycleNameBytes) {
            return std::unexpected(com::Error::InvalidArgument);
        }
        std::string service_name;
        if (run_id.empty()) {
            service_name = "Nexigen/EM/State/" + std::string(app_name);
        } else {
            auto scope = com::RunScope::create(run_id);
            if (!scope) {
                return std::unexpected(com::Error::InvalidArgument);
            }
            auto derived = scope->channel("EM/State/" + std::string(app_name));
            if (!derived) {
                return std::unexpected(com::Error::InvalidArgument);
            }
            service_name = std::move(*derived);
        }
        const std::string event_name = service_name + "/Event";
        const auto service = com::ServiceName::create(service_name.c_str());
        const auto event_service = com::ServiceName::create(event_name.c_str());
        if (!service || !event_service) {
            return std::unexpected(com::Error::InvalidArgument);
        }
        auto publisher =
            com::Publisher<contracts::ApplicationLifecycleEvent>::create(node, *service);
        if (!publisher) {
            return std::unexpected(publisher.error());
        }
        auto event = com::EventNotifier::create(node, *event_service);
        if (!event) {
            return std::unexpected(event.error());
        }
        ApplicationLifecycleReporter reporter{std::string(app_name), app_id,
                                              std::move(service_name), std::move(*publisher),
                                              std::move(*event)};
        if (const com::Status created = reporter.publish(contracts::ApplicationPhase::Created);
            !created) {
            return std::unexpected(created.error());
        }
        return reporter;
    }

    /// @brief Copying is disabled: the reporter owns transport handles.
    ApplicationLifecycleReporter(const ApplicationLifecycleReporter&) = delete;
    /// @brief Copy assignment is disabled.
    ApplicationLifecycleReporter& operator=(const ApplicationLifecycleReporter&) = delete;
    /// @brief Move-construct, transferring transport handles and diagnostics.
    ApplicationLifecycleReporter(ApplicationLifecycleReporter&&) noexcept = default;
    /// @brief Move-assign, transferring transport handles and diagnostics.
    /// @return `*this`.
    ApplicationLifecycleReporter& operator=(ApplicationLifecycleReporter&&) noexcept = default;

    /// @brief Publish one explicit phase transition.
    ///
    /// The sequence advances and the monotonic-raw timestamp is sampled only
    /// when the sample send and its companion notification succeed. Failures
    /// increment the degradation counter and leave the last accepted phase
    /// unchanged.
    ///
    /// @param phase New phase.
    /// @param detail Bounded reason text (truncated to 64 bytes).
    /// @return Empty status on success, or the mapped transport error.
    /// @note Spec `app/application-phase`, requirement "Explicit lifecycle
    ///       phase transitions".
    [[nodiscard]] com::Status publish(contracts::ApplicationPhase phase,
                                      std::string_view detail = {}) noexcept {
        contracts::ApplicationLifecycleEvent event{};
        event.set_app(app_name_);
        event.app_id = app_id_;
        event.pid = static_cast<std::uint32_t>(::getpid());
        event.phase = phase;
        event.sequence = sequence_ + 1U;
        event.mono_ns = monotonic_raw_now_ns();
        event.set_detail(detail);
        const com::Status sent = publisher_.send_copy(event);
        if (!sent) {
            ++publish_failures_;
            return sent;
        }
        const com::Status notified = event_notifier_.notify();
        if (!notified) {
            ++publish_failures_;
            return notified;
        }
        ++sequence_;
        last_phase_ = phase;
        last_mono_ns_ = event.mono_ns;
        last_detail_.assign(event.detail_text());
        return {};
    }

    /// @brief Alias of `publish()` for call sites that read as a report.
    /// @param phase New phase.
    /// @param detail Bounded reason text.
    /// @return Empty status on success, or the transport error.
    [[nodiscard]] com::Status report(contracts::ApplicationPhase phase,
                                     std::string_view detail = {}) noexcept {
        return publish(phase, detail);
    }

    /// @brief Publish `Failed` with a bounded reason.
    /// @param detail Failure description.
    /// @return Transport status.
    [[nodiscard]] com::Status report_failed(std::string_view detail) noexcept {
        return publish(contracts::ApplicationPhase::Failed, detail);
    }

    /// @brief Whether the reporter owns an open channel.
    /// @return `true` for a successfully created reporter.
    [[nodiscard]] bool enabled() const noexcept { return true; }

    /// @brief Last accepted phase.
    /// @return Last phase published successfully; `Created` before the first.
    [[nodiscard]] contracts::ApplicationPhase last_phase() const noexcept { return last_phase_; }

    /// @brief Last accepted sequence number.
    /// @return Monotonic publication sequence.
    [[nodiscard]] std::uint64_t sequence() const noexcept { return sequence_; }

    /// @brief Last accepted monotonic-raw timestamp.
    /// @return `CLOCK_MONOTONIC_RAW` nanoseconds.
    [[nodiscard]] std::uint64_t last_mono_ns() const noexcept { return last_mono_ns_; }

    /// @brief Number of failed publication attempts.
    /// @return Degradation count.
    [[nodiscard]] std::uint64_t publish_failures() const noexcept { return publish_failures_; }

    /// @brief Application name carried by events and JSON.
    /// @return Borrowed view valid while the reporter is alive.
    [[nodiscard]] std::string_view app_name() const noexcept { return app_name_; }

    /// @brief Application identity carried by events and JSON.
    /// @return Canonical identity value.
    [[nodiscard]] core::AppId app_id() const noexcept { return app_id_; }

    /// @brief Service name of the phase channel.
    /// @return Borrowed service name view.
    [[nodiscard]] std::string_view service_name() const noexcept { return service_name_; }

    /// @brief Last accepted detail text.
    /// @return Borrowed detail view.
    [[nodiscard]] std::string_view last_detail() const noexcept { return last_detail_; }

    /// @brief Cold-path diagnostic rendering.
    /// @return Text naming the application, id, last phase, sequence and detail.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const {
        return std::format("ApplicationLifecycleReporter(app={}, app_id={}, phase={}, sequence={}, "
                           "last_mono_ns={}, detail={}, publish_failures={}, service={})",
                           app_name_, app_id_.to_string(),
                           nexigen::contracts::to_string(last_phase_), sequence_, last_mono_ns_,
                           last_detail_, publish_failures_, service_name_);
    }

private:
    /// @brief Adopt constructed transport handles.
    ApplicationLifecycleReporter(std::string app_name, core::AppId app_id, std::string service_name,
                                 com::Publisher<contracts::ApplicationLifecycleEvent> publisher,
                                 com::EventNotifier event_notifier) noexcept
        : app_name_(std::move(app_name)), app_id_(app_id), service_name_(std::move(service_name)),
          publisher_(std::move(publisher)), event_notifier_(std::move(event_notifier)) {}

    /// @brief Sample `CLOCK_MONOTONIC_RAW` in nanoseconds, or zero on failure.
    [[nodiscard]] static std::uint64_t monotonic_raw_now_ns() noexcept {
        ::timespec ts{};
        if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
            return 0U;
        }
        return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
               static_cast<std::uint64_t>(ts.tv_nsec);
    }

    friend void to_json(nlohmann::json& j, const ApplicationLifecycleReporter& reporter);
    friend void from_json(const nlohmann::json& j, ApplicationLifecycleReporter& reporter) noexcept;

    std::string app_name_{};     ///< Application name (bounded at create).
    core::AppId app_id_{};       ///< Canonical identity.
    std::string service_name_{}; ///< Phase channel service.
    com::Publisher<contracts::ApplicationLifecycleEvent> publisher_; ///< Phase event stream.
    com::EventNotifier event_notifier_;                              ///< Companion wake event.
    contracts::ApplicationPhase last_phase_{
        contracts::ApplicationPhase::Created}; ///< Last accepted phase.
    std::uint64_t sequence_{0};                ///< Last accepted sequence.
    std::uint64_t last_mono_ns_{0};            ///< Last accepted timestamp.
    std::string last_detail_{};                ///< Last accepted detail.
    std::uint64_t publish_failures_{0};        ///< Failed publication attempts.
};

/// @brief Free helper mirroring the member diagnostic.
/// @param reporter Reporter to render.
/// @return Same text as `reporter.to_string()`.
[[nodiscard]] inline std::string to_string(const ApplicationLifecycleReporter& reporter) {
    return reporter.to_string();
}

/// @brief Serialize reporter diagnostics as JSON.
/// @param j Destination JSON value.
/// @param reporter Reporter whose diagnostic fields are encoded.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const ApplicationLifecycleReporter& reporter);

/// @brief Parse reporter diagnostics from JSON without throwing.
///
/// Only diagnostic fields are updated; transport handles stay intact. Hostile
/// input leaves the reporter unchanged.
///
/// @param j Source JSON value.
/// @param reporter Destination.
/// @note Mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, ApplicationLifecycleReporter& reporter) noexcept;

} // namespace nexigen::app

/// @brief `std::formatter` for `ApplicationLifecycleReporter` (mandate 11).
template <>
struct std::formatter<nexigen::app::ApplicationLifecycleReporter>
    : std::formatter<std::string_view> {
    /// @brief Format the reporter via its diagnostic member.
    /// @tparam Ctx Format context type.
    /// @param reporter Reporter to render.
    /// @param ctx Format context.
    /// @return Context output iterator.
    template <class Ctx>
    auto format(const nexigen::app::ApplicationLifecycleReporter& reporter, Ctx& ctx) const {
        const std::string text = reporter.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
