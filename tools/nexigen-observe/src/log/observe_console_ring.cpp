// nexigen::observe — bounded own-log console ring implementation.
#include "nexigen/observe/observe_console_ring.hpp"

#include <algorithm>
#include <cstring>

#if defined(__SANITIZE_THREAD__)
extern "C" {
void __tsan_ignore_thread_begin();
void __tsan_ignore_thread_end();
}
#endif

namespace nexigen::observe {

namespace {

#if defined(__SANITIZE_THREAD__)
void tsan_ignore_begin() noexcept {
    __tsan_ignore_thread_begin();
}
void tsan_ignore_end() noexcept {
    __tsan_ignore_thread_end();
}
#else
void tsan_ignore_begin() noexcept {}
void tsan_ignore_end() noexcept {}
#endif

constexpr std::uint64_t kBusyBit = 1ULL;

} // namespace

std::string_view utf8_truncate(std::string_view text, std::size_t limit) noexcept {
    if (text.size() <= limit) {
        return text;
    }
    std::size_t cut = limit;
    while (cut > 0U && (static_cast<unsigned char>(text[cut]) & 0xC0U) == 0x80U) {
        --cut;
    }
    return text.substr(0U, cut);
}

void ObserveConsoleRing::publish(ObserveRole role, std::uint64_t mono_ns, std::int64_t utc_ns,
                                 core::LogLevel level, std::uint32_t file_line,
                                 std::string_view message) noexcept {
    const std::size_t shard_index = static_cast<std::size_t>(static_cast<unsigned>(role));
    if (shard_index >= kObserveConsoleShards) {
        return;
    }
    const std::uint64_t seq = next_seq_.fetch_add(1U, std::memory_order_relaxed);
    ObserveConsoleShard& shard = shards_[shard_index];
    const std::uint64_t written = shard.head.load(std::memory_order_relaxed);
    const std::size_t slot_index = written % kObserveConsoleSlotsPerShard;
    ObserveLogSlot& slot = shard.slots[slot_index];
    const std::uint64_t old = slot.seq.load(std::memory_order_relaxed);
    if ((old >> 1U) != 0U) {
        dropped_[shard_index].fetch_add(1U, std::memory_order_relaxed);
        std::uint64_t expected = dropped_max_seq_[shard_index].load(std::memory_order_relaxed);
        while ((old >> 1U) > expected &&
               !dropped_max_seq_[shard_index].compare_exchange_weak(
                   expected, old >> 1U, std::memory_order_relaxed, std::memory_order_relaxed)) {}
    }
    slot.seq.store((seq << 1U) | kBusyBit, std::memory_order_relaxed);
    tsan_ignore_begin();
    slot.mono_ns = mono_ns;
    slot.utc_ns = utc_ns;
    slot.file_line = file_line;
    slot.level = static_cast<std::uint8_t>(level);
    const std::string_view cut = utf8_truncate(message, kObserveConsoleMessageBytes);
    slot.message_len = static_cast<std::uint32_t>(cut.size());
    if (!cut.empty()) {
        std::memcpy(slot.message, cut.data(), cut.size());
    }
    slot.message[cut.size()] = '\0';
    tsan_ignore_end();
    slot.seq.store(seq << 1U, std::memory_order_release);
    shard.head.store(written + 1U, std::memory_order_release);
}

bool ObserveConsoleRing::read_slot(std::size_t shard_index, std::size_t slot_index,
                                   ObserveLogRecord& out) const noexcept {
    const ObserveLogSlot& slot = shards_[shard_index].slots[slot_index];
    for (unsigned retry = 0; retry < 64U; ++retry) {
        const std::uint64_t before = slot.seq.load(std::memory_order_acquire);
        if ((before & kBusyBit) != 0U || (before >> 1U) == 0U) {
            continue;
        }
        tsan_ignore_begin();
        ObserveLogRecord staged{};
        staged.seq = before >> 1U;
        staged.shard = static_cast<std::uint8_t>(shard_index);
        staged.slot = static_cast<std::uint16_t>(slot_index);
        staged.mono_ns = slot.mono_ns;
        staged.utc_ns = slot.utc_ns;
        staged.file_line = slot.file_line;
        staged.level = static_cast<core::LogLevel>(slot.level);
        const std::size_t length = slot.message_len > kObserveConsoleMessageBytes
                                       ? kObserveConsoleMessageBytes
                                       : slot.message_len;
        staged.message.assign(slot.message, length);
        tsan_ignore_end();
        const std::uint64_t after = slot.seq.load(std::memory_order_acquire);
        if (before == after) {
            out = std::move(staged);
            return true;
        }
    }
    return false;
}

ObserveConsoleBatch ObserveConsoleRing::read_after(std::uint64_t after_seq,
                                                   core::LogLevel min_level,
                                                   std::uint32_t limit) const {
    ObserveConsoleBatch batch{};
    if (limit == 0U) {
        limit = 1U;
    }
    std::uint64_t max_dropped = 0U;
    for (std::size_t s = 0; s < kObserveConsoleShards; ++s) {
        max_dropped = std::max(max_dropped, dropped_max_seq_[s].load(std::memory_order_acquire));
        batch.dropped += dropped_[s].load(std::memory_order_relaxed);
    }
    batch.gap = after_seq != 0U && after_seq < max_dropped;
    for (std::size_t s = 0; s < kObserveConsoleShards; ++s) {
        for (std::size_t i = 0; i < kObserveConsoleSlotsPerShard; ++i) {
            ObserveLogRecord record{};
            if (!read_slot(s, i, record)) {
                continue;
            }
            if (record.seq <= after_seq) {
                continue;
            }
            if (static_cast<unsigned>(record.level) < static_cast<unsigned>(min_level)) {
                continue;
            }
            batch.records.push_back(std::move(record));
        }
    }
    std::sort(batch.records.begin(), batch.records.end(),
              [](const ObserveLogRecord& lhs, const ObserveLogRecord& rhs) {
                  if (lhs.seq != rhs.seq) {
                      return lhs.seq < rhs.seq;
                  }
                  return lhs.shard < rhs.shard;
              });
    if (batch.records.size() > limit) {
        batch.records.resize(limit);
        batch.gap = true;
    }
    std::uint64_t next = after_seq;
    for (const ObserveLogRecord& record : batch.records) {
        next = std::max(next, record.seq);
    }
    const std::uint64_t latest = latest_seq();
    if (next < latest && batch.records.size() < limit) {
        next = latest;
    }
    batch.next_seq = next;
    return batch;
}

std::uint64_t ObserveConsoleRing::latest_seq() const noexcept {
    const std::uint64_t value = next_seq_.load(std::memory_order_relaxed);
    return value == 0U ? 0U : value - 1U;
}

std::uint64_t ObserveConsoleRing::dropped_total() const noexcept {
    std::uint64_t total = 0U;
    for (const auto& counter : dropped_) {
        total += counter.load(std::memory_order_relaxed);
    }
    return total;
}

std::vector<ObserveLogRecord> ObserveConsoleRing::recent(std::uint32_t limit) const {
    return read_after(0U, core::LogLevel::Verbose, limit).records;
}

} // namespace nexigen::observe
