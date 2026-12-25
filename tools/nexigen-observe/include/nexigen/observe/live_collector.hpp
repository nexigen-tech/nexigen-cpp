// nexigen::observe — read-only live COM collector (run-scoped status + metrics).
#pragma once

#include <cstdint>
#include <memory>
#include <stop_token>
#include <string>

#include <nexigen/core/result.hpp>
#include <nexigen/observe/live_model.hpp>
#include <nexigen/observe/observe_config.hpp>
#include <nexigen/observe/observe_log.hpp>

namespace nexigen::observe {

/// @brief Single-writer live collector over read-only COM fields/events/metrics.
class LiveCollector {
public:
    LiveCollector(const ObserveConfig& config, LiveModel& model, ObserveLog& log,
                  std::string run_id = {});
    ~LiveCollector();
    LiveCollector(const LiveCollector&) = delete;
    LiveCollector& operator=(const LiveCollector&) = delete;

    /// @brief Open the COM node and read-only endpoints (missing services stay unavailable).
    [[nodiscard]] core::Status initialize(std::string& error);
    /// @brief WorkerThread start hook.
    [[nodiscard]] core::Status on_start() noexcept;
    /// @brief WorkerThread loop body.
    void run(std::stop_token stop) noexcept;
    /// @brief One non-blocking poll/drain step (tests and loop).
    void poll_once(std::uint64_t now_mono_ns);
    /// @brief Whether a COM node was constructed (offline must remain false).
    [[nodiscard]] bool com_initialized() const noexcept;
    /// @brief Number of opened status subscribers/listeners (tests/diagnostics).
    [[nodiscard]] std::size_t open_status_channels() const noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace nexigen::observe
