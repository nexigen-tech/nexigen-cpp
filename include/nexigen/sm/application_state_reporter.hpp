// nexigen::sm — application readiness reporting (change add-em-orchestration;
// spec exec/application-state; design D1; moved from nexigen::contracts by
// change contracts-com-split; run-scoped by run-scoped-platform-channels).
//
// The client API an application calls after its internal initialization and
// thread pinning: it publishes a typed ApplicationLifecycleEvent with phase
// Running through pub/sub on the run-scoped per-application channel
// `Nexigen/<run_id>/EM/State/<app>`. Until this notification arrives and the
// EM drains it, the application remains starting for dependency gating.
#pragma once

#include <cstdint>
#include <ctime>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/contracts/application_lifecycle_event.hpp>

namespace nexigen::sm {

/// @brief Publishes typed readiness events for one application.
///
/// Wraps a `com::Publisher<ApplicationLifecycleEvent>` bound to the run-scoped
/// `Nexigen/<run_id>/EM/State/<app>` channel and publishes typed phase samples
/// (`Running` for `AppState::Running`, otherwise `Failed` with bounded detail
/// `ready`) with a monotonic sequence and `CLOCK_MONOTONIC_RAW` timestamp; the
/// EM drains its typed subscriber on readiness polling. The value is move-only
/// and owned by the application's initialization path. Reporting happens once
/// after initialization and thread pinning, not from a hot callback, and
/// `to_string` is cold path only.
///
/// @note Spec `exec/application-state`, requirement "Report application state".
/// @note Spec `exec/application-state`, requirement "Application state
///       diagnostics".
/// @warning The publisher borrows the node; it must not outlive `com::Node`.
class ApplicationStateReporter {
public:
    /// @brief Open (or create) the per-application readiness channel on the
    ///        node, deriving the run scope from `NEXIGEN_RUN_ID`.
    ///
    /// A present-but-empty or malformed `NEXIGEN_RUN_ID` fails with
    /// `InvalidArgument`. When the variable is absent, standalone mode uses
    /// the historical unscoped `Nexigen/EM/State/<app_name>` name.
    ///
    /// @param node Com node that owns the transport; must outlive the reporter.
    /// @param app_name Application name used to derive the service name.
    /// @return A ready reporter, or the com error from name creation or
    ///         publisher creation.
    /// @note Spec `exec/application-state`, requirement "Report application
    ///       state".
    [[nodiscard]] static com::Result<ApplicationStateReporter>
    create(com::Node& node, std::string_view app_name) noexcept {
        auto scope = com::run_scope_from_env_if_present();
        if (!scope.has_value()) {
            return std::unexpected(com::Error::InvalidArgument);
        }
        if (scope->has_value()) {
            return create_for_run(node, (*scope)->run_id_view(), app_name);
        }
        return create_standalone(node, app_name, "Nexigen/EM/State/" + std::string(app_name));
    }

    /// @brief Open the readiness channel for an explicit validated run id.
    ///
    /// @param node Com node that owns the transport; must outlive the reporter.
    /// @param run_id Non-empty validated suite run id.
    /// @param app_name Application name reported by the child.
    /// @return A ready reporter, or `InvalidArgument` for an empty/malformed
    ///         run id or a transport creation error.
    /// @note Spec `exec/application-state`, requirement "Report application
    ///       state".
    [[nodiscard]] static com::Result<ApplicationStateReporter>
    create_for_run(com::Node& node, std::string_view run_id, std::string_view app_name) noexcept {
        auto scope = com::RunScope::create(run_id);
        if (!scope.has_value()) {
            return std::unexpected(com::Error::InvalidArgument);
        }
        const std::string stream = "EM/State/" + std::string(app_name);
        auto service = scope->channel(stream);
        if (!service.has_value()) {
            return std::unexpected(com::Error::InvalidArgument);
        }
        return create_standalone(node, app_name, *service);
    }

    /// @brief Open the readiness channel on an explicit standalone service name.
    ///
    /// @param node Com node that owns the transport; must outlive the reporter.
    /// @param app_name Application name kept for diagnostics.
    /// @param service_name Explicit service name for standalone operation.
    /// @return A ready reporter, or the com error from name/publisher creation.
    /// @note Spec `com/run-scoped-channels`, requirement "Standalone tools may
    ///       use explicit unscoped service names".
    [[nodiscard]] static com::Result<ApplicationStateReporter>
    create_standalone(com::Node& node, std::string_view app_name,
                      std::string_view service_name) noexcept {
        if (service_name.empty()) {
            return std::unexpected(com::Error::InvalidArgument);
        }
        const std::string service(service_name);
        const auto name = com::ServiceName::create(service.c_str());
        if (!name) {
            return std::unexpected(name.error());
        }
        auto publisher =
            com::Publisher<nexigen::contracts::ApplicationLifecycleEvent>::create(node, *name);
        if (!publisher) {
            return std::unexpected(publisher.error());
        }
        return ApplicationStateReporter{app_name, std::move(*publisher)};
    }

    /// @brief Move construct a reporter, transferring the publisher.
    ApplicationStateReporter(ApplicationStateReporter&&) noexcept = default;

    /// @brief Move assign a reporter, transferring the publisher.
    /// @return The destination reporter.
    ApplicationStateReporter& operator=(ApplicationStateReporter&&) noexcept = default;

    /// @brief Report the application's current state.
    ///
    /// `Running` publishes a typed `ApplicationLifecycleEvent` with phase
    /// `Running` on the readiness channel so the EM can release its dependents
    /// once drained. The last successfully published state is cached for
    /// diagnostics.
    ///
    /// @param state State to publish; mapped to the typed event phase.
    /// @return The publisher result; on success `last_state()` becomes `state`.
    /// @note Spec `exec/application-state`, requirement "Report application
    ///       state".
    /// @note Spec `exec/process-supervision`, requirement "Dependency-ordered
    ///       startup".
    [[nodiscard]] com::Status report(contracts::AppState state) noexcept {
        nexigen::contracts::ApplicationLifecycleEvent event{};
        event.set_app(app_name_);
        event.phase = state == contracts::AppState::Running
                          ? nexigen::contracts::ApplicationPhase::Running
                          : nexigen::contracts::ApplicationPhase::Failed;
        event.sequence = ++sequence_;
        ::timespec ts{};
        if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) == 0) {
            event.mono_ns = static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
                            static_cast<std::uint64_t>(ts.tv_nsec);
        }
        event.set_detail("ready");
        const com::Status sent = publisher_.send_copy(event);
        if (sent.has_value()) {
            last_state_ = state;
        }
        return sent;
    }

    /// @brief The last state this reporter published.
    ///
    /// @return The cached state, or `contracts::AppState::Unknown` before the
    ///         first successful report.
    [[nodiscard]] contracts::AppState last_state() const noexcept { return last_state_; }

    /// @brief The application name carried in diagnostics and JSON.
    /// @return Borrowed view valid while this reporter is alive.
    [[nodiscard]] std::string_view app_name() const noexcept { return app_name_; }

    /// @brief Cold-path diagnostic (mandate 9): the application and its state.
    ///
    /// @return `ApplicationStateReporter(app=<name>, state=<state>)`.
    /// @note Spec `exec/application-state`, requirement "Application state
    ///       diagnostics".
    [[nodiscard]] std::string to_string() const {
        return std::format("ApplicationStateReporter(app={}, state={})", app_name_,
                           contracts::to_string(last_state_));
    }

private:
    /// @brief Construct a reporter from a prepared typed publisher.
    ///
    /// @param app_name Application name kept for diagnostics.
    /// @param publisher Bound lifecycle-event publisher.
    ApplicationStateReporter(
        std::string_view app_name,
        com::Publisher<nexigen::contracts::ApplicationLifecycleEvent> publisher) noexcept
        : app_name_(app_name), publisher_(std::move(publisher)) {}

    friend void to_json(nlohmann::json& j, const ApplicationStateReporter& reporter);
    friend void from_json(const nlohmann::json& j, ApplicationStateReporter& reporter) noexcept;

    std::string app_name_; ///< Application name used in diagnostics.
    com::Publisher<nexigen::contracts::ApplicationLifecycleEvent> publisher_; ///< Phase publisher.
    std::uint64_t sequence_{0};                                    ///< Publication sequence.
    contracts::AppState last_state_{contracts::AppState::Unknown}; ///< Last published state.
};

/// @brief Free helper (mandate 9): mirrors the member.
///
/// @param reporter Reporter to render.
/// @return The same text as `reporter.to_string()`.
[[nodiscard]] inline std::string to_string(const ApplicationStateReporter& reporter) {
    return reporter.to_string();
}

/// @brief ADL JSON writer for an application state reporter (cold path).
///
/// Writes the application name and the canonical last reported state.
///
/// @param j Output JSON value, replaced by the reporter object.
/// @param reporter Reporter to serialize.
/// @note Project mandate 10; cold path only.
void to_json(nlohmann::json& j, const ApplicationStateReporter& reporter);

/// @brief ADL JSON reader, strictly non-throwing under `JSON_NOEXCEPTION=1`.
///
/// Hostile, wrong-typed, or unknown-state input leaves `reporter` unchanged.
///
/// @param j Input JSON value.
/// @param reporter Destination, untouched on hostile input.
/// @note Project mandate 10; cold path only.
void from_json(const nlohmann::json& j, ApplicationStateReporter& reporter) noexcept;

} // namespace nexigen::sm

/// @brief The reporter formats as its diagnostic string (mandate 11).
template <>
struct std::formatter<nexigen::sm::ApplicationStateReporter> : std::formatter<std::string_view> {
    /// @brief Format the reporter through its `to_string()` member.
    ///
    /// @tparam Ctx `std::formatter` context type.
    /// @param reporter Reporter to format.
    /// @param ctx Format context receiving the text.
    /// @return The context's output iterator.
    template <class Ctx>
    auto format(const nexigen::sm::ApplicationStateReporter& reporter, Ctx& ctx) const {
        const std::string text = reporter.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
