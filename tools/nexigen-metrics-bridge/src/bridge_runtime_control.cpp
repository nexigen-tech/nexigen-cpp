// nexigen::tools::bridge — signal wait, shutdown and bridge process entry.
#include "bridge_runtime_internal.hpp"

namespace nexigen::tools::bridge {

volatile std::sig_atomic_t g_stop_requested = 0;

void handle_signal(int) noexcept {
    g_stop_requested = 1;
}

void BridgeSession::wait_for_stop() noexcept {
    std::signal(SIGTERM, &handle_signal);
    std::signal(SIGINT, &handle_signal);
    while (g_stop_requested == 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

void BridgeSession::shutdown() noexcept {
    em_phase(contracts::ApplicationPhase::Terminating, "shutdown");
    if (logger_) {
        logger_->log(core::LogLevel::Info, "event=bridge_stopping");
    }
    if (collector_worker_) {
        collector_worker_->request_stop();
        collector_worker_->join();
        collector_worker_.reset();
    }
    collector_.reset();
    if (logger_) {
        static_cast<void>(logger_->flush());
        static_cast<void>(logger_->quiesce());
        logger_.reset();
    }
    publisher_.reset();
    provider_.reset();
    if (sink_) {
        sink_->stop();
        sink_.reset();
    }
    if (spool_) {
        spool_->close();
        spool_.reset();
    }
    phm_.reset();
    phm_open_ = false;
    em_phase(contracts::ApplicationPhase::Terminated, "stopped");
    reporter_.reset();
    node_.reset();
    if (time_base_attached_) {
        chrono::TimeBaseClock::detach();
        time_base_attached_ = false;
    }
}

int BridgeSession::run() {
    if (const int initialized = initialize(); initialized != 0) {
        return initialized;
    }
    wait_for_stop();
    shutdown();
    return 0;
}

int run_bridge_process(const BridgeConfig& config, std::string_view telemetry_settings_override) {
    std::string settings_path = telemetry_settings_override.empty()
                                    ? config.telemetry_settings_path
                                    : std::string(telemetry_settings_override);
    BridgeSession session(config, std::move(settings_path));
    return session.run();
}

} // namespace nexigen::tools::bridge
