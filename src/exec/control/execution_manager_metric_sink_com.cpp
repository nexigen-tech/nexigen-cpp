// nexigen::exec — COM-enabled execution-manager metric sink
// (change execution-time-budgets).
//
// Compiled only into `nexigen_exec_control` when NEXIGEN_ENABLE_COM=ON. The
// factory returns an unstarted sink; `ExecutionTimeMonitor` registers every
// counter first and then calls `start()`, which opens one iceoryx2 node and
// publishes the execution-manager metric batches on the run-scoped metrics
// stream that `nexigen-metricsd` consumes.
#include <chrono>
#include <atomic>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/com/telemetry_spool_config.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/exec/control/execution_manager_logging.hpp>
#include <nexigen/exec/control/execution_manager_metric_sink.hpp>
#include <nexigen/exec/suite/detail/run_scope_check.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>
#include <nexigen/metrics/metric_snapshot.hpp>
#include <nexigen/recorder/recorder_status.hpp>

namespace nexigen::exec {

namespace {

/// @brief Run-scoped metrics service consumed by the metrics daemon.
///
/// Mirrors `com::run_scoped_service("Metrics", ...)` with the manifest's run
/// id, because the suite supervisor does not set `NEXIGEN_RUN_ID` for itself.
///
/// @param run_id Suite run id; empty yields no service (startup fails).
/// @return `Nexigen/<run_id>/Metrics`, or an empty string when `run_id` is empty.
[[nodiscard]] std::string metrics_service(std::string_view run_id) {
    if (!detail::valid_run_scope_id(run_id)) {
        return {};
    }
    return detail::run_scoped_channel(run_id, "Metrics");
}

/// @brief Iceoryx2 sink that opens its node only when `start()` is called.
class Iceoryx2ExecutionManagerMetricSink final : public ExecutionManagerMetricSink {
public:
    /// @brief Store the configuration; no transport is opened yet.
    ///
    /// @param config Sink configuration with the run-scoped service name.
    explicit Iceoryx2ExecutionManagerMetricSink(metrics::ValidatedIceoryx2MetricSinkConfig config,
                                                std::string run_id)
        : config_(std::move(config)), run_id_(std::move(run_id)) {}

    /// @brief Create the node and open the pub-sub and event endpoints.
    ///
    /// Runs after every execution-time counter is registered, so a name or
    /// capacity failure during registration never reaches an open transport.
    ///
    /// @return Success once the sink can publish, or the startup failure.
    [[nodiscard]] core::Status start() noexcept override {
        if (started_) {
            return {};
        }
        auto node = com::Node::create();
        if (!node.has_value()) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        node_.emplace(std::move(*node));
        sink_.emplace(config_, &*node_);
        const core::Status started = sink_->start();
        if (!started.has_value()) {
            sink_.reset();
            node_.reset();
            return started;
        }
        const ExecutionManagerMetricSpoolOptions options = execution_manager_metric_spool_options();
        if (options.configured && !options.path.empty()) {
            com::ValidatedTelemetrySpoolConfig::Builder spool_builder;
            spool_builder.set_path(options.path);
            spool_builder.set_max_bytes(options.max_bytes);
            auto spool = std::make_unique<com::TelemetrySpool>();
            const auto validated = spool_builder.build();
            if (validated.has_value() && spool->open(*validated).has_value()) {
                spool_ = std::move(spool);
                sink_->set_spool(spool_.get());
                const std::string status_service = "Nexigen/" + run_id_ + "/RecorderStatus";
                if (const auto status_name = com::ServiceName::create(status_service.c_str());
                    status_name.has_value()) {
                    com::PublishSubscribeOptions status_options{};
                    status_options.max_subscribers = 16U;
                    status_options.history_size = 1U;
                    auto subscriber = com::Subscriber<recorder::RecorderStatus>::create(
                        *node_, *status_name, status_options);
                    if (subscriber.has_value()) {
                        status_subscriber_.emplace(std::move(*subscriber));
                    }
                }
            } else {
                warn_execution_manager(
                    "event=telemetry_mirror_degraded detail=metrics_spool_open_failed");
                record_execution_manager_metric_spool_dropped(1U);
            }
        }
        started_ = true;
        return {};
    }

    [[nodiscard]] core::Status
    on_event(const metrics::MetricBatchSnapshot& batch) noexcept override {
        if (!started_ || !sink_.has_value()) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        if (spool_ != nullptr) {
            if (status_subscriber_.has_value()) {
                while (true) {
                    const auto got = status_subscriber_->receive();
                    if (!got.has_value() || !got->has_value()) {
                        break;
                    }
                    const recorder::RecorderStatus& status = (*got)->payload();
                    if (status.version == recorder::kRecorderStatusVersion &&
                        status.state == recorder::RecorderState::Recording) {
                        last_heartbeat_ = std::chrono::steady_clock::now();
                        have_heartbeat_ = true;
                    }
                }
            }
            const bool fresh =
                have_heartbeat_ &&
                std::chrono::steady_clock::now() - last_heartbeat_ <= std::chrono::seconds(2);
            spool_->set_recorder_ready(fresh);
            const std::uint64_t dropped = spool_->dropped();
            if (dropped > last_reported_dropped_) {
                record_execution_manager_metric_spool_dropped(dropped - last_reported_dropped_);
                last_reported_dropped_ = dropped;
                if (!degradation_logged_) {
                    degradation_logged_ = true;
                    warn_execution_manager(
                        "event=telemetry_mirror_degraded detail=metrics_spool_overflow");
                }
            }
        }
        return sink_->on_event(batch);
    }

    [[nodiscard]] core::Status flush() noexcept override {
        return started_ && sink_.has_value() ? sink_->flush() : core::Status{};
    }

    [[nodiscard]] bool active() const noexcept override { return started_; }

    [[nodiscard]] std::string to_string() const override {
        return started_ && sink_.has_value() ? sink_->to_string()
                                             : "Iceoryx2ExecutionManagerMetricSink(not started)";
    }

private:
    metrics::ValidatedIceoryx2MetricSinkConfig config_; ///< Service name and frame identity.
    std::string run_id_{};                              ///< Suite run id for recorder status.
    std::optional<com::Node> node_{};                   ///< Opened in `start()`.
    std::optional<metrics::Iceoryx2MetricSink> sink_{}; ///< Publisher over `node_`.
    std::unique_ptr<com::TelemetrySpool> spool_{};      ///< Early metrics spool.
    std::optional<com::Subscriber<recorder::RecorderStatus>> status_subscriber_{};
    std::chrono::steady_clock::time_point last_heartbeat_{};
    bool have_heartbeat_{false};
    std::uint64_t last_reported_dropped_{0};
    bool degradation_logged_{false};
    bool started_{false}; ///< `start()` succeeded.
};

/// @brief Build the unstarted iceoryx2 sink.
///
/// @param run_id Suite run id used for the service name.
/// @return The sink; transport startup happens later in `start()`.
[[nodiscard]] std::unique_ptr<ExecutionManagerMetricSink>
make_metric_sink(std::string_view run_id) {
    metrics::ValidatedIceoryx2MetricSinkConfig::Builder builder;
    builder.set_service_name(metrics_service(run_id));
    const ExecutionManagerMetricSpoolOptions& options = execution_manager_metric_spool_options();
    core::AppId app_id = core::AppId::from_literal("EXEC");
    if (options.configured && !options.app_id.empty()) {
        if (auto parsed = core::AppId::create(options.app_id); parsed.has_value()) {
            app_id = *parsed;
        }
    }
    builder.set_app_id(app_id);
    const auto config = builder.build();
    if (!config) {
        return nullptr;
    }
    return std::make_unique<Iceoryx2ExecutionManagerMetricSink>(*config, std::string(run_id));
}

} // namespace

void install_execution_manager_metric_sink_factory() noexcept {
    set_execution_manager_metric_sink_factory(&make_metric_sink);
}

} // namespace nexigen::exec
