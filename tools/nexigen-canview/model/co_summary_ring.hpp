// nexigen-canview — bounded, sparse CANopen presentation journal.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace nexigen::canview {

/// @brief One sparse CANopen presentation summary keyed by record sequence.
struct CoSummaryEntry {
    std::uint64_t seq{0};   ///< Absolute record sequence.
    std::uint16_t index{0}; ///< Object index.
    std::uint8_t subindex{0}; ///< Object subindex.
    std::uint8_t kind{0};   ///< Summary kind; `completed_write` today.
    std::uint16_t size{0};  ///< Written byte count.
    std::uint8_t pad[2]{};  ///< Reserved.

    /// @brief Kind value for a completed SDO write.
    static constexpr std::uint8_t completed_write{1U};
};

/// @brief Fixed ring of stateful CANopen presentation summaries.
///
/// Only data that cannot be reconstructed from the frame is stored: today the
/// completed-SDO-write size. Entries are appended in increasing `seq`; lookups
/// binary-search the logical order.
class CoSummaryRing {
public:
    /// @brief Maximum retained summaries (1 MiB total).
    static constexpr std::size_t capacity{65'536U};

    /// @brief Drop every entry.
    void clear() noexcept;

    /// @brief Append one summary; the oldest entry is evicted when full.
    /// @param seq Absolute record sequence.
    /// @param entry Summary to retain.
    void append(std::uint64_t seq, const CoSummaryEntry& entry) noexcept;

    /// @brief Find the summary for one record.
    /// @param seq Absolute record sequence.
    /// @return Entry or `nullptr`.
    [[nodiscard]] const CoSummaryEntry* find(std::uint64_t seq) const noexcept;

    /// @brief Retained summaries.
    /// @return Count.
    [[nodiscard]] std::size_t size() const noexcept { return count_; }

private:
    std::array<CoSummaryEntry, capacity> entries_{}; ///< Ring storage.
    std::size_t head_{0};                            ///< Oldest entry.
    std::size_t count_{0};                           ///< Retained entries.
};

} // namespace nexigen::canview
