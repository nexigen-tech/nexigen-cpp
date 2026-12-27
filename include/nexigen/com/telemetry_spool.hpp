// nexigen::com — bounded raw-frame telemetry spool with fail-open replay.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/com/telemetry_spool_config.hpp>
#include <nexigen/com/telemetry_stream_kind.hpp>
#include <nexigen/core/result.hpp>

namespace nexigen::com {

/// @brief File magic at the start of a telemetry spool file ("NXSP").
inline constexpr std::uint32_t kTelemetrySpoolFileMagic = 0x4E585350U;
/// @brief File magic at the start of every spool record ("NXSR").
inline constexpr std::uint32_t kTelemetrySpoolRecordMagic = 0x4E585352U;
/// @brief Spool format version.
///
/// Version 2 carries the 8192-byte payload capacity for the labelled/gap
/// `MetricFrame`; files from an older version reinitialize as a fresh ring.
inline constexpr std::uint16_t kTelemetrySpoolVersion = 2U;
/// @brief Fixed spool file header size in bytes.
inline constexpr std::size_t kTelemetrySpoolHeaderSize = 64U;
/// @brief Fixed spool record header size in bytes.
inline constexpr std::size_t kTelemetrySpoolRecordHeaderSize = 64U;
/// @brief Maximum payload bytes carried by one spooled frame.
inline constexpr std::size_t kTelemetrySpoolMaxPayload = 8192U;
/// @brief Fixed number of per-producer SPSC shards.
inline constexpr std::size_t kTelemetrySpoolShards = 4U;
/// @brief Slots per SPSC shard.
inline constexpr std::size_t kTelemetrySpoolShardCapacity = 32U;
/// @brief Maximum number of records replayed in one chunk.
inline constexpr std::size_t kTelemetrySpoolReplayChunk = 64U;

/// @brief Operational mode of the spool state machine.
enum class TelemetrySpoolMode : std::uint8_t {
    Live,      ///< Fresh recorder heartbeat; frames are not spooled.
    Buffering, ///< Heartbeat absent/stale; frames are appended to the spool.
    Replaying, ///< Heartbeat present; buffered records are replayed in order.
};

/// @brief One fixed-size spooled frame stored in a producer shard.
struct alignas(8) SpooledFrame {
    TelemetryStreamKind kind{TelemetryStreamKind::Log};         ///< Frame kind.
    TransportHeader header{};                                   ///< Original transport header.
    std::uint32_t payload_size{0};                              ///< Valid bytes in `payload`.
    std::array<std::byte, kTelemetrySpoolMaxPayload> payload{}; ///< Raw frame bytes.
};

static_assert(sizeof(TelemetryStreamKind) == 1U, "stream kind is one wire byte");
static_assert(sizeof(SpooledFrame::payload) == 8192U, "payload capacity is fixed at 8192 bytes");
static_assert(sizeof(SpooledFrame::payload) == kTelemetrySpoolMaxPayload);

/// @brief Replay callback for one stored raw frame.
using TelemetrySpoolReplayCallback = void (*)(void* context, TelemetryStreamKind kind,
                                              const TransportHeader& header,
                                              std::span<const std::byte> payload) noexcept;
/// @brief Replay callback invoked once after a non-empty chunk was delivered.
using TelemetrySpoolChunkCallback = void (*)(void* context) noexcept;

/// @brief File-backed bounded ring spool for raw telemetry frames.
///
/// The hot path (`observe_frame`) is wait-free and allocation-free: it copies a
/// frame into one of four per-producer SPSC shards. A background worker drains
/// the shards into the ring file while the recorder is unavailable and replays
/// records in `spool_seq` order once a fresh heartbeat returns.
///
/// @note Spec `com/telemetry-spool`.
class TelemetrySpool {
public:
    TelemetrySpool() noexcept;
    ~TelemetrySpool();

    TelemetrySpool(const TelemetrySpool&) = delete;
    TelemetrySpool& operator=(const TelemetrySpool&) = delete;
    TelemetrySpool(TelemetrySpool&&) = delete;
    TelemetrySpool& operator=(TelemetrySpool&&) = delete;

    /// @brief Open/scan the file and start the worker from a validated config.
    ///
    /// Consumes the validated accessors directly without re-running config
    /// invariants.
    ///
    /// @param config Immutable validated spool configuration.
    /// @return OK, or `SystemError`/worker-start error.
    /// @note Spec `com/spool-config-api`, requirement "TelemetrySpool and
    ///       callers consume validated configs".
    [[nodiscard]] core::Status open(const ValidatedTelemetrySpoolConfig& config) noexcept;

    /// @brief Validate raw configuration, open/scan the file, and start the worker.
    ///
    /// Delegates through `make_validated_telemetry_spool_config()`, preserving
    /// the historical `InvalidArgument`/`SystemError` behavior.
    ///
    /// @param config Raw spool path, byte budget, and worker specification.
    /// @return OK, or `InvalidArgument`/`SystemError`.
    [[nodiscard]] core::Status open(const TelemetrySpoolConfig& config) noexcept;

    /// @brief Stop the worker and close the file; safe to call repeatedly.
    void close() noexcept;

    /// @brief Whether the spool file is currently open.
    [[nodiscard]] bool is_open() const noexcept;

    /// @brief Directly append one record to the ring file (cold/background path).
    /// @return OK, or an error when the file is unavailable or the frame is too large.
    [[nodiscard]] core::Status append_record(TelemetryStreamKind kind,
                                             const TransportHeader& header,
                                             std::span<const std::byte> payload) noexcept;

    /// @brief Offer a frame from a telemetry worker (wait-free, allocation-free).
    ///
    /// In `Live` mode this returns immediately. In `Buffering`/`Replaying` the
    /// frame is copied into the calling producer's fixed shard; a full shard
    /// drops the frame and increments `dropped()`.
    void observe_frame(TelemetryStreamKind kind, const TransportHeader& header,
                       std::span<const std::byte> payload) noexcept;

    /// @brief Report an observed recorder heartbeat (false = absent/stale).
    void set_recorder_ready(bool ready) noexcept;

    /// @brief Begin a live publication lease when the spool is in live mode.
    ///
    /// Returns `true` only when the mode is `Live`; the caller must then call
    /// `end_live_publish()` after the transport send. The spool waits for all
    /// in-flight leases to end before it starts replaying on its worker thread.
    [[nodiscard]] bool begin_live_publish() noexcept;
    /// @brief Release a lease acquired by `begin_live_publish()`.
    void end_live_publish() noexcept;

    /// @brief Bind the typed replay callbacks on the cold path.
    ///
    /// Replaces every previously registered replay callback pair with this one.
    void set_replay_callbacks(TelemetrySpoolReplayCallback frame_callback,
                              TelemetrySpoolChunkCallback chunk_callback, void* context) noexcept;

    /// @brief Add or replace the replay callbacks registered for `context`.
    ///
    /// Allows a shared spool to feed more than one typed publisher (for example
    /// the logger and the metric sink) without one overwriting the other. The
    /// entry is replaced in place when `context` is already registered.
    void add_replay_callbacks(TelemetrySpoolReplayCallback frame_callback,
                              TelemetrySpoolChunkCallback chunk_callback, void* context) noexcept;

    /// @brief Remove the replay callbacks registered for `context`.
    ///
    /// Waits for an in-flight replay callback to finish before returning, so the
    /// caller may safely release the callback context immediately afterwards.
    void remove_replay_callbacks(void* context) noexcept;

    /// @brief Current state-machine mode.
    [[nodiscard]] TelemetrySpoolMode mode() const noexcept;

    /// @brief Monotonic count of frames appended to the file.
    [[nodiscard]] std::uint64_t appended() const noexcept;
    /// @brief Monotonic count of frames published by replay.
    [[nodiscard]] std::uint64_t replayed() const noexcept;
    /// @brief Monotonic count of dropped/overwritten frames.
    [[nodiscard]] std::uint64_t dropped() const noexcept;
    /// @brief Bytes skipped while scanning/replaying a corrupt or truncated tail.
    [[nodiscard]] std::uint64_t skipped_bytes() const noexcept;
    /// @brief Whether the spool is in degraded (I/O-failed) mode.
    [[nodiscard]] bool degraded() const noexcept;
    /// @brief Whether the configured worker spec failed in `BestEffort` mode.
    ///
    /// @return `true` when the last successful open saw a partial/absolute
    ///         worker-spec application failure that degraded placement only.
    [[nodiscard]] bool worker_spec_failed() const noexcept;
    /// @brief Number of valid records currently buffered on disk.
    [[nodiscard]] std::uint64_t buffered_records() const noexcept;

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/// @brief Free `to_string` helper mirroring the member.
[[nodiscard]] inline std::string to_string(const TelemetrySpool& spool) {
    return spool.to_string();
}

} // namespace nexigen::com

/// @brief `std::formatter` for the telemetry spool diagnostic.
template <> struct std::formatter<nexigen::com::TelemetrySpool> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::com::TelemetrySpool& spool, Ctx& ctx) const {
        const std::string text = spool.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
