// nexigen::observe — bounded single-writer live ring, cells, and event ring.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/observe/gap_reason.hpp>
#include <nexigen/observe/live_ring_config.hpp>
#include <nexigen/observe/time_series.hpp>

namespace nexigen::observe {

/// @brief Fixed default capacities from the design layout table.
inline constexpr std::size_t kLiveDefaultMaxSeries = 128U;
inline constexpr std::size_t kLiveDefaultWindowSamples = 3600U;
inline constexpr std::size_t kLiveEventSlots = 2048U;
inline constexpr std::size_t kLiveGapSlots = 32U;
inline constexpr std::size_t kLiveStatusCells = 8U;
inline constexpr std::size_t kLiveStatusDataBytes = 16384U;
inline constexpr std::size_t kLiveHostDataBytes = 65536U;
inline constexpr std::size_t kLiveEventPayloadBytes = 992U;

/// @brief Live status cell kinds.
enum class LiveCellKind : std::uint8_t {
    Em = 0,
    Phm = 1,
    Sm = 2,
    Recorder = 3,
    TimeBase = 4,
    Derived = 5,
    Bridge = 6,
    Probe = 7,
};

/// @brief Fixed ring header.
struct alignas(64) RingHeader {
    std::atomic<std::uint64_t> tail{0};
    std::atomic<std::uint64_t> dropped{0};
    std::atomic<std::uint64_t> resync_epoch{0};
    std::uint8_t pad[40]{};
};
static_assert(sizeof(RingHeader) == 64U);

/// @brief Fixed event ring slot.
struct alignas(64) EventRingSlot {
    std::atomic<std::uint64_t> seq{0};
    std::uint64_t mono_ns{0};
    std::uint64_t utc_ns{0};
    std::uint16_t kind{0};
    std::uint16_t flags{0};
    std::uint32_t payload_size{0};
    std::byte payload[kLiveEventPayloadBytes]{};
};
static_assert(sizeof(EventRingSlot) == 1024U);

/// @brief Per-series metadata and sequence counters.
struct alignas(64) SeriesMeta {
    std::atomic<std::uint64_t> write_seq{0};
    std::atomic<std::uint64_t> gap_epoch{0};
    std::uint64_t first_mono_ns{0};
    std::uint64_t reserved[5]{};
};
static_assert(sizeof(SeriesMeta) == 64U);

/// @brief Fixed 64-byte metric point/stats slot.
struct alignas(8) MetricPointSlot {
    std::atomic<std::uint64_t> seq{0};
    std::int64_t t_mono_ns{0};
    std::int64_t t_utc_ns{INT64_MIN};
    double value{0.0};
    double min_value{0.0};
    double max_value{0.0};
    double stddev{0.0};
    std::uint64_t count{0};
};
static_assert(sizeof(MetricPointSlot) == 64U);
static_assert(alignof(MetricPointSlot) == 8U);

/// @brief Fixed gap slot.
struct alignas(8) SeriesGapSlot {
    std::int64_t start_mono_ns{0};
    std::int64_t end_mono_ns{0};
    std::uint8_t reason{0};
    std::uint8_t pad[7]{};
};
static_assert(sizeof(SeriesGapSlot) == 24U);

/// @brief Fixed status cell (seqlock word + bounded payload).
struct alignas(64) StatusCell {
    std::atomic<std::uint64_t> seq{0};
    std::uint8_t pad[56]{};
    std::byte data[kLiveStatusDataBytes]{};
};
static_assert(sizeof(StatusCell) == 16448U);

/// @brief Fixed host cell.
struct alignas(64) HostCell {
    std::atomic<std::uint64_t> seq{0};
    std::uint8_t pad[56]{};
    std::byte data[kLiveHostDataBytes]{};
};
static_assert(sizeof(HostCell) == 65600U);

/// @brief One sample appended to a series.
struct LiveSample {
    std::int64_t t_mono_ns{0};
    std::int64_t t_utc_ns{INT64_MIN};
    double value{0.0};
    bool has_stats{false};
    double min_value{0.0};
    double max_value{0.0};
    double stddev{0.0};
    std::uint64_t count{0};
};

/// @brief Event ring read result.
struct LiveEventRecord {
    std::uint64_t seq{0};
    std::uint64_t mono_ns{0};
    std::uint64_t utc_ns{0};
    std::uint16_t kind{0};
    std::uint16_t flags{0};
    std::vector<std::byte> payload{};
};

/// @brief Bounded single-writer live model with fixed preallocated arrays.
class LiveRing {
public:
    explicit LiveRing(const LiveRingConfig& config);
    ~LiveRing();
    LiveRing(const LiveRing&) = delete;
    LiveRing& operator=(const LiveRing&) = delete;
    LiveRing(LiveRing&&) noexcept;
    LiveRing& operator=(LiveRing&&) noexcept;

    /// @brief Admit a series by name/labels; returns id or -1 when budget exceeded.
    [[nodiscard]] std::int32_t admit_series(std::string_view name, std::string_view labels);
    /// @brief Find an admitted series id by name (-1 when absent).
    [[nodiscard]] std::int32_t find_series(std::string_view name) const noexcept;
    /// @brief Number of admitted series.
    [[nodiscard]] std::size_t series_count() const noexcept;
    /// @brief Name of a series id (empty when invalid).
    [[nodiscard]] std::string_view series_name(std::uint32_t id) const noexcept;
    /// @brief Labels of a series id.
    [[nodiscard]] std::string_view series_labels(std::uint32_t id) const noexcept;

    /// @brief Append one point (no allocation; single writer only).
    void append_point(std::uint32_t series_id, const LiveSample& sample) noexcept;
    /// @brief Append one explicit gap marker (no allocation; single writer only).
    void append_gap(std::uint32_t series_id, GapReason reason, std::int64_t start_mono_ns,
                    std::int64_t end_mono_ns) noexcept;
    /// @brief Append one compact event marker (no allocation; single writer only).
    void publish_event(std::uint16_t kind, std::uint16_t flags, std::uint64_t mono_ns,
                       std::uint64_t utc_ns, std::span<const std::byte> payload) noexcept;

    /// @brief Cold-path stable copy of one series' retained samples/gaps.
    [[nodiscard]] TimeSeries read_series(std::uint32_t series_id) const;
    /// @brief Cold-path read of events after `after_seq`.
    [[nodiscard]] std::vector<LiveEventRecord> read_events(std::uint64_t after_seq,
                                                           std::size_t limit) const;
    /// @brief Write a status cell snapshot (seqlock).
    void write_status_cell(LiveCellKind kind, std::span<const std::byte> data) noexcept;
    /// @brief Read a status cell snapshot (empty on failure/unwritten).
    [[nodiscard]] bool read_status_cell(LiveCellKind kind, std::vector<std::byte>& out) const;
    /// @brief Write the host cell snapshot (seqlock).
    void write_host_cell(std::span<const std::byte> data) noexcept;
    /// @brief Read the host cell snapshot.
    [[nodiscard]] bool read_host_cell(std::vector<std::byte>& out) const;

    /// @brief Ring header (single writer counters).
    [[nodiscard]] const RingHeader& header() const noexcept { return *header_; }
    /// @brief Configuration.
    [[nodiscard]] const LiveRingConfig& config() const noexcept { return config_; }
    /// @brief Window samples allocated.
    [[nodiscard]] std::size_t window_samples() const noexcept { return window_samples_; }

private:
    struct Storage;
    LiveRingConfig config_{};
    std::unique_ptr<Storage> storage_;
    std::size_t window_samples_{kLiveDefaultWindowSamples};
    std::size_t series_capacity_{kLiveDefaultMaxSeries};
    std::unique_ptr<RingHeader> header_;
};

} // namespace nexigen::observe
