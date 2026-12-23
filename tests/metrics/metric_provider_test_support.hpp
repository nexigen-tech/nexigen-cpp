// Shared helpers for the split nexigen::metrics provider/harvester tests.
#pragma once

#include "metrics_test_support.hpp"

#include <condition_variable>
#include <iterator>
#include <mutex>
#include <optional>

#include <nexigen/core/app_id.hpp>
#include <nexigen/core/diagnostic_binding.hpp>
#include <nexigen/chrono/time_base_clock.hpp>
#include <nexigen/core/fault_injection.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>
#include "../support/test_time_base.hpp"

/// Sink that timestamps every batch and records the worker's affinity.
class SpacingSink {
public:
    struct Sample {
        double ns;
        bool affinity_ok;
    };

    [[nodiscard]] core::Status on_event(const metrics::MetricBatchSnapshot&) noexcept {
        timespec ts{};
        clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
        const double ns = static_cast<double>(ts.tv_sec) * 1e9 + static_cast<double>(ts.tv_nsec);
        cpu_set_t set;
        CPU_ZERO(&set);
        const bool affinity_ok =
            ::pthread_getaffinity_np(::pthread_self(), sizeof(set), &set) == 0 &&
            CPU_COUNT(&set) == 1 &&
            (expected_cpu_ < 0 || CPU_ISSET(static_cast<std::size_t>(expected_cpu_), &set));
        samples_ns_.push_back(ns);
        affinity_ok_.push_back(affinity_ok);
        return batch_status_;
    }

    [[nodiscard]] core::Status flush() noexcept {
        ++flushes_;
        return flush_status_;
    }

    void expect_cpu(int cpu) noexcept { expected_cpu_ = cpu; }
    void fail_batch(core::Status status) noexcept { batch_status_ = status; }
    void fail_flush(core::Status status) noexcept { flush_status_ = status; }

    std::vector<double> samples_ns_{};
    std::vector<bool> affinity_ok_{};
    int flushes_{0};

private:
    int expected_cpu_{-1};
    core::Status batch_status_{};
    core::Status flush_status_{};
};

struct ProviderDiagCollector {
    int count{0};
    nexigen::core::DiagnosticEvent last{};
};
