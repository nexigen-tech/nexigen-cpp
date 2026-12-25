// nexigen::observe — fixed 2 MiB own-log console ring.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/core/log_level.hpp>
#include <nexigen/observe/observe_log_record.hpp>

namespace nexigen::observe {

/// @brief Role shards of the console ring (main, collector, http, 5 reserved).
enum class ObserveRole : std::uint8_t {
    Main = 0,
    Collector = 1,
    Http = 2,
};

/// @brief Fixed layout numbers of the console ring.
inline constexpr std::size_t kObserveConsoleShards = 8U;
inline constexpr std::size_t kObserveConsoleSlotsPerShard = 256U;
inline constexpr std::size_t kObserveConsoleSlotBytes = 1024U;
inline constexpr std::size_t kObserveConsoleMessageBytes = 960U;
inline constexpr std::size_t kObserveConsoleHeadBytes = 64U;
inline constexpr std::size_t kObserveConsoleStorageBytes =
    kObserveConsoleShards *
    (kObserveConsoleHeadBytes + kObserveConsoleSlotsPerShard * kObserveConsoleSlotBytes);
static_assert(kObserveConsoleStorageBytes == 2097664U, "console ring fixed layout");

/// @brief One seqlock slot of the console ring.
struct alignas(64) ObserveLogSlot {
    std::atomic<std::uint64_t> seq{0};           ///< Odd while writing, even when stable.
    std::uint64_t mono_ns{0};                    ///< Monotonic-raw timestamp.
    std::int64_t utc_ns{INT64_MIN};              ///< Nullable UTC timestamp.
    std::uint32_t file_line{0};                  ///< Source line.
    std::uint32_t message_len{0};                ///< Valid message bytes.
    std::uint8_t level{0};                       ///< core::LogLevel value.
    std::uint8_t padding[31]{};                  ///< Reserved; zero.
    char message[kObserveConsoleMessageBytes]{}; ///< UTF-8 message, NUL-terminated.
};
static_assert(sizeof(ObserveLogSlot) == kObserveConsoleSlotBytes, "console slot layout");

/// @brief One producer shard: 64-byte head + 256 fixed slots.
struct alignas(64) ObserveConsoleShard {
    std::atomic<std::uint64_t> head{0};                   ///< Per-shard published record count.
    ObserveLogSlot slots[kObserveConsoleSlotsPerShard]{}; ///< Overwrite-oldest slots.
};
static_assert(sizeof(ObserveConsoleShard) == 262208U, "console shard layout");

/// @brief Result of one bounded console ring read.
struct ObserveConsoleBatch {
    std::vector<ObserveLogRecord> records{}; ///< Sorted stable records.
    std::uint64_t next_seq{0};               ///< Cursor to pass as next `after_seq`.
    std::uint64_t dropped{0};                ///< Cumulative overwritten slot count.
    bool gap{false};                         ///< Cursor predates retained window.
};

/// @brief Truncate `text` to at most `limit` bytes on a UTF-8 boundary.
[[nodiscard]] std::string_view utf8_truncate(std::string_view text, std::size_t limit) noexcept;

/// @brief Fixed preallocated per-role wait-free console ring.
class ObserveConsoleRing {
public:
    ObserveConsoleRing() noexcept = default;
    ObserveConsoleRing(const ObserveConsoleRing&) = delete;
    ObserveConsoleRing& operator=(const ObserveConsoleRing&) = delete;

    /// @brief Publish one record into a shard (wait-free, no allocation).
    void publish(ObserveRole role, std::uint64_t mono_ns, std::int64_t utc_ns, core::LogLevel level,
                 std::uint32_t file_line, std::string_view message) noexcept;

    /// @brief Read records with global sequence newer than `after_seq`.
    [[nodiscard]] ObserveConsoleBatch read_after(std::uint64_t after_seq, core::LogLevel min_level,
                                                 std::uint32_t limit) const;

    /// @brief Latest published global sequence (0 when empty).
    [[nodiscard]] std::uint64_t latest_seq() const noexcept;
    /// @brief Total cumulative overwritten slots across shards.
    [[nodiscard]] std::uint64_t dropped_total() const noexcept;
    /// @brief Build a record from a slot copy for SSE/API use.
    [[nodiscard]] std::vector<ObserveLogRecord> recent(std::uint32_t limit) const;
    /// @brief Fixed storage size in bytes.
    [[nodiscard]] static constexpr std::size_t storage_bytes() noexcept {
        return sizeof(std::array<ObserveConsoleShard, kObserveConsoleShards>);
    }

private:
    bool read_slot(std::size_t shard, std::size_t slot, ObserveLogRecord& out) const noexcept;

    std::array<ObserveConsoleShard, kObserveConsoleShards> shards_{};
    std::array<std::atomic<std::uint64_t>, kObserveConsoleShards> dropped_{};
    std::array<std::atomic<std::uint64_t>, kObserveConsoleShards> dropped_max_seq_{};
    std::atomic<std::uint64_t> next_seq_{1};
};

} // namespace nexigen::observe
