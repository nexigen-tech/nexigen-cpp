// Tests nexigen::chrono time-base service — client/probe/publisher/worker group.
#include "time_base_test_support.hpp"
#include "../support/config_constructors.hpp"
#include "../support/chrono_config_drafts.hpp"

namespace {

// --- client attach, required domains, holdover/fail-fast (spec
// chrono/time-base "Client attach and required domains", "Holdover and
// fail-fast").

void run_client_edge_cases(TimeBaseClient& client, nexigen::chrono::detail::TimeBaseWriter& writer,
                           const TimeBaseClientConfig& config, const std::string& name,
                           std::uint64_t now, DomainInstant from_tsc) {
    // Free-helper diagnostics for the client.
    NX_CHECK(to_string(client) == client.to_string());

    // Same-domain conversion with a conflicting epoch is rejected.
    NX_CHECK(!client.convert(from_tsc, k_host_counter_domain_id, 2U).has_value());

    // A required domain that disappears from a new generation fails fast.
    TimeBaseBlock without_required{};
    without_required.status = TimeBaseStatus::Ready;
    without_required.boot_token = 0x77U;
    without_required.domain_count = 2U;
    without_required.rows[0].domain_id = k_monotonic_raw_domain_id;
    without_required.rows[0].domain_class = TimeDomainClass::SystemClock;
    without_required.rows[0].lock = LockState::Locked;
    without_required.rows[0].scale_fwd_q32 = 1ULL << 32U;
    without_required.rows[0].native_anchor = now;
    without_required.rows[0].canonical_anchor_ns = static_cast<std::int64_t>(now);
    without_required.rows[0].valid_from_native = now;
    without_required.rows[0].valid_to_native = now + 10'000'000'000ULL;
    without_required.rows[0].valid_from_canonical = now;
    without_required.rows[0].valid_to_canonical = now + 10'000'000'000ULL;
    without_required.rows[1].domain_id = k_realtime_domain_id;
    without_required.rows[1].domain_class = TimeDomainClass::SystemClock;
    without_required.rows[1].lock = LockState::Locked;
    without_required.rows[1].epoch = 1U;
    without_required.rows[1].scale_fwd_q32 = 1ULL << 32U;
    without_required.rows[1].scale_rev_q32 = 1ULL << 32U;
    without_required.rows[1].flags = DomainCoefficient::has_reverse_bit;
    without_required.rows[1].native_anchor = now + 1'000'000U;
    without_required.rows[1].canonical_anchor_ns = static_cast<std::int64_t>(now);
    without_required.rows[1].valid_from_canonical = now;
    without_required.rows[1].valid_to_canonical = now + 1'000'000'000ULL;
    writer.publish(without_required, now + 300'000'000ULL);
    NX_CHECK(client.on_tick(now + 300'000'000ULL) == ClientState::Lost);

    // A block without the hub row cannot be attached.
    auto nohub_segment = nexigen::chrono::detail::TimeBaseSegment::create(name + "-nohub", 0x77U);
    NX_CHECK(nohub_segment.has_value());
    if (nohub_segment) {
        TimeBaseBlock nohub{};
        nohub.status = TimeBaseStatus::Ready;
        nohub.domain_count = 1U;
        nohub.rows[0] = without_required.rows[1];
        nexigen::chrono::detail::TimeBaseWriter{*nohub_segment->block()}.publish(nohub, now);
        auto nohub_client = TimeBaseClient::attach(name + "-nohub", config);
        NX_CHECK(!nohub_client.has_value());
        if (!nohub_client.has_value()) {
            NX_CHECK(nohub_client.error() == nexigen::core::ErrorCode::NotFound);
        }
        nohub_segment->unlink();
    }

    // A block with a broken identity is reported as corrupt.
    auto corrupt_segment =
        nexigen::chrono::detail::TimeBaseSegment::create(name + "-corrupt", 0x77U);
    NX_CHECK(corrupt_segment.has_value());
    if (corrupt_segment) {
        corrupt_segment->block()->magic = 0U;
        auto corrupt_client = TimeBaseClient::attach(name + "-corrupt", config);
        NX_CHECK(!corrupt_client.has_value());
        if (!corrupt_client.has_value()) {
            NX_CHECK(corrupt_client.error() == nexigen::core::ErrorCode::CorruptData);
        }
        corrupt_segment->unlink();
    }
}

void test_time_base_client() {
    const std::string name = "/nexigen-tb-client-" + std::to_string(static_cast<long>(::getpid()));
    auto segment = nexigen::chrono::detail::TimeBaseSegment::create(name, 0x77U);
    NX_CHECK(segment.has_value());
    if (!segment) {
        return;
    }
    nexigen::chrono::detail::TimeBaseWriter writer{*segment->block()};

    const auto now_result = Timestamp::now();
    NX_CHECK(now_result.has_value());
    if (!now_result) {
        return;
    }
    const std::uint64_t now = now_result->nanoseconds();

    auto publish_block =
        [&](std::uint64_t heartbeat, std::uint64_t tsc_epoch, std::uint64_t utc_valid_to,
            TimeBaseStatus status = TimeBaseStatus::Ready, bool with_device = false) {
            TimeBaseBlock staged{};
            staged.status = status;
            staged.boot_token = 0x77U;
            staged.utc_offset_ns = 1'000'000;
            staged.utc_unc_ns = 10U;
            staged.domain_count = with_device ? 4U : 3U;
            staged.rows[0].domain_id = k_monotonic_raw_domain_id;
            staged.rows[0].domain_class = TimeDomainClass::SystemClock;
            staged.rows[0].lock = LockState::Locked;
            staged.rows[0].scale_fwd_q32 = 1ULL << 32U;
            staged.rows[0].native_anchor = now;
            staged.rows[0].canonical_anchor_ns = static_cast<std::int64_t>(now);
            staged.rows[0].valid_from_native = now;
            staged.rows[0].valid_to_native = now + 10'000'000'000ULL;
            staged.rows[0].valid_from_canonical = now;
            staged.rows[0].valid_to_canonical = now + 10'000'000'000ULL;
            staged.rows[1].domain_id = k_host_counter_domain_id;
            staged.rows[1].domain_class = TimeDomainClass::CycleCounter;
            staged.rows[1].lock = LockState::Locked;
            staged.rows[1].epoch = tsc_epoch;
            staged.rows[1].scale_fwd_q32 = 1ULL << 32U;
            staged.rows[1].native_anchor = now * 3U;
            staged.rows[1].canonical_anchor_ns = static_cast<std::int64_t>(now);
            staged.rows[1].valid_from_native = now * 3U;
            staged.rows[1].valid_to_native = (now + 10'000'000'000ULL) * 3U;
            staged.rows[1].valid_from_canonical = now;
            staged.rows[1].valid_to_canonical = now + 10'000'000'000ULL;
            const std::uint32_t realtime_index = with_device ? 3U : 2U;
            DomainCoefficient& realtime = staged.rows[realtime_index];
            realtime.domain_id = k_realtime_domain_id;
            realtime.domain_class = TimeDomainClass::SystemClock;
            realtime.lock = LockState::Locked;
            realtime.epoch = 1U;
            realtime.native_anchor = now + 1'000'000U;
            realtime.canonical_anchor_ns = static_cast<std::int64_t>(now);
            realtime.scale_fwd_q32 = 1ULL << 32U;
            realtime.scale_rev_q32 = 1ULL << 32U;
            realtime.flags = DomainCoefficient::has_reverse_bit;
            realtime.valid_from_native = now + 1'000'000U;
            realtime.valid_to_native = utc_valid_to + 1'000'000U;
            realtime.valid_from_canonical = now;
            realtime.valid_to_canonical = utc_valid_to;
            if (with_device) {
                staged.rows[2].domain_id = 9U;
                staged.rows[2].domain_class = TimeDomainClass::DeviceClock;
                staged.rows[2].lock = LockState::Locked;
                staged.rows[2].epoch = 1U;
                staged.rows[2].scale_fwd_q32 = 1ULL << 32U;
                staged.rows[2].native_anchor = now;
                staged.rows[2].canonical_anchor_ns = static_cast<std::int64_t>(now);
                staged.rows[2].valid_from_native = now;
                staged.rows[2].valid_to_native = now + 10'000'000'000ULL;
                staged.rows[2].valid_from_canonical = now;
                staged.rows[2].valid_to_canonical = now + 10'000'000'000ULL;
            }
            writer.publish(staged, heartbeat);
        };

    publish_block(now, 5U, now + 1'000'000'000ULL);

    TimeBaseClientConfig config{};
    config.required_domains[0] = k_host_counter_domain_id;
    config.required_count = 1U;
    config.stale_after = std::chrono::milliseconds{50};
    config.holdover = std::chrono::milliseconds{100};

    // A block that is not usable must fail attach, even with every required row.
    publish_block(now, 5U, now + 1'000'000'000ULL, TimeBaseStatus::NotReady);
    auto not_ready = TimeBaseClient::attach(name, config);
    NX_CHECK(!not_ready.has_value());
    if (!not_ready.has_value()) {
        NX_CHECK(not_ready.error() == nexigen::core::ErrorCode::NotInitialized);
    }
    publish_block(now, 5U, now + 1'000'000'000ULL, TimeBaseStatus::Lost);
    auto lost = TimeBaseClient::attach(name, config);
    NX_CHECK(!lost.has_value());
    if (!lost.has_value()) {
        NX_CHECK(lost.error() == nexigen::core::ErrorCode::NotFound);
    }
    publish_block(now, 5U, now + 1'000'000'000ULL);

    auto attached = TimeBaseClient::attach(name, config);
    NX_CHECK(attached.has_value());
    if (!attached) {
        return;
    }
    TimeBaseClient client = std::move(*attached);
    NX_CHECK(client.state() == ClientState::Attached);
    NX_CHECK(client.status() == TimeBaseStatus::Ready);

    const DomainCoefficient* tsc = client.coefficient(k_host_counter_domain_id);
    NX_CHECK(tsc != nullptr);
    if (tsc != nullptr) {
        NX_CHECK(tsc->epoch == 5U);
    }

    // Conversion through the cached map.
    const auto canonical = client.canonical_from_native(k_host_counter_domain_id, now * 3U + 30U);
    NX_CHECK(canonical.has_value());
    if (canonical) {
        NX_CHECK(*canonical == static_cast<std::int64_t>(now + 30U));
    }
    NX_CHECK(!client.canonical_from_native(9U, 1U).has_value());

    // A negative canonical instant has no UTC instant, and a stale epoch is
    // rejected on both the identity and the explicit-target epochs.
    NX_CHECK(!client.utc_from_canonical(-1).has_value());
    NX_CHECK(!client
                  .convert(DomainInstant{k_host_counter_domain_id, 6U, now * 3U + 30U},
                           k_host_counter_domain_id)
                  .has_value());
    NX_CHECK(!client
                  .convert(DomainInstant{k_host_counter_domain_id, 5U, now * 3U + 30U},
                           k_host_counter_domain_id, 6U)
                  .has_value());

    // Any-to-any conversion through the hub.
    const DomainInstant from_tsc{k_host_counter_domain_id, 5U, now * 3U + 30U};
    const auto hub_instant = client.convert(from_tsc, k_monotonic_raw_domain_id);
    NX_CHECK(hub_instant.has_value());
    if (hub_instant.has_value()) {
        NX_CHECK(hub_instant->value == now + 30U);
    }
    const auto to_realtime = client.convert(from_tsc, k_realtime_domain_id);
    // @scenario chrono/time-base#Any pair resolves through the hub
    NX_CHECK(to_realtime.has_value());
    if (to_realtime.has_value()) {
        NX_CHECK(to_realtime->epoch == 1U);
        NX_CHECK(to_realtime->value == now + 1'000'030ULL);
    }
    const auto same = client.convert(from_tsc, k_host_counter_domain_id);
    // @scenario chrono/time-base#Same domain is the identity
    NX_CHECK(same.has_value() && same->value == from_tsc.value);
    // A same-domain conversion also respects the native validity window.
    NX_CHECK(
        !client.convert(DomainInstant{k_host_counter_domain_id, 5U, 0U}, k_host_counter_domain_id)
             .has_value());
    NX_CHECK(
        !client.convert(DomainInstant{k_host_counter_domain_id, 99U, 1U}, k_monotonic_raw_domain_id)
             .has_value());
    NX_CHECK(client.last_snapshot().has_value());

    // The 3-argument overload pins the destination epoch.
    NX_CHECK(client.convert(from_tsc, k_realtime_domain_id, 1U).has_value());
    NX_CHECK(!client.convert(from_tsc, k_realtime_domain_id, 2U).has_value());
    // A destination row that does not cover the converted hub instant fails
    // instead of extrapolating: realtime is only valid for one second here.
    // @scenario chrono/time-base#Invalid interval is unresolved
    NX_CHECK(!client
                  .convert(DomainInstant{k_monotonic_raw_domain_id, 0U, now + 2'000'000'000ULL},
                           k_realtime_domain_id)
                  .has_value());

    // UTC is derived from the published series and expires with it.
    NX_CHECK(client.utc_from_canonical(static_cast<std::int64_t>(now)).has_value());
    NX_CHECK(*client.utc_from_canonical(static_cast<std::int64_t>(now)) ==
             static_cast<std::int64_t>(now + 1'000'000U));
    NX_CHECK(
        !client.utc_from_canonical(static_cast<std::int64_t>(now + 2'000'000'000ULL)).has_value());

    // Freshness: attached -> holdover -> lost, all on the canonical scale.
    NX_CHECK(client.on_tick(now) == ClientState::Attached);
    NX_CHECK(client.on_tick(now + 60'000'000ULL) == ClientState::Holdover);
    // The daemon returning inside the window with the same epoch recovers.
    publish_block(now + 60'000'000ULL, 5U, now + 1'000'000'000ULL);
    // @scenario chrono/time-base#Recovery inside the window is silent
    NX_CHECK(client.on_tick(now + 60'000'000ULL) == ClientState::Attached);
    publish_block(now, 5U, now + 1'000'000'000ULL);
    // @scenario chrono/time-base#Stale heartbeat is observable
    NX_CHECK(client.on_tick(now + 101'000'000ULL) == ClientState::Lost);
    // @scenario chrono/time-base#Holdover is bounded
    NX_CHECK(client.on_tick(now + 102'000'000ULL) == ClientState::Lost);

    // A daemon restart that preserves the epoch is transparent.
    publish_block(now + 200'000'000ULL, 5U, now + 2'000'000'000ULL);
    // @scenario chrono/time-base#Restart with unchanged epochs is transparent
    NX_CHECK(client.on_tick(now + 200'000'000ULL) == ClientState::Attached);

    // A non-required domain may disappear without stopping the client.
    publish_block(now + 220'000'000ULL, 5U, now + 2'000'000'000ULL, TimeBaseStatus::Ready, true);
    // @scenario chrono/time-base#Non-required degradation does not stop the client
    NX_CHECK(client.on_tick(now + 220'000'000ULL) == ClientState::Attached);
    NX_CHECK(client.coefficient(9U) != nullptr);
    publish_block(now + 230'000'000ULL, 5U, now + 2'000'000'000ULL, TimeBaseStatus::Degraded,
                  false);
    NX_CHECK(client.on_tick(now + 230'000'000ULL) == ClientState::Attached);
    NX_CHECK(client.coefficient(9U) == nullptr);

    // An epoch change is immediate loss, without a holdover window.
    publish_block(now + 250'000'000ULL, 6U, now + 2'000'000'000ULL);
    // @scenario chrono/time-base#Epoch change fails fast
    NX_CHECK(client.on_tick(now + 250'000'000ULL) == ClientState::Lost);

    // Attaching while a required domain is absent fails outright.
    auto missing = TimeBaseClient::attach("/nexigen-tb-client-missing", config);
    NX_CHECK(!missing.has_value());

    NX_CHECK(!client.to_string().empty());
    NX_CHECK(std::format("{}", client) == client.to_string());

    // ClientState vocabulary.
    NX_CHECK(to_string(ClientState::Attached) == "attached");
    NX_CHECK(to_string(ClientState::Holdover) == "holdover");
    NX_CHECK(to_string(ClientState::Lost) == "lost");
    ClientState parsed = ClientState::Lost;
    NX_CHECK(from_string("holdover", parsed));
    NX_CHECK(parsed == ClientState::Holdover);
    NX_CHECK(!from_string("bogus", parsed));
    nlohmann::json state_json;
    to_json(state_json, ClientState::Attached);
    NX_CHECK(state_json == "attached");
    ClientState decoded_state = ClientState::Lost;
    from_json(state_json, decoded_state);
    NX_CHECK(decoded_state == ClientState::Attached);
    NX_CHECK(std::format("{}", ClientState::Holdover) == "holdover");

    run_client_edge_cases(client, writer, config, name, now, from_tsc);
}

// --- probe jitter (spec chrono/time-base "Jitter-tolerant probe sampling").

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
std::atomic<bool> g_tsc_jitter_stalled{false};
std::atomic<int> g_tsc_skew_cpu{-1};

bool tsc_jitter_hook(nexigen::core::fault_injection::FaultPoint point) noexcept {
    if (point != nexigen::core::fault_injection::FaultPoint::Chrono_tsc_probe_stall) {
        return false;
    }
    // One-shot: the first bracketed sample is perturbed, retries are clean.
    return !g_tsc_jitter_stalled.exchange(true);
}

bool tsc_skew_hook(nexigen::core::fault_injection::FaultPoint point) noexcept {
    if (point != nexigen::core::fault_injection::FaultPoint::Chrono_tsc_probe_stall) {
        return false;
    }
    // Persistent on one CPU: retries can never produce a clean sample there.
    return ::sched_getcpu() == g_tsc_skew_cpu.load(std::memory_order_relaxed);
}
#endif

void test_tsc_probe_tolerates_jitter() {
    using namespace nexigen;

    // A machine whose counter is not certifiable cannot exercise the retry
    // path; the certification itself is covered by host_domain_production.
    if (!probe_tsc_synchronized()) {
        std::printf("tsc probe jitter: counter not certifiable; skipped\n");
        return;
    }
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    g_tsc_jitter_stalled.store(false, std::memory_order_relaxed);
    core::fault_injection::set_fault_hook(&tsc_jitter_hook);
    const bool certified = probe_tsc_synchronized();
    core::fault_injection::set_fault_hook(nullptr);
    NX_CHECK(g_tsc_jitter_stalled.load(std::memory_order_relaxed));
    // @scenario chrono/time-base#Scheduling jitter is not counter skew
    NX_CHECK(certified);
    FakeHostState jitter_state{};
    jitter_state.synchronized = certified;
    TimeBaseBlock jitter_block{};
    const HostDomainResult jitter_result = sample_host_domains(
        fake_source(jitter_state), jitter_block, 0x42U, 1'000'000U, 1ULL << 32U, true);
    NX_CHECK(jitter_result.status == TimeBaseStatus::Ready);
    NX_CHECK(jitter_block.find(k_host_counter_domain_id) != nullptr);
#else
    std::printf("tsc probe jitter: fault injection disabled; skipped\n");
#endif
}

void test_tsc_probe_rejects_skew() {
    using namespace nexigen;

    if (!probe_tsc_synchronized()) {
        std::printf("tsc probe skew: counter not certifiable; skipped\n");
        return;
    }
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    cpu_set_t mask{};
    CPU_ZERO(&mask);
    if (::sched_getaffinity(0, sizeof(mask), &mask) != 0) {
        std::printf("tsc probe skew: affinity unavailable; skipped\n");
        return;
    }
    int skew_cpu = -1;
    for (int cpu = CPU_SETSIZE - 1; cpu >= 0; --cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &mask) != 0) {
            skew_cpu = cpu;
            break;
        }
    }
    if (skew_cpu < 0) {
        std::printf("tsc probe skew: empty affinity mask; skipped\n");
        return;
    }
    g_tsc_skew_cpu.store(skew_cpu, std::memory_order_relaxed);
    core::fault_injection::set_fault_hook(&tsc_skew_hook);
    const bool certified = probe_tsc_synchronized();
    core::fault_injection::set_fault_hook(nullptr);
    g_tsc_skew_cpu.store(-1, std::memory_order_relaxed);
    NX_CHECK(!certified);
    cpu_set_t restored{};
    CPU_ZERO(&restored);
    NX_CHECK(::sched_getaffinity(0, sizeof(restored), &restored) == 0);
    NX_CHECK(CPU_EQUAL(&mask, &restored) != 0);
#else
    std::printf("tsc probe skew: fault injection disabled; skipped\n");
#endif
}

// --- production host source (spec chrono/time-base "Canonical monotonic
// scale"; design D-D).

void test_host_domain_production() {
    using namespace nexigen;

    // The cross-core probe pins the caller and must restore the original mask
    // (chrono/time-base: "Jitter-tolerant probe sampling"). Snapshot before the
    // first probe, which runs inside production_host_clock().
    cpu_set_t original{};
    CPU_ZERO(&original);
    NX_CHECK(::sched_getaffinity(0, sizeof(original), &original) == 0);

    HostClockState state{};
    const HostClockSource source = production_host_clock(state);
    NX_CHECK(source.self == &state);
    NX_CHECK(source.canonical_ns != nullptr);
    NX_CHECK(source.counter_ticks != nullptr);
    NX_CHECK(source.monotonic_ns != nullptr && source.tai_ns != nullptr &&
             source.realtime_ns != nullptr);
    NX_CHECK(source.canonical_ns(source.self) != 0U);
    static_cast<void>(source.counter_ticks(source.self));
    static_cast<void>(source.monotonic_ns(source.self));
    static_cast<void>(source.tai_ns(source.self));
    static_cast<void>(source.realtime_ns(source.self));
    NX_CHECK(source.clocksource_is_tsc != nullptr && source.tsc_synchronized != nullptr);
    static_cast<void>(source.clocksource_is_tsc(source.self));
    static_cast<void>(source.tsc_synchronized(source.self));

    static_cast<void>(probe_tsc_synchronized());
    cpu_set_t restored{};
    CPU_ZERO(&restored);
    NX_CHECK(::sched_getaffinity(0, sizeof(restored), &restored) == 0);
    // @scenario chrono/time-base#Certification preserves the caller's affinity
    NX_CHECK(CPU_EQUAL(&original, &restored) != 0);

    const std::uint64_t scale = measure_counter_scale(source, std::chrono::milliseconds{1});
    TimeBaseBlock block{};
    const HostDomainResult sampled = sample_host_domains(source, block, 1U, 1U, scale, true);
    NX_CHECK(sampled.rows >= 1U);
    TimeBaseBlock system{};
    NX_CHECK(sample_system_domains(source, system, 1U, 1U));
    NX_CHECK(system.domain_count >= 3U);

    // Canonical read failure loses the base with no rows.
    auto zero_clock = +[](void* self) noexcept -> std::uint64_t {
        static_cast<void>(self);
        return 0U;
    };
    auto fixed_clock = +[](void* self) noexcept -> std::uint64_t {
        static_cast<void>(self);
        return 1'000U;
    };
    HostClockSource failing{&state,  zero_clock, nullptr, nullptr,
                            nullptr, nullptr,    nullptr, nullptr};
    TimeBaseBlock lost{};
    const HostDomainResult lost_sample = sample_host_domains(failing, lost, 1U, 1U, 1U, false);
    NX_CHECK(lost_sample.status == TimeBaseStatus::Lost);
    NX_CHECK(lost_sample.rows == 0U);

    // A counter that never advances cannot produce a scale.
    auto stale_counter = +[](void* self) noexcept -> std::uint64_t {
        static_cast<void>(self);
        return 0U;
    };
    HostClockSource degenerate{&state,  fixed_clock, stale_counter, nullptr,
                               nullptr, nullptr,     nullptr,       nullptr};
    NX_CHECK(measure_counter_scale(degenerate, std::chrono::milliseconds{1}) == 0U);

    // System sampling fails when the monotonic read is zero.
    TimeBaseBlock system_fail{};
    NX_CHECK(!sample_system_domains(degenerate, system_fail, 1U, 1U));

    // The row writer stops at the table capacity.
    TimeBaseBlock full{};
    full.domain_count = static_cast<std::uint16_t>(time_base_max_domains);
    NX_CHECK(sample_system_domains(source, full, 1U, 1U));
    NX_CHECK(full.domain_count == time_base_max_domains);
}

// --- publish loop (spec chrono/time-base "Coefficient history", "Time-base
// status"; design D-F).

namespace {

struct AdvancingFake {
    std::uint64_t offset_ns{0};
    bool is_tsc{true};
    bool synchronized{true};
    bool fail_clock{false};
};

std::uint64_t advancing_mono(void* self) noexcept {
    const auto* const state = static_cast<const AdvancingFake*>(self);
    const auto now = Timestamp::now();
    return (!now || state->fail_clock) ? 0U : now->nanoseconds() + state->offset_ns;
}

std::uint64_t advancing_ticks(void* self) noexcept {
    const auto* const state = static_cast<const AdvancingFake*>(self);
    const auto now = Timestamp::now();
    return now ? now->nanoseconds() * 3U + state->offset_ns * 3U : 0U;
}

bool advancing_is_tsc(void* self) noexcept {
    return static_cast<const AdvancingFake*>(self)->is_tsc;
}

bool advancing_sync(void* self) noexcept {
    return static_cast<const AdvancingFake*>(self)->synchronized;
}

HostClockSource advancing_source(AdvancingFake& state) noexcept {
    return HostClockSource{&state,  &advancing_mono, &advancing_ticks,  nullptr,
                           nullptr, nullptr,         &advancing_is_tsc, &advancing_sync};
}

struct RecordingHistory {
    std::vector<TimeBaseHistoryEntry> entries{};
};

bool record_history(void* self, const TimeBaseHistoryEntry& entry) noexcept {
    static_cast<RecordingHistory*>(self)->entries.push_back(entry);
    return true;
}

} // namespace

void test_time_base_publisher() {
    const std::string name = "/nexigen-tb-pub-" + std::to_string(static_cast<long>(::getpid()));
    auto segment = nexigen::chrono::detail::TimeBaseSegment::create(name, 0x55U);
    NX_CHECK(segment.has_value());
    if (!segment) {
        return;
    }

    AdvancingFake clock{};
    RecordingHistory history{};
    ChronoDaemonDraft config{};
    config.publish_interval = std::chrono::seconds{1};
    TimeBasePublisher publisher{*segment,
                                config,
                                advancing_source(clock),
                                TimeBasePublisher::HistorySink{&history, &record_history},
                                "01234567-89ab-cdef-0123-456789abcdef",
                                0x55U};
    publisher.measure(std::chrono::milliseconds{1});
    NX_CHECK(publisher.counter_scale() > 0U);

    const auto now_result = Timestamp::now();
    NX_CHECK(now_result.has_value());
    if (!now_result) {
        return;
    }
    const std::uint64_t now = now_result->nanoseconds();

    // First publication: canonical plus TSC rows, both recorded.
    publisher.publish(now);
    // @scenario chrono/time-base#Host-only configuration is valid
    NX_CHECK(publisher.status() == TimeBaseStatus::Ready);
    NX_CHECK(publisher.generation() == 4U);
    NX_CHECK(history.entries.size() == 2U);
    if (history.entries.size() == 2U) {
        NX_CHECK(history.entries[0].status == TimeBaseStatus::Ready);
        NX_CHECK(history.entries[0].gap == false);
        NX_CHECK(history.entries[0].coefficient.domain_id == k_monotonic_raw_domain_id);
        NX_CHECK(history.entries[1].coefficient.domain_id == k_host_counter_domain_id);
    }

    nexigen::chrono::detail::TimeBaseReader reader{*segment->block()};
    TimeBaseBlock snapshot{};
    NX_CHECK(reader.read(snapshot));
    NX_CHECK(snapshot.status == TimeBaseStatus::Ready);
    // @scenario chrono/time-sync#Standalone is the no-PTP mode
    NX_CHECK(snapshot.sync_mode == SyncMode::Standalone);
    // @scenario chrono/time-base#No hardware domains is a valid configuration
    NX_CHECK(snapshot.domain_count == 2U);
    NX_CHECK(snapshot.generation == publisher.generation());
    NX_CHECK(snapshot.heartbeat_ns == now);
    NX_CHECK(snapshot.service_flags.has(ServiceFlag::HostCounterAvailable));
    NX_CHECK(snapshot.service_flags.has(ServiceFlag::HostCounterSynchronized));
    // @scenario chrono/time-base#Snapshot references the map generation
    NX_CHECK(snapshot.last_snapshot.generation == snapshot.generation);
    NX_CHECK(history.entries[0].generation == snapshot.generation);

    // A second publication with an unchanged map records nothing new.
    publisher.publish(now + 1'000'000'000ULL);
    NX_CHECK(publisher.generation() == 6U);
    NX_CHECK(history.entries.size() == 2U);
    NX_CHECK(reader.read(snapshot));
    NX_CHECK(snapshot.heartbeat_ns == now + 1'000'000'000ULL);

    // Losing the TSC domain degrades the base and records its removal.
    clock.is_tsc = false;
    publisher.publish(now + 2'000'000'000ULL);
    NX_CHECK(publisher.status() == TimeBaseStatus::Degraded);
    NX_CHECK(history.entries.size() == 3U);
    if (history.entries.size() == 3U) {
        NX_CHECK(history.entries.back().coefficient.domain_id == k_host_counter_domain_id);
        NX_CHECK(history.entries.back().coefficient.lock == LockState::Unsupported);
    }

    // A clock failure loses the base entirely and records the removal.
    clock.fail_clock = true;
    publisher.publish(now + 3'000'000'000ULL);
    NX_CHECK(publisher.status() == TimeBaseStatus::Lost);
    NX_CHECK(history.entries.size() == 4U);
    if (history.entries.size() == 4U) {
        NX_CHECK(history.entries.back().coefficient.domain_id == k_monotonic_raw_domain_id);
        NX_CHECK(history.entries.back().coefficient.lock == LockState::Unsupported);
    }
    // @scenario chrono/time-base#Every change is appended
    NX_CHECK(history.entries[0].generation == 4U);
    NX_CHECK(history.entries[0].coefficient.lock == LockState::Locked);
    NX_CHECK(history.entries[1].generation == 4U);
    NX_CHECK(history.entries[1].coefficient.domain_id == k_host_counter_domain_id);
    NX_CHECK(history.entries[1].coefficient.lock == LockState::Locked);

    // Recovery, then a long silence is recorded as an explicit gap.
    clock.fail_clock = false;
    clock.is_tsc = true;
    publisher.publish(now + 4'000'000'000ULL);
    const std::size_t before_gap = history.entries.size();
    publisher.publish(now + 20'000'000'000ULL);
    NX_CHECK(history.entries.size() > before_gap);
    bool saw_gap = false;
    for (const auto& entry : history.entries) {
        if (entry.gap) {
            saw_gap = true;
        }
    }
    // @scenario chrono/time-base#Downtime is a gap
    NX_CHECK(saw_gap);

    // Shutdown publishes a final Lost block and records a Lost gap in the
    // history (symmetric with the recorder session's gap=1 for a Lost base).
    const std::size_t before_lost = history.entries.size();
    publisher.mark_lost(now + 21'000'000'000ULL);
    NX_CHECK(publisher.status() == TimeBaseStatus::Lost);
    NX_CHECK(reader.read(snapshot));
    NX_CHECK(snapshot.status == TimeBaseStatus::Lost);
    NX_CHECK(snapshot.heartbeat_ns == now + 21'000'000'000ULL);
    NX_CHECK(history.entries.size() == before_lost + 1U);
    if (history.entries.size() == before_lost + 1U) {
        NX_CHECK(history.entries.back().gap);
        NX_CHECK(history.entries.back().status == TimeBaseStatus::Lost);
    }
}

// --- realtime step/slew verdicts (spec chrono/time-base "Time-base status";
// design D-E).

namespace {

struct SystemFake {
    std::uint64_t raw_ns{1'000'000'000ULL};
    std::int64_t realtime_offset_ns{0};
    bool fail_system{false};
};

std::uint64_t system_fake_mono(void* self) noexcept {
    return static_cast<SystemFake*>(self)->raw_ns;
}

std::uint64_t system_fake_ticks(void* self) noexcept {
    static_cast<void>(self);
    return 0U;
}

std::uint64_t system_fake_monotonic(void* self) noexcept {
    const auto* const state = static_cast<SystemFake*>(self);
    return state->fail_system ? 0U : state->raw_ns;
}

std::uint64_t system_fake_tai(void* self) noexcept {
    const auto* const state = static_cast<SystemFake*>(self);
    return state->fail_system ? 0U : state->raw_ns + 37'000'000'000ULL;
}

std::uint64_t system_fake_realtime(void* self) noexcept {
    const auto* const state = static_cast<SystemFake*>(self);
    if (state->fail_system) {
        return 0U;
    }
    return static_cast<std::uint64_t>(static_cast<std::int64_t>(state->raw_ns) +
                                      state->realtime_offset_ns);
}

HostClockSource system_fake_source(SystemFake& state) noexcept {
    return HostClockSource{&state,
                           &system_fake_mono,
                           &system_fake_ticks,
                           &system_fake_monotonic,
                           &system_fake_tai,
                           &system_fake_realtime,
                           nullptr,
                           nullptr};
}

} // namespace

void test_time_base_step_detection() {
    using nexigen::chrono::detail::TimeBaseSegment;
    using nexigen::chrono::detail::TimeBaseReader;

    const std::string name = "/nexigen-tb-step-" + std::to_string(static_cast<long>(::getpid()));
    auto segment = TimeBaseSegment::create(name, 0x5354U);
    NX_CHECK(segment.has_value());
    if (!segment) {
        return;
    }

    SystemFake clock{};
    RecordingHistory history{};
    ChronoDaemonDraft config{};
    config.segment_name = name;
    config.publish_tsc = false;
    config.publish_interval = std::chrono::milliseconds{100};
    TimeBasePublisher publisher{*segment,
                                config,
                                system_fake_source(clock),
                                TimeBasePublisher::HistorySink{&history, &record_history},
                                "01234567-89ab-cdef-0123-456789abcdef",
                                0x5354U};
    publisher.measure(std::chrono::milliseconds{1});

    publisher.publish(clock.raw_ns);
    TimeBaseBlock block{};
    NX_CHECK(TimeBaseReader{*segment->block()}.read(block));
    NX_CHECK(!block.service_flags.has(ServiceFlag::StepDetected));
    NX_CHECK(block.service_flags.has(ServiceFlag::TaiAvailable));
    NX_CHECK(block.service_flags.has(ServiceFlag::TaiSynchronized));
    // The published hub-to-UTC offset is the Realtime row's anchor pair (single
    // writer, no separate sampled offset).
    const DomainCoefficient* const realtime_row = block.find(k_realtime_domain_id);
    NX_CHECK(realtime_row != nullptr);
    if (realtime_row != nullptr) {
        NX_CHECK(block.utc_offset_ns == static_cast<std::int64_t>(realtime_row->native_anchor) -
                                            realtime_row->canonical_anchor_ns);
    }

    // A two second realtime jump is a step, not a slew.
    clock.raw_ns += 100'000'000ULL;
    clock.realtime_offset_ns += 2'000'000'000LL;
    publisher.publish(clock.raw_ns);
    NX_CHECK(TimeBaseReader{*segment->block()}.read(block));
    // @scenario chrono/time-sync#Flags reflect observed state
    NX_CHECK(block.service_flags.has(ServiceFlag::StepDetected));
    const DomainCoefficient* const realtime = block.find(k_realtime_domain_id);
    NX_CHECK(realtime != nullptr);
    if (realtime != nullptr) {
        NX_CHECK(realtime->lock == LockState::Holdover);
    }

    // A small rate error over the minimum window is a slew.
    clock.raw_ns += 100'000'000ULL;
    clock.realtime_offset_ns += 100'000LL;
    publisher.publish(clock.raw_ns);
    NX_CHECK(TimeBaseReader{*segment->block()}.read(block));
    NX_CHECK(block.service_flags.has(ServiceFlag::SlewActive));
    NX_CHECK(block.last_snapshot.domain_count >= 3U);
    NX_CHECK(block.last_snapshot.find(k_tai_domain_id) != nullptr);

    segment->unlink();
}

// --- synchronization-mode derivation (spec chrono/time-sync "Platform sync
// mode"; design D-E).

void test_sync_mode_transitions() {
    using nexigen::chrono::detail::TimeBaseSegment;
    using nexigen::chrono::detail::TimeBaseReader;

    const std::string name = "/nexigen-tb-sync-" + std::to_string(static_cast<long>(::getpid()));
    auto segment = TimeBaseSegment::create(name, 0x5359U);
    NX_CHECK(segment.has_value());
    if (!segment) {
        return;
    }
    SystemFake clock{};
    RecordingHistory history{};
    ChronoDaemonDraft config{};
    config.segment_name = name;
    config.publish_tsc = false;
    config.publish_interval = std::chrono::milliseconds{100};
    config.holdover_window = std::chrono::milliseconds{300};
    config.sync_mode = SyncMode::PtpSynced;
    TimeBasePublisher publisher{*segment,
                                config,
                                system_fake_source(clock),
                                TimeBasePublisher::HistorySink{&history, &record_history},
                                "01234567-89ab-cdef-0123-456789abcdef",
                                0x5359U};
    publisher.measure(std::chrono::milliseconds{1});
    TimeBaseBlock block{};

    // TAI is disciplined: the policy derives PtpSynced on its own.
    publisher.publish(clock.raw_ns);
    NX_CHECK(TimeBaseReader{*segment->block()}.read(block));
    // @scenario chrono/time-sync#PTP lock reports PtpSynced
    NX_CHECK(block.sync_mode == SyncMode::PtpSynced);
    NX_CHECK(block.service_flags.has(ServiceFlag::PtpStackReady));

    // TAI loss starts the holdover window.
    // @scenario chrono/time-sync#Loss transitions through Holdover
    clock.raw_ns += 100'000'000ULL;
    clock.fail_system = true;
    publisher.publish(clock.raw_ns);
    NX_CHECK(TimeBaseReader{*segment->block()}.read(block));
    NX_CHECK(block.sync_mode == SyncMode::Holdover);
    NX_CHECK(!block.service_flags.has(ServiceFlag::TaiSynchronized));

    // Inside the window it stays Holdover.
    clock.raw_ns += 100'000'000ULL;
    publisher.publish(clock.raw_ns);
    NX_CHECK(TimeBaseReader{*segment->block()}.read(block));
    NX_CHECK(block.sync_mode == SyncMode::Holdover);

    // Past the window it drops to Standalone.
    clock.raw_ns += 500'000'000ULL;
    publisher.publish(clock.raw_ns);
    NX_CHECK(TimeBaseReader{*segment->block()}.read(block));
    NX_CHECK(block.sync_mode == SyncMode::Standalone);

    // Forced policies are published verbatim.
    publisher.set_sync_mode(SyncMode::Holdover);
    clock.raw_ns += 100'000'000ULL;
    publisher.publish(clock.raw_ns);
    NX_CHECK(TimeBaseReader{*segment->block()}.read(block));
    NX_CHECK(block.sync_mode == SyncMode::Holdover);

    // Missing services: required bits stay set, readiness stays clear.
    publisher.set_sync_mode(SyncMode::PtpSynced);
    ServiceFlags required{};
    required.set(ServiceFlag::Ptp4lRequired);
    required.set(ServiceFlag::Phc2sysRequired);
    publisher.set_service_flags(required);
    clock.raw_ns += 100'000'000ULL;
    publisher.publish(clock.raw_ns);
    NX_CHECK(TimeBaseReader{*segment->block()}.read(block));
    // @scenario chrono/time-sync#Missing services are visible
    NX_CHECK(block.service_flags.has(ServiceFlag::Ptp4lRequired));
    NX_CHECK(block.service_flags.has(ServiceFlag::Phc2sysRequired));
    NX_CHECK(!block.service_flags.has(ServiceFlag::PtpStackReady));
    NX_CHECK(block.sync_mode != SyncMode::PtpSynced);

    segment->unlink();
}

// --- hardware domains and 1 Hz snapshot (spec chrono/time-base "Hardware
// domain access modes", "1 Hz service snapshot"; design D-F, D-G).

void test_time_base_hardware() {
    using nexigen::chrono::detail::TimeBaseSegment;
    using nexigen::chrono::detail::TimeBaseWriter;

    const std::string name = "/nexigen-tb-hw-" + std::to_string(static_cast<long>(::getpid()));
    auto segment = TimeBaseSegment::create(name, 0x4857U);
    NX_CHECK(segment.has_value());
    if (!segment) {
        return;
    }

    AdvancingFake clock{};
    RecordingHistory history{};
    ChronoDaemonDraft config{};
    config.segment_name = name;
    config.domains.push_back(nexigen::test_support::domain_config(
        "simulated", "phc-uuid", "/dev/ptp9", 25'000'000U, DeviceAccessMode::PhcCrossTimestamp));
    TimeBasePublisher publisher{*segment,
                                config,
                                advancing_source(clock),
                                TimeBasePublisher::HistorySink{&history, &record_history},
                                "01234567-89ab-cdef-0123-456789abcdef",
                                0x4857U};

    SimulatedPhcDevice phc{nexigen::chrono::device_domain_base, 1U, 1ULL << 32U, 1'000U, 4U};
    SimulatedTimeBaseDevice registers{17U, 1U, 1ULL << 32U, 2'000U, 6U};
    RegisterPairDevice registers_reader{registers.register_pair_backend()};
    NX_CHECK(publisher.bind_device(phc.backend()));
    NX_CHECK(publisher.bind_device(registers_reader.backend()));
    NX_CHECK(publisher.device_count() == 2U);
    // The config declares one PHC domain; the register device is extra but the
    // declared domain is bound, so nothing is missing.
    NX_CHECK(publisher.missing_domain_count() == 0U);
    NX_CHECK(!publisher.bind_device(phc.backend()));

    publisher.measure(std::chrono::milliseconds{1});
    const auto now_result = Timestamp::now();
    NX_CHECK(now_result.has_value());
    if (!now_result) {
        return;
    }
    const std::uint64_t now = now_result->nanoseconds();
    publisher.set_sync_mode(SyncMode::Holdover);
    for (std::uint64_t step = 0U; step < 12U; ++step) {
        publisher.publish(now + step * 100'000'000ULL);
    }

    nexigen::chrono::detail::TimeBaseReader reader{*segment->block()};
    TimeBaseBlock snapshot{};
    NX_CHECK(reader.read(snapshot));
    NX_CHECK(snapshot.sync_mode == SyncMode::Holdover);
    const DomainCoefficient* const phc_row = snapshot.find(nexigen::chrono::device_domain_base);
    NX_CHECK(phc_row != nullptr);
    if (phc_row != nullptr) {
        NX_CHECK(phc_row->domain_class == TimeDomainClass::DeviceClock);
        NX_CHECK(phc_row->has_reverse());
        NX_CHECK(!phc_row->manual_pair());
    }
    const DomainCoefficient* const register_row = snapshot.find(17U);
    NX_CHECK(register_row != nullptr);
    if (register_row != nullptr) {
        NX_CHECK(register_row->latched());
        NX_CHECK(register_row->ptm_capable());
    }
    NX_CHECK(snapshot.service_flags.has(ServiceFlag::PhcPresent));
    NX_CHECK(snapshot.service_flags.has(ServiceFlag::DeclaredDomainsComplete));

    // The 1 Hz snapshot appears only after one second of publication time.
    const TimeSnapshot& published_snapshot = snapshot.last_snapshot;
    NX_CHECK(published_snapshot.domain_count >= 3U);
    NX_CHECK(published_snapshot.generation != 0U);
    NX_CHECK(published_snapshot.sync_mode == SyncMode::Holdover);
    NX_CHECK(published_snapshot.find(nexigen::chrono::device_domain_base) != nullptr);

    // @scenario chrono/time-base#Snapshot carries every domain
    NX_CHECK(published_snapshot.domain_count == snapshot.domain_count);
    std::uint32_t snapshot_entries = 0U;
    for (std::uint32_t i = 0U; i < snapshot.domain_count; ++i) {
        const DomainCoefficient& row = snapshot.rows[i];
        const SnapshotDomainValue* const value = published_snapshot.find(row.domain_id);
        NX_CHECK(value != nullptr);
        if (value != nullptr) {
            NX_CHECK(value->domain_id == row.domain_id);
            NX_CHECK(value->epoch == row.epoch);
            NX_CHECK(value->lock == row.lock);
            NX_CHECK(value->value != 0U);
            ++snapshot_entries;
        }
    }
    NX_CHECK(snapshot_entries == snapshot.domain_count);

    // Manual pair: the published row must carry `manual_pair` and not PTM.
    struct ManualHwState {
        std::uint64_t ticks{5'000U};
        std::uint64_t raw{0U};
    };
    ManualHwState manual_state{};
    manual_state.raw = now > 1'000'000'000ULL ? now - 1'000'000'000ULL : 0U;
    ManualPairDevice manual_device{18U,
                                   1U,
                                   "legacy",
                                   &manual_state,
                                   +[](void* self) noexcept -> std::uint64_t {
                                       auto* const state = static_cast<ManualHwState*>(self);
                                       state->ticks += 1'000U;
                                       return state->ticks;
                                   },
                                   +[](void* self) noexcept -> std::uint64_t {
                                       auto* const state = static_cast<ManualHwState*>(self);
                                       state->raw += 1'000U;
                                       return state->raw;
                                   }};
    NX_CHECK(publisher.bind_device(manual_device.backend()));
    for (std::uint64_t step = 12U; step < 16U; ++step) {
        publisher.publish(now + step * 100'000'000ULL);
    }
    NX_CHECK(nexigen::chrono::detail::TimeBaseReader{*segment->block()}.read(snapshot));
    const DomainCoefficient* const manual_row = snapshot.find(18U);
    NX_CHECK(manual_row != nullptr);
    if (manual_row != nullptr) {
        // @scenario chrono/time-base#Manual pair for legacy modules
        NX_CHECK(manual_row->manual_pair());
        NX_CHECK(!manual_row->ptm_capable());
        NX_CHECK(manual_row->unc_ns > 0U);
    }

    // A declared PHC that never binds degrades the base.
    ChronoDaemonDraft missing_config{};
    missing_config.segment_name = name;
    missing_config.domains.push_back(nexigen::test_support::domain_config(
        "absent", "uuid", "/dev/ptp7", 0U, DeviceAccessMode::PhcCrossTimestamp));
    const std::string missing_name =
        "/nexigen-tb-hw-missing-" + std::to_string(static_cast<long>(::getpid()));
    auto missing_segment = TimeBaseSegment::create(missing_name, 0x4D49U);
    NX_CHECK(missing_segment.has_value());
    if (missing_segment) {
        RecordingHistory missing_history{};
        TimeBasePublisher missing_publisher{
            *missing_segment,
            missing_config,
            advancing_source(clock),
            TimeBasePublisher::HistorySink{&missing_history, &record_history},
            "01234567-89ab-cdef-0123-456789abcdef",
            0x4D49U};
        // @scenario chrono/time-base#Declared domain is expected
        NX_CHECK(missing_publisher.missing_domain_count() == 1U);
        missing_publisher.measure(std::chrono::milliseconds{1});
        missing_publisher.publish(now);
        // @scenario chrono/time-base#Declared but absent domain degrades
        NX_CHECK(missing_publisher.status() == TimeBaseStatus::Degraded);
        TimeBaseBlock missing_block{};
        NX_CHECK(
            nexigen::chrono::detail::TimeBaseReader{*missing_segment->block()}.read(missing_block));
        NX_CHECK(!missing_block.service_flags.has(ServiceFlag::DeclaredDomainsComplete));
        missing_segment->unlink();
    }

    segment->unlink();
}

// --- history file (spec chrono/time-base "Coefficient history").

void test_time_base_history_writer() {
    const std::string path =
        "/tmp/nexigen-tb-history-" + std::to_string(static_cast<long>(::getpid())) + ".jsonl";
    ::unlink(path.c_str());

    TimeBaseHistoryEntry first{};
    first.generation = 5U;
    first.status = TimeBaseStatus::Ready;
    first.gap = false;
    first.set_boot_uuid("01234567-89ab-cdef-0123-456789abcdef");
    first.coefficient.domain_id = 7U;
    first.coefficient.domain_class = TimeDomainClass::DeviceClock;
    first.coefficient.lock = LockState::Locked;

    TimeBaseHistoryEntry second{};
    second.generation = 6U;
    second.status = TimeBaseStatus::Degraded;
    second.gap = true;
    second.set_boot_uuid("01234567-89ab-cdef-0123-456789abcdef");

    {
        TimeBaseHistoryWriter writer{JsonFileSinkConfig{path, false}};
        NX_CHECK(writer.is_open());
        NX_CHECK(!writer.to_string().empty());
        NX_CHECK(writer.sink().append != nullptr);
        NX_CHECK(writer.append(first));
        NX_CHECK(writer.append(second));
        NX_CHECK(writer.flush().has_value());
    }

    // A closed writer reports failure without aborting; a null sink callback
    // and the free diagnostic helper are also safe.
    TimeBaseHistoryWriter closed{
        JsonFileSinkConfig{"/nexigen-nonexistent-dir/history.jsonl", false}};
    NX_CHECK(!closed.is_open());
    NX_CHECK(!closed.append(first));
    NX_CHECK(!closed.flush().has_value());
    NX_CHECK(!closed.sink().append(nullptr, first));
    NX_CHECK(!closed.to_string().empty());
    NX_CHECK(to_string(closed) == closed.to_string());

    TimeBaseHistoryWriter full{JsonFileSinkConfig{"/dev/full", false}};
    if (full.is_open()) {
        NX_CHECK(!full.append(first));
    }

    std::ifstream input{path};
    NX_CHECK(input.is_open());
    std::string line_one;
    std::string line_two;
    NX_CHECK(static_cast<bool>(std::getline(input, line_one)));
    NX_CHECK(static_cast<bool>(std::getline(input, line_two)));
    if (!line_one.empty() && !line_two.empty()) {
        const nlohmann::json parsed_one = nlohmann::json::parse(line_one, nullptr, false);
        const nlohmann::json parsed_two = nlohmann::json::parse(line_two, nullptr, false);
        NX_CHECK(!parsed_one.is_discarded());
        NX_CHECK(!parsed_two.is_discarded());
        NX_CHECK(parsed_one["schema"] == 2);
        NX_CHECK(parsed_one["generation"] == 5);
        NX_CHECK(parsed_one["boot_uuid"] == "01234567-89ab-cdef-0123-456789abcdef");
        NX_CHECK(parsed_one["gap"] == false);
        NX_CHECK(parsed_one["coefficient"]["domain_id"] == 7);
        NX_CHECK(parsed_two["gap"] == true);
        NX_CHECK(parsed_two["generation"] == 6);
    }
    ::unlink(path.c_str());
}

void test_time_base_history_restart() {
    const std::string path = "/tmp/nexigen-tb-history-restart-" +
                             std::to_string(static_cast<long>(::getpid())) + ".jsonl";
    ::unlink(path.c_str());

    TimeBaseHistoryEntry first{};
    first.generation = 5U;
    first.status = TimeBaseStatus::Ready;
    first.coefficient.domain_id = 7U;
    first.coefficient.domain_class = TimeDomainClass::DeviceClock;
    first.coefficient.lock = LockState::Locked;
    first.coefficient.epoch = 3U;
    first.coefficient.native_anchor = 1'000U;
    first.coefficient.canonical_anchor_ns = 2'000;
    first.coefficient.scale_fwd_q32 = 1ULL << 32U;
    first.coefficient.scale_rev_q32 = 1ULL << 32U;
    first.coefficient.flags = DomainCoefficient::has_reverse_bit;
    first.coefficient.valid_from_native = 0U;
    first.coefficient.valid_to_native = 10'000U;
    first.coefficient.valid_from_canonical = 1'000U;
    first.coefficient.valid_to_canonical = 11'000U;
    first.set_boot_uuid("01234567-89ab-cdef-0123-456789abcdef");
    TimeBaseHistoryEntry second{};
    second.generation = 7U;
    second.status = TimeBaseStatus::Ready;
    second.set_boot_uuid("01234567-89ab-cdef-0123-456789abcdef");

    // Two daemon lifetimes open the same history path: earlier entries must
    // survive (spec "History survives a daemon restart").
    {
        TimeBaseHistoryWriter writer{JsonFileSinkConfig{path, true}};
        NX_CHECK(writer.is_open());
        NX_CHECK(writer.append(first));
        NX_CHECK(writer.flush().has_value());
    }
    {
        TimeBaseHistoryWriter writer{JsonFileSinkConfig{path, true}};
        NX_CHECK(writer.is_open());
        NX_CHECK(writer.append(second));
        NX_CHECK(writer.flush().has_value());
    }

    // A closed writer reports failure without aborting; a null sink callback
    // and the free diagnostic helper are also safe.
    TimeBaseHistoryWriter closed{
        JsonFileSinkConfig{"/nexigen-nonexistent-dir/history.jsonl", false}};
    NX_CHECK(!closed.is_open());
    NX_CHECK(!closed.append(first));
    NX_CHECK(!closed.flush().has_value());
    NX_CHECK(!closed.sink().append(nullptr, first));
    NX_CHECK(!closed.to_string().empty());
    NX_CHECK(to_string(closed) == closed.to_string());

    TimeBaseHistoryWriter full{JsonFileSinkConfig{"/dev/full", false}};
    if (full.is_open()) {
        NX_CHECK(!full.append(first));
    }

    std::ifstream input{path};
    NX_CHECK(input.is_open());
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(input, line)) {
        lines.push_back(line);
    }
    // @scenario chrono/time-base#History survives a daemon restart
    NX_CHECK(lines.size() == 2U);
    if (lines.size() == 2U) {
        const nlohmann::json line_one = nlohmann::json::parse(lines[0], nullptr, false);
        const nlohmann::json line_two = nlohmann::json::parse(lines[1], nullptr, false);
        NX_CHECK(!line_one.is_discarded() && line_one["generation"] == 5);
        NX_CHECK(!line_two.is_discarded() && line_two["generation"] == 7);
        NX_CHECK(line_one["coefficient"]["domain_id"] == 7);
        NX_CHECK(line_one["coefficient"]["epoch"] == 3);
        NX_CHECK(line_one["coefficient"]["valid_from_canonical"] == 1'000);
        NX_CHECK(line_one["coefficient"]["valid_to_canonical"] == 11'000);
    }
    ::unlink(path.c_str());
}

void test_boot_identity() {
    char text[boot_token_text_size + 1U]{};
    const std::uint64_t token = 0x0123456789abcdefULL;
    const std::string_view rendered = format_boot_token(token, text);
    NX_CHECK(rendered.size() == 16U);
    NX_CHECK(rendered == "0123456789abcdef");

    std::uint64_t parsed = 0;
    NX_CHECK(parse_boot_token(rendered, parsed));
    NX_CHECK(parsed == token);
    NX_CHECK(!parse_boot_token("xyz", parsed));
    NX_CHECK(!parse_boot_token("0123456789abcde", parsed));

    NX_CHECK(boot_token_from_uuid("01234567-89ab-cdef-0123-456789abcdef") == 0x0123456789abcdefULL);
    // The live kernel token is either readable or zero; a nonzero value must
    // round-trip through its own text form.
    char live_text[boot_token_text_size + 1U]{};
    const std::uint64_t live = current_boot_token();
    static_cast<void>(format_boot_token(live, live_text));
    std::uint64_t live_parsed = 1;
    NX_CHECK(parse_boot_token(std::string_view(live_text, boot_token_text_size), live_parsed));
    NX_CHECK(live_parsed == live);
}

void test_time_base_clock() {
    using nexigen::chrono::detail::TimeBaseSegment;
    using nexigen::chrono::detail::TimeBaseWriter;

    const std::string name = "/nexigen-tb-clock-" + std::to_string(static_cast<long>(::getpid()));
    auto created = TimeBaseSegment::create(name, 0x00C10C4B00C10C4BULL);
    NX_CHECK(created.has_value());
    if (!created) {
        return;
    }
    std::optional<TimeBaseSegment> owner{std::move(*created)};

    TimeBaseBlock block{};
    block.status = TimeBaseStatus::Ready;
    block.boot_token = 0x00C10C4B00C10C4BULL;
    block.domain_count = 1U;
    block.utc_offset_ns = 1'000;
    block.rows[0].domain_id = k_realtime_domain_id;
    block.rows[0].domain_class = TimeDomainClass::SystemClock;
    block.rows[0].lock = LockState::Locked;
    block.rows[0].native_anchor = 1'000U;
    block.rows[0].canonical_anchor_ns = 0;
    block.rows[0].scale_fwd_q32 = 1ULL << 32U;
    block.rows[0].scale_rev_q32 = 1ULL << 32U;
    block.rows[0].flags = DomainCoefficient::has_reverse_bit;
    block.rows[0].valid_from_native = 0U;
    block.rows[0].valid_to_native = 10'000'001ULL;
    block.rows[0].valid_from_canonical = 0U;
    block.rows[0].valid_to_canonical = 10'000'000ULL;
    TimeBaseWriter writer{*owner->block()};
    writer.publish(block, 500U);

    NX_CHECK(TimeBaseClock::attach(name).has_value());
    NX_CHECK(TimeBaseClock::attached());
    NX_CHECK(TimeBaseClock::segment_name() == name);
    NX_CHECK(TimeBaseClock::boot_token() == 0x00C10C4B00C10C4BULL);
    NX_CHECK(TimeBaseClock::utc_from_canonical(2'000) == std::optional<std::int64_t>{3'000});
    // Beyond the published horizon the value stays unresolved.
    NX_CHECK(!TimeBaseClock::utc_from_canonical(10'000'001).has_value());
    NX_CHECK(!TimeBaseClock::utc_from_canonical(-1).has_value());

    // An uncalibrated publication produces no fabricated UTC.
    block.rows[0].lock = LockState::Unsupported;
    writer.publish(block, 600U);
    NX_CHECK(!TimeBaseClock::utc_from_canonical(2'000).has_value());

    TimeBaseClock::detach();
    NX_CHECK(!TimeBaseClock::attached());
    NX_CHECK(!TimeBaseClock::utc_from_canonical(2'000).has_value());
    NX_CHECK(!TimeBaseClock::boot_token().has_value());
}

} // namespace

void suite_host_domain_production() {
    run_suite("host_domain_production", test_host_domain_production);
}

void suite_tsc_probe_tolerates_jitter() {
    run_suite("tsc_probe_jitter", test_tsc_probe_tolerates_jitter);
}

void suite_tsc_probe_rejects_skew() {
    run_suite("tsc_probe_skew", test_tsc_probe_rejects_skew);
}

void suite_time_base_client() {
    run_suite("time_base_client", test_time_base_client);
}

void suite_time_base_publisher() {
    run_suite("time_base_publisher", test_time_base_publisher);
}

void suite_time_base_history_writer() {
    run_suite("time_base_history_writer", test_time_base_history_writer);
}

void suite_time_base_history_restart() {
    run_suite("time_base_history_restart", test_time_base_history_restart);
}

void suite_boot_identity() {
    run_suite("boot_identity", test_boot_identity);
}

void suite_time_base_clock() {
    run_suite("time_base_clock", test_time_base_clock);
}

void suite_time_base_hardware() {
    run_suite("time_base_hardware", test_time_base_hardware);
}

void suite_time_base_step_detection() {
    run_suite("time_base_step_detection", test_time_base_step_detection);
}

void suite_sync_mode_transitions() {
    run_suite("sync_mode_transitions", test_sync_mode_transitions);
}
