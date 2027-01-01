// Split from tracing_test.cpp: nexigen::tracing provider.

#include "tracing_test_support.hpp"
#include "../support/tracing_config_drafts.hpp"

#include <array>
#include <filesystem>

namespace nexigen::tracing::detail {

/// @brief Test-only seam reaching `TracerProvider`'s private liveness flag.
///
/// A friend of `TracerProvider` (declared in `tracer_provider.hpp`); used only
/// by `provider_flush_consumer_stopped` to simulate a consumer that died
/// without sealing. Defined here so the production header stays test-free.
struct TracingTestSeam {
    template <std::size_t ShardCapacity, std::size_t MaxThreads>
    static void
    simulate_consumer_stopped(TracerProvider<ShardCapacity, MaxThreads>& provider) noexcept {
        provider.consuming_.store(false, std::memory_order_release);
    }
};

} // namespace nexigen::tracing::detail

namespace {

bool same_config(const tracing::TraceProviderDraft& a, const tracing::TraceProviderDraft& b) {
    return a.background_cpus == b.background_cpus && a.max_tracers == b.max_tracers &&
           a.max_spans_per_window == b.max_spans_per_window && a.window_ns == b.window_ns &&
           a.worker_poll_interval_us == b.worker_poll_interval_us;
}

bool same_stats(const tracing::DroppedStats& a, const tracing::DroppedStats& b) {
    return a.rate_limited == b.rate_limited && a.buffer_full == b.buffer_full &&
           a.slot_exhausted == b.slot_exhausted;
}

[[nodiscard]] std::filesystem::path tracing_repository_root() {
    std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    if (!std::filesystem::exists(root / "include/nexigen/tracing/tracer.hpp")) {
        root = std::filesystem::current_path();
        while (root.has_parent_path() &&
               !std::filesystem::exists(root / "include/nexigen/tracing/tracer.hpp")) {
            root = root.parent_path();
        }
    }
    return root;
}

[[nodiscard]] std::string read_tracing_source(const std::filesystem::path& relative) {
    std::ifstream input(tracing_repository_root() / relative, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

void provider_lifecycle() {
    using Provider = tracing::TracerProvider<64, 32>;
    using BigProvider = tracing::TracerProvider<1024, 32>;

    // Compile-time shape pins: default footprint is the ~10 MiB one-block
    // budget (design D5) and the object is cache-line aligned (never stack).
    static_assert(sizeof(BigProvider) > 10 * 1024 * 1024);
    static_assert(sizeof(BigProvider) % 64 == 0);
    static_assert(alignof(BigProvider) == 64);
    static_assert(BigProvider::capacity() == 1024);
    static_assert(BigProvider::max_threads() == 32);

    tracing::NullTraceSink null_sink{};

    // Zero heap allocation during construction AND tracer creation: the
    // provider is placement-constructed into static storage.
    {
        alignas(Provider) static std::byte storage[sizeof(Provider)];
        const std::size_t arena_before = arena_used();
        const std::size_t heap_before = heap_in_use();
        auto* provider =
            new (static_cast<void*>(storage)) Provider(tracing::TraceProviderDraft{}, null_sink);
        NX_CHECK(arena_used() == arena_before);
        NX_CHECK(heap_in_use() == heap_before);

        const auto first = provider->get_tracer("engine");
        const auto again = provider->get_tracer("engine");
        const auto other = provider->get_tracer("physics");
        NX_CHECK(first.has_value() && again.has_value() && other.has_value());
        // @scenario tracing/tracer-provider#Repeated scope names return the same tracer
        NX_CHECK(*again == *first);             // repeated name → same handle
        NX_CHECK(*other != *first);             // distinct name → distinct tracer
        NX_CHECK(arena_used() == arena_before); // tracer creation: zero alloc
        NX_CHECK(heap_in_use() == heap_before);

        // The diagnostic surface (spec "Handles and snapshots render
        // diagnostics").
        // @scenario tracing/tracer-provider#Handles and snapshots render diagnostics
        NX_CHECK((*first)->to_string() == "Tracer(scope=engine)");
        NX_CHECK(tracing::to_string(**first) == (*first)->to_string());
        NX_CHECK(std::format("{}", **first) == (*first)->to_string());
        const nlohmann::json tracer_json = **first;
        NX_CHECK(tracer_json.is_object());
        NX_CHECK(tracer_json.at("scope").get<std::string>() == "engine");
        NX_CHECK(provider->to_string().find("TracerProvider(") == 0U);
        NX_CHECK(std::format("{}", *provider) == provider->to_string());
        const tracing::DroppedStats drops = provider->dropped();
        NX_CHECK(drops.to_string() == tracing::to_string(drops));
        NX_CHECK(std::format("{}", drops) == drops.to_string());

        // initialize: idempotent, and the worker launches.
        NX_CHECK(provider->initialize().has_value());
        NX_CHECK(provider->initialize().has_value()); // second call: no-op Ok
        for (int spins = 0; spins < 2'000 && !provider->worker_started(); ++spins) {
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
        NX_CHECK(provider->worker_started());
        NX_CHECK(provider->worker_start_code() == core::ErrorCode::Ok);
        // @scenario tracing/tracer-provider#Distinct scope names return distinct tracers
        {
            auto first_span = (*first)->start_span("first-scope", tracing::SpanKind::Internal);
            auto other_span = (*other)->start_span("other-scope", tracing::SpanKind::Internal);
            NX_CHECK(first_span.active());
            NX_CHECK(other_span.active());
            NX_CHECK(provider->flush().has_value());
        }

        // Control plane round-trips.
        NX_CHECK(provider->is_enabled());
        NX_CHECK(provider->sampling() == tracing::SamplingDecision::RecordAndSample);
        provider->set_enabled(false);
        NX_CHECK(!provider->is_enabled());
        provider->set_sampling(tracing::SamplingDecision::Drop);
        NX_CHECK(provider->sampling() == tracing::SamplingDecision::Drop);
        provider->set_enabled(true);
        provider->set_sampling(tracing::SamplingDecision::RecordAndSample);
        NX_CHECK(provider->is_enabled());
        NX_CHECK(provider->sampling() == tracing::SamplingDecision::RecordAndSample);

        // Dead handles (spec "Dead handles report NotInitialized"): the
        // provider's static storage stays mapped, destruction flips the
        // liveness flag, and handle use fails cleanly.
        const auto doomed = provider->get_tracer("doomed");
        NX_CHECK(doomed.has_value());
        std::destroy_at(provider);
        // @scenario tracing/tracer-provider#Dead handles report NotInitialized
        const auto stale = provider->get_tracer("engine");
        NX_CHECK(!stale.has_value());
        NX_CHECK(stale.error() == core::ErrorCode::NotInitialized);
        {
            auto span = (*doomed)->start_span("after-death", tracing::SpanKind::Internal);
            NX_CHECK(span.error() == core::ErrorCode::NotInitialized);
            NX_CHECK(!span.active());
            static_cast<void>(span.end()); // no-op, no crash
        }
    }
}

void provider_pool_exhaustion() {
    using Provider = tracing::TracerProvider<64, 32>;
    tracing::NullTraceSink null_sink{};

    // Pool exhaustion: BufferFull at the configured limit, existing usable.
    {
        alignas(Provider) static std::byte storage[sizeof(Provider)];
        tracing::TraceProviderDraft config{};
        config.max_tracers = 2;
        auto* provider = new (static_cast<void*>(storage)) Provider(config, null_sink);
        const auto a = provider->get_tracer("a");
        const auto b = provider->get_tracer("b");
        const auto c = provider->get_tracer("c");
        NX_CHECK(a.has_value() && b.has_value());
        // @scenario tracing/tracer-provider#Pool exhaustion is surfaced
        NX_CHECK(!c.has_value() && c.error() == core::ErrorCode::BufferFull);
        // Previously created tracers remain usable.
        {
            auto span = (*a)->start_span("still-works", tracing::SpanKind::Server);
            NX_CHECK(span.active());
        }
        // Oversized scope names are rejected (bounded slot storage).
        const auto too_long = provider->get_tracer(
            "a-scope-name-that-is-longer-than-the-forty-seven-byte-bound-for-sure");
        NX_CHECK(!too_long.has_value() && too_long.error() == core::ErrorCode::InvalidArgument);
        std::destroy_at(provider);
    }
}

void provider_serialization() {
    // Config + DroppedStats trios (spec "Provider serialization surfaces").
    {
        tracing::TraceProviderDraft config{};
        config.background_cpus = nexigen::runtime::CpuSet::from_core_mask(0x5);
        config.max_tracers = 8;
        config.max_spans_per_window = 1000;
        config.window_ns = 500'000'000;
        NX_CHECK(config.to_string() == tracing::to_string(config));
        NX_CHECK(std::format("{}", config) == config.to_string());
        const nlohmann::json j = config;
        // @scenario tracing/tracer-provider#Provider config round-trips through JSON
        tracing::TraceProviderDraft back{};
        nlohmann::from_json(j, back);
        NX_CHECK(back.background_cpus == nexigen::runtime::CpuSet::from_core_mask(0x5) &&
                 back.max_tracers == 8 && back.max_spans_per_window == 1000 &&
                 back.window_ns == 500'000'000);
        NX_CHECK(back.worker_poll_interval_us == 1000U); // default round-trips
        tracing::TraceProviderDraft tuned = config;
        tuned.worker_poll_interval_us = 7500U;
        NX_CHECK(tuned.to_string().find("worker_poll_interval_us=7500") != std::string::npos);
        tracing::TraceProviderDraft tuned_back{};
        nlohmann::from_json(nlohmann::json(tuned), tuned_back);
        NX_CHECK(tuned_back.worker_poll_interval_us == 7500U);
        // Hostile JSON leaves values unchanged.
        const tracing::TraceProviderDraft before = back;
        for (const nlohmann::json& bad :
             {nlohmann::json(1), nlohmann::json{1, 2}, nlohmann::json(nullptr),
              nlohmann::json{{"core_mask", "x"}, {"max_tracers", false}}}) {
            nlohmann::from_json(bad, back);
            NX_CHECK(same_config(back, before));
        }

        const tracing::DroppedStats stats{3, 5, 7};
        NX_CHECK(stats.total() == 15);
        NX_CHECK(stats.to_string() == tracing::to_string(stats));
        NX_CHECK(std::format("{}", stats) == stats.to_string());
        const nlohmann::json j_stats = stats;
        tracing::DroppedStats stats_back{};
        nlohmann::from_json(j_stats, stats_back);
        NX_CHECK(stats_back.rate_limited == 3 && stats_back.buffer_full == 5 &&
                 stats_back.slot_exhausted == 7);
        const tracing::DroppedStats stats_before = stats_back;
        for (const nlohmann::json& bad :
             {nlohmann::json(1), nlohmann::json{1, 2}, nlohmann::json(nullptr)}) {
            nlohmann::from_json(bad, stats_back);
            NX_CHECK(same_stats(stats_back, stats_before));
        }
    }
}

void provider_idle_wakeups() {
    using Provider = tracing::TracerProvider<64, 32>;

    // Worker idle behaviour: the poll interval bounds idle wake-ups, and a
    // flush is still answered at the next wake-up.
    {
        auto process_tids = [] {
            std::vector<long> tids;
            if (DIR* dir = ::opendir("/proc/self/task")) {
                while (const dirent* entry = ::readdir(dir)) {
                    if (entry->d_name[0] != '.') {
                        tids.push_back(std::strtol(entry->d_name, nullptr, 10));
                    }
                }
                ::closedir(dir);
            }
            return tids;
        };
        auto voluntary_switches = [](long tid) {
            std::ifstream status("/proc/self/task/" + std::to_string(tid) + "/status");
            std::string line;
            while (std::getline(status, line)) {
                if (line.rfind("voluntary_ctxt_switches:", 0) == 0) {
                    return std::strtol(line.c_str() + 24, nullptr, 10);
                }
            }
            return -1L;
        };
        auto idle_wakeups = [&](std::uint32_t poll_us, int window_ms) {
            tracing::NullTraceSink idle_sink{};
            tracing::TraceProviderDraft config{};
            config.worker_poll_interval_us = poll_us;
            alignas(Provider) static std::byte storage[sizeof(Provider)];
            const std::vector<long> before = process_tids();
            auto* provider = new (static_cast<void*>(storage)) Provider(config, idle_sink);
            NX_CHECK(provider->initialize().has_value());
            for (int spins = 0; spins < 2'000 && !provider->worker_started(); ++spins) {
                std::this_thread::sleep_for(std::chrono::microseconds(500));
            }
            long worker = -1;
            for (const long tid : process_tids()) {
                if (std::find(before.begin(), before.end(), tid) == before.end()) {
                    worker = tid;
                }
            }
            NX_CHECK(worker > 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(100)); // backoff settles
            const long start = voluntary_switches(worker);
            std::this_thread::sleep_for(std::chrono::milliseconds(window_ms));
            const long end = voluntary_switches(worker);
            const auto t0 = std::chrono::steady_clock::now();
            NX_CHECK(provider->flush().has_value());
            NX_CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(2));
            std::destroy_at(provider);
            return (start < 0 || end < 0) ? -1L : end - start;
        };
        const long dflt = idle_wakeups(1000U, 500);
        const long tuned = idle_wakeups(20'000U, 500);
        std::printf(
            "tracing worker idle: default poll -> %ld, 20 ms poll -> %ld wake-ups / 500 ms\n", dflt,
            tuned);
        // @scenario tracing/tracer-provider#Idle consumer wake-ups are bounded by the ceiling
        NX_CHECK(dflt >= 0 && dflt < 1200); // former 200 us poll: ~2000
        NX_CHECK(tuned >= 0 && tuned < 120);
    }
}

void provider_affinity() {
    using Provider = tracing::TracerProvider<64, 32>;

    // Worker affinity round-trip (spec "Worker affinity matches the
    // configured mask"): a valid single allowed core, the mask the WORKER
    // observed, and the affinity at delivery time.
    {
        std::uint64_t allowed = 0ULL;
        NX_CHECK(tracing::detail::self_affinity(allowed).has_value());
        std::uint64_t core = 0ULL;
        for (std::size_t bit = 0; bit < 64U && core == 0ULL; ++bit) {
            if ((allowed & (1ULL << bit)) != 0ULL) {
                core = 1ULL << bit;
            }
        }
        RecordingSink sink{};
        tracing::TraceProviderDraft config{};
        config.background_cpus = nexigen::runtime::CpuSet::from_core_mask(core);
        alignas(Provider) static std::byte storage[sizeof(Provider)];
        auto* provider = new (static_cast<void*>(storage)) Provider(config, sink);
        NX_CHECK(provider->initialize().has_value());
        const auto tracer = provider->get_tracer("affinity");
        NX_CHECK(tracer.has_value());
        { auto span = (*tracer)->start_span("pinned", tracing::SpanKind::Internal); }
        NX_CHECK(provider->flush().has_value());
        NX_CHECK(provider->worker_started());
        NX_CHECK(provider->worker_start_code() == core::ErrorCode::Ok);
        // @scenario tracing/tracer-provider#Worker affinity matches the configured mask
        NX_CHECK(provider->worker_mask() == core); // the worker's own reading
        NX_CHECK((provider->worker_thread_report().applied() &
                  nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
        NX_CHECK(provider->worker_thread_report().failed() == 0U);
        NX_CHECK(sink.count == 1);
        NX_CHECK(sink.deliverer_tid.load(std::memory_order_relaxed) != 0U);
        NX_CHECK(sink.deliverer_tid.load(std::memory_order_relaxed) !=
                 static_cast<std::uint32_t>(::syscall(SYS_gettid))); // not main
        NX_CHECK(sink.deliverer_mask.load(std::memory_order_relaxed) ==
                 core); // pthread_getaffinity_np ON the worker at delivery
        sink.reset();
        std::destroy_at(provider);
    }

    // Zero-mask inheritance (spec: "a zero mask inherits OS placement"): the
    // worker's mask equals the creating thread's mask at construction time.
    {
        std::uint64_t main_mask = 0ULL;
        NX_CHECK(tracing::detail::self_affinity(main_mask).has_value());
        RecordingSink sink{};
        alignas(Provider) static std::byte storage[sizeof(Provider)];
        auto* provider =
            new (static_cast<void*>(storage)) Provider(tracing::TraceProviderDraft{}, sink);
        NX_CHECK(provider->initialize().has_value());
        for (int spins = 0; spins < 2'000 && !provider->worker_started(); ++spins) {
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
        NX_CHECK(provider->worker_started());
        NX_CHECK(provider->worker_mask() == main_mask);
        std::destroy_at(provider);
    }
}

void provider_pin_failure() {
    using Provider = tracing::TracerProvider<64, 32>;

    // A failing mask surfaces SystemError in the startup snapshot WITHOUT
    // stopping the pipeline (spec "Pin failures are visible"): probe every
    // single-bit mask on a probe thread and use the first the MACHINE
    // rejects (an offline core or a cgroup-restricted box). On a fully
    // available 64-CPU machine no uint64 mask can fail — the assertion then
    // runs the identical code path on the positive side with a printed note
    // (only the input differs; the error handling is unreachable there).
    {
        std::atomic<std::uint64_t> failing{0ULL};
        {
            std::jthread probe([&failing] {
                for (std::size_t bit = 63; bit > 0; --bit) {
                    if (!tracing::detail::pin_self(1ULL << bit).has_value()) {
                        failing.store(1ULL << bit, std::memory_order_relaxed);
                        return;
                    }
                }
            });
            probe.join();
        }
        RecordingSink sink{};
        tracing::TraceProviderDraft config{};
        const std::uint64_t rejected = failing.load(std::memory_order_relaxed);
        config.background_cpus = nexigen::runtime::CpuSet::from_core_mask(
            rejected != 0ULL ? rejected : 1ULL); // pinnable fallback
        alignas(Provider) static std::byte storage[sizeof(Provider)];
        auto* provider = new (static_cast<void*>(storage)) Provider(config, sink);
        NX_CHECK(provider->initialize().has_value());
        const auto tracer = provider->get_tracer("pin-probe");
        NX_CHECK(tracer.has_value());
        { auto span = (*tracer)->start_span("still-records", tracing::SpanKind::Internal); }
        NX_CHECK(provider->flush().has_value());
        NX_CHECK(provider->worker_started());
        NX_CHECK(sink.count == 1); // spans still record and drain either way
        if (rejected != 0ULL) {
            std::printf("provider: failing mask 0x%llx rejected as expected\n",
                        static_cast<unsigned long long>(rejected));
            NX_CHECK(provider->worker_start_code() == core::ErrorCode::SystemError);
        } else {
            std::printf("provider: all 64 single-bit masks pin on this machine "
                        "(64 online CPUs) — SystemError snapshot assertion run "
                        "on the positive path only\n");
            NX_CHECK(provider->worker_start_code() == core::ErrorCode::Ok);
        }
        sink.reset();
        std::destroy_at(provider);
    }
    // A high CPU id that is not in the process's affinity set must fail the
    // affinity request visibly while the BestEffort pipeline keeps draining.
    {
        const std::array<std::uint32_t, 1> offline{1023U};
        const auto offline_set = nexigen::runtime::CpuSet::from_cpus(offline);
        NX_CHECK(offline_set.has_value());
        if (offline_set.has_value()) {
            RecordingSink sink{};
            tracing::TraceProviderDraft config{};
            config.background_cpus = *offline_set;
            alignas(Provider) static std::byte storage[sizeof(Provider)];
            auto* provider = new (static_cast<void*>(storage)) Provider(config, sink);
            NX_CHECK(provider->initialize().has_value());
            const auto tracer = provider->get_tracer("offline-cpu");
            NX_CHECK(tracer.has_value());
            if (tracer.has_value()) {
                std::thread producer([tracer = *tracer] {
                    auto span = tracer->start_span("still-records", tracing::SpanKind::Internal);
                    static_cast<void>(span);
                });
                producer.join();
            }
            // clang-format off
            // @scenario tracing/tracer-provider#Pin failures are visible without stopping the pipeline
            // clang-format on
            NX_CHECK(provider->flush().has_value());
            NX_CHECK(provider->worker_started());
            NX_CHECK(provider->worker_start_code() == core::ErrorCode::SystemError);
            NX_CHECK((provider->worker_thread_report().failed() &
                      nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
            NX_CHECK(sink.count == 1);
            sink.reset();
            std::destroy_at(provider);
        }
    }
}

void provider_high_cpu_support() {
    using Provider = tracing::TracerProvider<64, 32>;
    const std::array<std::uint32_t, 1> high_cpu{64U};
    const auto high_set = nexigen::runtime::CpuSet::from_cpus(high_cpu);
    NX_CHECK(high_set.has_value());
    if (!high_set.has_value()) {
        return;
    }
    cpu_set_t allowed{};
    const bool cpu64_allowed =
        ::sched_getaffinity(0, sizeof(allowed), &allowed) == 0 && CPU_ISSET(64, &allowed);
    RecordingSink sink{};
    tracing::TraceProviderDraft config{};
    config.background_cpus = *high_set;
    alignas(Provider) static std::byte storage[sizeof(Provider)];
    auto* provider = new (static_cast<void*>(storage)) Provider(config, sink);
    // @scenario tracing/tracer-provider#CPU above 63 is supported
    NX_CHECK(provider->to_string().find("background_cpus=64") != std::string::npos);
    NX_CHECK(config.background_cpus.contains(64U));
    NX_CHECK(provider->initialize().has_value());
    const auto tracer = provider->get_tracer("high-cpu");
    NX_CHECK(tracer.has_value());
    if (tracer.has_value()) {
        std::thread producer([tracer = *tracer] {
            auto span = tracer->start_span("high-cpu-span", tracing::SpanKind::Internal);
            static_cast<void>(span);
        });
        producer.join();
    }
    NX_CHECK(provider->flush().has_value());
    NX_CHECK(sink.count == 1);
    if (cpu64_allowed) {
        NX_CHECK(provider->worker_start_code() == core::ErrorCode::Ok);
    } else {
        NX_CHECK(provider->worker_start_code() == core::ErrorCode::SystemError);
        NX_CHECK((provider->worker_thread_report().failed() &
                  nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    }
    sink.reset();
    std::destroy_at(provider);
}

void provider_stress_fifo() {
    // Per-shard FIFO and fair drain under 32-thread stress (spec): every
    // thread's spans drain in that thread's start order, no thread starved.
    // ShardCapacity 1024 ≥ per-thread span count: drops are impossible by
    // construction, so the assertions check ORDER, not queueing luck.
    {
        using StressProvider = tracing::TracerProvider<1024, 32>;
        RecordingSink sink{};
        alignas(StressProvider) static std::byte storage[sizeof(StressProvider)];
        auto* provider =
            new (static_cast<void*>(storage)) StressProvider(tracing::TraceProviderDraft{}, sink);
        NX_CHECK(provider->initialize().has_value());
        const auto tracer = provider->get_tracer("stress");
        NX_CHECK(tracer.has_value());

        constexpr int threads = 32;
        constexpr int per_thread = 300;
        std::atomic<int> ready{0};
        std::atomic<bool> go{false};
        std::array<std::atomic<bool>, static_cast<std::size_t>(threads)> allow_exit{};
        for (auto& flag : allow_exit) {
            flag.store(false, std::memory_order_relaxed);
        }
        std::vector<std::jthread> workers;
        workers.reserve(threads);
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([tracer = *tracer, &ready, &go, &allow_exit, t] {
                ready.fetch_add(1, std::memory_order_relaxed);
                while (!go.load(std::memory_order_relaxed)) {
                    std::this_thread::yield();
                }
                for (int i = 0; i < per_thread; ++i) {
                    auto span = tracer->start_span("stress-span", tracing::SpanKind::Internal);
                    static_cast<void>(span.set_attribute("seq", i));
                }
                while (!allow_exit[static_cast<std::size_t>(t)].load(std::memory_order_acquire)) {
                    std::this_thread::yield();
                }
            });
        }
        while (ready.load(std::memory_order_relaxed) < threads) {
            std::this_thread::yield();
        }
        go.store(true, std::memory_order_relaxed);
        // Exit one producer at a time: TLS slot release takes the cold
        // registry lock, and simultaneous exits under TSan can livelock that
        // spinlock even though every thread has already produced its spans.
        for (int t = 0; t < threads; ++t) {
            allow_exit[static_cast<std::size_t>(t)].store(true, std::memory_order_release);
            workers[static_cast<std::size_t>(t)].join();
        }
        NX_CHECK(provider->flush().has_value());

        // @scenario tracing/tracer-provider#Up to 32 producer threads get exclusive shards
        NX_CHECK(sink.count == static_cast<std::size_t>(threads) * per_thread);
        NX_CHECK(sink.over_capacity.load(std::memory_order_relaxed) == 0);
        NX_CHECK(provider->dropped().total() == 0);
        // Per-thread FIFO: sequence attributes strictly increasing per tid;
        // every producer thread represented.
        std::unordered_map<std::uint32_t, int> last_seq;
        std::unordered_map<std::uint32_t, int> counts;
        // @scenario tracing/tracer-provider#Per-shard FIFO and fair drain hold
        for (std::size_t i = 0; i < sink.count; ++i) {
            const tracing::SpanRecord& record = sink.view()[i];
            NX_CHECK(record.attribute_count == 1);
            const std::int64_t seq = record.attributes[0].value.i64;
            const auto inserted = last_seq.emplace(record.thread_id, -1);
            NX_CHECK(seq > inserted.first->second); // in this thread's order
            inserted.first->second = static_cast<int>(seq);
            ++counts[record.thread_id];
        }
        NX_CHECK(last_seq.size() == static_cast<std::size_t>(threads)); // no starvation
        for (const auto& [tid, count] : counts) {
            NX_CHECK(count == per_thread);
            static_cast<void>(tid);
        }
        sink.reset();
        std::destroy_at(provider);
    }
}

void provider_thread_pool() {
    using Provider = tracing::TracerProvider<64, 32>;

    // Sequential short-lived threads: each exits and the consumer drains its
    // shard before the next starts, so slots are reused and every span is
    // accepted (spec "Sequential thread churn beyond the slot count keeps
    // logging").
    {
        RecordingSink sink{};
        alignas(Provider) static std::byte storage[sizeof(Provider)];
        auto* provider =
            new (static_cast<void*>(storage)) Provider(tracing::TraceProviderDraft{}, sink);
        NX_CHECK(provider->initialize().has_value());
        const auto tracer = provider->get_tracer("pool");
        NX_CHECK(tracer.has_value());
        for (int t = 0; t < 33; ++t) {
            std::jthread ephemeral([tracer = *tracer] {
                auto span = tracer->start_span("ephemeral", tracing::SpanKind::Consumer);
                static_cast<void>(span);
            });
            ephemeral.join();
            NX_CHECK(provider->flush().has_value()); // drain and release the slot
        }
        NX_CHECK(provider->dropped().slot_exhausted == 0);
        NX_CHECK(provider->dropped().buffer_full == 0);
        NX_CHECK(provider->dropped().rate_limited == 0);
        NX_CHECK(sink.count == 33); // every sequential thread was accepted
        sink.reset();
        std::destroy_at(provider);
    }

    // Concurrent threads: all claim before any exits, so the 33rd is dropped
    // and counted while the first 32 keep their slots.
    {
        RecordingSink sink{};
        alignas(Provider) static std::byte storage[sizeof(Provider)];
        auto* provider =
            new (static_cast<void*>(storage)) Provider(tracing::TraceProviderDraft{}, sink);
        NX_CHECK(provider->initialize().has_value());
        const auto tracer = provider->get_tracer("pool");
        NX_CHECK(tracer.has_value());
        std::atomic<int> started{0};
        std::array<std::atomic<bool>, 33> release{};
        for (auto& flag : release) {
            flag.store(false, std::memory_order_relaxed);
        }
        std::vector<std::jthread> threads;
        threads.reserve(33);
        for (int t = 0; t < 33; ++t) {
            threads.emplace_back([tracer = *tracer, &started, &release, t] {
                auto span = tracer->start_span("concurrent", tracing::SpanKind::Consumer);
                started.fetch_add(1, std::memory_order_release);
                while (!release[static_cast<std::size_t>(t)].load(std::memory_order_acquire)) {
                    std::this_thread::yield();
                }
            });
        }
        while (started.load(std::memory_order_acquire) < 33) {
            std::this_thread::yield();
        }
        // Every thread has claimed (or been dropped) before any exits; close
        // the TLS slot releases one at a time to avoid atomic spinlock
        // contention in the cold registry path under TSan.
        for (int t = 0; t < 33; ++t) {
            release[static_cast<std::size_t>(t)].store(true, std::memory_order_release);
            threads[static_cast<std::size_t>(t)].join();
        }
        NX_CHECK(provider->flush().has_value());
        // @scenario tracing/tracer-provider#Threads beyond the pool drop visibly
        NX_CHECK(provider->dropped().slot_exhausted == 1); // exactly the 33rd
        NX_CHECK(provider->dropped().buffer_full == 0);
        NX_CHECK(provider->dropped().rate_limited == 0);
        NX_CHECK(sink.count == 32); // the first 32 threads' spans drained
        sink.reset();
        std::destroy_at(provider);
    }
}

void provider_drop_counters() {
    using Provider = tracing::TracerProvider<64, 32>;

    // Exact drop counters, deterministic (never-initialized provider: no
    // consumer exists, so capacity accounting is exact):
    //   buffer_full: capacity 64 → 70 spans, 64 accepted, 6 dropped;
    //   destruction then drains exactly the 64 accepted records inline.
    // The spans run on a DEDICATED thread: this suite constructs many
    // providers on the main thread, and the 4-entry TLS slot map fills —
    // a 5th provider would re-claim a fresh slot (and fresh throttle
    // window) per span. One producer thread per provider is the deployment
    // model the design assumes.
    {
        RecordingSink sink{};
        alignas(Provider) static std::byte storage[sizeof(Provider)];
        auto* provider =
            new (static_cast<void*>(storage)) Provider(tracing::TraceProviderDraft{}, sink);
        const auto tracer = provider->get_tracer("fill");
        NX_CHECK(tracer.has_value());
        // @scenario tracing/tracer-provider#Producers never wait on the worker
        std::atomic<int> attempted{0};
        std::jthread producer([tracer = *tracer, &attempted] {
            for (int i = 0; i < 70; ++i) {
                attempted.fetch_add(1, std::memory_order_relaxed);
                auto span = tracer->start_span("filler", tracing::SpanKind::Internal);
                NX_CHECK(span.active()); // the push drops, the span is still valid
                static_cast<void>(span.set_attribute("i", i));
            }
        });
        producer.join();
        // @scenario tracing/scoped-span#Producers are immune to consumer stalls
        NX_CHECK(attempted.load(std::memory_order_relaxed) == 70);
        // @scenario tracing/tracer-provider#Full shards count as buffer_full
        // @scenario tracing/scoped-span#A full shard drops instead of blocking
        NX_CHECK(provider->dropped().buffer_full == 6);
        NX_CHECK(provider->dropped().rate_limited == 0);
        NX_CHECK(provider->dropped().slot_exhausted == 0);
        std::destroy_at(provider);  // inline drain of the never-initialized
        NX_CHECK(sink.count == 64); // every ACCEPTED record delivered
        NX_CHECK(sink.started.load(std::memory_order_relaxed));
        NX_CHECK(sink.stopped.load(std::memory_order_relaxed));
        sink.reset();
    }
}

void provider_rate_budget() {
    using Provider = tracing::TracerProvider<64, 32>;

    // The span-rate budget counts rate_limited exactly (spec "The span-rate
    // budget counts rate_limited"): budget 2 per 1 s window, on a dedicated
    // producer thread (same TLS-slot reasoning as above).
    {
        RecordingSink sink{};
        tracing::TraceProviderDraft config{};
        config.max_spans_per_window = 2;
        config.window_ns = 1'000'000'000;
        alignas(Provider) static std::byte storage[sizeof(Provider)];
        auto* provider = new (static_cast<void*>(storage)) Provider(config, sink);
        NX_CHECK(provider->initialize().has_value());
        const auto tracer = provider->get_tracer("budget");
        NX_CHECK(tracer.has_value());
        std::atomic<int> active_count{0};
        std::jthread producer([tracer = *tracer, &active_count] {
            for (int i = 0; i < 3; ++i) {
                auto span = tracer->start_span("budgeted", tracing::SpanKind::Producer);
                NX_CHECK(span.active() == (i < 2)); // the third is rejected
                if (span.active()) {
                    active_count.fetch_add(1, std::memory_order_relaxed);
                }
            }
            auto span4 = tracer->start_span("rejected", tracing::SpanKind::Producer);
            NX_CHECK(!span4.active()); // rejected BEFORE queue interaction
        });
        producer.join();
        NX_CHECK(active_count.load(std::memory_order_relaxed) == 2);
        // @scenario tracing/tracer-provider#The span-rate budget counts rate_limited
        NX_CHECK(provider->dropped().rate_limited == 2);
        NX_CHECK(provider->dropped().buffer_full == 0);
        NX_CHECK(provider->flush().has_value());
        NX_CHECK(sink.count == 2);
        sink.reset();
        std::destroy_at(provider);
    }
}

void provider_flush() {
    using Provider = tracing::TracerProvider<64, 32>;

    // Flush barrier: returns only after drain durability, and sink errors
    // propagate (spec "Flush waits for durability").
    {
        // Durability: spans ended, flush, sink saw every record AND its own
        // flush() ran before flush() returned.
        RecordingSink sink{};
        alignas(Provider) static std::byte storage[sizeof(Provider)];
        auto* provider =
            new (static_cast<void*>(storage)) Provider(tracing::TraceProviderDraft{}, sink);
        NX_CHECK(provider->initialize().has_value());
        const auto tracer = provider->get_tracer("barrier");
        NX_CHECK(tracer.has_value());
        for (int i = 0; i < 10; ++i) {
            auto span = (*tracer)->start_span("durability", tracing::SpanKind::Internal);
            static_cast<void>(span);
        }
        NX_CHECK(provider->flush().has_value());
        // @scenario tracing/tracer-provider#Flush waits for durability
        NX_CHECK(sink.count == 10); // drained before flush() returned
        NX_CHECK(sink.flush_calls.load(std::memory_order_relaxed) >= 1);
        sink.reset();
        std::destroy_at(provider);

        // Error propagation: a failing sink flush surfaces as SystemError.
        FailingFlushSink failing{};
        alignas(Provider) static std::byte storage2[sizeof(Provider)];
        auto* provider2 =
            new (static_cast<void*>(storage2)) Provider(tracing::TraceProviderDraft{}, failing);
        NX_CHECK(provider2->initialize().has_value());
        const auto tracer2 = provider2->get_tracer("failing");
        NX_CHECK(tracer2.has_value());
        { auto span = (*tracer2)->start_span("x", tracing::SpanKind::Internal); }
        const core::Status flushed = provider2->flush();
        NX_CHECK(!flushed.has_value());
        NX_CHECK(flushed.error() == core::ErrorCode::SystemError);
        // @scenario tracing/tracer-provider#Unbound provider stays silent
        const core::Status unbound_status = provider2->delivery_status();
        NX_CHECK(!unbound_status.has_value());
        NX_CHECK(unbound_status.error() == core::ErrorCode::SystemError);
        provider2->~TracerProvider();
    }
}

void provider_flush_consumer_stopped() {
    using Provider = tracing::TracerProvider<64, 32>;
    tracing::NullTraceSink sink{};
    alignas(Provider) static std::byte storage[sizeof(Provider)];
    auto* provider =
        new (static_cast<void*>(storage)) Provider(tracing::TraceProviderDraft{}, sink);
    NX_CHECK(provider->initialize().has_value());
    tracing::detail::TracingTestSeam::simulate_consumer_stopped(*provider);

    const auto reinit = provider->initialize();
    // @scenario tracing/tracer-provider#Repeated initialization notices a dead consumer
    NX_CHECK(!reinit.has_value() && reinit.error() == core::ErrorCode::SystemError);

    const auto start = std::chrono::steady_clock::now();
    const core::Status flushed = provider->flush();
    const auto elapsed = std::chrono::steady_clock::now() - start;
    // @scenario tracing/tracer-provider#Flush fails fast after the consumer stops
    NX_CHECK(!flushed.has_value());
    NX_CHECK(flushed.error() == core::ErrorCode::SystemError);
    NX_CHECK(elapsed < std::chrono::seconds(1));

    std::destroy_at(provider);
}

void provider_shutdown() {
    using Provider = tracing::TracerProvider<64, 32>;
    tracing::NullTraceSink null_sink{};

    // Shutdown drain: destruction loses no accepted record (spec "Destruction
    // does not lose accepted records") — no flush() call before destruction.
    {
        RecordingSink sink{};
        alignas(Provider) static std::byte storage[sizeof(Provider)];
        auto* provider =
            new (static_cast<void*>(storage)) Provider(tracing::TraceProviderDraft{}, sink);
        NX_CHECK(provider->initialize().has_value());
        const auto tracer = provider->get_tracer("shutdown");
        NX_CHECK(tracer.has_value());
        for (int i = 0; i < 25; ++i) {
            auto span = (*tracer)->start_span("last-words", tracing::SpanKind::Internal);
            static_cast<void>(span);
        }
        std::destroy_at(provider); // drain-on-join
        // @scenario tracing/tracer-provider#Destruction does not lose accepted records
        NX_CHECK(sink.count == 25);
        NX_CHECK(sink.stopped.load(std::memory_order_relaxed));
        sink.reset();
    }

    // flush() before initialize() reports NotInitialized (no worker exists).
    {
        alignas(Provider) static std::byte storage[sizeof(Provider)];
        auto* provider =
            new (static_cast<void*>(storage)) Provider(tracing::TraceProviderDraft{}, null_sink);
        const core::Status flushed = provider->flush();
        NX_CHECK(!flushed.has_value());
        NX_CHECK(flushed.error() == core::ErrorCode::NotInitialized);
        std::destroy_at(provider);
    }
}

void test_provider_quiesce() {
    // Explicit quiescence: final drain, closed control plane, live storage.
    using Provider = tracing::TracerProvider<64, 32>;
    RecordingSink sink{};
    alignas(Provider) static std::byte storage[sizeof(Provider)];
    auto* provider =
        new (static_cast<void*>(storage)) Provider(tracing::TraceProviderDraft{}, sink);
    NX_CHECK(provider->initialize().has_value());

    const auto tracer = provider->get_tracer("quiesce");
    NX_CHECK(tracer.has_value());
    if (!tracer) {
        return;
    }

    {
        auto span = (*tracer)->start_span("delivered", tracing::SpanKind::Internal);
        NX_CHECK(span.active());
    }

    NX_CHECK(provider->quiesce().has_value());
    NX_CHECK(sink.started.load());
    NX_CHECK(sink.stopped.load());
    // @scenario tracing/tracer-provider#Accepted spans are delivered
    NX_CHECK(sink.count == 1U); // accepted span delivered before the call returns

    // Idempotent: no second drain, no second sink stop/flush.
    const int flushes_sealed = sink.flush_calls.load();
    // @scenario tracing/tracer-provider#Repeated quiescence is harmless
    NX_CHECK(provider->quiesce().has_value());
    NX_CHECK(sink.count == 1U);
    NX_CHECK(sink.flush_calls.load() == flushes_sealed);

    // Control plane is closed.
    // @scenario tracing/tracer-provider#Quiesced hierarchy is closed
    const auto late = provider->get_tracer("late");
    NX_CHECK(!late.has_value() && late.error() == core::ErrorCode::NotInitialized);
    const auto late_flush = provider->flush();
    NX_CHECK(!late_flush.has_value() && late_flush.error() == core::ErrorCode::NotInitialized);
    const auto late_init = provider->initialize();
    NX_CHECK(!late_init.has_value() && late_init.error() == core::ErrorCode::NotInitialized);

    // A span started on an existing handle after quiescence is inactive.
    // @scenario tracing/tracer-provider#Handles stay memory-safe while span starts close
    auto inactive = (*tracer)->start_span("late-span", tracing::SpanKind::Internal);
    NX_CHECK(!inactive.active());
    NX_CHECK(inactive.error() == core::ErrorCode::NotInitialized);

    // Diagnostics stay available; destruction performs no drain.
    // @scenario tracing/tracer-provider#Diagnostics remain available
    NX_CHECK(!provider->to_string().empty());
    NX_CHECK(!provider->dropped().to_string().empty());
    NX_CHECK(!provider->worker_thread_report().to_string().empty());
    const std::size_t count_before_destruction = sink.count;
    const int flushes_before_destruction = sink.flush_calls.load();
    std::destroy_at(provider);
    // @scenario tracing/tracer-provider#Quiesced provider is not drained again
    NX_CHECK(sink.flush_calls.load() == flushes_before_destruction);
    // @scenario tracing/tracer-provider#Destruction does not drain twice
    NX_CHECK(sink.count == count_before_destruction);

    // A span already in flight when quiescence runs is memory-safe and never
    // delivered.
    RecordingSink inflight_sink{};
    alignas(Provider) static std::byte inflight_storage[sizeof(Provider)];
    auto* inflight_provider = new (static_cast<void*>(inflight_storage))
        Provider(tracing::TraceProviderDraft{}, inflight_sink);
    NX_CHECK(inflight_provider->initialize().has_value());
    const auto inflight_tracer = inflight_provider->get_tracer("inflight");
    NX_CHECK(inflight_tracer.has_value());
    if (!inflight_tracer) {
        return;
    }
    {
        std::atomic<bool> span_active{false};
        std::atomic<bool> started{false};
        std::atomic<bool> release{false};
        std::thread producer([tracer = *inflight_tracer, &span_active, &started, &release] {
            auto span = tracer->start_span("still-running", tracing::SpanKind::Internal);
            span_active.store(span.active(), std::memory_order_relaxed);
            started.store(true, std::memory_order_release);
            while (!release.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
        });
        while (!started.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        NX_CHECK(inflight_provider->quiesce().has_value());
        release.store(true, std::memory_order_release);
        producer.join();
        NX_CHECK(span_active.load(std::memory_order_relaxed));
    } // finish_span pushes into a stopped ring; no consumer, no delivery
    // @scenario tracing/tracer-provider#Spans already in flight
    NX_CHECK(inflight_sink.count == 0U);
    std::destroy_at(inflight_provider);
}

struct ToggleDeliverySink {
    std::atomic<bool> fail{false};
    std::atomic<int> events{0};
    std::atomic<int> starts{0};
    core::Status start() noexcept {
        starts.fetch_add(1);
        return {};
    }
    core::Status on_event(const tracing::SpanRecord&) noexcept {
        events.fetch_add(1, std::memory_order_relaxed);
        return fail.load(std::memory_order_relaxed) ? std::unexpected(core::ErrorCode::SystemError)
                                                    : core::Status{};
    }
    core::Status flush() noexcept { return {}; }
    void stop() noexcept {}
    std::string to_string() const { return "ToggleDeliverySink"; }
};

struct TracingDiagCollector {
    std::atomic<int> count{0};
    std::atomic<nexigen::core::DiagnosticSource> last_source{
        nexigen::core::DiagnosticSource::Chrono};
    std::atomic<nexigen::core::DiagnosticKind> last_kind{nexigen::core::DiagnosticKind::Started};
    std::atomic<nexigen::core::ErrorCode> last_error{nexigen::core::ErrorCode::Ok};
};

void test_provider_diagnostics() {
    std::thread producer([] {
        using nexigen::core::DiagnosticKind;
        using nexigen::core::DiagnosticSource;

        using Provider = tracing::TracerProvider<64, 32>;
        ToggleDeliverySink sink{};
        TracingDiagCollector collector{};
        const nexigen::core::DiagnosticBinding binding{
            &collector, [](void* self, const nexigen::core::DiagnosticEvent& event) noexcept {
                auto* c = static_cast<TracingDiagCollector*>(self);
                c->last_source.store(event.source, std::memory_order_relaxed);
                c->last_kind.store(event.kind, std::memory_order_relaxed);
                c->last_error.store(event.error, std::memory_order_relaxed);
                c->count.fetch_add(1, std::memory_order_release);
            }};

        alignas(Provider) static std::byte storage[sizeof(Provider)];
        auto* provider = new (static_cast<void*>(storage))
            Provider(tracing::TraceProviderDraft{}, sink, binding);

        // initialize() reports Started.
        NX_CHECK(provider->initialize().has_value());
        // @scenario tracing/tracer-provider#Start is reported once
        NX_CHECK(collector.count.load() == 1);
        NX_CHECK(collector.last_source.load() == DiagnosticSource::Tracing);
        NX_CHECK(collector.last_kind.load() == DiagnosticKind::Started);
        provider->set_enabled(true);

        const auto tracer = provider->get_tracer("diag");
        NX_CHECK(tracer.has_value());
        if (!tracer) {
            return;
        }

        // A failing delivery degrades once; repeated failures do not repeat it.
        sink.fail.store(true, std::memory_order_relaxed);
        {
            auto span = (*tracer)->start_span("failing", tracing::SpanKind::Internal);
            NX_CHECK(span.active());
            NX_CHECK(span.error() == nexigen::core::ErrorCode::Ok);
        }
        for (int i = 0; i < 2000 && collector.count.load() < 2; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        // @scenario tracing/tracer-provider#A failing delivery degrades once
        NX_CHECK(collector.count.load() == 2);
        NX_CHECK(collector.last_kind.load() == DiagnosticKind::Degraded);
        NX_CHECK(collector.last_error.load() == nexigen::core::ErrorCode::SystemError);
        // @scenario tracing/tracer-provider#Status is pollable without I/O
        const int events_before_status = sink.events.load(std::memory_order_relaxed);
        const auto status = provider->delivery_status();
        NX_CHECK(sink.events.load(std::memory_order_relaxed) == events_before_status);
        NX_CHECK(!status.has_value() && status.error() == nexigen::core::ErrorCode::SystemError);

        // The flush barrier confirms recovery once.
        NX_CHECK(provider->flush().has_value());
        // @scenario tracing/tracer-provider#Recovery is reported
        NX_CHECK(collector.count.load() == 3);
        NX_CHECK(collector.last_kind.load() == DiagnosticKind::Recovered);
        NX_CHECK(provider->delivery_status().has_value());

        // A healthy delivery after recovery emits nothing new.
        sink.fail.store(false, std::memory_order_relaxed);
        { auto span = (*tracer)->start_span("recovered", tracing::SpanKind::Internal); }
        NX_CHECK(provider->flush().has_value());
        NX_CHECK(collector.count.load() == 3);

        // Quiescence is the terminal event; destruction emits nothing.
        NX_CHECK(provider->quiesce().has_value());
        // @scenario tracing/tracer-provider#Quiescence is reported last
        NX_CHECK(collector.count.load() == 4);
        NX_CHECK(collector.last_kind.load() == DiagnosticKind::Quiesced);
        std::destroy_at(provider);
        NX_CHECK(collector.count.load() == 4);
    });
    producer.join();
}

void test_provider_binding_mode() {
    using Provider = tracing::TracerProvider<64, 32>;
    ToggleDeliverySink sink{};
    TracingDiagCollector collector{};
    const nexigen::core::DiagnosticBinding binding{
        &collector, [](void* self, const nexigen::core::DiagnosticEvent& event) noexcept {
            auto* c = static_cast<TracingDiagCollector*>(self);
            c->last_source.store(event.source, std::memory_order_relaxed);
            c->last_kind.store(event.kind, std::memory_order_relaxed);
            c->last_error.store(event.error, std::memory_order_relaxed);
            c->count.fetch_add(1, std::memory_order_release);
        }};

    alignas(Provider) static std::byte storage[sizeof(Provider)];
    auto* provider =
        new (static_cast<void*>(storage)) Provider(tracing::TraceProviderDraft{}, sink);

    // Configuration mode accepts the binding.
    // @scenario tracing/tracer-provider#Configuration binding succeeds
    NX_CHECK(provider->bind_diagnostics(binding).has_value());
    NX_CHECK(collector.count.load() == 0); // configuration binding is silent
    NX_CHECK(provider->initialize().has_value());
    // @scenario tracing/tracer-provider#A bound callback receives provider events
    NX_CHECK(collector.count.load() == 1); // Started from initialize

    // A running consumer rejects a rebind.
    // @scenario tracing/tracer-provider#Live rebinding is rejected
    const auto live = provider->bind_diagnostics(binding);
    NX_CHECK(!live.has_value() && live.error() == nexigen::core::ErrorCode::Conflict);

    NX_CHECK(provider->quiesce().has_value());
    // @scenario tracing/tracer-provider#Sealed provider rejects binding
    const auto sealed = provider->bind_diagnostics(binding);
    NX_CHECK(!sealed.has_value() && sealed.error() == nexigen::core::ErrorCode::Conflict);
    std::destroy_at(provider);
}

void provider_required_failure_rollback() {
    struct Body {
        std::atomic<bool>* started;
        std::atomic<bool>* ran;
        core::Status on_start() noexcept {
            started->store(true, std::memory_order_relaxed);
            return {};
        }
        void run(std::stop_token) noexcept { ran->store(true, std::memory_order_relaxed); }
    };
    const std::array<std::uint32_t, 1> offline{1023U};
    const auto offline_set = nexigen::runtime::CpuSet::from_cpus(offline);
    NX_CHECK(offline_set.has_value());
    if (!offline_set.has_value()) {
        return;
    }
    nexigen::runtime::ThreadSpec spec{};
    spec.set_cpus(*offline_set);
    spec.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    std::atomic<bool> started{false};
    std::atomic<bool> ran{false};
    nexigen::runtime::WorkerThread<Body> worker{};
    const core::Status start_status = worker.start(spec, Body{&started, &ran});
    // @scenario tracing/tracer-provider#Required failure rolls back initialization
    NX_CHECK(!start_status.has_value());
    NX_CHECK(start_status.error() == core::ErrorCode::SystemError);
    NX_CHECK(!started.load(std::memory_order_relaxed));
    NX_CHECK(!ran.load(std::memory_order_relaxed));
    NX_CHECK(!worker.joinable());
    NX_CHECK((worker.report().failed() & nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    const std::string provider_impl =
        read_tracing_source("include/nexigen/tracing/detail/tracer_provider_impl.hpp");
    NX_CHECK(provider_impl.find("status = worker_.start(worker_spec, Body{this}, "
                                "worker_stack_size);") != std::string::npos);
    NX_CHECK(provider_impl.find("update_delivery_status(status);") != std::string::npos);
}

void provider_null_meter_check() {
    const std::string provider_header =
        read_tracing_source("include/nexigen/tracing/tracer_provider.hpp");
    // @scenario tracing/tracer-provider#Null meter removes counter code
    NX_CHECK(provider_header.find("M = core::NullMeter") != std::string::npos);
    NX_CHECK(provider_header.find("if (meter == nullptr)") != std::string::npos);
    using Provider = tracing::TracerProvider<64, 4>;
    tracing::NullTraceSink sink{};
    alignas(Provider) static std::byte storage[sizeof(Provider)];
    auto* provider =
        new (static_cast<void*>(storage)) Provider(tracing::TraceProviderDraft{}, sink);
    NX_CHECK(provider->initialize().has_value());
    const auto tracer = provider->get_tracer("null-meter");
    NX_CHECK(tracer.has_value());
    if (tracer.has_value()) {
        std::thread producer([tracer = *tracer] {
            auto span = tracer->start_span("span", tracing::SpanKind::Internal);
            NX_CHECK(span.active());
        });
        producer.join();
    }
    NX_CHECK(provider->flush().has_value());
    std::destroy_at(provider);
}

void provider_recording_hot_path() {
    const char* const producer_headers[] = {
        "include/nexigen/tracing/scoped_span.hpp",
        "include/nexigen/tracing/tracer.hpp",
        "include/nexigen/tracing/tracer_provider.hpp",
        "include/nexigen/tracing/detail/tracer_provider_impl.hpp",
    };
    // @scenario tracing/com-trace-sink#Recording hot path is unchanged
    for (const char* header_path : producer_headers) {
        const std::string source = read_tracing_source(header_path);
        NX_CHECK(!source.empty());
        NX_CHECK(source.find("SpanFrame") == std::string::npos);
        NX_CHECK(source.find("ComTraceSink") == std::string::npos);
        NX_CHECK(source.find("hash_location") == std::string::npos);
        NX_CHECK(source.find("send_copy") == std::string::npos);
        NX_CHECK(source.find("notifier_") == std::string::npos);
    }
    const std::string scoped_span = read_tracing_source("include/nexigen/tracing/scoped_span.hpp");
    NX_CHECK(scoped_span.find("on_event") == std::string::npos);
}

void provider_complexity_check() {
    const std::string header = read_tracing_source("include/nexigen/tracing/tracer.hpp");
    NX_CHECK(!header.empty());
    const bool lizard_available = std::system("command -v lizard >/dev/null 2>&1") == 0;
    if (lizard_available) {
        const std::string check =
            "python3 '" + (tracing_repository_root() / "cmake/check_complexity.py").string() +
            "' --threshold 12 '" +
            (tracing_repository_root() / "include/nexigen/tracing/tracer.hpp").string() +
            "' >/dev/null 2>&1";
        // @scenario tracing/tracer-provider#Post-refactor lizard report
        NX_CHECK(std::system(check.c_str()) == 0);
    }
}

void provider_validated_config() {
    using Provider = tracing::TracerProvider<64, 32>;
    using namespace nexigen::core;

    tracing::TraceProviderDraft raw{};
    raw.background_cpus = nexigen::runtime::CpuSet::from_core_mask(0x5ULL);
    raw.max_tracers = 4U;
    raw.max_spans_per_window = 5U;
    raw.window_ns = 1000U;
    raw.worker_poll_interval_us = 7500U;
    // @scenario tracing/config-api#Valid factories preserve values
    const auto validated = tracing::make_validated_tracer_provider_config(raw);
    NX_CHECK(validated.has_value());
    if (validated) {
        NX_CHECK(validated->background_cpus() == raw.background_cpus);
        NX_CHECK(validated->max_tracers() == 4U);
        NX_CHECK(validated->max_spans_per_window() == 5U);
        NX_CHECK(validated->window_ns() == 1000U);
        NX_CHECK(validated->worker_poll_interval_us() == 7500U);
        NX_CHECK(validated->to_string() == raw.to_string());
        NX_CHECK(tracing::to_string(*validated) == raw.to_string());
        NX_CHECK(std::format("{}", *validated) == raw.to_string());
    }
    static_assert(!std::is_default_constructible_v<tracing::ValidatedTracerProviderConfig>);

    // @scenario tracing/config-api#Provider config gets one validation authority
    std::string_view field{};
    auto reject = [&field](tracing::TraceProviderDraft bad) mutable {
        field = {};
        const auto result = tracing::make_validated_tracer_provider_config(bad, &field);
        NX_CHECK(!result.has_value());
        NX_CHECK(result.error() == ErrorCode::InvalidArgument);
        NX_CHECK(!bad.validate().has_value());
        NX_CHECK(bad.validate().error() == ErrorCode::InvalidArgument);
        return field;
    };
    // @scenario tracing/config-api#Invalid configs fail atomically
    auto bad = raw;
    bad.max_tracers = 0U;
    NX_CHECK(reject(bad) == "max_tracers");
    bad = raw;
    bad.max_tracers = tracing::max_tracers_limit + 1U;
    NX_CHECK(reject(bad) == "max_tracers");
    bad = raw;
    bad.window_ns = 0U;
    NX_CHECK(reject(bad) == "window_ns");
    bad = raw;
    bad.max_spans_per_window = 0U;
    NX_CHECK(reject(bad) == "max_spans_per_window");
    bad = raw;
    bad.worker_poll_interval_us = nexigen::runtime::WorkerTuning::min_poll_interval_us - 1U;
    NX_CHECK(reject(bad) == "worker_poll_interval_us");
    bad = raw;
    bad.worker_poll_interval_us = nexigen::runtime::WorkerTuning::max_poll_interval_us + 1U;
    NX_CHECK(reject(bad) == "worker_poll_interval_us");

    // Accepted boundaries: both-zero and both-positive rates, poll bounds.
    auto boundary = raw;
    boundary.max_spans_per_window = 0U;
    boundary.window_ns = 0U;
    boundary.worker_poll_interval_us = nexigen::runtime::WorkerTuning::min_poll_interval_us;
    NX_CHECK(boundary.validate().has_value());
    boundary.worker_poll_interval_us = nexigen::runtime::WorkerTuning::max_poll_interval_us;
    NX_CHECK(tracing::make_validated_tracer_provider_config(boundary).has_value());

    // @scenario tracing/config-api#Validated values are immutable
    auto mutable_source = raw;
    mutable_source.max_tracers = 63U;
    mutable_source.window_ns = 99U;
    NX_CHECK(validated.has_value());
    if (validated) {
        tracing::ValidatedTracerProviderConfig copied{*validated};
        const tracing::ValidatedTracerProviderConfig moved{
            tracing::ValidatedTracerProviderConfig{*validated}};
        NX_CHECK(copied.max_tracers() == 4U);
        NX_CHECK(moved.window_ns() == 1000U);
        mutable_source.max_tracers = 1U;
        NX_CHECK(mutable_source.max_tracers == 1U);
        NX_CHECK(copied.max_tracers() == 4U);
        NX_CHECK(moved.window_ns() == 1000U);
    }

    tracing::NullTraceSink sink{};
    if (validated) {
        // @scenario tracing/config-api#Provider accepts validated config
        alignas(Provider) static std::byte storage[sizeof(Provider)];
        auto* provider = new (static_cast<void*>(storage)) Provider(*validated, sink);
        NX_CHECK(provider->initialize().has_value());
        const auto tracer = provider->get_tracer("validated");
        NX_CHECK(tracer.has_value());
        if (tracer.has_value()) {
            NX_CHECK(provider->is_enabled());
            NX_CHECK(provider->sampling() == tracing::SamplingDecision::RecordAndSample);
            std::thread producer([tracer = *tracer] {
                auto span = tracer->start_span("validated-span", tracing::SpanKind::Internal);
                NX_CHECK(span.active());
            });
            producer.join();
            NX_CHECK(provider->dropped().rate_limited == 0U);
        }
        NX_CHECK(provider->flush().has_value());
        NX_CHECK(provider->to_string().find("worker_poll_interval_us=7500") != std::string::npos);
        std::destroy_at(provider);
    }

    // @scenario tracing/config-api#Raw provider overload delegates
    {
        tracing::ValidatedTracerProviderConfig::Builder builder;
        builder.set_max_tracers(1U);
        const auto built = builder.build();
        NX_CHECK(built.has_value());
        if (built) {
            alignas(Provider) static std::byte storage[sizeof(Provider)];
            auto* provider = new (static_cast<void*>(storage)) Provider(*built, sink);
            NX_CHECK(provider->to_string().find("tracer_limit=1") != std::string::npos);
            NX_CHECK(provider->initialize().has_value());
            std::destroy_at(provider);
        }
    }
    {
        // Invalid configurations fail atomically in the builder before a
        // validated provider can be constructed.
        std::string_view rejected_field{};
        auto check_rejected = [&rejected_field](tracing::TraceProviderDraft invalid,
                                                std::string_view expected_field) {
            const auto rejected = invalid.build(&rejected_field);
            NX_CHECK(!rejected.has_value());
            if (!rejected.has_value()) {
                NX_CHECK(rejected.error() == ErrorCode::InvalidArgument);
            }
            NX_CHECK(rejected_field == expected_field);
        };
        tracing::TraceProviderDraft raw_invalid{};
        raw_invalid.max_tracers = 0U;
        check_rejected(raw_invalid, "max_tracers");
        raw_invalid = tracing::TraceProviderDraft{};
        raw_invalid.worker_poll_interval_us =
            nexigen::runtime::WorkerTuning::max_poll_interval_us + 1U;
        check_rejected(raw_invalid, "worker_poll_interval_us");
        raw_invalid = tracing::TraceProviderDraft{};
        raw_invalid.max_spans_per_window = 5U; // half-zero rate pair
        check_rejected(raw_invalid, "window_ns");
        raw_invalid = tracing::TraceProviderDraft{};
        raw_invalid.window_ns = 1000U; // half-zero rate pair
        check_rejected(raw_invalid, "max_spans_per_window");
    }
}

void test_provider() {
    provider_lifecycle();
    provider_pool_exhaustion();
    provider_serialization();
    provider_idle_wakeups();
    provider_affinity();
    provider_pin_failure();
    provider_high_cpu_support();
    provider_required_failure_rollback();
    provider_stress_fifo();
    provider_thread_pool();
    provider_drop_counters();
    provider_rate_budget();
    provider_flush();
    provider_flush_consumer_stopped();
    provider_shutdown();
    provider_null_meter_check();
    test_provider_quiesce();
    test_provider_diagnostics();
    test_provider_binding_mode();
    provider_validated_config();
    provider_recording_hot_path();
    provider_complexity_check();
}

} // namespace

void suite_provider() {
    run_suite("provider", test_provider);
}
