// nexigen::exec — COM-enabled execution-manager metric sink
// (change execution-time-budgets).
//
// Compiled only into `nexigen_exec_control` when NEXIGEN_ENABLE_COM=ON. The
// factory returns an unstarted sink; `ExecutionTimeMonitor` registers every
// counter first and then calls `start()`, which opens one iceoryx2 node and
// publishes the execution-manager metric batches on the run-scoped metrics
// stream that `nexigen-metricsd` consumes.
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/exec/control/execution_manager_metric_sink.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>
#include <nexigen/metrics/metric_snapshot.hpp>

namespace nexigen::exec {

namespace {

/// @brief Run-scoped metrics service consumed by the metrics daemon.
///
/// Mirrors `com::run_scoped_service("Metrics", ...)` with the manifest's run
/// id, because the suite supervisor does not set `NEXIGEN_RUN_ID` for itself.
///
/// @param run_id Suite run id; empty selects the unscoped fallback.
/// @return `Nexigen/<run_id>/Metrics`, or `Nexigen/Metrics/nexigen`.
[[nodiscard]] std::string metrics_service(std::string_view run_id) {
    if (run_id.empty()) {
        return "Nexigen/Metrics/nexigen";
    }
    std::string name = "Nexigen/";
    name += run_id;
    name += "/Metrics";
    return name;
}

/// @brief Iceoryx2 sink that opens its node only when `start()` is called.
class Iceoryx2ExecutionManagerMetricSink final : public ExecutionManagerMetricSink {
public:
    /// @brief Store the configuration; no transport is opened yet.
    ///
    /// @param config Sink configuration with the run-scoped service name.
    explicit Iceoryx2ExecutionManagerMetricSink(metrics::Iceoryx2MetricSinkConfig config)
        : config_(std::move(config)) {}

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
        started_ = true;
        return {};
    }

    [[nodiscard]] core::Status
    on_event(const metrics::MetricBatchSnapshot& batch) noexcept override {
        if (!started_ || !sink_.has_value()) {
            return std::unexpected(core::ErrorCode::NotInitialized);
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
    metrics::Iceoryx2MetricSinkConfig config_{};        ///< Service name and frame identity.
    std::optional<com::Node> node_{};                   ///< Opened in `start()`.
    std::optional<metrics::Iceoryx2MetricSink> sink_{}; ///< Publisher over `node_`.
    bool started_{false};                               ///< `start()` succeeded.
};

/// @brief Build the unstarted iceoryx2 sink.
///
/// @param run_id Suite run id used for the service name.
/// @return The sink; transport startup happens later in `start()`.
[[nodiscard]] std::unique_ptr<ExecutionManagerMetricSink>
make_metric_sink(std::string_view run_id) {
    metrics::Iceoryx2MetricSinkConfig config{};
    config.service_name = metrics_service(run_id);
    config.app_id = core::AppId::from_literal("EXEC");
    return std::make_unique<Iceoryx2ExecutionManagerMetricSink>(std::move(config));
}

} // namespace

void install_execution_manager_metric_sink_factory() noexcept {
    set_execution_manager_metric_sink_factory(&make_metric_sink);
}

} // namespace nexigen::exec
