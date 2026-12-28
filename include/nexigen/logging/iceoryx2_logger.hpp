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

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/app_id.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/log_service_options.hpp>
#include <nexigen/runtime/thread_management.hpp>

#if __has_include(<iox2/iceoryx2.hpp>)
#include <array>
#include <cstdio>
#include <cstring>
#include <optional>

#include <iox2/iceoryx2.hpp>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/logging/iceoryx2_sink.hpp>
#include <nexigen/logging/logger_core.hpp>

#endif

namespace nexigen::logging {

struct Settings;
struct SpamProtectionConfig;
class LoggerPolicyConfig;
class ThrottleConfig;

/// @brief Immutable validated iceoryx2-logger configuration (ADR 0113).
///
/// Constructible through the nested `Builder`, validated `from_json` or the
/// `make_validated_iceoryx2_logger_config()` settings factory (the former raw
/// `Iceoryx2LoggerConfig` DTO is removed, ADR 0120). Stores every transport
/// identity, capacity, policy, throttle and placement value privately behind
/// read-only accessors.
///
/// @note Spec `logging/validated-config`, requirement "Logger configurations
///       are created as immutable validated values".
class ValidatedIceoryx2LoggerConfig {
public:
    /// @brief Fluent staged construction of an immutable iceoryx2-logger configuration.
    class Builder {
    public:
        Builder();
        ~Builder();
        Builder(const Builder&);
        Builder& operator=(const Builder&);
        Builder(Builder&&) noexcept;
        Builder& operator=(Builder&&) noexcept;

        Builder& set_service_name(std::string value) noexcept;
        Builder& set_app_id(core::AppId value) noexcept;
        Builder& set_max_subscribers(std::uint32_t value) noexcept;
        Builder& set_history_size(std::uint32_t value) noexcept;
        Builder& set_policy(LoggerPolicyConfig value) noexcept;
        Builder& set_throttle(ThrottleConfig value) noexcept;
        Builder& set_worker_thread(nexigen::runtime::ThreadSpec value) noexcept;
        [[nodiscard]] core::Result<ValidatedIceoryx2LoggerConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        struct State;
        std::unique_ptr<State> state_; ///< Compiled staged storage (ADR 0132).

        friend class ValidatedIceoryx2LoggerConfig;
    };

    ValidatedIceoryx2LoggerConfig(const ValidatedIceoryx2LoggerConfig&);
    ValidatedIceoryx2LoggerConfig& operator=(const ValidatedIceoryx2LoggerConfig&);
    ValidatedIceoryx2LoggerConfig(ValidatedIceoryx2LoggerConfig&&) noexcept;
    ValidatedIceoryx2LoggerConfig& operator=(ValidatedIceoryx2LoggerConfig&&) noexcept;
    ~ValidatedIceoryx2LoggerConfig();

    /// @brief Parse and validate an iceoryx2-logger configuration from JSON (cold path).
    [[nodiscard]] static core::Result<ValidatedIceoryx2LoggerConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Validated run-scoped pub/sub service name.
    [[nodiscard]] std::string_view service_name() const noexcept;
    /// @brief Validated canonical application code.
    [[nodiscard]] const core::AppId& app_id() const noexcept;
    /// @brief Validated subscriber/receiver pool size.
    [[nodiscard]] std::uint32_t max_subscribers() const noexcept;
    /// @brief Validated per-subscriber history depth.
    [[nodiscard]] std::uint32_t history_size() const noexcept;
    /// @brief Validated shared logger policy.
    [[nodiscard]] const LoggerPolicyConfig& policy() const noexcept;
    /// @brief Validated window throttle policy.
    [[nodiscard]] const ThrottleConfig& throttle() const noexcept;
    /// @brief Validated worker thread specification.
    [[nodiscard]] const nexigen::runtime::ThreadSpec& worker_thread() const noexcept;

    /// @brief Cold-path diagnostic rendering of every validated field.
    ///
    /// @return The same field order and spelling as the historical logger config.
    /// @note Project mandate 9; the body lives in `iceoryx2_logger_config.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    struct Impl;
    explicit ValidatedIceoryx2LoggerConfig(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_; ///< Compiled immutable storage (ADR 0132).

    friend class Builder;
};

/// @brief Free `to_string` entry point for the validated iceoryx2 config.
///
/// @param cfg Validated config to render.
/// @return Exactly `cfg.to_string()`.
[[nodiscard]] inline std::string to_string(const ValidatedIceoryx2LoggerConfig& cfg) {
    return cfg.to_string();
}

/// @brief Map merged logging settings directly to a validated iceoryx2 config.
[[nodiscard]] core::Result<ValidatedIceoryx2LoggerConfig>
make_validated_iceoryx2_logger_config(const Settings& settings,
                                      std::string_view* failure_field = nullptr) noexcept;

/// @brief Write the validated iceoryx2-logger configuration as JSON (cold path).
void to_json(nlohmann::json& j, const ValidatedIceoryx2LoggerConfig& cfg);

namespace detail {

/// @brief Compiled capacity check for the iceoryx2 logger settings overload.
///
/// Shares the capacity rule with the `check_capacity` template without pulling
/// `logging/settings.hpp` into this header.
/// @note Cold path only (ADR 0132).
[[nodiscard]] core::Status check_iceoryx2_capacity(const Settings& settings,
                                                   std::size_t shard_capacity,
                                                   std::size_t max_threads,
                                                   std::size_t message_capacity) noexcept;

/// @brief Compiled policy view helpers for the inline validated initializer.
///
/// The logger header only forward-declares `LoggerPolicyConfig`; these compiled
/// accessors read its fields without including `logging/logger_options.hpp`.
/// @note Cold path only (ADR 0132).
[[nodiscard]] core::LogLevel
iceoryx2_initial_level(const ValidatedIceoryx2LoggerConfig& cfg) noexcept;
[[nodiscard]] std::uint32_t
iceoryx2_poll_interval_us(const ValidatedIceoryx2LoggerConfig& cfg) noexcept;
[[nodiscard]] const SpamProtectionConfig&
iceoryx2_spam_protection(const ValidatedIceoryx2LoggerConfig& cfg) noexcept;
[[nodiscard]] const ThrottleConfig&
iceoryx2_throttle(const ValidatedIceoryx2LoggerConfig& cfg) noexcept;

} // namespace detail

} // namespace nexigen::logging

#if __has_include(<iox2/iceoryx2.hpp>)
namespace nexigen::logging {

namespace detail {

/// @brief Capacity fields read from a live publish-subscribe service.
///
/// Trivially copyable snapshot of the transport's static configuration. It
/// carries no ownership and is produced only on the cold startup path.
///
/// @note Spec `logging/iceoryx2-logger`, requirement "Log service capacity is a
///       shared contract".
struct LogServiceShape {
    std::uint64_t max_subscribers{0}; ///< Service subscriber limit.
    std::uint64_t max_publishers{0};  ///< Service publisher limit.
    std::uint64_t max_nodes{0};       ///< Service node limit.
    std::uint64_t buffer_depth{0};    ///< Per-subscriber sample depth.
    std::uint64_t history{0};         ///< Publisher history size.
    bool safe_overflow{false};        ///< Oldest-sample eviction flag.

    /// @brief Compare this shape with the shared log-service constants.
    ///
    /// @return `true` when every field equals the shared contract.
    /// @note Cold path only; no allocation and no transport access.
    [[nodiscard]] bool compatible() const noexcept {
        return max_subscribers == kLogServiceMaxSubscribers &&
               max_publishers == kLogServiceMaxPublishers && max_nodes == kLogServiceMaxNodes &&
               buffer_depth == kLogServiceBufferDepth && history == kLogServiceHistoryDepth &&
               safe_overflow == kLogServiceSafeOverflow;
    }

    /// @brief Render the shape for cold-path diagnostics.
    ///
    /// @return Text naming every capacity field.
    /// @note Allocates; cold path only.
    [[nodiscard]] std::string to_string() const {
        std::string out = "LogServiceShape(max_subscribers=" + std::to_string(max_subscribers);
        out += ", max_publishers=" + std::to_string(max_publishers);
        out += ", max_nodes=" + std::to_string(max_nodes);
        out += ", buffer_depth=" + std::to_string(buffer_depth);
        out += ", history=" + std::to_string(history);
        out += ", safe_overflow=" + std::string(safe_overflow ? "true" : "false") + ")";
        return out;
    }
};

/// @brief Free `to_string` mirror for the shape (mandate 9).
///
/// @param shape Shape to render.
/// @return Exactly `shape.to_string()`.
[[nodiscard]] inline std::string to_string(const LogServiceShape& shape) {
    return shape.to_string();
}

/// @brief Read the live log service's capacity shape.
///
/// @param node Node used for the transport query.
/// @param service_name NUL-terminated service name.
/// @return The live shape, or `std::nullopt` when the service is absent, the
///         name is invalid, or the transport cannot read the configuration.
/// @note Cold path only: called during startup before any worker exists.
/// @note Spec `logging/iceoryx2-logger`, requirement "Log service capacity is a
///       shared contract", scenario "Existing incompatible service is
///       rejected".
[[nodiscard]] inline std::optional<LogServiceShape>
query_log_service_shape(com::Node& node, const char* service_name) noexcept {
    if (service_name == nullptr) {
        return std::nullopt;
    }
    const auto name = com::ServiceName::create(service_name);
    if (!name.has_value()) {
        return std::nullopt;
    }
    auto details = iox2::Service<iox2::ServiceType::Ipc>::details(
        name->handle(), node.handle().config(), iox2::MessagingPattern::PublishSubscribe);
    if (!details.has_value() || !details->has_value()) {
        return std::nullopt;
    }
    const auto shape = (*details)->static_details.publish_subscribe();
    return LogServiceShape{shape.max_subscribers(), shape.max_publishers(),
                           shape.max_nodes(),       shape.subscriber_max_buffer_size(),
                           shape.history_size(),    shape.has_safe_overflow()};
}

/// @brief Format the mismatch between the live shape and the shared contract.
///
/// Writes one stable sentence naming both the existing and the required
/// capacities, suitable for a startup error line.
///
/// @param service_name Service name to include (length-bounded in the output).
/// @param shape Existing live shape.
/// @param out Destination buffer.
/// @param cap Capacity of `out` in bytes.
/// @return Bytes written (excluding the NUL), or `0` when the buffer is too
///         small or `out` is null.
/// @note Cold path only; never allocates.
[[nodiscard]] inline std::size_t format_shape_mismatch(std::string_view service_name,
                                                       const LogServiceShape& shape, char* out,
                                                       std::size_t cap) noexcept {
    if (out == nullptr || cap == 0U) {
        return 0U;
    }
    char name[512];
    const std::size_t name_length = service_name.size() < 511U ? service_name.size() : 511U;
    service_name.copy(name, name_length);
    name[name_length] = '\0';
    const int written = std::snprintf(
        out, cap,
        "log service '%.*s' exists with max_subscribers=%llu max_publishers=%llu max_nodes=%llu "
        "buffer_depth=%llu history=%llu safe_overflow=%s; required max_subscribers=%llu "
        "max_publishers=%llu max_nodes=%llu buffer_depth=%llu history=%llu safe_overflow=%s",
        static_cast<int>(name_length), name, static_cast<unsigned long long>(shape.max_subscribers),
        static_cast<unsigned long long>(shape.max_publishers),
        static_cast<unsigned long long>(shape.max_nodes),
        static_cast<unsigned long long>(shape.buffer_depth),
        static_cast<unsigned long long>(shape.history), shape.safe_overflow ? "true" : "false",
        static_cast<unsigned long long>(kLogServiceMaxSubscribers),
        static_cast<unsigned long long>(kLogServiceMaxPublishers),
        static_cast<unsigned long long>(kLogServiceMaxNodes),
        static_cast<unsigned long long>(kLogServiceBufferDepth),
        static_cast<unsigned long long>(kLogServiceHistoryDepth),
        kLogServiceSafeOverflow ? "true" : "false");
    if (written <= 0 || static_cast<std::size_t>(written) >= cap) {
        return 0U;
    }
    return static_cast<std::size_t>(written);
}

} // namespace detail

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
/// @tparam M Meter type; unconstrained here so policy declaration headers can
///         name it with a forward-declared meter, with `MeterLike<M>` enforced
///         through the `LoggerCore`/producer base when the class is instantiated.
/// @note Spec `logging/iceoryx2-logger`, requirement "Worker publishes frames off
///       the hot path".
/// @note Spec `logging/multi-producer`, requirement "Pre-allocated per-thread
///       shard array".
template <std::size_t ShardCapacity = 128, std::size_t MessageCapacity = 128,
          std::size_t MaxThreads = 32, class M = core::NullMeter>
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
    /// @brief Optional borrowed raw-frame spool bound on the cold path.
    std::atomic<com::TelemetrySpool*> spool_{nullptr};
    /// @brief Startup rejection text; empty when initialization succeeded.
    std::array<char, 512> diagnostic_{};

public:
    /// @brief Construction-time configuration accepted by `initialize()`.
    using Config = ValidatedIceoryx2LoggerConfig;
    /// @brief Worker stack for the foreign-runtime (iceoryx2 FFI) start path.
    ///
    /// The Rust service builder uses more stack than the small background
    /// default, so this sink opts into a 1 MiB stack explicitly.
    static constexpr std::size_t worker_stack_size = std::size_t{1U} * 1024U * 1024U;

    /// @brief Construct the logger; `initialize()` must run before logging.
    Iceoryx2Logger() noexcept = default;
    /// @brief Stop the worker before the transport node is released.
    ///
    /// The worker's sink borrows `node_` and `spool_`, which are derived-class
    /// members destroyed before the base `LoggerCore` stops the worker. Quiescing
    /// in the destructor body joins the worker while both are still alive.
    ~Iceoryx2Logger() noexcept { static_cast<void>(quiesce()); }
    /// @brief Copy construction is deleted; shard rings are address-pinned.
    Iceoryx2Logger(const Iceoryx2Logger&) = delete;
    /// @brief Copy assignment is deleted; shard rings are address-pinned.
    Iceoryx2Logger& operator=(const Iceoryx2Logger&) = delete;
    /// @brief Move construction is deleted; shard rings are address-pinned.
    Iceoryx2Logger(Iceoryx2Logger&&) = delete;
    /// @brief Move assignment is deleted; shard rings are address-pinned.
    Iceoryx2Logger& operator=(Iceoryx2Logger&&) = delete;

    /// @brief Bind or clear the optional borrowed telemetry spool on the cold path.
    /// @param spool Spool owned by the caller that must outlive the logger, or null.
    void set_spool(com::TelemetrySpool* spool) noexcept {
        spool_.store(spool, std::memory_order_release);
    }

    /// @brief Initialize the transport from an immutable validated configuration.
    ///
    /// Consumes the read-only accessors directly without revalidating config
    /// invariants: creates the local node, copies the validated identity into
    /// fixed sink storage, prepares the producer policy and starts the pinned
    /// worker. Preserves the same initialization and failure order as the
    /// historical configuration path.
    ///
    /// @param cfg Validated transport configuration.
    /// @param meter Optional borrowed meter for producer counters.
    /// @param spool Optional borrowed telemetry spool bound on the cold path.
    /// @return OK once the worker is running; otherwise the first failure.
    /// @note Spec `logging/validated-config`, requirement "Logger invariants
    ///       have one source and loggers accept validated configs".
    [[nodiscard]] core::Status initialize(const ValidatedIceoryx2LoggerConfig& cfg,
                                          M* meter = nullptr,
                                          com::TelemetrySpool* spool = nullptr) noexcept {
        this->clear_startup_diagnostic();
        if (spool != nullptr) {
            spool_.store(spool, std::memory_order_release);
        }
        if (const core::Status idle = this->ensure_not_running(); !idle) {
            return this->fail(idle);
        }
        if (const core::Status bound = this->bind_meter(meter); !bound) {
            return this->fail(bound);
        }
        return run_validated(cfg);
    }

    /// @brief Initialize from the merged settings file and environment.
    ///
    /// Retained best-effort settings convenience overload: runs the explicit
    /// capacity check, validates the common options through
    /// `make_validated_iceoryx2_logger_config()` into a temporary validated
    /// config and delegates to the validated overload. The temporary starts from
    /// the config defaults, so this overload uses the default service name and
    /// application id; a caller that needs a specific transport identity (the
    /// app policy does) configures it through the nested builder and calls the
    /// validated overload directly.
    ///
    /// @param settings Merged settings produced by the settings layer.
    /// @param meter Optional borrowed meter for producer counters; `nullptr`
    ///        (the default) disables counter creation.
    /// @return OK once the worker is running; `ErrorCode::InvalidArgument` when an
    ///         explicit capacity violates this instantiation, otherwise whatever
    ///         the config overload reports.
    /// @note Spec `logging/logging-settings`, requirement "Settings initialization
    ///       is uniform across loggers".
    [[nodiscard]] core::Status initialize(const Settings& settings, M* meter = nullptr,
                                          com::TelemetrySpool* spool = nullptr) noexcept {
        this->clear_startup_diagnostic();
        if (const core::Status capacity = detail::check_iceoryx2_capacity(
                settings, ShardCapacity, MaxThreads, MessageCapacity);
            !capacity) {
            return this->fail(capacity);
        }
        std::string_view reason{};
        const core::Result<ValidatedIceoryx2LoggerConfig> validated =
            make_validated_iceoryx2_logger_config(settings, &reason);
        if (!validated) {
            return this->fail(std::unexpected(core::ErrorCode::InvalidArgument), reason);
        }
        return initialize(*validated, meter, spool);
    }

    /// @brief Non-terminal suspension: flush, join worker, release transport handles.
    ///
    /// Distinct from terminal `quiesce()`: `resume()` recreates the worker and
    /// transport node from the stored original configuration. No worker thread
    /// or transport handle remains alive while suspended (fork-safe).
    [[nodiscard]] core::Status suspend() noexcept {
        if (suspended_) {
            return {};
        }
        if (!this->worker_.running()) {
            return {};
        }
        const core::Status flushed = this->worker_.flush();
        this->worker_.stop();
        node_.reset();
        suspended_ = true;
        return flushed;
    }

    /// @brief Resume the worker after `suspend()` with the original configuration.
    [[nodiscard]] core::Status resume() noexcept {
        if (!resumable_) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        if (!suspended_) {
            return {};
        }
        if (!node_.has_value()) {
            auto node = com::Node::create();
            if (!node) {
                return std::unexpected(core::ErrorCode::SystemError);
            }
            node_.emplace(std::move(*node));
        }
        const core::Status started =
            this->start_worker_with_stack(resume_thread_, worker_stack_size, resume_settings_,
                                          &this->producer_, &*node_, &spool_);
        if (started) {
            suspended_ = false;
        }
        return started;
    }

    /// @brief Terminal quiescence; ends suspension and blocks resume until re-init.
    [[nodiscard]] core::Status quiesce() noexcept {
        const core::Status result =
            detail::LoggerCore<detail::Iceoryx2Sink<Producer>, ShardCapacity, MessageCapacity,
                               MaxThreads, M>::quiesce();
        suspended_ = false;
        resumable_ = false;
        return result;
    }

    /// @brief Render the logger's state for cold-path diagnostics.
    ///
    /// @return Threshold plus the shard-pool and writer snapshot — shard and
    ///         message capacities, shard count, aggregated pending records,
    ///         per-cause drop totals, whether the writer started, the cumulative
    ///         skipped-record count, and the startup rejection text when
    ///         initialization failed (including an incompatible live service).
    /// @note Mandate 9 (`to_string`), and spec `logging/iceoryx2-logger`,
    ///       requirement "Iceoryx2 logger diagnostics"; `logging/logger-concept`,
    ///       requirement "Diagnostic strings expose startup and skips". Never
    ///       call this on a hot path.
    [[nodiscard]] std::string to_string() const {
        return this->finish_to_string("Iceoryx2Logger", true);
    }

private:
    /// @brief Start the transport from an already validated config.
    ///
    /// Assumes the caller stored the spool, checked not-running and bound the
    /// meter; creates the node and starts the worker from validated accessors.
    [[nodiscard]] core::Status run_validated(const ValidatedIceoryx2LoggerConfig& cfg) noexcept {
        auto node = com::Node::create();
        if (!node) {
            return this->fail(std::unexpected(core::ErrorCode::SystemError));
        }
        node_.emplace(std::move(*node));

        // Reject an existing service created with a different capacity shape
        // before the worker starts: the transport would otherwise fail the
        // publisher creation with a generic error and no values.
        if (!verify_existing_service_shape(cfg.service_name())) {
            return this->fail(std::unexpected(core::ErrorCode::SystemError),
                              std::string_view(diagnostic_.data()));
        }

        typename Sink::Settings settings{};
        detail::copy_into(cfg.service_name(), settings.service_name, settings.service_name_len);
        std::memcpy(settings.app_id, cfg.app_id().data(), sizeof(settings.app_id));
        settings.max_subscribers = cfg.max_subscribers();
        settings.history_size = cfg.history_size();

        const core::Status prepared = this->prepare(
            detail::iceoryx2_poll_interval_us(cfg), detail::iceoryx2_initial_level(cfg),
            detail::iceoryx2_spam_protection(cfg), &detail::iceoryx2_throttle(cfg));
        if (!prepared) {
            return this->fail(prepared);
        }
        const nexigen::runtime::ThreadSpec& thread = cfg.worker_thread();
        const core::Status started = this->start_worker_with_stack(
            thread, worker_stack_size, settings, &this->producer_, &*node_, &spool_);
        if (started) {
            resume_thread_ = thread;
            resume_settings_ = settings;
            resumable_ = true;
            suspended_ = false;
        }
        return this->fail(started);
    }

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
    [[nodiscard]] bool verify_existing_service_shape(std::string_view service_name) noexcept {
        if (!node_.has_value()) {
            return true; // the sink surfaces the missing node
        }
        const std::string owned(service_name);
        const auto shape = detail::query_log_service_shape(*node_, owned.c_str());
        if (!shape.has_value() || shape->compatible()) {
            return true;
        }
        static_cast<void>(detail::format_shape_mismatch(service_name, *shape, diagnostic_.data(),
                                                        diagnostic_.size()));
        return false;
    }

    /// @brief Stored sink settings used to recreate the worker on resume.
    typename Sink::Settings resume_settings_{};
    /// @brief Stored worker thread spec used to recreate the worker on resume.
    nexigen::runtime::ThreadSpec resume_thread_{};
    /// @brief Whether initialization succeeded and resume() can recreate the worker.
    bool resumable_{false};
    /// @brief Whether the logger is currently suspended.
    bool suspended_{false};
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

} // namespace nexigen::logging
#endif
