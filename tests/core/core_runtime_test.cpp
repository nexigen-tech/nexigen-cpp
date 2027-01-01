// Tests nexigen::core — ShardPool/sink_pack/sink_io/affinity group.
#include "core_test_support.hpp"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <nexigen/runtime/worker_thread.hpp>
#include <nexigen/runtime/worker_tuning.hpp>
#include <nexigen/metrics/detail/affinity.hpp>
#include <nexigen/tracing/detail/affinity.hpp>

#if defined(__linux__)
#include <sys/prctl.h>
#endif

namespace {

bool has_private_cpu_conversion(const char* path) noexcept {
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    constexpr std::size_t overlap = 9U;
    char buffer[4096U + 16U]{};
    std::size_t carried = 0U;
    bool found = false;
    for (;;) {
        const ssize_t got = ::read(fd, buffer + carried, 4096U);
        if (got < 0) {
            break;
        }
        const std::size_t size = carried + static_cast<std::size_t>(got);
        buffer[size] = '\0';
        if (std::strstr(buffer, "CPU_ZERO(&") != nullptr ||
            std::strstr(buffer, "CPU_SET(") != nullptr) {
            found = true;
            break;
        }
        if (got == 0) {
            break;
        }
        const std::size_t next = size < overlap ? size : overlap;
        std::memmove(buffer, buffer + size - next, next);
        carried = next;
    }
    ::close(fd);
    return found;
}

bool is_source_name(const char* name) noexcept {
    const char* dot = std::strrchr(name, '.');
    return dot != nullptr && (std::strcmp(dot, ".hpp") == 0 || std::strcmp(dot, ".cpp") == 0);
}

bool scan_private_cpu_conversion_tree(const char* directory_path, const char* allowed_path,
                                      char* offender, std::size_t offender_size) noexcept {
    DIR* directory = ::opendir(directory_path);
    if (directory == nullptr) {
        return false;
    }
    bool found = false;
    while (!found) {
        const dirent* entry = ::readdir(directory);
        if (entry == nullptr) {
            break;
        }
        if (std::strcmp(entry->d_name, ".") == 0 || std::strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        char path[4096]{};
        if (std::snprintf(path, sizeof(path), "%s/%s", directory_path, entry->d_name) <= 0) {
            continue;
        }
        struct stat info{};
        if (::lstat(path, &info) != 0) {
            continue;
        }
        if (S_ISDIR(info.st_mode)) {
            found = scan_private_cpu_conversion_tree(path, allowed_path, offender, offender_size);
            continue;
        }
        if (!S_ISREG(info.st_mode) || std::strcmp(path, allowed_path) == 0) {
            continue;
        }
        if (!is_source_name(entry->d_name)) {
            continue;
        }
        if (has_private_cpu_conversion(path)) {
            found = true;
            std::snprintf(offender, offender_size, "%s", path);
        }
    }
    ::closedir(directory);
    return found;
}

// --- ShardPool TLS-cache bounds (change fix-p1-races-process-correctness,
// spec logging/multi-producer "Thread-local slot registration", scenario
// "TLS cache exhaustion drops without burning registration slots"):
// 8 distinct pools per thread are cached wait-free; a ninth pool takes the
// counted slot_exhausted drop WITHOUT advancing the registration counter per
// record (analysis #10: the old size-4 map burned one global slot per emit).
void test_shard_pool_tls_cache() {
    using Pool = nexigen::runtime::ShardPool<std::uint64_t, 8, 16>;
    std::vector<std::unique_ptr<Pool>> pools;
    pools.reserve(9);
    std::vector<std::int32_t> first_slots{};
    for (std::size_t i = 0; i < 8; ++i) {
        pools.push_back(std::make_unique<Pool>());
        const std::int32_t slot = pools.back()->claim_slot();
        NX_CHECK(slot >= 0);
        first_slots.push_back(slot);
    }
    // Cached steady path: every later call on a cached pool returns the
    // same slot (thread-local map hit; no shared atomic touched). Slots are
    // per-pool numbers, so cross-pool equality is expected and irrelevant.
    bool steady_ok = true;
    bool whole_values = true;
    for (std::size_t i = 0; i < 8; ++i) {
        if (pools[i]->claim_slot() != first_slots[i]) {
            steady_ok = false;
        }
        if (first_slots[i] < 0) {
            whole_values = false;
        }
    }
    NX_CHECK(steady_ok);
    NX_CHECK(whole_values);

    // Ninth pool: TLS map full → counted drop (its own counter, fresh 0→1).
    pools.push_back(std::make_unique<Pool>());
    NX_CHECK(pools.back()->claim_slot() == -1);
    NX_CHECK(pools.back()->slot_exhausted() == 1);

    // The critical regression probe: repeated overflow edges (the old
    // per-record burn path) must NOT advance this pool's registration
    // high-water mark — it stays 0 while every edge is counted.
    std::size_t counted_edges = 0;
    for (std::size_t i = 0; i < 100; ++i) {
        if (pools.back()->claim_slot() == -1) {
            ++counted_edges;
        }
    }
    NX_CHECK(counted_edges == 100);
    NX_CHECK(pools.back()->slot_exhausted() == 101);
    NX_CHECK(pools.back()->active() == 0);

    // A second thread claiming the same pool takes the NEXT registration
    // slot of that pool (fetch_add after this thread's first claim) — TSan
    // must not see any race on the pool machinery. The claim result is read
    // only after an explicit join (happens-before edge).
    const std::int32_t observed = [&] {
        std::int32_t thread_slot = -2;
        std::jthread claimer([&] { thread_slot = pools.front()->claim_slot(); });
        claimer.join();
        return thread_slot;
    }();
    NX_CHECK(observed == first_slots[0] + 1);
}

// --- ShardPool slot lifecycle (change fix-slot-lifecycle-and-logger-options,
// spec logging/multi-producer "Shard reuse preserves every record"): the new
// tests cover draining-before-free, sequential churn beyond MaxThreads, record
// preservation across reuse, and stale TLS entries after pool destruction.
void test_shard_pool_lifecycle() {
    using One = nexigen::runtime::ShardPool<std::uint64_t, 8, 1>;
    {
        One pool;
        std::int32_t slot = -1;
        std::jthread owner([&] {
            slot = pool.claim_slot();
            NX_CHECK(slot == 0);
            NX_CHECK(pool.ring(static_cast<std::size_t>(slot)).try_push(11U).has_value());
        });
        owner.join();
        NX_CHECK(pool.slot_state(0U) == One::SlotState::Draining);

        std::int32_t late = -2;
        std::jthread before_drain([&] { late = pool.claim_slot(); });
        before_drain.join();
        NX_CHECK(late == -1); // draining slot is not claimable
        NX_CHECK(pool.slot_exhausted() == 1U);

        std::uint64_t value = 0U;
        NX_CHECK(pool.pop(value).has_value());
        NX_CHECK(value == 11U);
        NX_CHECK(pool.slot_state(0U) == One::SlotState::Free);

        std::int32_t reused = -2;
        std::jthread next([&] {
            reused = pool.claim_slot();
            NX_CHECK(reused == 0);
            NX_CHECK(pool.ring(0U).try_push(12U).has_value());
        });
        next.join();
        NX_CHECK(pool.slot_state(0U) == One::SlotState::Draining);
        NX_CHECK(pool.pop(value).has_value());
        NX_CHECK(value == 12U); // no record crosses the reuse
        NX_CHECK(pool.slot_state(0U) == One::SlotState::Free);
    }

    // Sequential churn beyond MaxThreads: each thread exits and the consumer
    // drains before the next one starts, so every slot is reusable.
    {
        using Two = nexigen::runtime::ShardPool<std::uint64_t, 8, 2>;
        Two pool;
        std::uint64_t next_value = 0U;
        std::uint64_t drained = 0U;
        for (int i = 0; i < 20; ++i) {
            std::jthread producer([&] {
                const std::int32_t slot = pool.claim_slot();
                NX_CHECK(slot >= 0);
                NX_CHECK(
                    pool.ring(static_cast<std::size_t>(slot)).try_push(next_value).has_value());
            });
            producer.join();
            ++next_value;
            std::uint64_t value = 0U;
            while (pool.pop(value).has_value()) {
                ++drained;
            }
        }
        NX_CHECK(drained == 20U);
        NX_CHECK(pool.slot_exhausted() == 0U);
    }

    // Stale TLS entry must not adopt a slot of a new pool at the same address.
    {
        using Tiny = nexigen::runtime::ShardPool<std::uint64_t, 4, 1>;
        alignas(64) std::byte storage[sizeof(Tiny)]{};
        auto* first = new (static_cast<void*>(storage)) Tiny();
        NX_CHECK(first->claim_slot() == 0);
        first->~Tiny();
        auto* second = new (static_cast<void*>(storage)) Tiny();
        NX_CHECK(second->claim_slot() == 0);
        second->~Tiny();
    }

    // A registration destructor that runs after the pool is gone is a no-op.
    {
        using Tiny = nexigen::runtime::ShardPool<std::uint64_t, 4, 1>;
        auto pool = std::make_unique<Tiny>();
        std::atomic<bool> claimed{false};
        std::atomic<bool> release{false};
        std::jthread producer([&] {
            NX_CHECK(pool->claim_slot() == 0);
            claimed.store(true, std::memory_order_release);
            while (!release.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
        });
        while (!claimed.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        pool.reset(); // destroy the pool before the producer thread exits
        release.store(true, std::memory_order_release);
        producer.join();
    }
}

// --- ShardPool live-pool registry (change fix-shard-pool-registry, spec
// logging/multi-producer "Live-pool registration is unbounded"): every live
// pool must stay discoverable by TLS release, even beyond the removed 64-slot
// table. Each exited producer must mark its slot Draining.
void test_shard_pool_registry_unbounded() {
    using One = nexigen::runtime::ShardPool<std::uint64_t, 8, 1>;
    constexpr std::size_t kPools = 65U; // one more than the old fixed cap
    std::array<One, kPools> pools{};    // all live before any producer thread runs
    std::array<std::int32_t, kPools> slots{};

    std::vector<std::jthread> producers;
    producers.reserve(kPools);
    for (std::size_t i = 0; i < kPools; ++i) {
        producers.emplace_back([&pools, &slots, i] { slots[i] = pools[i].claim_slot(); });
    }
    for (std::jthread& producer : producers) {
        producer.join();
    }

    for (std::size_t i = 0; i < kPools; ++i) {
        NX_CHECK(slots[i] == 0); // every pool had a free slot for its producer
        NX_CHECK(pools[i].slot_state(0U) == One::SlotState::Draining);
    }
    std::printf("shard_pool_registry: %zu live pools all released their exited owner's slot\n",
                kPools);
}

// --- SPSC relaxed position snapshots (change fix-flush-control-plane, task
// 1.1): producer/consumer indices advance only on accepted operations and are
// readable from a third thread without blocking or synchronization.
// @scenario core/runtime-boundary#The ring buffer stays inline
void test_ring_positions() {
    SpscRingBuffer<std::uint64_t, 8> ring{};
    NX_CHECK(ring.producer_position() == 0U);
    NX_CHECK(ring.consumer_position() == 0U);

    NX_CHECK(ring.try_push(11U).has_value());
    // @scenario core/spsc-ring-buffer#Producer position advances on push
    NX_CHECK(ring.producer_position() == 1U); // advanced on push
    NX_CHECK(ring.consumer_position() == 0U);

    std::uint64_t out = 0U;
    NX_CHECK(ring.try_pop(out).has_value());
    NX_CHECK(out == 11U);
    // @scenario core/spsc-ring-buffer#Consumer position advances on pop
    NX_CHECK(ring.consumer_position() == 1U); // advanced on pop
    NX_CHECK(ring.producer_position() == 1U);

    // A rejected push advances nothing.
    for (std::uint64_t v = 0U; v < 8U; ++v) {
        NX_CHECK(ring.try_push(v).has_value());
    }
    const std::size_t full_position = ring.producer_position();
    NX_CHECK(!ring.try_push(99U).has_value());
    NX_CHECK(ring.producer_position() == full_position);
    while (ring.try_pop(out)) {}

    // Third thread: snapshots are readable while both endpoints are active.
    static SpscRingBuffer<std::uint64_t, 8> shared{};
    constexpr std::uint64_t kCount = 100'000U;
    std::atomic<bool> stop_reader{false};
    bool snapshots_ok = true;
    std::jthread reader([&] {
        std::size_t last_producer = 0U;
        std::size_t last_consumer = 0U;
        // @scenario core/spsc-ring-buffer#Third thread observes a snapshot
        while (!stop_reader.load(std::memory_order_relaxed)) {
            // Consumer head first, then producer tail: reading the tail after
            // the head keeps `head <= tail` valid even as the producer advances
            // between the two relaxed loads.
            const std::size_t c = shared.consumer_position();
            const std::size_t p = shared.producer_position();
            if (p < last_producer || c < last_consumer || c > p) {
                snapshots_ok = false;
            }
            last_producer = p;
            last_consumer = c;
        }
    });
    std::jthread producer([&] {
        for (std::uint64_t v = 0U; v < kCount; ++v) {
            while (!shared.try_push(v).has_value()) {}
        }
    });
    std::jthread consumer([&] {
        std::uint64_t taken = 0U;
        while (taken < kCount) {
            std::uint64_t value = 0U;
            if (shared.try_pop(value).has_value()) {
                ++taken;
            }
        }
    });
    producer.join();
    consumer.join();
    stop_reader.store(true, std::memory_order_relaxed);
    reader.join();
    NX_CHECK(snapshots_ok);
    NX_CHECK(shared.producer_position() == kCount);
    NX_CHECK(shared.consumer_position() == kCount);
    std::printf("ring_positions: push/pop advance, third-thread snapshots monotonic\n");
}

// --- ShardPool flush targets (change fix-flush-control-plane, task 1.2): the
// capture freezes accepted positions; `drained_to` ignores records accepted
// after the snapshot, free shards start satisfied, and a draining slot keeps
// its target until the consumer catches up.
void test_shard_pool_flush_targets() {
    using Pool = nexigen::runtime::ShardPool<std::uint64_t, 8, 4>;
    Pool pool{};

    // Free shards are captured at zero, so an empty pool is already drained.
    const Pool::FlushTargets initial = pool.capture_flush_targets();
    NX_CHECK(initial.size() == 4U);
    NX_CHECK(pool.drained_to(initial));

    const std::int32_t slot = pool.claim_slot();
    NX_CHECK(slot == 0);
    for (std::uint64_t v = 0U; v < 3U; ++v) {
        NX_CHECK(pool.ring(0U).try_push(v).has_value());
    }
    const Pool::FlushTargets targets = pool.capture_flush_targets();
    NX_CHECK(targets[0] == 3U); // free slots stay zero and satisfied
    NX_CHECK(!pool.drained_to(targets));

    // The producer keeps pushing after the snapshot; the captured target must
    // not wait for those newer records.
    for (std::uint64_t v = 3U; v < 6U; ++v) {
        NX_CHECK(pool.ring(0U).try_push(v).has_value());
    }
    std::uint64_t out = 0U;
    for (std::uint64_t expected = 0U; expected < 3U; ++expected) {
        NX_CHECK(pool.pop(out).has_value());
        NX_CHECK(out == expected);
    }
    NX_CHECK(pool.drained_to(targets)); // target met; three newer records remain
    NX_CHECK(pool.ring(0U).size() == 3U);

    const Pool::FlushTargets later = pool.capture_flush_targets();
    NX_CHECK(later[0] == 6U); // a fresh capture covers the newer records
    NX_CHECK(!pool.drained_to(later));
    while (pool.pop(out).has_value()) {}
    NX_CHECK(pool.drained_to(later));

    // A draining slot: the owner exits with records pending, and its target
    // stays unmet until the consumer drains the ring.
    std::jthread owner([&] {
        const std::int32_t draining_slot = pool.claim_slot();
        NX_CHECK(draining_slot == 1);
        NX_CHECK(pool.ring(1U).try_push(100U).has_value());
        NX_CHECK(pool.ring(1U).try_push(101U).has_value());
    });
    owner.join();
    NX_CHECK(pool.slot_state(1U) == Pool::SlotState::Draining);
    const Pool::FlushTargets draining_targets = pool.capture_flush_targets();
    NX_CHECK(draining_targets[1] == 2U);
    NX_CHECK(!pool.drained_to(draining_targets));
    NX_CHECK(pool.pop(out).has_value());
    NX_CHECK(out == 100U);
    NX_CHECK(!pool.drained_to(draining_targets));
    NX_CHECK(pool.pop(out).has_value());
    NX_CHECK(out == 101U);
    NX_CHECK(pool.drained_to(draining_targets));
    std::printf("shard_pool_flush_targets: capture, free slots, late records, draining\n");
}

// --- ShardPool drain fairness (change honest-mutation-measurement, task 3.2):
// one flooded shard must yield after its 16-record slice so the other shards
// are served before it continues. The empty sweep returns the cursor to slot 0.
using DrainPool = nexigen::runtime::ShardPool<std::uint64_t, 64, 3>;

constexpr std::chrono::seconds wait_budget() {
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
    return std::chrono::seconds(30);
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
    return std::chrono::seconds(30);
#else
    return std::chrono::seconds(3);
#endif
#else
    return std::chrono::seconds(3);
#endif
}

template <class Predicate> bool wait_until(Predicate predicate) {
    const auto deadline = std::chrono::steady_clock::now() + wait_budget();
    while (std::chrono::steady_clock::now() < deadline) {
        if (predicate()) {
            return true;
        }
        std::this_thread::yield();
    }
    return predicate();
}

struct DrainProducer {
    DrainPool& pool;
    std::array<std::atomic<std::int32_t>, 3>& slots;
    std::atomic<int>& ready;
    std::atomic<bool>& pushes_ok;
    std::atomic<bool>& release;

    void run(std::size_t index, std::size_t count, std::uint64_t base) const {
        const std::int32_t slot = pool.claim_slot();
        slots[index].store(slot, std::memory_order_release);
        if (slot < 0) {
            pushes_ok.store(false, std::memory_order_relaxed);
        } else {
            for (std::size_t i = 0; i < count; ++i) {
                if (!pool.ring(static_cast<std::size_t>(slot)).try_push(base + i).has_value()) {
                    pushes_ok.store(false, std::memory_order_relaxed);
                }
            }
        }
        ready.fetch_add(1, std::memory_order_release);
        while (!release.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
    }
};

void check_drain_order(const std::vector<std::uint64_t>& order) {
    NX_CHECK(order.size() == 22U);
    if (order.size() != 22U) {
        return;
    }
    bool first_slice = true;
    for (std::size_t i = 0; i < 16U; ++i) {
        if (order[i] != 1000U + i) {
            first_slice = false;
        }
    }
    NX_CHECK(first_slice);
    NX_CHECK((order[16] == 2000U && order[17] == 3000U) ||
             (order[16] == 3000U && order[17] == 2000U));
    NX_CHECK(order[18] == 1016U && order[19] == 1017U && order[20] == 1018U && order[21] == 1019U);
}

bool collect_drain_order(DrainPool& pool, std::vector<std::uint64_t>& order) {
    std::array<std::atomic<std::int32_t>, 3> slots{};
    for (auto& slot : slots) {
        slot.store(-1, std::memory_order_relaxed);
    }
    std::atomic<int> ready{0};
    std::atomic<bool> pushes_ok{true};
    std::atomic<bool> release{false};
    const DrainProducer producer{pool, slots, ready, pushes_ok, release};

    std::jthread flooded([&] { producer.run(0, 20, 1000U); });
    const bool flooded_ready =
        wait_until([&] { return slots[0].load(std::memory_order_acquire) >= 0; });
    if (!flooded_ready) {
        release.store(true, std::memory_order_release);
        flooded.join();
        return false;
    }
    std::jthread single_a([&] { producer.run(1, 1, 2000U); });
    std::jthread single_b([&] { producer.run(2, 1, 3000U); });
    const bool all_ready = wait_until([&] { return ready.load(std::memory_order_acquire) == 3; });
    const std::int32_t slot_a = slots[1].load(std::memory_order_acquire);
    const std::int32_t slot_b = slots[2].load(std::memory_order_acquire);
    const bool slots_ok = slots[0].load(std::memory_order_acquire) == 0 &&
                          ((slot_a == 1 && slot_b == 2) || (slot_a == 2 && slot_b == 1));

    bool ok =
        all_ready && slots_ok && pushes_ok.load(std::memory_order_relaxed) && pool.active() == 3U;
    if (ok) {
        // Out-of-range slot diagnostics are safe no-ops.
        pool.release_slot(DrainPool::max_threads());
        ok = pool.slot_state(0U) == DrainPool::SlotState::Active &&
             pool.slot_state(DrainPool::max_threads()) == DrainPool::SlotState::Free;
    }
    if (ok) {
        std::uint64_t value = 0;
        while (pool.pop(value).has_value()) {
            order.push_back(value);
        }
    }
    release.store(true, std::memory_order_release);
    flooded.join();
    single_a.join();
    single_b.join();
    return ok;
}

void test_shard_pool_drain_fairness() {
    DrainPool pool{};
    std::vector<std::uint64_t> order;
    order.reserve(23);
    const bool ok = collect_drain_order(pool, order);
    NX_CHECK(ok);
    if (ok) {
        check_drain_order(order);
    }
}

void test_shard_pool_empty_sweep() {
    using Pool = nexigen::runtime::ShardPool<std::uint64_t, 8, 2>;
    Pool pool{};
    std::array<std::atomic<std::int32_t>, 2> slots{};
    for (auto& slot : slots) {
        slot.store(-1, std::memory_order_relaxed);
    }
    std::atomic<int> ready{0};
    std::atomic<int> pushed{0};
    std::atomic<bool> push{false};
    std::atomic<bool> ok{true};

    auto start = [&](std::size_t index, std::uint64_t value) {
        return std::jthread([&, index, value] {
            const std::int32_t slot = pool.claim_slot();
            slots[index].store(slot, std::memory_order_release);
            ready.fetch_add(1, std::memory_order_release);
            while (!push.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
            if (slot < 0 ||
                !pool.ring(static_cast<std::size_t>(slot)).try_push(value).has_value()) {
                ok.store(false, std::memory_order_relaxed);
            }
            pushed.fetch_add(1, std::memory_order_release);
        });
    };

    std::jthread first = start(0, 10U);
    std::jthread second = start(1, 20U);
    const bool all_ready = wait_until([&] { return ready.load(std::memory_order_acquire) == 2; });
    NX_CHECK(all_ready);
    if (!all_ready || slots[0].load(std::memory_order_acquire) < 0 ||
        slots[1].load(std::memory_order_acquire) < 0 ||
        slots[0].load(std::memory_order_acquire) == slots[1].load(std::memory_order_acquire)) {
        push.store(true, std::memory_order_release);
        first.join();
        second.join();
        NX_CHECK(all_ready);
        NX_CHECK(slots[0].load(std::memory_order_acquire) >= 0);
        NX_CHECK(slots[1].load(std::memory_order_acquire) >= 0);
        NX_CHECK(slots[0].load(std::memory_order_acquire) !=
                 slots[1].load(std::memory_order_acquire));
        return;
    }
    NX_CHECK(pool.active() == 2U);

    std::uint64_t value = 0;
    NX_CHECK(!pool.pop(value).has_value()); // a full empty sweep returns the cursor to slot 0

    push.store(true, std::memory_order_release);
    const bool all_pushed = wait_until([&] { return pushed.load(std::memory_order_acquire) == 2; });
    NX_CHECK(all_pushed);
    NX_CHECK(ok.load(std::memory_order_relaxed));
    if (!all_pushed) {
        first.join();
        second.join();
        return;
    }
    const std::uint64_t slot_zero_value = slots[0].load(std::memory_order_acquire) == 0 ? 10U : 20U;
    const std::uint64_t slot_one_value = slot_zero_value == 10U ? 20U : 10U;
    NX_CHECK(pool.pop(value).has_value());
    NX_CHECK(value == slot_zero_value);
    NX_CHECK(pool.pop(value).has_value());
    NX_CHECK(value == slot_one_value);

    first.join();
    second.join();
}

// --- sink_pack suite (dedup-sink-plumbing): the variadic fan-out member
// pack that composite sinks inherit. Runtime probes via NX_CHECK plus
// compile-time contract probes via static_assert.

struct FanoutStubAlpha {
    std::size_t visit{};
};
struct FanoutStubBeta {
    std::size_t visit{};
};
struct FanoutStubGamma {
    std::size_t visit{};
};

// Non-default-constructible, move-only member (the injection-ctor probe).
struct FanoutConfiguredSink {
    int configured{0};
    int moved_from_marker{0};
    explicit FanoutConfiguredSink(int value) noexcept : configured(value) {}
    FanoutConfiguredSink(FanoutConfiguredSink&& other) noexcept
        : configured(other.configured), moved_from_marker(1) {
        other.configured = -1;
    }
    FanoutConfiguredSink(const FanoutConfiguredSink&) = delete;
    FanoutConfiguredSink& operator=(const FanoutConfiguredSink&) = delete;
    FanoutConfiguredSink& operator=(FanoutConfiguredSink&&) = delete;
};

// Unit probe: a test-only consumer mirroring how real composite sinks
// consume the pack — public inheritance plus public re-exposure of the
// protected iteration surface (the same widening idiom diagnostics use).
template <class... Sinks> struct FanoutProbe final : nexigen::core::sink_pack::Fanout<Sinks...> {
    using nexigen::core::sink_pack::Fanout<Sinks...>::Fanout;
    using nexigen::core::sink_pack::Fanout<Sinks...>::for_each;
};

using FanoutABC = FanoutProbe<FanoutStubAlpha, FanoutStubBeta, FanoutStubGamma>;

// The empty fan-out satisfies the shared sink contract, and the plumbing types
// deliberately carry no serialization/formatting surface.
struct EmptyCompositeSink final : nexigen::core::sink_pack::Fanout<> {
    Status on_event(const int&) noexcept { return {}; }
    Status flush() noexcept { return {}; }
};

// @scenario core/sink-plumbing#Empty composite default-satisfies the module sink concept
static_assert(nexigen::core::concepts::Sink<EmptyCompositeSink, int>);

template <class T>
concept HasMemberToString = requires(const T& value) { value.to_string(); };
template <class T>
concept HasFreeToString = requires(const T& value) { to_string(value); };
template <class T>
concept HasToJson = requires(const T& value, nlohmann::json& out) { to_json(out, value); };

// @scenario core/sink-plumbing#Plumbing types carry no serialization surface
static_assert(!HasMemberToString<nexigen::core::sink_pack::Fanout<>>);
static_assert(!HasFreeToString<nexigen::core::sink_pack::Fanout<>>);
static_assert(!HasToJson<nexigen::core::sink_pack::Fanout<>>);
static_assert(!std::formattable<const nexigen::core::sink_pack::Fanout<>&, char>);

void test_sink_pack() {
    // Reference identity: index access and type access return the same member.
    FanoutABC pack{};
    // @scenario core/sink-plumbing#Index and type access agree
    NX_CHECK(&pack.template get<0>() == &pack.get<FanoutStubAlpha>());
    NX_CHECK(&pack.template get<1>() == &pack.get<FanoutStubBeta>());
    NX_CHECK(&pack.template get<2>() == &pack.get<FanoutStubGamma>());
    static_assert(FanoutABC::size == 3, "fan-out size must be the pack length");

    // Const surface: same identity, const references returned.
    const FanoutABC& const_pack = pack;
    NX_CHECK(&const_pack.template get<0>() == &const_pack.get<FanoutStubAlpha>());

    // Pack-order iteration: the comma-fold visits index 0 first, each member
    // exactly once ([expr.fold] guarantees left-to-right sequencing).
    std::size_t order = 0;
    pack.for_each([&order](auto& member) { member.visit = order++; });
    // @scenario core/sink-plumbing#Iteration visits members in pack order
    NX_CHECK(pack.get<FanoutStubAlpha>().visit == 0);
    NX_CHECK(pack.get<FanoutStubBeta>().visit == 1);
    NX_CHECK(pack.get<FanoutStubGamma>().visit == 2);

    // Empty pack: iterable zero times, size 0, default-constructible.
    FanoutProbe<> empty{};
    static_assert(nexigen::core::sink_pack::Fanout<>::size == 0);
    bool visited_empty = false;
    empty.for_each([&visited_empty](auto&) { visited_empty = true; });
    NX_CHECK(visited_empty == false);

    // combine(): first failure wins; a later success never masks it;
    // ok+ok stays ok.
    const nexigen::core::Status ok{};
    const nexigen::core::Status failing_x{std::unexpected(nexigen::core::ErrorCode::BufferFull)};
    const nexigen::core::Status failing_y{std::unexpected(nexigen::core::ErrorCode::SystemError)};
    // @scenario core/sink-plumbing#First-failure combination
    NX_CHECK(nexigen::core::sink_pack::combine(nexigen::core::sink_pack::combine(ok, failing_x),
                                               failing_y) == failing_x);
    NX_CHECK(nexigen::core::sink_pack::combine(ok, ok).has_value());
    NX_CHECK(!nexigen::core::sink_pack::combine(failing_x, ok).has_value());
    NX_CHECK((nexigen::core::sink_pack::combine(failing_x, ok).error() ==
              nexigen::core::ErrorCode::BufferFull));

    // Member injection: a non-default-constructible, move-only configured
    // sink is moved into the tuple and keeps its state.
    // @scenario core/sink-plumbing#Configured member injection keeps working
    FanoutProbe<FanoutConfiguredSink> configured_pack{FanoutConfiguredSink{77}};
    NX_CHECK(configured_pack.get<FanoutConfiguredSink>().configured == 77);
    NX_CHECK(configured_pack.get<0>().configured == 77);
    NX_CHECK(configured_pack.get<FanoutConfiguredSink>().moved_from_marker == 1);

    // Compile-time contract probes (declaration-level facts that CAN be
    // probed statically). The negative access case (absent/duplicate type,
    // out-of-range index) is additionally enforced in CI by an automated
    // negative-compile probe — body static_asserts are not reachable through
    // requires-expressions (the declaration substitutes cleanly), so the
    // recipe style of tests/logging/logging_test.cpp:97 and
    // tests/tracing/tracing_test.cpp:1220 graduated into a real CTest entry:
    //
    //   ctest -R nexigen_sink_pack_negative_compile
    //
    // driven by tests/core/negative_compile.sh over
    // tests/core/neg/sink_pack_negative.cpp (expected: "static assertion
    // failed" hits — duplicated type, absent type, index beyond the pack).
    // The script fails the suite if the probe TU ever compiles.

    // Default-constructibility gate (declaration-level requires-clauses are
    // probeable statically): the pack forbids default construction when any
    // member is non-default-constructible ...
    static_assert(
        !std::is_default_constructible_v<nexigen::core::sink_pack::Fanout<FanoutConfiguredSink>>);
    // ... and keeps it for all-default-constructible packs (the empty pack
    // included, so the "empty composite satisfies the sink contract" gate
    // keeps holding).
    static_assert(
        std::is_default_constructible_v<
            nexigen::core::sink_pack::Fanout<FanoutStubAlpha, FanoutStubBeta, FanoutStubGamma>>);
    static_assert(std::is_default_constructible_v<nexigen::core::sink_pack::Fanout<>>);
}

// --- sink_io suite (dedup-sink-plumbing): shared fd plumbing — write loop
// (partial writes + EINTR retry), open flag parity, fsync mapping.

// Probe storage: static ONLY — the harness replaces global operator new
// with a finite, monotonic 64 KiB arena, so probe buffers must not touch
// the heap at all (2 × 192 KiB live in .bss).
constexpr std::size_t g_sink_io_blob_size = 192U * 1024U;
alignas(16) char g_sink_io_blob[g_sink_io_blob_size]{};
alignas(16) char g_sink_io_received[g_sink_io_blob_size]{};
std::size_t g_sink_io_received_total = 0;
std::atomic<bool> g_sink_io_atomic_writer_failed{false};

void test_sink_io_errors() {
    // Invalid descriptor: write_all maps the failure to SystemError and
    // never reports success.
    // @scenario core/sink-plumbing#Write failure is reported, not swallowed
    NX_CHECK(!nexigen::core::sink_io::write_all(-1, "x", 1).has_value());
    NX_CHECK((nexigen::core::sink_io::write_all(-1, "x", 1).error() ==
              nexigen::core::ErrorCode::SystemError));
    NX_CHECK(!nexigen::core::sink_io::fsync_fd(-1).has_value());
}

void test_sink_io_open_flags() {
    // Open flag parity. The mode assertion runs under a pinned umask 022
    // (restored after this subsection): mode bits apply only at first
    // creation, so the pre-existence fixture can't come from fopen/other
    // creators with their own default mode.
    const mode_t previous_umask = ::umask(0022);
    const mode_t expected_mode = 0644 & ~0022;

    const char* const toggled_path = "/tmp/opencode/nexigen-sink-io-parity.txt";
    ::unlink(toggled_path); // fresh creation: the 0644 mode is applied here

    // @scenario core/sink-plumbing#Open flag parity
    const int created = nexigen::core::sink_io::open_output(toggled_path, /*append=*/true);
    NX_CHECK(created >= 0);
    NX_CHECK(nexigen::core::sink_io::write_all(created, "hello\n", 6).has_value());
    {
        struct stat st{};
        if (created >= 0) {
            NX_CHECK(::fstat(created, &st) == 0);
        }
        NX_CHECK((st.st_mode & 07777U) == expected_mode);
        NX_CHECK((::fcntl(created, F_GETFD) & FD_CLOEXEC) != 0);
    }
    static_cast<void>(::close(created));

    // Truncate policy: pre-existing text replaced entirely.
    const int truncated = nexigen::core::sink_io::open_output(toggled_path, /*append=*/false);
    NX_CHECK(truncated >= 0);
    NX_CHECK(nexigen::core::sink_io::write_all(truncated, "world\n", 6).has_value());
    static_cast<void>(::close(truncated));
    {
        std::FILE* back = std::fopen(toggled_path, "r");
        char readback[16]{};
        const std::size_t got = std::fread(readback, 1, sizeof(readback), back);
        std::fclose(back);
        NX_CHECK(got == 6 && std::memcmp(readback, "world\n", 6) == 0);
    }

    // Append policy: pre-existing content preserved, new bytes appended.
    const int appended = nexigen::core::sink_io::open_output(toggled_path, /*append=*/true);
    NX_CHECK(appended >= 0);
    NX_CHECK(nexigen::core::sink_io::write_all(appended, "plus\n", 5).has_value());
    static_cast<void>(::close(appended));
    {
        std::FILE* back = std::fopen(toggled_path, "r");
        char readback[16]{};
        const std::size_t got = std::fread(readback, 1, sizeof(readback), back);
        std::fclose(back);
        NX_CHECK(got == 11 && std::memcmp(readback, "world\nplus\n", 11) == 0);
    }
    std::remove(toggled_path);
    static_cast<void>(::umask(previous_umask));
}

void test_sink_io_fsync() {
    // fsync_fd success on a real file descriptor.
    {
        const char* const fsync_path = "/tmp/opencode/nexigen-sink-io-fsync.txt";
        const int fd = ::open(fsync_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        NX_CHECK(fd >= 0);
        NX_CHECK(nexigen::core::sink_io::fsync_fd(fd).has_value());
        static_cast<void>(::close(fd));
        std::remove(fsync_path);
    }
}

void test_sink_io_write(int* pipe_fds, sigset_t& old_mask) {
    // Full-write loop under partial writes + EINTR: a 192 KiB blob through a
    // 64 KiB pipe cap on a throttled reader, with an interval timer firing
    // during blocked writes (SIGALRM handler without SA_RESTART ⇒ real
    // EINTR returns). The loop must finish exactly, in order, with no loss
    // and no duplication.
    //
    // Storage: file-scope static buffers ONLY — the harness replaces global
    // operator new with a finite, monotonic 64 KiB arena, so probe buffers
    // must not touch the heap at all.
    constexpr std::size_t blob_size = 192U * 1024U;
    for (std::size_t i = 0; i < blob_size; ++i) {
        g_sink_io_blob[i] = static_cast<char>((i * 31U + 7U) & 0xFFU);
    }

    NX_CHECK(::pipe2(pipe_fds, O_CLOEXEC) == 0);

    // SIGPIPE shield: the sink_io contract targets regular files (where
    // SIGPIPE never fires); the pipe probes below block it around the
    // writes only, restoring the previous mask afterwards.
    sigset_t sigpipe_mask{};
    sigemptyset(&sigpipe_mask);
    sigaddset(&sigpipe_mask, SIGPIPE);
    ::sigprocmask(SIG_BLOCK, &sigpipe_mask, &old_mask);

    // Interval-timer wiring: a no-op handler, period 1 ms, no SA_RESTART —
    // so blocked writes genuinely return EINTR and the loop's retry branch
    // runs (repeatedly; timer disarmed before restore).
    struct sigaction def_action{};
    struct sigaction alarm_action{};
    alarm_action.sa_handler = [](int) {};
    NX_CHECK(::sigaction(SIGALRM, &alarm_action, &def_action) == 0);
    struct itimerval stop_timer{};
    struct itimerval alarm_timer{};
    alarm_timer.it_value.tv_usec = 1000;    // first tick after 1 ms
    alarm_timer.it_interval.tv_usec = 1000; // then every 1 ms
    NX_CHECK(::setitimer(ITIMER_REAL, &alarm_timer, nullptr) == 0);

    // Throttled reader: it polls so it can bail out even if the writer
    // thread failed, and it tolerates EINTR from the same timer. Works on
    // the static receive buffer (no heap).
    g_sink_io_atomic_writer_failed = false;
    g_sink_io_received_total = 0;
    std::jthread reader([&]() {
        char chunk[8192];
        int polls = 0;
        while (g_sink_io_received_total < blob_size && polls < 1000) {
            if (g_sink_io_atomic_writer_failed.load(std::memory_order_relaxed)) {
                break;
            }
            struct pollfd pfd{};
            pfd.fd = pipe_fds[0];
            pfd.events = POLLIN;
            const int ready = ::poll(&pfd, 1, 100);
            ++polls;
            if (ready <= 0) {
                continue;
            }
            const ssize_t got = ::read(pipe_fds[0], chunk, sizeof(chunk));
            if (got > 0) {
                const std::size_t room = blob_size - g_sink_io_received_total;
                const std::size_t take =
                    static_cast<std::size_t>(got) < room ? static_cast<std::size_t>(got) : room;
                std::memcpy(g_sink_io_received + g_sink_io_received_total, chunk, take);
                g_sink_io_received_total += take;
            } else if (got < 0 && errno == EINTR) {
                continue;
            } else if (got == 0) {
                break;
            }
        }
    });

    // The shared loop does the whole 192 KiB in one call.
    const nexigen::core::Status full_write =
        nexigen::core::sink_io::write_all(pipe_fds[1], g_sink_io_blob, blob_size);
    if (!full_write.has_value()) {
        g_sink_io_atomic_writer_failed.store(true, std::memory_order_relaxed);
    }
    NX_CHECK(full_write.has_value());
    NX_CHECK(!g_sink_io_atomic_writer_failed.load());

    // Disarm the timer and restore the default handler before joining.
    NX_CHECK(::setitimer(ITIMER_REAL, &stop_timer, nullptr) == 0);
    NX_CHECK(::sigaction(SIGALRM, &def_action, nullptr) == 0);
    reader.join();

    // Byte integrity: exactly the original bytes, in order, no loss, no dup.
    // @scenario core/sink-plumbing#Partial writes complete in order
    NX_CHECK(g_sink_io_received_total == blob_size);
    std::size_t mismatches = 0;
    if (g_sink_io_received_total == blob_size) {
        for (std::size_t i = 0; i < blob_size; ++i) {
            if (g_sink_io_received[i] != g_sink_io_blob[i]) {
                ++mismatches;
            }
        }
    }
    NX_CHECK(mismatches == 0);
}

void test_sink_io_epipe(int* pipe_fds, const sigset_t& old_mask) {
    // Closed-read-end failure probe: with SIGPIPE blocked, write reports
    // EPIPE — the loop maps any unexpected errno to SystemError.
    ::close(pipe_fds[0]);

    // Observer overload (spec core/sink-plumbing, scenario "Observer sees the
    // failing errno"): the callback receives EPIPE exactly once and the loop
    // still returns SystemError.
    int observed_error = 0;
    int observer_calls = 0;
    const nexigen::core::Status observed_probe = nexigen::core::sink_io::write_all(
        pipe_fds[1], "tail", 4, [&observed_error, &observer_calls](int error) noexcept {
            ++observer_calls;
            observed_error = error;
        });
    NX_CHECK(!observed_probe.has_value());
    NX_CHECK((observed_probe.error() == nexigen::core::ErrorCode::SystemError));
    // @scenario core/sink-plumbing#Observer sees the failing errno
    NX_CHECK(observer_calls == 1);
    NX_CHECK(observed_error == EPIPE);

    // Three-argument path (scenario "Default observer leaves file sinks
    // unchanged"): the no-op observer changes nothing about the status.
    // @scenario core/sink-plumbing#Default observer leaves file sinks unchanged
    const nexigen::core::Status epipe_probe =
        nexigen::core::sink_io::write_all(pipe_fds[1], "tail", 4);
    NX_CHECK(!epipe_probe.has_value());
    NX_CHECK((epipe_probe.error() == nexigen::core::ErrorCode::SystemError));
    ::close(pipe_fds[1]);

    // Consume the pending SIGPIPE generated by the closed-read-end probe:
    // it was blocked at delivery time, so it is still queued; restoring the
    // old mask now would deliver it with the default (lethal) disposition.
    sigset_t pipe_only{};
    sigemptyset(&pipe_only);
    sigaddset(&pipe_only, SIGPIPE);
    struct timespec reap_timeout{0, 100 * 1000 * 1000}; // 100 ms
    ::sigtimedwait(&pipe_only, nullptr, &reap_timeout);

    // Restore the previous SIGPIPE mask.
    ::sigprocmask(SIG_SETMASK, &old_mask, nullptr);
}

void test_sink_io() {
    test_sink_io_errors();
    test_sink_io_open_flags();
    test_sink_io_fsync();
    int pipe_fds[2] = {-1, -1};
    sigset_t old_mask{};
    test_sink_io_write(pipe_fds, old_mask);
    test_sink_io_epipe(pipe_fds, old_mask);
}

// --- affinity_core suite (dedup-affinity-core): the single thread-affinity
// implementation in nexigen::runtime::affinity. Probes are allocation-free
// (finite arena) and restore the main thread's affinity afterwards.

// @scenario core/runtime-boundary#Affinity is compiled
void test_affinity_core() {
    // Fresh main-thread query: success, non-empty representable mask.
    std::uint64_t original = 0;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(original).has_value());
    // @scenario core/affinity#Query reports the pre-pinning platform state
    NX_CHECK(original != 0ULL);

    // Zero mask: InvalidArgument, thread state untouched.
    // @scenario core/affinity#Zero mask is rejected, thread state untouched
    NX_CHECK(!nexigen::runtime::affinity::pin_self(0ULL).has_value());
    NX_CHECK((nexigen::runtime::affinity::pin_self(0ULL).error() ==
              nexigen::core::ErrorCode::InvalidArgument));
    std::uint64_t after_zero = 0;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(after_zero).has_value());
    NX_CHECK(after_zero == original);

    const std::uint64_t single = 1ULL << first_core_of(original);
    NX_CHECK(nexigen::runtime::affinity::pin_self(single).has_value());
    std::uint64_t pinned = 0;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(pinned).has_value());
    // @scenario core/affinity#Round-trip pin then query agrees
    NX_CHECK(pinned == single); // round-trip pin/query agreement

    // Ungrantable CPU (host with <64 online cores — the usual CI/host case):
    // the far bit must surface SystemError, not success or an exception.
    std::uint64_t online_count = 0;
    for (std::uint64_t bit = 0; bit < 64ULL; ++bit) {
        if ((original & (1ULL << bit)) != 0ULL) {
            ++online_count;
        }
    }
    if (online_count < 64ULL) {
        // @scenario core/affinity#Ungrantable CPU surfaces a system error
        NX_CHECK(!nexigen::runtime::affinity::pin_self(1ULL << 63).has_value());
        NX_CHECK((nexigen::runtime::affinity::pin_self(1ULL << 63).error() ==
                  nexigen::core::ErrorCode::SystemError));
        // The failed pin must not have changed the pinned state.
        std::uint64_t still_pinned = 0;
        NX_CHECK(nexigen::runtime::affinity::self_affinity(still_pinned).has_value());
        NX_CHECK(still_pinned == single);
    } else {
        std::printf("affinity_core: host has 64+ online cores; absent-CPU probe skipped\n");
    }

    // @scenario core/affinity#Each thread pins only itself
    // Calling-thread-only: two threads pin DIFFERENT available cores and each
    // query sees exactly its own (spawn-side pinning must not leak across).
    std::uint64_t second_bit = 64ULL;
    for (std::uint64_t bit = first_core_of(original) + 1ULL; bit < 64ULL; ++bit) {
        if ((original & (1ULL << bit)) != 0ULL) {
            second_bit = bit;
            break;
        }
    }
    if (second_bit != 64ULL) {
        const std::uint64_t core_a = first_core_of(original);
        const std::uint64_t core_b = second_bit;
        std::uint64_t seen_a = 0;
        std::uint64_t seen_b = 0;
        // Harness counters (g_checks/g_failures) are single-threaded by
        // design — worker threads only record plain flags/locals; the main
        // thread asserts after join (happens-before edge).
        std::atomic<bool> ok_a{false};
        std::atomic<bool> ok_b{false};
        std::jthread thread_a([&seen_a, &ok_a, core_a] {
            ok_a.store(nexigen::runtime::affinity::pin_self(1ULL << core_a).has_value() &&
                           nexigen::runtime::affinity::self_affinity(seen_a).has_value(),
                       std::memory_order_relaxed);
        });
        std::jthread thread_b([&seen_b, &ok_b, core_b] {
            ok_b.store(nexigen::runtime::affinity::pin_self(1ULL << core_b).has_value() &&
                           nexigen::runtime::affinity::self_affinity(seen_b).has_value(),
                       std::memory_order_relaxed);
        });
        thread_a.join();
        thread_b.join();
        NX_CHECK(ok_a.load());
        NX_CHECK(ok_b.load());
        NX_CHECK(seen_a == (1ULL << core_a));
        NX_CHECK(seen_b == (1ULL << core_b));
    } else {
        std::printf("affinity_core: single-core host; independence probe skipped\n");
    }

    // Restore the main thread's scheduler view.
    NX_CHECK(nexigen::runtime::affinity::pin_self(original).has_value());
}

struct LoopAllocBody {
    std::atomic<std::uint64_t>* iterations{nullptr};
    std::atomic<std::ptrdiff_t>* alloc_delta{nullptr};

    void run(std::stop_token) noexcept {
        const std::size_t before = g_alloc_used;
        std::uint64_t count = 0U;
        while (count < 100'000U) {
            ++count;
        }
        alloc_delta->store(static_cast<std::ptrdiff_t>(g_alloc_used - before),
                           std::memory_order_release);
        iterations->store(count, std::memory_order_release);
    }
};

void test_loader_single_implementation() {
    const std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    const char* const loaders[] = {"src/chrono/settings.cpp", "src/metrics/metrics_settings.cpp",
                                   "src/tracing/tracing_settings.cpp"};
    // @scenario core/sink-plumbing#Single implementation backs all three loaders
    for (const char* relative : loaders) {
        std::ifstream input(root / relative);
        NX_CHECK(input.is_open());
        const std::string text((std::istreambuf_iterator<char>(input)),
                               std::istreambuf_iterator<char>());
        NX_CHECK(text.find("#include <nexigen/core/settings_io.hpp>") != std::string::npos);
        NX_CHECK(text.find("settings_io") != std::string::npos);
        for (const char* private_copy :
             {"enum class FileRead", "FileRead read_text_file(", "bool unsigned_value(",
              "void add_diagnostic(", "void read_uint(", "void read_sink_string(",
              "void read_sink_bool(", "void read_sink_uint(", "const nlohmann::json* find_sink("}) {
            NX_CHECK(text.find(private_copy) == std::string::npos);
        }
    }
}

void test_affinity_legacy_shims() {
    std::uint64_t original = 0U;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(original).has_value());
    NX_CHECK(original != 0ULL);

    const Status metrics_zero = nexigen::metrics::detail::pin_self(0ULL);
    NX_CHECK(!metrics_zero.has_value());
    NX_CHECK(metrics_zero.error() == ErrorCode::InvalidArgument);
    const Status tracing_zero = nexigen::tracing::detail::pin_self(0ULL);
    NX_CHECK(!tracing_zero.has_value());
    NX_CHECK(tracing_zero.error() == ErrorCode::InvalidArgument);

    std::uint64_t bit = 1ULL;
    while ((original & bit) == 0U && bit != 0ULL) {
        bit <<= 1U;
    }
    if (bit != 0ULL) {
        std::atomic<int> result{0};
        std::jthread probe([&] {
            const Status pinned = nexigen::metrics::detail::pin_self(bit);
            std::uint64_t seen = 0U;
            const Status queried = nexigen::tracing::detail::self_affinity(seen);
            result.store(pinned.has_value() && queried.has_value() && seen == bit ? 1 : -1,
                         std::memory_order_relaxed);
        });
        probe.join();
        NX_CHECK(result.load(std::memory_order_relaxed) == 1);
    }
    // @scenario core/affinity#Existing call sites and suites unchanged
    NX_CHECK(&nexigen::metrics::detail::pin_self == &nexigen::runtime::affinity::pin_self);
    NX_CHECK(&nexigen::tracing::detail::self_affinity ==
             &nexigen::runtime::affinity::self_affinity);

    const std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    // @scenario core/affinity#Audit finds one implementation and four forwarders
    NX_CHECK(
        std::filesystem::is_regular_file(root / "include/nexigen/metrics/detail/affinity.hpp") &&
        std::filesystem::is_regular_file(root / "include/nexigen/tracing/detail/affinity.hpp"));
    NX_CHECK(!std::filesystem::exists(root / "include/nexigen/chrono/detail/affinity.hpp") &&
             !std::filesystem::exists(root / "include/nexigen/logging/detail/affinity.hpp"));
    const std::string allowed_conversion_file =
        (root / "src/runtime/thread_management.cpp").string();
    const std::string include_tree = (root / "include/nexigen").string();
    const std::string source_tree = (root / "src").string();
    char private_conversion_file[4096]{};
    const bool found_private_conversion =
        scan_private_cpu_conversion_tree(include_tree.c_str(), allowed_conversion_file.c_str(),
                                         private_conversion_file,
                                         sizeof(private_conversion_file)) ||
        scan_private_cpu_conversion_tree(source_tree.c_str(), allowed_conversion_file.c_str(),
                                         private_conversion_file, sizeof(private_conversion_file));
    NX_CHECK(!found_private_conversion);
    if (found_private_conversion) {
        std::fprintf(stderr, "private CPU conversion: %s\n", private_conversion_file);
    }
}

void test_thread_placement_edges() {
    using namespace nexigen::runtime;
    // Empty CpuSet preserves inherited placement; default spec preserves attrs.
    std::uint64_t before = 0U;
    NX_CHECK(affinity::self_affinity(before).has_value());
    ThreadSpec empty_cpus{};
    empty_cpus.set_cpus(CpuSet{});
    ThreadApplyReport empty_report{};
    NX_CHECK(apply_thread_spec_self(empty_cpus, empty_report).has_value());
    // @scenario core/thread-management#Empty set preserves inherited placement
    NX_CHECK(empty_report.requested() == 0U);
    NX_CHECK(empty_report.applied() == 0U);
    NX_CHECK(empty_report.failed() == 0U);
    std::uint64_t after_empty = 0U;
    NX_CHECK(affinity::self_affinity(after_empty).has_value());
    NX_CHECK(after_empty == before);

    ThreadSpec defaults{};
    ThreadApplyReport default_report{};
    NX_CHECK(apply_thread_spec_self(defaults, default_report).has_value());
    // @scenario core/thread-management#Default spec preserves inherited attributes
    NX_CHECK(defaults.apply_mode() == ThreadApplyMode::BestEffort);
    NX_CHECK(default_report.requested() == 0U);
    NX_CHECK(default_report.applied() == 0U);
    NX_CHECK(default_report.failed() == 0U);
    NX_CHECK(default_report.first_error() == nexigen::core::ErrorCode::Ok);
    std::uint64_t after_default = 0U;
    NX_CHECK(affinity::self_affinity(after_default).has_value());
    NX_CHECK(after_default == before);

    // Existing value semantics and JSON round-trip remain intact.
    ThreadSpec legacy{};
    NX_CHECK(legacy.set_name("legacy-worker").has_value());
    NX_CHECK(legacy.name() == "legacy-worker");
    const CpuSet mask = CpuSet::from_core_mask(0x5ULL);
    NX_CHECK(mask.contains(0U) && mask.contains(2U) && mask.count() == 2U);
    const nlohmann::json encoded = mask;
    CpuSet decoded{};
    from_json(encoded, decoded);
    // @scenario core/thread-management#Existing thread-management tests pass unchanged
    NX_CHECK(decoded == mask);

    // Host availability is checked at application: a representable CPU the
    // host/cpuset does not permit fails with SystemError, not InvalidArgument.
    cpu_set_t allowed{};
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    std::uint32_t unavailable = CpuSet::max_cpu_id + 1U;
    for (std::uint32_t cpu = 0U; cpu <= CpuSet::max_cpu_id; ++cpu) {
        if (!CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            unavailable = cpu;
            break;
        }
    }
    if (unavailable <= CpuSet::max_cpu_id) {
        const std::uint32_t ids[] = {unavailable};
        const Result<CpuSet> unavailable_set = CpuSet::from_cpus(ids);
        NX_CHECK(unavailable_set.has_value());
        if (unavailable_set.has_value()) {
            ThreadSpec spec{};
            spec.set_cpus(*unavailable_set);
            spec.set_apply_mode(ThreadApplyMode::Required);
            bool applied = true;
            ThreadApplyReport report{};
            std::jthread probe([&] { applied = apply_thread_spec_self(spec, report).has_value(); });
            probe.join();
            // @scenario core/thread-management#Host availability is checked at application
            NX_CHECK(!applied);
            NX_CHECK(report.failed() == ThreadApplyReport::affinity_mask);
            NX_CHECK(report.first_error() == nexigen::core::ErrorCode::SystemError);
        }
    } else {
        std::printf(
            "thread_placement_edges: host exposes every CPU_SET id; unavailable probe skipped\n");
    }

    // Current affinity is not a subset constraint: pinning to one core and then
    // widening to another permitted core succeeds.
    const std::uint64_t first_bit = before & (~before + 1ULL);
    const std::uint64_t remaining = before & ~first_bit;
    if (first_bit != 0ULL && remaining != 0ULL) {
        const std::uint64_t second_bit = remaining & (~remaining + 1ULL);
        const std::uint32_t first_cpu = static_cast<std::uint32_t>(std::countr_zero(first_bit));
        const std::uint32_t second_cpu = static_cast<std::uint32_t>(std::countr_zero(second_bit));
        const std::uint32_t first_ids[] = {first_cpu};
        const std::uint32_t second_ids[] = {second_cpu};
        const Result<CpuSet> first_set = CpuSet::from_cpus(first_ids);
        const Result<CpuSet> second_set = CpuSet::from_cpus(second_ids);
        NX_CHECK(first_set.has_value() && second_set.has_value());
        if (first_set.has_value() && second_set.has_value()) {
            bool pinned = false;
            bool widened = false;
            std::jthread probe([&] {
                ThreadSpec pin_spec{};
                pin_spec.set_cpus(*first_set);
                pin_spec.set_apply_mode(ThreadApplyMode::Required);
                ThreadApplyReport pin_report{};
                pinned = apply_thread_spec_self(pin_spec, pin_report).has_value();
                if (pinned) {
                    ThreadSpec widen_spec{};
                    widen_spec.set_cpus(*second_set);
                    widen_spec.set_apply_mode(ThreadApplyMode::Required);
                    ThreadApplyReport widen_report{};
                    std::uint64_t observed = 0U;
                    widened = apply_thread_spec_self(widen_spec, widen_report).has_value() &&
                              affinity::self_affinity(observed).has_value() &&
                              observed == second_bit;
                }
            });
            probe.join();
            NX_CHECK(pinned);
            // @scenario core/thread-management#Current affinity is not a subset constraint
            NX_CHECK(widened);
        }
    } else {
        std::printf("thread_placement_edges: single-core host; widening probe skipped\n");
    }
}

void test_worker_tuning() {
    using nexigen::runtime::WorkerTuning;
    WorkerTuning defaults{};
    // @scenario core/worker-tuning#Defaults match the documented policy
    NX_CHECK(defaults.poll_interval_us == 1000U);
    NX_CHECK(defaults.spin_budget == 4U);
    NX_CHECK(WorkerTuning::default_poll_interval_us == 1000U);
    NX_CHECK(WorkerTuning::default_spin_budget == 4U);
    NX_CHECK(WorkerTuning::min_poll_interval_us == 50U);
    NX_CHECK(WorkerTuning::max_poll_interval_us == 100'000U);
    NX_CHECK(WorkerTuning::backoff_floor_us == 100U);

    // @scenario core/worker-tuning#Requests outside the range are clamped
    NX_CHECK(WorkerTuning::clamp_poll_us(0U) == 50U);
    NX_CHECK(WorkerTuning::clamp_poll_us(1'000'000U) == 100'000U);
    NX_CHECK(WorkerTuning::clamp_poll_us(1000U) == 1000U);

    // @scenario core/worker-tuning#Sleeps double up to the ceiling
    NX_CHECK(WorkerTuning::backoff_us(1U, 1000U) == 100U);
    NX_CHECK(WorkerTuning::backoff_us(2U, 1000U) == 200U);
    NX_CHECK(WorkerTuning::backoff_us(3U, 1000U) == 400U);
    NX_CHECK(WorkerTuning::backoff_us(4U, 1000U) == 800U);
    NX_CHECK(WorkerTuning::backoff_us(5U, 1000U) == 1000U);
    NX_CHECK(WorkerTuning::backoff_us(6U, 1000U) == 1000U);
    NX_CHECK(WorkerTuning::backoff_us(1U, 50U) == 50U);

#if defined(__linux__) && defined(PR_GET_TIMERSLACK) && defined(PR_SET_TIMERSLACK)
    unsigned long widened = 0UL;
    unsigned long narrow = 0UL;
    std::jthread widener([&widened] {
        static_cast<void>(::prctl(PR_SET_TIMERSLACK, 50000UL, 0, 0, 0));
        WorkerTuning::apply_timer_slack(1000U);
        widened = static_cast<unsigned long>(::prctl(PR_GET_TIMERSLACK));
    });
    widener.join();
    std::jthread narrower([&narrow] {
        static_cast<void>(::prctl(PR_SET_TIMERSLACK, 50000UL, 0, 0, 0));
        WorkerTuning::apply_timer_slack(50U);
        narrow = static_cast<unsigned long>(::prctl(PR_GET_TIMERSLACK));
    });
    narrower.join();
    // @scenario core/worker-tuning#Slack never drops below the kernel default
    NX_CHECK(widened == 500000UL);
    NX_CHECK(narrow == 50000UL);
#endif
}

void test_settings_loader_diagnostics() {
    namespace io = nexigen::core::settings_io;
    using Src = nexigen::core::SettingsSource;
    std::vector<SettingsDiagnostic> diagnostics;
    std::uint64_t counter = 42U;
    io::read_uint(nlohmann::json{{"collect_interval_ns", "bad"}}, "collect_interval_ns", 100ULL,
                  counter, diagnostics, Src::Local);
    NX_CHECK(counter == 42U);
    NX_CHECK(diagnostics.size() == 1U);
    NX_CHECK(diagnostics.back().field == "collect_interval_ns");
    NX_CHECK(diagnostics.back().message == "expected an integer in range");
    NX_CHECK(diagnostics.back().source == Src::Local);

    std::string path = "/keep";
    io::read_sink_string(nlohmann::json{{"path", 7}}, "path", path, diagnostics, Src::Environment);
    NX_CHECK(path == "/keep");
    NX_CHECK(diagnostics.size() == 2U);
    NX_CHECK(diagnostics.back().field == "sink.path");
    NX_CHECK(diagnostics.back().message == "expected a string");
    NX_CHECK(diagnostics.back().source == Src::Environment);

    bool append = true;
    io::read_sink_bool(nlohmann::json{{"append", "no"}}, "append", append, diagnostics,
                       Src::Computed);
    NX_CHECK(append);
    NX_CHECK(diagnostics.size() == 3U);
    NX_CHECK(diagnostics.back().field == "sink.append");
    NX_CHECK(diagnostics.back().message == "expected a boolean");
    NX_CHECK(diagnostics.back().source == Src::Computed);

    const nlohmann::json bad_sink{{"sink", 7}};
    NX_CHECK(io::find_sink(bad_sink, diagnostics, Src::Local) == nullptr);
    NX_CHECK(diagnostics.size() == 4U);
    NX_CHECK(diagnostics.back().field == "sink");
    NX_CHECK(diagnostics.back().message == "expected a JSON object");
    NX_CHECK(diagnostics.back().source == Src::Local);
    // @scenario core/sink-plumbing#Loader diagnostics unchanged after consolidation
    NX_CHECK(diagnostics[0].message == "expected an integer in range" &&
             diagnostics[1].message == "expected a string" &&
             diagnostics[2].message == "expected a boolean" &&
             diagnostics[3].message == "expected a JSON object");
}

void test_worker_thread_loop_path_no_alloc() {
    std::atomic<std::uint64_t> iterations{0U};
    std::atomic<std::ptrdiff_t> alloc_delta{-1};
    nexigen::runtime::WorkerThread<LoopAllocBody> worker{};
    LoopAllocBody body{&iterations, &alloc_delta};
    NX_CHECK(worker.start(nexigen::runtime::ThreadSpec{}, body).has_value());
    for (int i = 0; i < 2000 && iterations.load(std::memory_order_acquire) == 0U; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    // @scenario core/serialization#Vocabulary is cold-path only
    // @scenario core/worker-thread#The loop path adds no work
    NX_CHECK(iterations.load(std::memory_order_acquire) == 100'000U);
    NX_CHECK(alloc_delta.load(std::memory_order_acquire) == 0);
    worker.stop();
}
} // namespace

void suite_ring_positions() {
    run_suite("ring_positions", test_ring_positions);
}

void suite_shard_pool_tls_cache() {
    run_suite("shard_pool_tls_cache", test_shard_pool_tls_cache);
}

void suite_shard_pool_lifecycle() {
    run_suite("shard_pool_lifecycle", test_shard_pool_lifecycle);
}

void suite_shard_pool_registry_unbounded() {
    run_suite("shard_pool_registry", test_shard_pool_registry_unbounded);
}

void suite_shard_pool_flush_targets() {
    run_suite("shard_pool_flush_targets", test_shard_pool_flush_targets);
}

void suite_shard_pool_drain_fairness() {
    run_suite("shard_pool_drain_fairness", test_shard_pool_drain_fairness);
}

void suite_shard_pool_empty_sweep() {
    run_suite("shard_pool_empty_sweep", test_shard_pool_empty_sweep);
}

void suite_sink_pack() {
    run_suite("sink_pack", test_sink_pack);
}

void suite_sink_io() {
    run_suite("sink_io", test_sink_io);
}

void suite_affinity_core() {
    run_suite("affinity_core", test_affinity_core);
}

void suite_thread_placement_edges() {
    run_suite("thread_placement_edges", test_thread_placement_edges);
}

void suite_worker_tuning() {
    run_suite("worker_tuning", test_worker_tuning);
}

void suite_settings_loader_diagnostics() {
    run_suite("settings_loader_diagnostics", test_settings_loader_diagnostics);
}

void suite_worker_thread_loop_path_no_alloc() {
    run_suite("worker_thread_loop_path_no_alloc", test_worker_thread_loop_path_no_alloc);
}

void suite_affinity_legacy_shims() {
    run_suite("affinity_legacy_shims", test_affinity_legacy_shims);
}

void suite_loader_single_implementation() {
    run_suite("loader_single_implementation", test_loader_single_implementation);
}
