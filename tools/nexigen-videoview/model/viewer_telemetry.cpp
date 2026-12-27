// nexigen-videoview — viewer telemetry implementation (change video-streams).
#include "viewer_telemetry.hpp"

#include <chrono>
#include <cstdio>

#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>

namespace nexigen::videoview {

namespace {

[[nodiscard]] nexigen::metrics::ValidatedMetricProviderConfig telemetry_config() {
    nexigen::metrics::ValidatedMetricProviderConfig::Builder builder;
    builder.set_collect_interval(std::chrono::nanoseconds{0});
    const auto config = builder.build();
    return *config;
}

} // namespace

ViewerTelemetry::ViewerTelemetry() : provider_(telemetry_config(), sink_) {
    const auto meter = provider_.get_meter("nexigen-videoview", "1.0.0");
    if (meter.has_value()) {
        const auto received =
            (*meter)
                ->create_counter<nexigen::metrics::ConcurrencyPolicy::MultiThreaded,
                                 nexigen::metrics::AccessPolicy::Readable>("frames_received_total");
        const auto dropped =
            (*meter)
                ->create_counter<nexigen::metrics::ConcurrencyPolicy::MultiThreaded,
                                 nexigen::metrics::AccessPolicy::Readable>("frames_dropped_total");
        const auto rejections =
            (*meter)
                ->create_counter<nexigen::metrics::ConcurrencyPolicy::MultiThreaded,
                                 nexigen::metrics::AccessPolicy::Readable>(
                    "decode_rejections_total");
        const auto errors = (*meter)
                                ->create_counter<nexigen::metrics::ConcurrencyPolicy::MultiThreaded,
                                                 nexigen::metrics::AccessPolicy::Readable>(
                                    "transport_errors_total");
        const auto depth =
            (*meter)
                ->create_gauge<std::int64_t, nexigen::metrics::ConcurrencyPolicy::MultiThreaded,
                               nexigen::metrics::AccessPolicy::Readable>("handoff_depth");
        const auto latency =
            (*meter)
                ->create_gauge<std::int64_t, nexigen::metrics::ConcurrencyPolicy::MultiThreaded,
                               nexigen::metrics::AccessPolicy::Readable>("decode_latency_ns");
        received_ = received.value_or(nullptr);
        dropped_ = dropped.value_or(nullptr);
        rejections_ = rejections.value_or(nullptr);
        transport_errors_ = errors.value_or(nullptr);
        handoff_depth_ = depth.value_or(nullptr);
        decode_latency_ns_ = latency.value_or(nullptr);
    }
    const auto policy = nexigen::logging::LoggerPolicyConfig::Builder{}
                            .set_initial_level(nexigen::core::LogLevel::Warning)
                            .build();
    nexigen::logging::ValidatedConsoleLoggerConfig::Builder builder;
    builder.set_policy(*policy);
    const auto log_config = builder.build();
    logger_ready_ = log_config && logger_.initialize(*log_config).has_value();
}

ViewerTelemetry::~ViewerTelemetry() = default;

void ViewerTelemetry::record_received(std::uint64_t count) noexcept {
    if (received_ != nullptr) {
        received_->add(count);
    }
}

void ViewerTelemetry::record_dropped(std::uint64_t count) noexcept {
    if (dropped_ != nullptr) {
        dropped_->add(count);
    }
}

void ViewerTelemetry::record_rejections(std::uint64_t count) noexcept {
    if (rejections_ != nullptr) {
        rejections_->add(count);
    }
}

void ViewerTelemetry::record_transport_errors(std::uint64_t count) noexcept {
    if (transport_errors_ != nullptr) {
        transport_errors_->add(count);
    }
}

void ViewerTelemetry::set_handoff_depth(std::int64_t depth) noexcept {
    if (handoff_depth_ != nullptr) {
        handoff_depth_->set(depth);
    }
}

void ViewerTelemetry::set_decode_latency_ns(std::int64_t latency) noexcept {
    if (decode_latency_ns_ != nullptr) {
        decode_latency_ns_->set(latency);
    }
}

void ViewerTelemetry::log_transport_error(std::string_view text) noexcept {
    if (logger_ready_) {
        logger_.error("nexigen-videoview: {}", text);
    } else {
        std::fprintf(stderr, "nexigen-videoview: %.*s\n", static_cast<int>(text.size()),
                     text.data());
    }
}

void ViewerTelemetry::log_decode_rejection(std::string_view text) noexcept {
    if (logger_ready_) {
        logger_.warning("nexigen-videoview: decode rejected {}", text);
    } else {
        std::fprintf(stderr, "nexigen-videoview: decode rejected %.*s\n",
                     static_cast<int>(text.size()), text.data());
    }
}

std::uint64_t ViewerTelemetry::received() const noexcept {
    return received_ == nullptr ? 0U : received_->read();
}

std::uint64_t ViewerTelemetry::dropped() const noexcept {
    return dropped_ == nullptr ? 0U : dropped_->read();
}

std::uint64_t ViewerTelemetry::rejections() const noexcept {
    return rejections_ == nullptr ? 0U : rejections_->read();
}

std::uint64_t ViewerTelemetry::transport_errors() const noexcept {
    return transport_errors_ == nullptr ? 0U : transport_errors_->read();
}

std::int64_t ViewerTelemetry::handoff_depth() const noexcept {
    return handoff_depth_ == nullptr ? 0 : handoff_depth_->read();
}

std::int64_t ViewerTelemetry::decode_latency_ns() const noexcept {
    return decode_latency_ns_ == nullptr ? 0 : decode_latency_ns_->read();
}

std::string ViewerTelemetry::to_string() const {
    return std::format("ViewerTelemetry(received={}, dropped={}, rejections={}, "
                       "transport_errors={}, depth={}, decode_latency_ns={})",
                       received(), dropped(), rejections(), transport_errors(), handoff_depth(),
                       decode_latency_ns());
}

} // namespace nexigen::videoview
