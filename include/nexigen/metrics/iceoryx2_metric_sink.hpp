// nexigen::metrics — client-side sink publishing harvested batches to
// iceoryx2 (change add-metrics-daemon; spec metrics/iceoryx2-metric-sink;
// design D1/D2/D3).
//
// Satisfies concepts::MetricSink. The provider's background harvester calls
// on_event; the sink fans the batch out into one MetricFrame per record,
// publishes each over the configured pub-sub service, and notifies listeners
// once per batch. Nothing here runs on a producer hot path: the provider only
// delivers batches on its harvester thread, and the publish path is
// allocation-free (a fixed scratch frame + zero-copy shared-memory loans).
#pragma once

#include <atomic>
#include <cstdint>
#include <cstring>
#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <unistd.h>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/metrics/metric_snapshot.hpp>

namespace nexigen::metrics {

/// @brief Sink that publishes one `MetricFrame` per harvested record over iceoryx2.
///
/// The provider's background harvester is the only caller of `on_event`; the
/// sink fans the batch into one fixed frame per record, publishes each over the
/// configured pub-sub service and notifies listeners once per non-empty batch.
/// Nothing runs on a producer hot path, and publishing is allocation-free (one
/// reusable scratch frame copied into each published loan). Copy is deleted
/// because `MetricProvider` keeps a pointer to the sink, which must outlive the
/// provider; `node_` is borrowed and must outlive the sink.
///
/// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Iceoryx2 metric sink
///       satisfies the sink concept".
class Iceoryx2MetricSink {
public:
    /// @brief Construct from an immutable validated sink configuration.
    ///
    /// Copies the validated accessors into fixed frame metadata, stamps the
    /// current process ID, and leaves the transport unopened until `start()`
    /// succeeds. Config invariants are not re-run because only
    /// `make_validated_iceoryx2_metric_sink_config()` can create the value.
    ///
    /// @param config Validated sink configuration.
    /// @param node iceoryx2 node that owns the publisher and notifier; borrowed,
    ///        must outlive this sink and may be null until `start()`.
    /// @param spool Optional borrowed telemetry spool.
    Iceoryx2MetricSink(const ValidatedIceoryx2MetricSinkConfig& config, com::Node* node,
                       com::TelemetrySpool* spool = nullptr) noexcept
        : node_{node}, spool_{spool}, pid_{static_cast<std::uint32_t>(::getpid())},
          config_valid_{true} {
        config_.app_id = config.app_id();
        config_.service_name = config.service_name();
        config_.subscriber_max_buffer_size = config.subscriber_max_buffer_size();
        initialize_identity();
    }

    /// @brief Copy the raw configuration into fixed frame metadata.
    ///
    /// Compatibility overload: validates the raw DTO through the shared factory
    /// and copies the validated accessors on success. An invalid configuration
    /// still constructs the sink so `start()` can report the same
    /// `ErrorCode::InvalidArgument` as before.
    ///
    /// @param config Sink configuration: app identifier, service name and
    ///        subscriber buffer depth.
    /// @param node iceoryx2 node that owns the publisher and notifier; borrowed,
    ///        must outlive this sink and may be null until `start()`.
    /// @param spool Optional borrowed telemetry spool.
    Iceoryx2MetricSink(const Iceoryx2MetricSinkConfig& config, com::Node* node,
                       com::TelemetrySpool* spool = nullptr) noexcept
        : node_{node}, spool_{spool}, pid_{static_cast<std::uint32_t>(::getpid())} {
        if (const core::Result<ValidatedIceoryx2MetricSinkConfig> validated =
                make_validated_iceoryx2_metric_sink_config(config);
            validated) {
            config_.app_id = validated->app_id();
            config_.service_name = validated->service_name();
            config_.subscriber_max_buffer_size = validated->subscriber_max_buffer_size();
            config_valid_ = true;
        } else {
            config_ = config;
            config_valid_ = false;
        }
        initialize_identity();
    }

    /// @brief Copy construction is deleted: the sink owns live transport handles.
    Iceoryx2MetricSink(const Iceoryx2MetricSink&) = delete;
    /// @brief Copy assignment is deleted: the sink owns live transport handles.
    Iceoryx2MetricSink& operator=(const Iceoryx2MetricSink&) = delete;

    /// @brief Bind an optional borrowed raw-frame spool on the cold path.
    /// @param spool Spool owned by the caller that must outlive the sink, or null.
    void set_spool(com::TelemetrySpool* spool) noexcept {
        spool_ = spool;
        if (spool != nullptr) {
            bind_spool(spool);
        }
    }

    /// @brief Cold start: open the pub-sub and event services and their endpoints.
    ///
    /// Creates (or opens) the configured pub-sub service, then the paired event
    /// service named `<service_name>Event`, and stores the publisher and
    /// notifier. Any failure leaves the sink unstarted and returns an error.
    ///
    /// @return Success once both endpoints exist, otherwise
    ///         `core::ErrorCode::SystemError` (null node, invalid service name,
    ///         or failed endpoint creation).
    /// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Iceoryx2 metric
    ///       sink configuration".
    [[nodiscard]] core::Status start() noexcept {
        if (!config_valid_) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (node_ == nullptr) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        const auto name = com::ServiceName::create(config_.service_name.c_str());
        if (!name) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        auto publisher = com::Publisher<MetricFrame, com::TransportHeader>::create(
            *node_, *name, config_.subscriber_max_buffer_size);
        if (!publisher) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        publisher_.emplace(std::move(*publisher));

        const std::string event_service = config_.service_name + "Event";
        const auto event_name = com::ServiceName::create(event_service.c_str());
        if (!event_name) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        auto notifier = com::EventNotifier::create(*node_, *event_name);
        if (!notifier) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        notifier_.emplace(std::move(*notifier));
        if (spool_ != nullptr) {
            bind_spool(spool_);
        }
        return {};
    }

    /// @brief Publish every record of the batch as a frame, then notify once.
    ///
    /// Each record is copied into the reusable scratch frame and published with
    /// `send_copy`; a transport that is out of samples drops that frame without
    /// blocking the harvester. The notifier fires once when at least one frame
    /// was published.
    ///
    /// @param batch Snapshot harvested by the provider; a null `records` pointer
    ///        is a successful no-op.
    /// @return Success, or `core::ErrorCode::NotInitialized` when `start()` has
    ///         not succeeded.
    /// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Batches are
    ///       published as frames".
    [[nodiscard]] core::Status on_event(const MetricBatchSnapshot& batch) noexcept {
        if (!publisher_.has_value()) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        if (batch.records == nullptr) {
            return {};
        }
        frame_.timestamp_ns = static_cast<std::int64_t>(batch.stamp.nanoseconds());
        return publish_frames(batch.record_count,
                              [&batch](MetricFrame& target, std::uint32_t index) noexcept {
                                  target.record = batch.records[index];
                              });
    }

    /// @brief Publish one explicit cold-path frame (for example a gap record).
    ///
    /// Shares the publisher, telemetry-spool tap, notifier and stamped header
    /// state with `on_event`. The sink stamps its configured application id
    /// and PID on the frame; the supplied timestamp and record (labels,
    /// validity/gap fields, payload) are carried intact.
    ///
    /// @param frame Frame to publish; its `timestamp_ns` and `record` are used.
    /// @return Success, or `core::ErrorCode::NotInitialized` when `start()` has
    ///         not succeeded. A spool-buffering publication is accepted and
    ///         buffered without transmitting.
    /// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Explicit gap
    ///       and reset frame publication".
    /// @warning Cold path only; serialize explicit calls and `on_event` on one
    ///          bridge thread (no internal lock is added).
    [[nodiscard]] core::Status publish_frame(const MetricFrame& frame) noexcept {
        if (!publisher_.has_value()) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        return publish_frames(1U, [&frame](MetricFrame& target, std::uint32_t) noexcept {
            target.timestamp_ns = frame.timestamp_ns;
            target.record = frame.record;
        });
    }

    /// @brief Publish a batch of explicit cold-path frames, notifying once.
    ///
    /// Each frame shares the publisher, spool tap, notifier and stamped header
    /// state with `on_event`; one notification is emitted after a non-empty
    /// live publication. An empty span is a successful no-op after start.
    ///
    /// @param frames Contiguous explicit frames to publish.
    /// @return Success, or `core::ErrorCode::NotInitialized` when the sink is
    ///         not started.
    /// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Explicit gap
    ///       and reset frame publication".
    /// @warning Cold path only; serialize with `on_event` and `publish_frame`.
    [[nodiscard]] core::Status publish_batch(std::span<const MetricFrame> frames) noexcept {
        if (!publisher_.has_value()) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        if (frames.empty()) {
            return {};
        }
        return publish_frames(static_cast<std::uint32_t>(frames.size()),
                              [frames](MetricFrame& target, std::uint32_t index) noexcept {
                                  target.timestamp_ns = frames[index].timestamp_ns;
                                  target.record = frames[index].record;
                              });
    }

    /// @brief Complete a flush request; published frames are already durable.
    ///
    /// @return Success status, always: every frame is in shared memory at
    ///         publish time, so flush performs no I/O.
    /// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Sink flush is a
    ///       no-op".
    [[nodiscard]] core::Status flush() noexcept { return {}; }

    /// @brief Drop the publisher and notifier, returning the sink to unstarted.
    ///
    /// Safe to call without a prior `start()`; `on_event` then reports
    /// `NotInitialized` until the next successful `start()`.
    void stop() noexcept {
        if (bound_spool_ != nullptr) {
            bound_spool_->remove_replay_callbacks(this);
        }
        publisher_.reset();
        notifier_.reset();
        bound_spool_ = nullptr;
        replay_dirty_ = false;
    }

    /// @brief Render the diagnostic string describing the transport binding.
    ///
    /// @return Service name, application identifier, PID and started flag;
    ///         allocates, cold path only.
    /// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Sink diagnostics";
    ///       project mandate 9 (`to_string`).
    [[nodiscard]] std::string to_string() const {
        return "Iceoryx2MetricSink(service=" + config_.service_name +
               ", app=" + config_.app_id.to_string() + ", pid=" + std::to_string(pid_) +
               ", started=" + (publisher_.has_value() ? "true" : "false") + ")";
    }

private:
    /// @brief Copy the 16-byte identity into the frame/header and stamp metadata.
    void initialize_identity() noexcept {
        static_assert(sizeof(MetricFrame) <= com::kTelemetrySpoolMaxPayload,
                      "MetricFrame must fit a telemetry spool record");
        std::memcpy(frame_.app_id, config_.app_id.data(), sizeof(frame_.app_id));
        std::memcpy(header_.app_id, config_.app_id.data(), sizeof(header_.app_id));
        frame_.pid = pid_;
        header_.pid = pid_;
        header_.publisher_id =
            (static_cast<std::uint64_t>(pid_) << 32U) ^ reinterpret_cast<std::uintptr_t>(this);
    }

    /// @brief Share spool/transport publication for batch and explicit frames.
    ///
    /// @tparam Stage Callable staging frame `index` into the scratch frame.
    /// @param count Number of frames to stage.
    /// @param stage Boxed staging operation; fills timestamp and record only.
    /// @return Success or the sink/publisher error arm.
    template <class Stage>
    [[nodiscard]] core::Status publish_frames(std::uint32_t count, Stage&& stage) noexcept {
        if (spool_ != nullptr) {
            if (spool_ != bound_spool_) {
                bind_spool(spool_);
            }
            if (!spool_->begin_live_publish()) {
                for (std::uint32_t i = 0; i < count; ++i) {
                    stage(frame_, i);
                    header_.sequence += 1U;
                    spool_->observe_frame(
                        com::TelemetryStreamKind::Metric, header_,
                        std::span<const std::byte>(reinterpret_cast<const std::byte*>(&frame_),
                                                   sizeof(MetricFrame)));
                }
                return {};
            }
        }
        std::uint32_t published = 0;
        for (std::uint32_t i = 0; i < count; ++i) {
            stage(frame_, i);
            header_.sequence += 1U;
            if (!publisher_->send_copy(frame_, header_)) {
                continue; // transport out of samples: dropped, never blocks
            }
            ++published;
        }
        if (spool_ != nullptr) {
            spool_->end_live_publish();
        }
        if (published > 0U && notifier_.has_value()) {
            static_cast<void>(notifier_->notify());
        }
        return {};
    }

    /// @brief Bind replay callbacks on the spool during cold startup.
    void bind_spool(com::TelemetrySpool* spool) noexcept {
        bound_spool_ = spool;
        spool->add_replay_callbacks(&Iceoryx2MetricSink::replay_frame_thunk,
                                    &Iceoryx2MetricSink::replay_chunk_thunk, this);
    }

    /// @brief Publish one stored raw metric frame with its stored header.
    void replay_frame(com::TelemetryStreamKind kind, const com::TransportHeader& header,
                      std::span<const std::byte> payload) noexcept {
        if (!publisher_.has_value() || kind != com::TelemetryStreamKind::Metric ||
            payload.size() != sizeof(MetricFrame)) {
            return;
        }
        MetricFrame frame{};
        std::memcpy(&frame, payload.data(), sizeof(MetricFrame));
        if (publisher_->send_copy(frame, header).has_value()) {
            replay_dirty_ = true;
        }
    }

    /// @brief Notify subscribers once at the end of a non-empty replay chunk.
    void replay_chunk() noexcept {
        if (replay_dirty_ && notifier_.has_value()) {
            static_cast<void>(notifier_->notify());
        }
        replay_dirty_ = false;
    }

    static void replay_frame_thunk(void* context, com::TelemetryStreamKind kind,
                                   const com::TransportHeader& header,
                                   std::span<const std::byte> payload) noexcept {
        static_cast<Iceoryx2MetricSink*>(context)->replay_frame(kind, header, payload);
    }

    static void replay_chunk_thunk(void* context) noexcept {
        static_cast<Iceoryx2MetricSink*>(context)->replay_chunk();
    }

    Iceoryx2MetricSinkConfig config_{};
    com::Node* node_{nullptr};
    com::TelemetrySpool* spool_{nullptr};
    com::TelemetrySpool* bound_spool_{nullptr};
    bool replay_dirty_{false};
    std::optional<com::Publisher<MetricFrame, com::TransportHeader>> publisher_{};
    com::TransportHeader header_{};
    std::optional<com::EventNotifier> notifier_{};
    std::uint32_t pid_{0};
    bool config_valid_{false};
    MetricFrame frame_{}; ///< reusable fixed scratch (no per-batch allocation)
};

/// @brief Free `to_string` helper mirroring the member function.
///
/// @param sink Sink to describe.
/// @return The same text as `Iceoryx2MetricSink::to_string`.
/// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Sink diagnostics";
///       project mandate 9.
[[nodiscard]] inline std::string to_string(const Iceoryx2MetricSink& sink) {
    return sink.to_string();
}

} // namespace nexigen::metrics

/// @brief `std::formatter` for the iceoryx2 sink; renders its diagnostic string.
///
/// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Sink diagnostics";
///       project mandate 11 (`std::formatter`).
template <>
struct std::formatter<nexigen::metrics::Iceoryx2MetricSink> : std::formatter<std::string_view> {
    /// @brief Write the sink's `to_string` text through the string formatter.
    ///
    /// @tparam Ctx Formatting context type supplied by `std::format`.
    /// @param sink Sink being formatted.
    /// @param ctx Destination formatting context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::metrics::Iceoryx2MetricSink& sink, Ctx& ctx) const {
        const std::string text = sink.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
