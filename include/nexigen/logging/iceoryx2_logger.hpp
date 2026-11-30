// nexigen::logging — asynchronous wait-free logger publishing LogFrames to
// iceoryx2 (change add-iceoryx2-logger; spec logging/iceoryx2-logger;
// design D3-D8).
//
// Shape: the producer hot path is the shared detail::Producer (level filter →
// shard slot → stamp → throttle → cached tid → pack → try_push — ~20 ns,
// never blocking, never allocating, never formatting). Everything transport-
// touching lives on one background std::jthread (detail::AsyncWorker) that
// drains the shards and publishes each rendered record as a fixed LogFrame
// over iceoryx2 pub-sub + event (worker-publish — the transport cost of
// ~278 ns lands on the pinned non-RT worker, not the producer).
//
// DROP STORY (spec): over-throttle -> rate-limited, ring-full -> buffer-full,
// no slot -> slot-exhausted (all counted). The worker carries the drop delta
// into the next published frame (REQ_LOGC_007).
//
// CONTRACT (spec logging/multi-producer): up to MaxThreads distinct producer
// threads per instance; the worker is the sole consumer. level()/dropped()/
// pending()/writer_*() are third-thread safe relaxed snapshots; flush() is the
// control-plane barrier, outside the never-block guarantee.
#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>

#include <nexigen/com/node.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/concepts/logger_concept.hpp>
#include <nexigen/logging/detail/iceoryx2_sink.hpp>
#include <nexigen/logging/detail/log_service_shape.hpp>
#include <nexigen/logging/detail/logger_core.hpp>
#include <nexigen/logging/iceoryx2_logger_config.hpp>
#include <nexigen/logging/log_service_capacity.hpp>
#include <nexigen/logging/settings.hpp>

namespace nexigen::logging {

/// @brief Asynchronous wait-free logger publishing fixed `LogFrame`s to iceoryx2.
///
/// Producers only filter, pack and enqueue into their own shard; the shared
/// `detail::Producer` plus `detail::AsyncWorker` and `detail::Iceoryx2Sink`
/// render each record and publish it over iceoryx2 pub-sub, followed by an event
/// notification, entirely on the pinned background worker. Nothing on the
/// producer path formats, allocates or touches the transport.
///
/// Drops are counted per cause (`rate_limited`, `buffer_full`,
/// `slot_exhausted`); the worker carries the local drop delta into the next
/// published frame so a downstream daemon observes losses without side-band
/// communication.
///
/// The logger creates its local node during `initialize()`; the node, rings and
/// scratch storage live for the logger's lifetime, which is why the type is
/// non-copyable and non-movable.
///
/// The record methods, level control, flush/quiescence, drop snapshots and
/// writer diagnostics are inherited from `detail::LoggerCore`; this class adds
/// the transport configuration, the node, the service-shape check and the
/// startup diagnostic.
///
/// @tparam ShardCapacity Records per shard ring; must be a power of two (the ring
///         buffer pins it with a `static_assert`), so aggregate capacity is
///         `capacity() * max_threads()`.
/// @tparam MessageCapacity Inline argument-blob size of each `LogRecord`.
/// @tparam MaxThreads Number of per-thread shards; producers beyond it take the
///         `slot-exhausted` drop path.
/// @note Spec `logging/iceoryx2-logger`, requirement "Worker publishes frames off
///       the hot path".
/// @note Spec `logging/multi-producer`, requirement "Pre-allocated per-thread
///       shard array".
template <std::size_t ShardCapacity = 128, std::size_t MessageCapacity = 128,
          std::size_t MaxThreads = 32, core::concepts::MeterLike M = core::NullMeter>
class Iceoryx2Logger
    : public detail::LoggerCore<
          detail::Iceoryx2Sink<detail::ProducerFor<ShardCapacity, MessageCapacity, MaxThreads, M>>,
          ShardCapacity, MessageCapacity, MaxThreads, M> {
    /// @brief Shard pool and hot-path producer used by this instantiation.
    using Producer = detail::ProducerFor<ShardCapacity, MessageCapacity, MaxThreads, M>;
    /// @brief Transport sink that renders and publishes each drained record.
    using Sink = detail::Iceoryx2Sink<Producer>;

    /// @brief Local iceoryx2 node, created by `initialize()` and outliving the worker.
    std::optional<com::Node> node_{};
    /// @brief Startup rejection text; empty when initialization succeeded.
    std::array<char, 512> diagnostic_{};

public:
    /// @brief Construction-time configuration accepted by `initialize()`.
    using Config = Iceoryx2LoggerConfig;

    /// @brief Construct the logger; `initialize()` must run before logging.
    Iceoryx2Logger() noexcept = default;
    /// @brief Copy construction is deleted; shard rings are address-pinned.
    Iceoryx2Logger(const Iceoryx2Logger&) = delete;
    /// @brief Copy assignment is deleted; shard rings are address-pinned.
    Iceoryx2Logger& operator=(const Iceoryx2Logger&) = delete;
    /// @brief Move construction is deleted; shard rings are address-pinned.
    Iceoryx2Logger(Iceoryx2Logger&&) = delete;
    /// @brief Move assignment is deleted; shard rings are address-pinned.
    Iceoryx2Logger& operator=(Iceoryx2Logger&&) = delete;

    /// @brief Initialize the transport: validate, create the node, start the writer.
    ///
    /// Initialization phase, called before any real-time work: validates the
    /// configuration, creates the local iceoryx2 node, copies the configuration
    /// into fixed sink storage, installs the throttle policy, calibrates the
    /// clocks and starts the pinned worker. An invalid configuration returns
    /// `InvalidArgument` WITHOUT starting the worker.
    ///
    /// @param cfg Transport and worker configuration: service name, application
    ///        id, subscriber/history limits, level, throttle and worker thread
    ///        spec. Views are copied into fixed storage.
    /// @param meter Optional borrowed meter for producer counters; `nullptr`
    ///        (the default) disables counter creation.
    /// @return OK once the worker is running; `ErrorCode::InvalidArgument` for an
    ///         empty/oversized service name, a bad application id, zero
    ///         subscriber/history limits, an incoherent throttle policy or an
    ///         invalid worker spec; `ErrorCode::Conflict` when the consumer is
    ///         already running (checked before node creation);
    ///         `ErrorCode::SystemError` when node creation, clock calibration or
    ///         thread start fails. Never inspect it via `.value()`.
    /// @note Spec `logging/iceoryx2-logger`, requirement "Iceoryx2 logger
    ///       configuration", scenario "Invalid config is rejected".
    [[nodiscard]] core::Status initialize(const Config& cfg, M* meter = nullptr) noexcept {
        if (const core::Status idle = this->ensure_not_running(); !idle) {
            return idle;
        }
        if (const core::Status bound = this->bind_meter(meter); !bound) {
            return bound;
        }
        if (!valid_config(cfg)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        const core::Status valid_thread = cfg.worker_thread.validate();
        if (!valid_thread) {
            return valid_thread;
        }

        auto node = com::Node::create();
        if (!node) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        node_.emplace(std::move(*node));

        // Reject an existing service created with a different capacity shape
        // before the worker starts: the transport would otherwise fail the
        // publisher creation with a generic error and no values.
        if (!verify_existing_service_shape(cfg.service_name)) {
            return std::unexpected(core::ErrorCode::SystemError);
        }

        typename Sink::Settings settings{};
        copy_into(cfg.service_name, settings.service_name, settings.service_name_len);
        std::memcpy(settings.app_id, cfg.app_id.data(), sizeof(settings.app_id));
        settings.max_subscribers = cfg.max_subscribers;
        settings.history_size = cfg.history_size;

        const core::Status prepared = this->prepare(cfg.worker_poll_interval_us, cfg.initial_level,
                                                    cfg.spam_protection, &cfg.throttle);
        if (!prepared) {
            return prepared;
        }
        return this->start_worker(cfg.worker_thread, settings, &this->producer_, &*node_);
    }

    /// @brief Initialize from the merged settings file and environment.
    ///
    /// Runs the explicit capacity check, maps the common options into a temporary
    /// `Iceoryx2LoggerConfig` through `apply_to` and delegates to the config
    /// overload. The temporary starts from the config defaults, so this overload
    /// uses the default service name and application id; a caller that needs a
    /// specific transport identity (the app policy does) sets it on the config
    /// and calls the config overload directly.
    ///
    /// @param settings Merged settings produced by the settings layer.
    /// @param meter Optional borrowed meter for producer counters; `nullptr`
    ///        (the default) disables counter creation.
    /// @return OK once the worker is running; `ErrorCode::InvalidArgument` when an
    ///         explicit capacity violates this instantiation, otherwise whatever
    ///         the config overload reports.
    /// @note Spec `logging/logging-settings`, requirement "Settings initialization
    ///       is uniform across loggers".
    [[nodiscard]] core::Status initialize(const Settings& settings, M* meter = nullptr) noexcept {
        const core::Status capacity =
            check_capacity<ShardCapacity, MaxThreads, MessageCapacity>(settings);
        if (!capacity) {
            return capacity;
        }
        Iceoryx2LoggerConfig cfg{};
        const core::Status applied = apply_to(settings, cfg);
        if (!applied) {
            return applied;
        }
        return initialize(cfg, meter);
    }

    /// @brief The startup diagnostic of the last rejected initialization.
    ///
    /// Set when `initialize()` rejects an existing log service whose capacity
    /// shape differs from the shared contract, naming both shapes. Empty when
    /// initialization succeeded or failed for another reason.
    ///
    /// @return Borrowed view of the logger-owned diagnostic buffer.
    /// @note Cold path only; the text is stable for the logger's lifetime.
    /// @note Spec `logging/iceoryx2-logger`, requirement "Log service capacity
    ///       is a shared contract", scenario "Existing incompatible service is
    ///       rejected".
    [[nodiscard]] std::string_view startup_diagnostic() const noexcept {
        return std::string_view(diagnostic_.data());
    }

    /// @brief Render the logger's state for cold-path diagnostics.
    ///
    /// @return Threshold plus the shard-pool and writer snapshot — shard and
    ///         message capacities, shard count, aggregated pending records,
    ///         per-cause drop totals, whether the writer started, and the
    ///         startup rejection text when initialization failed on an
    ///         incompatible live service.
    /// @note Mandate 9 (`to_string`), and spec `logging/iceoryx2-logger`,
    ///       requirement "Iceoryx2 logger diagnostics"; never call this on a hot
    ///       path.
    [[nodiscard]] std::string to_string() const {
        std::string out = this->core_to_string("Iceoryx2Logger") + ", writer_started=" +
                          std::string(this->writer_started() ? "true" : "false");
        if (diagnostic_[0] != '\0') {
            out += ", startup=" + std::string(diagnostic_.data());
        }
        out += ')';
        return out;
    }

private:
    /// @brief Reject an existing log service created with a different shape.
    ///
    /// Reads the live service's static configuration through the shared
    /// `detail::query_log_service_shape` helper before the worker starts. A
    /// missing service, an unreadable configuration, or a matching shape all
    /// proceed; a mismatch fills `diagnostic_` with both shapes and returns
    /// `false`. The daemon uses the same helper, so both report one wording.
    ///
    /// @param service_name Configured log-service name.
    /// @return `true` when the service is absent or compatible.
    /// @note Cold path only; runs on the caller's thread during `initialize()`.
    /// @note Spec `logging/iceoryx2-logger`, requirement "Log service capacity
    ///       is a shared contract", scenario "Existing incompatible service is
    ///       rejected".
    [[nodiscard]] bool verify_existing_service_shape(const std::string& service_name) noexcept {
        if (!node_.has_value()) {
            return true; // the sink surfaces the missing node
        }
        const auto shape = detail::query_log_service_shape(*node_, service_name.c_str());
        if (!shape.has_value() || shape->compatible()) {
            return true;
        }
        static_cast<void>(detail::format_shape_mismatch(service_name, *shape, diagnostic_.data(),
                                                        diagnostic_.size()));
        return false;
    }

    /// @brief Validate a required, non-empty bounded text field.
    ///
    /// @param value Candidate text (service name or application id).
    /// @param max Largest accepted length in bytes, excluding the terminator.
    /// @return `true` when `value` is non-empty, fits in `max` bytes and contains
    ///         no embedded NUL.
    [[nodiscard]] static bool valid_text(std::string_view value, std::size_t max) noexcept {
        return !value.empty() && value.size() <= max && value.find('\0') == std::string_view::npos;
    }

    /// @brief The complete configuration gate applied before the worker starts.
    ///
    /// @param cfg Configuration to check.
    /// @return `true` when the service name fits 511 bytes, the application id
    ///         is set, both subscriber and history limits are non-zero and
    ///         the throttle budget is coherent; every rejection maps to
    ///         `ErrorCode::InvalidArgument`.
    /// @note Spec `logging/iceoryx2-logger`, requirement "Iceoryx2 logger
    ///       configuration", scenario "Invalid config is rejected".
    [[nodiscard]] static bool valid_config(const Iceoryx2LoggerConfig& cfg) noexcept {
        const bool throttle_ok =
            !cfg.throttle.enabled ||
            (cfg.throttle.max_records_per_window != 0ULL && cfg.throttle.window_ns != 0ULL);
        // The service shape is a cross-process contract: an application cannot
        // require a different subscriber count or history depth than the shared
        // constants the daemon and the viewer use.
        const bool capacity_ok = cfg.max_subscribers == kLogServiceMaxSubscribers &&
                                 cfg.history_size == kLogServiceHistoryDepth;
        return valid_text(cfg.service_name, 511U) && !cfg.app_id.empty() && capacity_ok &&
               throttle_ok;
    }

    /// @brief Copy a string view into a fixed sink buffer, NUL-terminating it.
    ///
    /// @tparam N Capacity of the destination buffer in bytes.
    /// @param src Source text; may be longer than the buffer, in which case the
    ///        copy is truncated to `N - 1` bytes.
    /// @param dst Destination buffer of exactly `N` bytes.
    /// @param len_out Receives the number of copied bytes (excluding the
    ///        terminator).
    template <std::size_t N>
    static void copy_into(std::string_view src, char (&dst)[N], std::size_t& len_out) noexcept {
        const std::size_t take = src.size() < N ? src.size() : N - 1U;
        if (take > 0) {
            std::memcpy(dst, src.data(), take); // NOLINT(bugprone-suspicious-stringview-data-usage)
        }
        dst[take] = '\0';
        len_out = take;
    }
};

/// @brief Free helper mirroring `Iceoryx2Logger::to_string`.
///
/// @tparam ShardCapacity Records per shard ring of the dumped logger.
/// @tparam MessageCapacity Inline argument-blob size of its records.
/// @tparam MaxThreads Number of per-thread shards it owns.
/// @tparam M Meter type of the dumped logger.
/// @param logger Instance to render; also names the worker state.
/// @return The same text as `logger.to_string()`.
/// @note Mandate 9 (`to_string`), and spec `logging/iceoryx2-logger`,
///       requirement "Iceoryx2 logger diagnostics".
template <std::size_t ShardCapacity, std::size_t MessageCapacity, std::size_t MaxThreads,
          core::concepts::MeterLike M>
[[nodiscard]] std::string
to_string(const Iceoryx2Logger<ShardCapacity, MessageCapacity, MaxThreads, M>& logger) {
    return logger.to_string();
}

static_assert(concepts::Logger<Iceoryx2Logger<>>,
              "Iceoryx2Logger must satisfy the Logger contract (pinned at header level)");

} // namespace nexigen::logging
