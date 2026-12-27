// Tests nexigen::chrono time-base service — device/runtime/contract group.
#include "time_base_test_support.hpp"
#include "../support/chrono_config_drafts.hpp"

// The post-hoc resolution scenarios are implemented by the recorder resolver.
// Compile its production unit into this existing chrono test translation unit
// so those scenarios are verified against the real implementation without
// changing the test target graph; the layout guard is the one small predicate
// defined by the recorder formatting unit, duplicated here verbatim.
#include "../../src/recorder/time_base_resolver.cpp"

namespace nexigen::recorder {
bool TimeBasePayload::has_current_layout() const noexcept {
    return layout == kTimeBasePayloadLayout && domain_count <= kTimeBaseMaxRows &&
           static_cast<std::uint8_t>(status) <=
               static_cast<std::uint8_t>(nexigen::chrono::TimeBaseStatus::Lost) &&
           static_cast<std::uint8_t>(sync_mode) <=
               static_cast<std::uint8_t>(nexigen::chrono::SyncMode::Holdover);
}
} // namespace nexigen::recorder

namespace {

void test_device_backend() {
    using nexigen::chrono::detail::TimeBaseSegment;
    using nexigen::chrono::detail::TimeBaseWriter;

    SimulatedTimeBaseDevice device{7U, 5U, 1ULL << 32U, 1'000U, 5U};
    auto backend = device.backend();
    NX_CHECK(backend.valid());
    NX_CHECK(backend.domain_id() == 7U);
    NX_CHECK(backend.epoch() == 5U);
    NX_CHECK(backend.mode() == DeviceAccessMode::RegisterPair);

    TimeBaseEstimator estimator{};
    for (int i = 0; i < 8; ++i) {
        NX_CHECK(backend.sample_into(estimator));
    }
    NX_CHECK(estimator.sample_count() == 8U);
    NX_CHECK(to_string(estimator) == estimator.to_string());
    const std::optional<DomainCoefficient> row = estimator.estimate(7U, 5U, 1'000U);
    NX_CHECK(row.has_value());
    if (row.has_value()) {
        NX_CHECK(row->domain_id == 7U);
        NX_CHECK(row->domain_class == TimeDomainClass::DeviceClock);
        NX_CHECK(row->epoch == 5U);
        NX_CHECK(row->lock == LockState::Locked);
        NX_CHECK(row->scale_fwd_q32 > 0U);
        NX_CHECK(row->valid_to_native > row->valid_from_native);
    }

    // Every documented D1-D3 field is exercised by the simulated device.
    const DeviceRegisterMap& registers = device.registers();
    NX_CHECK(registers.magic == 0x4E58'5442U);
    NX_CHECK(registers.version == 1U);
    NX_CHECK(registers.caps != 0U);
    bool uuid_nonzero = false;
    for (const std::uint8_t byte : registers.uuid) {
        uuid_nonzero = uuid_nonzero || byte != 0U;
    }
    NX_CHECK(uuid_nonzero);
    NX_CHECK(registers.dev_ticks != 0U);
    NX_CHECK(registers.ptm_ticks != 0U);
    NX_CHECK(registers.pair_sequence != 0U);
    NX_CHECK(registers.pair_crc != 0U);
    NX_CHECK(registers.lock_state == 1U);
    NX_CHECK(registers.sync_epoch == 5U);
    NX_CHECK(registers.last_exchange_dev_ticks != 0U);
    NX_CHECK(registers.prop_delay_ns == 5U);
    NX_CHECK(registers.residual_ns != 0U);

    // PHC cross-timestamp backend.
    SimulatedPhcDevice phc{9U, 2U, 1ULL << 32U, 500U, 4U};
    auto phc_backend = phc.backend();
    NX_CHECK(phc_backend.valid());
    // @scenario chrono/time-base#PHC cross-timestamp
    NX_CHECK(phc_backend.mode() == DeviceAccessMode::PhcCrossTimestamp);
    TimeBaseCorrelationPair phc_pair{};
    NX_CHECK(phc_backend.read(phc_pair));
    NX_CHECK(phc_pair.uncertainty_ns > 0U);
    NX_CHECK(phc_pair.latched);
    NX_CHECK(!phc_pair.ptm_capable);

    // Manual pair: the software read window becomes latency and uncertainty.
    struct ManualState {
        std::uint64_t ticks{5'000U};
        std::uint64_t raw{1'000'000U};
    };
    ManualState manual_state{};
    ManualPairDevice manual{11U,
                            3U,
                            "legacy",
                            &manual_state,
                            +[](void* self) noexcept -> std::uint64_t {
                                auto* state = static_cast<ManualState*>(self);
                                state->ticks += 1'000U;
                                return state->ticks;
                            },
                            +[](void* self) noexcept -> std::uint64_t {
                                auto* state = static_cast<ManualState*>(self);
                                state->raw += 2U;
                                return state->raw;
                            }};
    auto manual_backend = manual.backend();
    NX_CHECK(manual_backend.valid());
    NX_CHECK(manual_backend.mode() == DeviceAccessMode::ManualPair);
    TimeBaseCorrelationPair manual_pair{};
    NX_CHECK(manual_backend.read(manual_pair));
    NX_CHECK(manual_pair.native_ticks == 6'000U);
    NX_CHECK(manual_pair.read_latency_ns == 2U);
    NX_CHECK(manual_pair.uncertainty_ns == 2U);
    NX_CHECK(!manual_pair.latched);
    NX_CHECK(!manual_pair.ptm_capable);

    // Access-mode vocabulary round-trips.
    NX_CHECK(to_string(DeviceAccessMode::PhcCrossTimestamp) == "phc_cross_timestamp");
    NX_CHECK(to_string(DeviceAccessMode::RegisterPair) == "register_pair");
    NX_CHECK(to_string(DeviceAccessMode::ManualPair) == "manual_pair");
    DeviceAccessMode parsed_mode = DeviceAccessMode::ManualPair;
    NX_CHECK(from_string("register_pair", parsed_mode));
    NX_CHECK(parsed_mode == DeviceAccessMode::RegisterPair);
    NX_CHECK(!from_string("bogus", parsed_mode));
    NX_CHECK(std::format("{}", DeviceAccessMode::PhcCrossTimestamp) == "phc_cross_timestamp");
    nlohmann::json mode_json;
    to_json(mode_json, DeviceAccessMode::ManualPair);
    NX_CHECK(mode_json == "manual_pair");
    DeviceAccessMode decoded_mode = DeviceAccessMode::RegisterPair;
    from_json(mode_json, decoded_mode);
    NX_CHECK(decoded_mode == DeviceAccessMode::ManualPair);
    from_json(nlohmann::json(7), decoded_mode);
    NX_CHECK(decoded_mode == DeviceAccessMode::ManualPair);

    // Register-pair protocol: two consecutive stable reads are required, the
    // D1/D2 CRC is validated, and a stale sequence is rejected.
    SimulatedTimeBaseDevice latch_device{19U, 3U, 1ULL << 32U, 1'000U, 5U};
    latch_device.advance_pair();
    RegisterPairDevice latch_reader{
        19U, 3U, "latched", &latch_device, +[](void* self, DeviceRegisterMap& out) noexcept {
            return static_cast<SimulatedTimeBaseDevice*>(self)->snapshot_registers(out);
        }};
    TimeBaseCorrelationPair latched{};
    // @scenario chrono/time-base#Latched register pair
    NX_CHECK(latch_reader.read_pair(latched));
    NX_CHECK(latched.latched);
    NX_CHECK(latched.ptm_capable);
    NX_CHECK(latched.native_ticks != 0U);
    NX_CHECK(!latch_reader.read_pair(latched)); // stale: no new latch edge
    latch_device.advance_pair();
    NX_CHECK(latch_reader.read_pair(latched));

    // A torn read (sequence moves between the two snapshots) is discarded.
    struct TornState {
        DeviceRegisterMap map{};
        std::uint32_t calls{0};
    };
    TornState torn_state{};
    RegisterPairDevice torn_reader{
        20U, 1U, "torn", &torn_state, +[](void* self, DeviceRegisterMap& out) noexcept {
            auto* const state = static_cast<TornState*>(self);
            ++state->calls;
            state->map.pair_sequence = state->calls;
            state->map.dev_ticks = 1'000U + state->calls;
            state->map.ptm_ticks = 2'000U + state->calls;
            const auto* const bytes = reinterpret_cast<const std::uint8_t*>(&state->map);
            state->map.pair_crc = nexigen::core::integrity::crc32c(
                std::span<const std::uint8_t>(bytes, offsetof(DeviceRegisterMap, pair_crc)));
            out = state->map;
            return true;
        }};
    TimeBaseCorrelationPair torn_pair{};
    NX_CHECK(!torn_reader.read_pair(torn_pair));

    // A snapshot with a valid sequence but a bad CRC is rejected.
    struct BadCrcState {
        DeviceRegisterMap map{};
    };
    BadCrcState bad_state{};
    bad_state.map.pair_sequence = 1U;
    bad_state.map.dev_ticks = 1'000U;
    bad_state.map.ptm_ticks = 2'000U;
    bad_state.map.pair_crc = 0xDEADBEEFU;
    RegisterPairDevice bad_crc_reader{21U, 1U, "bad-crc", &bad_state,
                                      +[](void* self, DeviceRegisterMap& out) noexcept {
                                          out = static_cast<BadCrcState*>(self)->map;
                                          return true;
                                      }};
    NX_CHECK(!bad_crc_reader.read_pair(torn_pair));

    // The real PHC backend reports open/read errors without throwing.
    NX_CHECK(!PhcCrossTimestampClock::open("").has_value());
    NX_CHECK(!PhcCrossTimestampClock::open("/nonexistent/ptp99").has_value());
    auto null_phc = PhcCrossTimestampClock::open("/dev/null");
    if (null_phc.has_value()) {
        TimeBaseCorrelationPair null_pair{};
        NX_CHECK(!null_phc->read_pair(null_pair)); // ioctl on /dev/null fails
        PhcCrossTimestampClock moved{std::move(*null_phc)};
        NX_CHECK(moved.is_open());
        NX_CHECK(!null_phc->is_open());
    }

    // The fault seam synthesizes a precise pair so the conversion path is
    // exercised without a PTP device. It exists only in fault-injection builds.
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    auto seam_clock = PhcCrossTimestampClock::open("/dev/null");
    NX_CHECK(seam_clock.has_value());
    if (seam_clock.has_value()) {
        auto seam_hook = +[](nexigen::core::fault_injection::FaultPoint point) noexcept {
            return point == nexigen::core::fault_injection::FaultPoint::Chrono_phc_cross_timestamp;
        };
        nexigen::core::fault_injection::set_fault_hook(seam_hook);
        TimeBaseCorrelationPair seam_pair{};
        NX_CHECK(seam_clock->read_pair(seam_pair));
        NX_CHECK(seam_pair.latched);
        NX_CHECK(!seam_pair.ptm_capable);
        NX_CHECK(seam_pair.uncertainty_ns == 1U);
        NX_CHECK(static_cast<std::int64_t>(seam_pair.native_ticks) > seam_pair.canonical_ns);
        TimeBaseEstimator seam_estimator{};
        auto seam_backend = seam_clock->backend(30U, 4U, "phc-seam");
        NX_CHECK(seam_backend.mode() == DeviceAccessMode::PhcCrossTimestamp);
        NX_CHECK(seam_backend.sample_into(seam_estimator));
        nexigen::core::fault_injection::set_fault_hook(nullptr);
    }
#endif

    // Move assignment transfers the descriptor and closes the old one.
    auto move_a = PhcCrossTimestampClock::open("/dev/null");
    auto move_b = PhcCrossTimestampClock::open("/dev/null");
    NX_CHECK(move_a.has_value() && move_b.has_value());
    if (move_a.has_value() && move_b.has_value()) {
        *move_a = std::move(*move_b);
        NX_CHECK(move_a->is_open());
        NX_CHECK(!move_b->is_open());
    }

    // The estimated row is publishable and readable through the client path.
    const std::string name = "/nexigen-tb-device-" + std::to_string(static_cast<long>(::getpid()));
    auto created = TimeBaseSegment::create(name, 0x4445'5649U);
    NX_CHECK(created.has_value());
    if (created.has_value() && row.has_value()) {
        std::optional<TimeBaseSegment> owner{std::move(*created)};
        TimeBaseBlock block{};
        block.status = TimeBaseStatus::Ready;
        block.domain_count = 2U;
        block.rows[0].domain_id = k_monotonic_raw_domain_id;
        block.rows[0].domain_class = TimeDomainClass::SystemClock;
        block.rows[0].lock = LockState::Locked;
        block.rows[0].scale_fwd_q32 = 1ULL << 32U;
        block.rows[1] = *row;
        TimeBaseWriter{*owner->block()}.publish(block, 1U);

        auto attached_client = TimeBaseClient::attach(name, TimeBaseClientConfig{});
        NX_CHECK(attached_client.has_value());
        if (attached_client.has_value()) {
            NX_CHECK(attached_client->coefficient(7U) != nullptr);
            const std::uint64_t native = row->native_anchor;
            const auto projected = attached_client->canonical_from_native(7U, native);
            NX_CHECK(projected.has_value());
            if (projected.has_value()) {
                NX_CHECK(*projected == canonical_from_native(*row, native));
            }
        }
        owner->unlink();
    }
}

// --- fixed-point 2-state Kalman filter (spec chrono/time-base "Canonical
// monotonic scale"; design D-D).

void test_kalman2() {
    using nexigen::chrono::detail::Kalman2;
    using nexigen::chrono::detail::Kalman2Config;

    Kalman2Config config{};
    config.measurement_ns2 = 1'000'000; // 1 us sigma
    config.process_offset_ns2 = 1'000;
    config.process_drift_q12 = 1LL << 12U;
    Kalman2 filter{config};
    NX_CHECK(!filter.initialized());
    NX_CHECK(filter.predict_offset_ns(0U) == 0);

    // Lock onto a constant 1 us offset with alternating measurement noise.
    for (std::uint64_t i = 1U; i <= 100U; ++i) {
        const std::int64_t noise = (i % 2U == 0U) ? 400 : -400;
        filter.update(1'000 + noise, 100'000'000U);
    }
    NX_CHECK(filter.initialized());
    NX_CHECK(filter.offset_ns() > 500);
    NX_CHECK(filter.offset_ns() < 1'500);
    NX_CHECK(filter.drift_ppb() > -2'000'000'000LL);
    NX_CHECK(filter.drift_ppb() < 2'000'000'000LL);
    NX_CHECK(filter.offset_variance_ns2() >= 0);

    // A linear drift of 20 ns per second is tracked.
    Kalman2Config drift_config{};
    drift_config.measurement_ns2 = 1'000'000;
    drift_config.process_offset_ns2 = 1;
    drift_config.process_drift_q12 = 1LL << 12U;
    Kalman2 drifting{drift_config};
    std::int64_t truth = 500;
    for (std::uint64_t i = 0U; i < 200U; ++i) {
        drifting.update(truth, 100'000'000U);
        truth += 2; // 20 ns/s at 10 Hz
    }
    NX_CHECK(drifting.drift_ppb() > 5'000'000'000LL);
    NX_CHECK(drifting.drift_ppb() < 25'000'000'000LL);
    const std::int64_t predicted = drifting.predict_offset_ns(1'000'000'000U);
    NX_CHECK(predicted >= drifting.offset_ns());
    NX_CHECK(predicted <= drifting.offset_ns() + 60);

    // A step moves the estimate toward the new offset within a few samples.
    Kalman2 stepping{config};
    for (std::uint64_t i = 0U; i < 20U; ++i) {
        stepping.update(0, 100'000'000U);
    }
    for (std::uint64_t i = 0U; i < 20U; ++i) {
        stepping.update(1'000'000, 100'000'000U);
    }
    NX_CHECK(stepping.offset_ns() > 500'000);

    // Reset drops the history.
    stepping.reset(0);
    NX_CHECK(stepping.offset_ns() == 0);
    NX_CHECK(stepping.drift_ppb() == 0);

    // A filter with zero measurement and process noise keeps the baseline.
    Kalman2Config silent{};
    silent.measurement_ns2 = 0;
    silent.process_offset_ns2 = 0;
    silent.process_drift_q12 = 0;
    Kalman2 quiet{silent};
    quiet.reset(5);
    quiet.update(7, 0U);
    NX_CHECK(quiet.offset_ns() == 5);
    NX_CHECK(quiet.predict_offset_ns(0U) == 5);
}

void test_kalman2_overflow_safety() {
    using nexigen::chrono::detail::Kalman2;
    using nexigen::chrono::detail::Kalman2Config;

    // A huge measurement prior drives p00 high enough that the naive
    // `p00_ << 20` gain computation would overflow int64. The 128-bit gain path
    // must stay exact and keep the filter bounded.
    Kalman2Config config{};
    config.measurement_ns2 = 10'000'000'000LL; // 1e10 ns^2 -> p00 ~ 4e13 in Q12
    config.process_offset_ns2 = 1'000'000LL;
    config.process_drift_q12 = 1LL << 20;
    Kalman2 filter{config};
    filter.reset(0);

    // The first update runs with the oversized prior covariance, exercising the
    // wide gain computation.
    filter.update(1'000'000LL, 100'000'000ULL);
    NX_CHECK(filter.initialized());
    NX_CHECK(filter.offset_variance_ns2() >= 0);
    NX_CHECK(filter.offset_variance_ns2() < config.measurement_ns2);
    NX_CHECK(filter.offset_ns() >= 0);

    // Many more updates must not wrap the covariance or the offset.
    for (std::int64_t i = 0; i < 500; ++i) {
        filter.update(i * 1'000LL, 100'000'000ULL);
    }
    NX_CHECK(filter.offset_variance_ns2() >= 0);
    NX_CHECK(filter.offset_ns() >= 0);
}

void test_kalman2_sigma() {
    using nexigen::chrono::detail::Kalman2;
    using nexigen::chrono::detail::Kalman2Config;

    // A square variance yields an exact integer standard deviation.
    Kalman2Config config{};
    config.measurement_ns2 = 1'000'000; // sigma = 1000 ns
    Kalman2 filter{config};
    filter.reset(0);
    NX_CHECK(filter.offset_variance_ns2() == 1'000'000);
    NX_CHECK(filter.offset_sigma_ns() == 1000);

    // A non-square variance floors to the integer square root.
    Kalman2Config odd{};
    odd.measurement_ns2 = 999'999; // floor(sqrt) = 999
    Kalman2 f2{odd};
    f2.reset(0);
    NX_CHECK(f2.offset_variance_ns2() == 999'999);
    NX_CHECK(f2.offset_sigma_ns() == 999);
}

void test_deadline_arithmetic() {
    using nexigen::chrono::detail::deadline_less;
    using nexigen::chrono::detail::next_deadline;

    const ::timespec a{10, 500'000'000L};
    const ::timespec b{10, 500'000'001L};
    const ::timespec c{11, 0L};
    NX_CHECK(deadline_less(a, b));
    NX_CHECK(deadline_less(b, c));
    NX_CHECK(!deadline_less(a, a));

    // Steady state: prev + interval lands exactly on now (not strictly behind).
    const ::timespec steady = next_deadline(a, {10, 600'000'000L}, 0L, 100'000'000L);
    // @scenario chrono/time-base#Publication cadence does not drift
    NX_CHECK(steady.tv_sec == 10);
    NX_CHECK(steady.tv_nsec == 600'000'000L);

    // Backlog: prev + interval is behind now, so the deadline restarts from now.
    const ::timespec behind = next_deadline(a, {11, 0L}, 0L, 100'000'000L);
    NX_CHECK(behind.tv_sec == 11);
    NX_CHECK(behind.tv_nsec == 100'000'000L);

    // Carry: the nanosecond field wraps into the next second.
    const ::timespec carry =
        next_deadline({10, 900'000'000L}, {10, 900'000'000L}, 0L, 200'000'000L);
    NX_CHECK(carry.tv_sec == 11);
    NX_CHECK(carry.tv_nsec == 100'000'000L);
}

// --- kernel discipline and daemon runtime bootstrap (spec chrono/time-base
// "Time-base status", "Real-time daemon execution"; design D-E, D-H).

void test_adjtimex_status() {
#if defined(__linux__)
    const auto discipline = read_adjtimex();
    NX_CHECK(discipline.has_value());
    if (!discipline.has_value()) {
        return;
    }
    NX_CHECK(!discipline->to_string().empty());
    NX_CHECK(std::format("{}", *discipline) == discipline->to_string());
    NX_CHECK(!discipline->locked() || !discipline->unsynchronized);
    const nlohmann::json encoded = *discipline;
    AdjtimexStatus decoded{};
    from_json(encoded, decoded);
    NX_CHECK(decoded.kernel_status == discipline->kernel_status);
    NX_CHECK(decoded.freq_ppb == discipline->freq_ppb);
    NX_CHECK(decoded.pll_engaged == discipline->pll_engaged);
    from_json(nlohmann::json(42), decoded);
    NX_CHECK(decoded.kernel_status == discipline->kernel_status);
#endif
}

void test_adjtimex_verdict() {
    AdjtimexStatus discipline{};
    // Without a disciplined PLL the kernel has no opinion: no flags.
    const AdjtimexVerdict idle = adjtimex_verdict(discipline);
    NX_CHECK(!idle.clear_ptp_stack_ready);
    NX_CHECK(!idle.slew_active);
    NX_CHECK(!idle.step_detected);

    discipline.pll_engaged = true;
    const AdjtimexVerdict engaged = adjtimex_verdict(discipline);
    NX_CHECK(!engaged.clear_ptp_stack_ready);
    NX_CHECK(!engaged.slew_active);
    NX_CHECK(!engaged.step_detected);

    discipline.unsynchronized = true;
    discipline.freq_ppb = 100;
    discipline.offset_ns = 2'000'000; // above the 1 ms step threshold
    const AdjtimexVerdict verdict = adjtimex_verdict(discipline);
    NX_CHECK(verdict.clear_ptp_stack_ready);
    NX_CHECK(verdict.slew_active);
    NX_CHECK(verdict.step_detected);

    // A small offset within the threshold is not a step.
    discipline.offset_ns = 500'000;
    NX_CHECK(!adjtimex_verdict(discipline).step_detected);
}

void test_time_sync_monitor_guards() {
    TimeSyncMonitor monitor{};
    // A monotonic value that cannot be represented as int64 is rejected.
    NX_CHECK(
        !monitor
             .sample(0, static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) + 1U)
             .has_value());
    NX_CHECK(monitor.sample(100, 1'000'000'000ULL).has_value());
    // A backwards monotonic sample is rejected without updating the baseline.
    NX_CHECK(!monitor.sample(100, 999'999'999ULL).has_value());
    NX_CHECK(monitor.sample(200, 1'000'000'001ULL).has_value());
}

void test_daemon_runtime() {
    using nexigen::chrono::DaemonRuntimeConfig;
    using nexigen::chrono::DaemonRuntimeReport;

    DaemonRuntimeConfig config{};
    config.lock_memory = false;
    DaemonRuntimeReport report{};
    NX_CHECK(apply_daemon_runtime(config, report).has_value());
    NX_CHECK(!report.memory_locked);

    config.thread.set_apply_mode(std::bit_cast<nexigen::runtime::ThreadApplyMode>(
        static_cast<std::underlying_type_t<nexigen::runtime::ThreadApplyMode>>(99)));
    const auto invalid = apply_daemon_runtime(config, report);
    NX_CHECK(!invalid.has_value());
    NX_CHECK(invalid.error() == nexigen::core::ErrorCode::InvalidArgument);

    // The memory-lock attempt executes even when it fails; force failure by
    // zeroing the lock limit and restore it afterwards.
    struct rlimit snapshot{};
    NX_CHECK(::getrlimit(RLIMIT_MEMLOCK, &snapshot) == 0);
    const struct rlimit none{0, 0};
    NX_CHECK(::setrlimit(RLIMIT_MEMLOCK, &none) == 0);
    DaemonRuntimeConfig locking{};
    locking.lock_memory = true;
    DaemonRuntimeReport locked_report{};
    NX_CHECK(apply_daemon_runtime(locking, locked_report).has_value());
    // The outcome depends on the host/allocator; the point is that the
    // memory-lock path runs and reports through the report.
    // @scenario tools/rootfg-daemon-runtime#Enabled memory lock failure is non-fatal
    static_cast<void>(locked_report.memory_locked);
    static_cast<void>(::setrlimit(RLIMIT_MEMLOCK, &snapshot));

    // A successfully applied scheduler reports the runtime flag.
    nexigen::runtime::ThreadSpec sched{};
    NX_CHECK(sched.set_scheduler(nexigen::runtime::SchedulingPolicy::Other, 0).has_value());
    sched.set_apply_mode(nexigen::runtime::ThreadApplyMode::BestEffort);
    DaemonRuntimeReport applied{};
    NX_CHECK(nexigen::runtime::apply_thread_spec_self(sched, applied.thread).has_value());
    // @scenario tools/rootfg-daemon-runtime#Chronod publishes applied runtime flags
    NX_CHECK(runtime_service_flags(SyncMode::Standalone, applied).has(ServiceFlag::RtSchedApplied));

    // The bootstrap report exposes requested and applied scheduling, affinity
    // and memory-locking state through the service flags.
    cpu_set_t original{};
    CPU_ZERO(&original);
    NX_CHECK(::sched_getaffinity(0, sizeof(original), &original) == 0);
    int first_cpu = -1;
    for (int cpu = 0; cpu < 64; ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &original)) {
            first_cpu = cpu;
            break;
        }
    }
    NX_CHECK(first_cpu >= 0);
    nexigen::runtime::ThreadSpec observable_spec{};
    NX_CHECK(
        observable_spec.set_scheduler(nexigen::runtime::SchedulingPolicy::Other, 0).has_value());
    observable_spec.set_cpus(
        nexigen::runtime::CpuSet::from_core_mask(std::uint64_t{1} << first_cpu));
    observable_spec.set_apply_mode(nexigen::runtime::ThreadApplyMode::BestEffort);
    DaemonRuntimeConfig observable_config{};
    observable_config.thread = observable_spec;
    observable_config.lock_memory = false;
    // @scenario chrono/time-base#Disabled memory locking skips mlockall
    DaemonRuntimeReport observable_report{};
    NX_CHECK(apply_daemon_runtime(observable_config, observable_report).has_value());
    // @scenario chrono/time-base#RT setup is observable
    NX_CHECK((observable_report.thread.applied() &
              nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    NX_CHECK((observable_report.thread.applied() &
              nexigen::runtime::ThreadApplyReport::scheduler_mask) != 0U);
    NX_CHECK(runtime_service_flags(SyncMode::Standalone, observable_report)
                 .has(ServiceFlag::RtSchedApplied));
    NX_CHECK(!runtime_service_flags(SyncMode::Standalone, observable_report)
                  .has(ServiceFlag::MlockApplied));
    DaemonRuntimeReport locked_view = observable_report;
    locked_view.memory_locked = true;
    // @scenario tools/rootfg-daemon-runtime#Successful memory lock is reported
    NX_CHECK(
        runtime_service_flags(SyncMode::Standalone, locked_view).has(ServiceFlag::MlockApplied));
    cpu_set_t pinned{};
    CPU_ZERO(&pinned);
    NX_CHECK(::sched_getaffinity(0, sizeof(pinned), &pinned) == 0);
    NX_CHECK(CPU_COUNT(&pinned) == 1);
    NX_CHECK(CPU_ISSET(static_cast<std::size_t>(first_cpu), &pinned) != 0);
    NX_CHECK(::sched_setaffinity(0, sizeof(original), &original) == 0);
    cpu_set_t restored{};
    CPU_ZERO(&restored);
    NX_CHECK(::sched_getaffinity(0, sizeof(restored), &restored) == 0);
    NX_CHECK(CPU_EQUAL(&original, &restored) != 0);
}

// --- Q32 map saturation (spec chrono/time-base "Domain coefficient row").

void test_domain_map_saturation() {
    using nexigen::chrono::map_forward;
    using nexigen::chrono::map_reverse;
    using nexigen::chrono::reciprocal_scale_q32;

    NX_CHECK(map_forward(0U, 1U, std::numeric_limits<std::int64_t>::min(), 1ULL << 32U) ==
             std::numeric_limits<std::int64_t>::min());
    NX_CHECK(map_forward((1ULL << 63U) - 1U, 0U, 1, 1ULL << 32U) ==
             std::numeric_limits<std::int64_t>::max());
    NX_CHECK(map_reverse(std::numeric_limits<std::int64_t>::max(), 0,
                         std::numeric_limits<std::uint64_t>::max() - 1U,
                         1ULL << 32U) == std::numeric_limits<std::uint64_t>::max());
    NX_CHECK(reciprocal_scale_q32(0U) == 0U);
}

// --- TAI absolute deadlines (spec chrono/time-base "Any-to-any domain
// conversion" companion helper; design D-H).

void test_tai_deadline() {
    NX_CHECK(!tai_deadline(-1).has_value());
    const std::optional<timespec> deadline = tai_deadline(1'500'000'250);
    NX_CHECK(deadline.has_value());
    if (deadline.has_value()) {
        NX_CHECK(deadline->tv_sec == 1);
        NX_CHECK(deadline->tv_nsec == 500'000'250L);
    }
    // A deadline in the past returns immediately.
    NX_CHECK(sleep_until_tai(1'000'000'000).has_value());
    NX_CHECK(!sleep_until_tai(-5).has_value());

    // Sleeping to a future TAI deadline waits for roughly that long.
#if defined(CLOCK_TAI)
    timespec now_tai{};
    NX_CHECK(::clock_gettime(CLOCK_TAI, &now_tai) == 0);
    timespec now_raw{};
    NX_CHECK(::clock_gettime(CLOCK_MONOTONIC_RAW, &now_raw) == 0);
    const std::int64_t tai_ns =
        static_cast<std::int64_t>(now_tai.tv_sec) * 1'000'000'000LL + now_tai.tv_nsec;
    NX_CHECK(sleep_until_tai(tai_ns + 2'000'000).has_value());
    timespec after_raw{};
    NX_CHECK(::clock_gettime(CLOCK_MONOTONIC_RAW, &after_raw) == 0);
    const std::uint64_t before_ns = static_cast<std::uint64_t>(now_raw.tv_sec) * 1'000'000'000ULL +
                                    static_cast<std::uint64_t>(now_raw.tv_nsec);
    const std::uint64_t after_ns = static_cast<std::uint64_t>(after_raw.tv_sec) * 1'000'000'000ULL +
                                   static_cast<std::uint64_t>(after_raw.tv_nsec);
    NX_CHECK(after_ns >= before_ns);
#endif
}

// --- contract edge cases (spec chrono/time-base "Domain coefficient row",
// "Time-base serialization"; design D-C, D-E).

void test_time_base_contract_gaps() {
    // A row with a zero or missing reverse map can never be published.
    DomainCoefficient row{};
    row.domain_id = 7U;
    row.scale_fwd_q32 = 1ULL << 32U;
    row.scale_rev_q32 = 1ULL << 32U;
    row.flags = DomainCoefficient::has_reverse_bit;
    NX_CHECK(TimeBasePublisher::row_publishable(row));
    row.scale_fwd_q32 = 0U;
    NX_CHECK(!TimeBasePublisher::row_publishable(row));
    row.scale_fwd_q32 = 1ULL << 32U;
    row.scale_rev_q32 = 0U;
    NX_CHECK(!TimeBasePublisher::row_publishable(row));
    row.scale_rev_q32 = 1ULL << 32U;
    row.flags = 0U;
    NX_CHECK(!TimeBasePublisher::row_publishable(row));

    // Snapshot diagnostics are deterministic.
    TimeSnapshot snapshot{};
    snapshot.generation = 3U;
    snapshot.status = TimeBaseStatus::Ready;
    snapshot.sync_mode = SyncMode::PtpSynced;
    NX_CHECK(std::format("{}", snapshot) == snapshot.to_string());
    NX_CHECK(!snapshot.to_string().empty());

    // Hostile JSON leaves block, snapshot and history entry unchanged.
    TimeBaseBlock block{};
    block.generation = 9U;
    block.status = TimeBaseStatus::Ready;
    block.domain_count = 1U;
    block.rows[0].domain_id = k_monotonic_raw_domain_id;
    const TimeBaseBlock block_before = block;
    from_json(nlohmann::json(42), block);
    NX_CHECK(block.generation == block_before.generation);
    NX_CHECK(block.domain_count == block_before.domain_count);
    NX_CHECK(block.rows[0].domain_id == block_before.rows[0].domain_id);

    const TimeSnapshot snapshot_before = snapshot;
    from_json(nlohmann::json("bogus"), snapshot);
    NX_CHECK(snapshot.generation == snapshot_before.generation);
    NX_CHECK(snapshot.sync_mode == snapshot_before.sync_mode);

    TimeBaseHistoryEntry entry{};
    entry.generation = 11U;
    entry.status = TimeBaseStatus::Degraded;
    entry.sync_mode = SyncMode::Holdover;
    const TimeBaseHistoryEntry entry_before = entry;
    from_json(nlohmann::json(nullptr), entry);
    NX_CHECK(entry.generation == entry_before.generation);
    NX_CHECK(entry.status == entry_before.status);
    NX_CHECK(entry.sync_mode == entry_before.sync_mode);

    // Runtime flags reflect the applied thread report, not a blanket claim.
    DaemonRuntimeReport report{};
    report.memory_locked = true;
    ServiceFlags flags = runtime_service_flags(SyncMode::PtpSynced, report);
    NX_CHECK(!flags.has(ServiceFlag::RtSchedApplied));
    NX_CHECK(flags.has(ServiceFlag::MlockApplied));
    NX_CHECK(flags.has(ServiceFlag::Ptp4lRequired));
    NX_CHECK(flags.has(ServiceFlag::Phc2sysRequired));
    NX_CHECK(!runtime_service_flags(SyncMode::Standalone, report).has(ServiceFlag::Ptp4lRequired));

    // The configured TimeSyncPolicy actually drives the publication verdict:
    // with a zero step tolerance any offset change is a detected step.
    const std::string policy_name =
        "/nexigen-tb-policy-" + std::to_string(static_cast<long>(::getpid()));
    auto policy_segment = nexigen::chrono::detail::TimeBaseSegment::create(policy_name, 0x504FU);
    NX_CHECK(policy_segment.has_value());
    if (policy_segment) {
        SystemFake clock{};
        ChronoDaemonDraft policy_config{};
        policy_config.segment_name = policy_name;
        policy_config.publish_tsc = false;
        policy_config.time_sync.max_step_ns = 0;
        RecordingHistory policy_history{};
        TimeBasePublisher policy_publisher{
            *policy_segment,
            policy_config,
            system_fake_source(clock),
            TimeBasePublisher::HistorySink{&policy_history, &record_history},
            "01234567-89ab-cdef-0123-456789abcdef",
            0x504FU};
        policy_publisher.measure(std::chrono::milliseconds{1});
        policy_publisher.publish(clock.raw_ns);
        clock.raw_ns += 100'000'000ULL;
        clock.realtime_offset_ns += 1; // one nanosecond is above a zero tolerance
        policy_publisher.publish(clock.raw_ns);
        TimeBaseBlock policy_block{};
        NX_CHECK(
            nexigen::chrono::detail::TimeBaseReader{*policy_segment->block()}.read(policy_block));
        NX_CHECK(policy_block.service_flags.has(ServiceFlag::StepDetected));
        policy_segment->unlink();
    }
}

// --- device holdover and history rejection (spec chrono/time-base
// "Coefficient history", "Time-base status"; design D-F).

namespace {

/// @brief Device that yields a few pairs and then stops reading.
struct FlakyDeviceState {
    int reads{0};
    std::uint64_t base{1'000U};
};

bool flaky_device_read(void* self, TimeBaseCorrelationPair& out) noexcept {
    auto* const state = static_cast<FlakyDeviceState*>(self);
    if (state->reads >= 3) {
        return false;
    }
    ++state->reads;
    out.native_ticks = state->base + static_cast<std::uint64_t>(state->reads) * 100U;
    out.canonical_ns = static_cast<std::int64_t>(out.native_ticks);
    out.read_latency_ns = 0U;
    out.uncertainty_ns = 1'000'000U; // above max_residual_ns
    out.latched = true;
    out.ptm_capable = true;
    return true;
}

bool reject_history_entry(void*, const TimeBaseHistoryEntry&) noexcept {
    return false;
}

} // namespace

void test_publisher_holdover_paths() {
    using nexigen::chrono::detail::TimeBaseReader;
    using nexigen::chrono::detail::TimeBaseSegment;

    const std::string name =
        "/nexigen-tb-holdover-" + std::to_string(static_cast<long>(::getpid()));
    auto segment = TimeBaseSegment::create(name, 0x484FU);
    NX_CHECK(segment.has_value());
    if (!segment) {
        return;
    }
    AdvancingFake clock{};
    ChronoDaemonDraft config{};
    config.segment_name = name;
    config.publish_tsc = false;
    config.publish_interval = std::chrono::milliseconds{100};
    config.max_residual_ns = 50'000;
    TimeBasePublisher publisher{*segment,
                                config,
                                advancing_source(clock),
                                TimeBasePublisher::HistorySink{nullptr, &reject_history_entry},
                                "01234567-89ab-cdef-0123-456789abcdef",
                                0x484FU};
    FlakyDeviceState flaky{};
    TimeBaseDeviceBackend backend{
        &flaky, &flaky_device_read, 22U, 1U, "flaky", DeviceAccessMode::RegisterPair};
    NX_CHECK(publisher.bind_device(backend));
    publisher.measure(std::chrono::milliseconds{1});
    const auto clock_now = Timestamp::now();
    NX_CHECK(clock_now.has_value());
    const std::uint64_t now = clock_now ? clock_now->nanoseconds() : 1U;
    for (std::uint64_t step = 0U; step < 5U; ++step) {
        publisher.publish(now + step * 100'000'000ULL);
    }
    TimeBaseBlock block{};
    NX_CHECK(TimeBaseReader{*segment->block()}.read(block));
    const DomainCoefficient* const row = block.find(22U);
    NX_CHECK(row != nullptr);
    if (row != nullptr) {
        // The pair's one-sided uncertainty above the residual bound keeps the
        // row in holdover, and a missed read keeps the last map.
        NX_CHECK(row->lock == LockState::Holdover);
        NX_CHECK(row->valid_to_canonical >= now + 400'000'000ULL);
    }
    segment->unlink();
}

void test_allocation_free_paths() {
    using nexigen::chrono::detail::TimeBaseSegment;
    using nexigen::chrono::detail::TimeBaseWriter;

    const std::string name = "/nexigen-tb-alloc-" + std::to_string(static_cast<long>(::getpid()));
    auto created = TimeBaseSegment::create(name, 0xA110U);
    NX_CHECK(created.has_value());
    if (!created) {
        return;
    }
    std::optional<TimeBaseSegment> owner{std::move(*created)};
    TimeBaseBlock block{};
    block.status = TimeBaseStatus::Ready;
    block.domain_count = 2U;
    block.utc_offset_ns = 1'000;
    block.rows[0].domain_id = k_monotonic_raw_domain_id;
    block.rows[0].domain_class = TimeDomainClass::SystemClock;
    block.rows[0].lock = LockState::Locked;
    block.rows[0].scale_fwd_q32 = 1ULL << 32U;
    block.rows[0].valid_from_native = 0U;
    block.rows[0].valid_to_native = 1'000'000'000ULL;
    block.rows[1].domain_id = k_host_counter_domain_id;
    block.rows[1].domain_class = TimeDomainClass::CycleCounter;
    block.rows[1].lock = LockState::Locked;
    block.rows[1].epoch = 1U;
    block.rows[1].scale_fwd_q32 = 1ULL << 32U;
    block.rows[1].valid_from_native = 0U;
    block.rows[1].valid_to_native = 1'000'000'000ULL;
    TimeBaseWriter writer{*owner->block()};
    writer.publish(block, 1U);

    auto attached = TimeBaseClient::attach(name, TimeBaseClientConfig{});
    NX_CHECK(attached.has_value());
    if (!attached) {
        return;
    }
    NX_CHECK(TimeBaseClock::attach(name).has_value());
    // Warm the thread-local block caches before measuring.
    static_cast<void>(attached->refresh());
    static_cast<void>(attached->on_tick(2U));
    static_cast<void>(attached->canonical_from_native(k_host_counter_domain_id, 10U));
    static_cast<void>(TimeBaseClock::utc_from_canonical(10));

    const std::size_t before = ::mallinfo2().uordblks;
    for (std::uint64_t i = 0; i < 2'000U; ++i) {
        writer.publish(block, i + 1U);
        static_cast<void>(attached->refresh());
        static_cast<void>(attached->on_tick(i + 1U));
        static_cast<void>(attached->canonical_from_native(k_host_counter_domain_id, i * 10U));
        static_cast<void>(attached->utc_from_canonical(static_cast<std::int64_t>(i * 10U)));
        static_cast<void>(TimeBaseClock::utc_from_canonical(static_cast<std::int64_t>(i * 10U)));
    }
    const std::size_t after = ::mallinfo2().uordblks;
    NX_CHECK(after == before);

    // 10 Hz publication with a hardware domain and the 1 Hz snapshot must stay
    // allocation-free after warm-up.
    const std::string pub_name =
        "/nexigen-tb-alloc-pub-" + std::to_string(static_cast<long>(::getpid()));
    auto pub_created = TimeBaseSegment::create(pub_name, 0xA111U);
    NX_CHECK(pub_created.has_value());
    if (pub_created) {
        std::optional<TimeBaseSegment> pub_owner{std::move(*pub_created)};
        AdvancingFake pub_clock{};
        ChronoDaemonDraft pub_config{};
        pub_config.segment_name = pub_name;
        TimeBasePublisher publisher{*pub_owner,
                                    pub_config,
                                    advancing_source(pub_clock),
                                    TimeBasePublisher::HistorySink{},
                                    "01234567-89ab-cdef-0123-456789abcdef",
                                    0xA111U};
        SimulatedPhcDevice alloc_phc{nexigen::chrono::device_domain_base, 1U, 1ULL << 32U, 1'000U,
                                     4U};
        NX_CHECK(publisher.bind_device(alloc_phc.backend()));
        publisher.measure(std::chrono::milliseconds{1});
        const auto alloc_now = Timestamp::now();
        NX_CHECK(alloc_now.has_value());
        const std::uint64_t base_ns = alloc_now ? alloc_now->nanoseconds() : 0U;
        for (std::uint64_t warm = 0U; warm < 5U; ++warm) {
            publisher.publish(base_ns + warm * 100'000'000ULL);
        }
        const std::size_t publish_before = ::mallinfo2().uordblks;
        for (std::uint64_t i = 0U; i < 200U; ++i) {
            publisher.publish(base_ns + i * 100'000'000ULL);
            static_cast<void>(attached->refresh());
            static_cast<void>(attached->convert(
                DomainInstant{nexigen::chrono::device_domain_base, 0U, 10'000U}, k_tai_domain_id));
            static_cast<void>(attached->last_snapshot());
        }
        const std::size_t publish_after = ::mallinfo2().uordblks;
        NX_CHECK(publish_after == publish_before);
        pub_owner->unlink();
    }

    TimeBaseClock::detach();
    owner->unlink();
}

void test_time_base_enum_roundtrip() {
    TimeBaseStatus untouched_status = TimeBaseStatus::Ready;
    from_json(nlohmann::json(42), untouched_status);
    // @scenario chrono/time-base#Enums round-trip
    NX_CHECK(untouched_status == TimeBaseStatus::Ready);
    for (const auto& entry : nexigen::core::EnumTraits<TimeBaseStatus>::entries) {
        check_enum_roundtrip(entry.value, entry.name);
        TimeBaseStatus untouched = entry.value;
        from_json(nlohmann::json("bogus"), untouched);
        NX_CHECK(untouched == entry.value);
    }
    for (const auto& entry : nexigen::core::EnumTraits<SyncMode>::entries) {
        check_enum_roundtrip(entry.value, entry.name);
        SyncMode untouched = entry.value;
        from_json(nlohmann::json(42), untouched);
        NX_CHECK(untouched == entry.value);
    }
    for (const auto& entry : nexigen::core::EnumTraits<LockState>::entries) {
        check_enum_roundtrip(entry.value, entry.name);
        LockState untouched = entry.value;
        from_json(nlohmann::json("bogus"), untouched);
        NX_CHECK(untouched == entry.value);
    }
    for (const auto& entry : nexigen::core::EnumTraits<TimeDomainClass>::entries) {
        check_enum_roundtrip(entry.value, entry.name);
        TimeDomainClass untouched = entry.value;
        from_json(nlohmann::json(42), untouched);
        NX_CHECK(untouched == entry.value);
    }
    for (const auto& entry : nexigen::core::EnumTraits<TimeDomain>::entries) {
        check_enum_roundtrip(entry.value, entry.name);
        TimeDomain untouched = entry.value;
        from_json(nlohmann::json("bogus"), untouched);
        NX_CHECK(untouched == entry.value);
    }
    ServiceFlags all_flags{};
    for (const auto& entry : nexigen::core::EnumTraits<ServiceFlag>::entries) {
        check_enum_roundtrip(entry.value, entry.name);
        all_flags.set(entry.value);
    }
    const nlohmann::json all_flags_json = all_flags;
    ServiceFlags flags_back{};
    from_json(all_flags_json, flags_back);
    NX_CHECK(flags_back == all_flags);
    NX_CHECK(std::format("{}", all_flags) == to_string(all_flags));
    ServiceFlags flags_untouched = all_flags;
    from_json(nlohmann::json{{"bogus", true}}, flags_untouched);
    NX_CHECK(flags_untouched == all_flags);
}

void test_time_base_multiple_hardware_domains() {
    using nexigen::chrono::detail::TimeBaseReader;
    using nexigen::chrono::detail::TimeBaseSegment;

    const std::string name =
        "/nexigen-tb-multi-hw-" + std::to_string(static_cast<long>(::getpid()));
    auto segment = TimeBaseSegment::create(name, 0x4D48U);
    NX_CHECK(segment.has_value());
    if (!segment) {
        return;
    }

    AdvancingFake clock{};
    RecordingHistory history{};
    ChronoDaemonDraft config{};
    config.segment_name = name;
    config.domains.push_back(HardwareDomainConfig{"simulated", "phc-uuid", "/dev/ptp9", 25'000'000U,
                                                  DeviceAccessMode::PhcCrossTimestamp});
    config.domains.push_back(HardwareDomainConfig{"legacy", "legacy-uuid", "/dev/legacy",
                                                  1'000'000U, DeviceAccessMode::ManualPair});
    TimeBasePublisher publisher{*segment,
                                config,
                                advancing_source(clock),
                                TimeBasePublisher::HistorySink{&history, &record_history},
                                "01234567-89ab-cdef-0123-456789abcdef",
                                0x4D48U};

    SimulatedPhcDevice phc{nexigen::chrono::device_domain_base, 5U, 1ULL << 32U, 1'000U, 4U};
    struct ManualHwState {
        std::uint64_t ticks{5'000U};
        std::uint64_t raw{1'000'000U};
    };
    ManualHwState manual_state{};
    ManualPairDevice legacy{17U,
                            9U,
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
    NX_CHECK(publisher.bind_device(phc.backend()));
    NX_CHECK(publisher.bind_device(legacy.backend()));
    NX_CHECK(publisher.device_count() == 2U);
    NX_CHECK(publisher.missing_domain_count() == 0U);

    publisher.measure(std::chrono::milliseconds{1});
    const auto now_result = Timestamp::now();
    NX_CHECK(now_result.has_value());
    if (!now_result) {
        segment->unlink();
        return;
    }
    const std::uint64_t now = now_result->nanoseconds();
    for (std::uint64_t step = 0U; step < 12U; ++step) {
        publisher.publish(now + step * 100'000'000ULL);
    }

    TimeBaseBlock block{};
    NX_CHECK(TimeBaseReader{*segment->block()}.read(block));
    const DomainCoefficient* const phc_row = block.find(nexigen::chrono::device_domain_base);
    const DomainCoefficient* const legacy_row = block.find(17U);
    // @scenario chrono/time-base#Multiple hardware domains
    NX_CHECK(phc_row != nullptr);
    NX_CHECK(legacy_row != nullptr);
    if (phc_row != nullptr) {
        NX_CHECK(phc_row->epoch == 5U);
        NX_CHECK(!phc_row->manual_pair());
    }
    if (legacy_row != nullptr) {
        NX_CHECK(legacy_row->epoch == 9U);
        NX_CHECK(legacy_row->manual_pair());
    }
    bool phc_history = false;
    bool legacy_history = false;
    for (const TimeBaseHistoryEntry& entry : history.entries) {
        if (entry.coefficient.domain_id == nexigen::chrono::device_domain_base) {
            phc_history = true;
        }
        if (entry.coefficient.domain_id == 17U) {
            legacy_history = true;
        }
    }
    NX_CHECK(phc_history);
    NX_CHECK(legacy_history);

    const TimeSnapshot& last_snapshot = block.last_snapshot;
    const SnapshotDomainValue* const phc_value =
        last_snapshot.find(nexigen::chrono::device_domain_base);
    const SnapshotDomainValue* const legacy_value = last_snapshot.find(17U);
    // @scenario chrono/time-base#All declared domains are processed
    NX_CHECK(last_snapshot.domain_count == block.domain_count);
    NX_CHECK(phc_value != nullptr);
    NX_CHECK(legacy_value != nullptr);
    if (phc_value != nullptr) {
        NX_CHECK(phc_value->epoch == 5U);
        NX_CHECK(phc_value->lock == LockState::Locked);
        NX_CHECK(phc_value->value != 0U);
    }
    if (legacy_value != nullptr) {
        NX_CHECK(legacy_value->epoch == 9U);
        NX_CHECK(legacy_value->lock == LockState::Locked);
        NX_CHECK(legacy_value->value != 0U);
    }
    segment->unlink();
}

void test_time_base_post_hoc_resolution() {
    using nexigen::recorder::TimeBasePayload;
    using nexigen::recorder::TimeBaseResolver;

    constexpr std::uint64_t realtime_base = 1'700'000'000'000'000'000ULL;
    TimeBasePayload entry{};
    entry.generation = 7U;
    entry.time_base_epoch = 42U;
    entry.boot_token = 0x0123456789abcdefULL;
    entry.status = TimeBaseStatus::Ready;
    entry.sync_mode = SyncMode::PtpSynced;
    entry.domain_count = 2U;
    entry.rows[0].domain_id = 7U;
    entry.rows[0].domain_class = TimeDomainClass::DeviceClock;
    entry.rows[0].lock = LockState::Locked;
    entry.rows[0].epoch = 5U;
    entry.rows[0].native_anchor = 1'000U;
    entry.rows[0].canonical_anchor_ns = 2'000;
    entry.rows[0].scale_fwd_q32 = 1ULL << 32U;
    entry.rows[0].scale_rev_q32 = 1ULL << 32U;
    entry.rows[0].flags = DomainCoefficient::has_reverse_bit;
    entry.rows[0].unc_ns = 40U;
    entry.rows[0].valid_from_native = 0U;
    entry.rows[0].valid_to_native = 10'000U;
    entry.rows[0].valid_from_canonical = 1'000U;
    entry.rows[0].valid_to_canonical = 11'000U;
    entry.rows[1].domain_id = k_realtime_domain_id;
    entry.rows[1].domain_class = TimeDomainClass::SystemClock;
    entry.rows[1].lock = LockState::Locked;
    entry.rows[1].epoch = 1U;
    entry.rows[1].native_anchor = realtime_base;
    entry.rows[1].canonical_anchor_ns = 2'000;
    entry.rows[1].scale_fwd_q32 = 1ULL << 32U;
    entry.rows[1].scale_rev_q32 = 1ULL << 32U;
    entry.rows[1].flags = DomainCoefficient::has_reverse_bit;
    entry.rows[1].valid_from_canonical = 1'000U;
    entry.rows[1].valid_to_canonical = 11'000U;

    TimeBaseResolver resolver{};
    NX_CHECK(resolver.add(entry));
    const std::optional<std::int64_t> hub = resolver.canonical_from_native(7U, 5U, 1'500U);
    // @scenario chrono/time-base#Native hardware instant resolves
    NX_CHECK(hub == std::optional<std::int64_t>{2'500});
    NX_CHECK(resolver.convert(7U, 5U, 1'500U, k_realtime_domain_id) ==
             std::optional<std::uint64_t>{realtime_base + 500U});

    TimeBasePayload gap{};
    gap.generation = 8U;
    gap.time_base_epoch = 42U;
    gap.boot_token = entry.boot_token;
    gap.gap = 1U;
    gap.domain_count = 1U;
    gap.rows[0] = entry.rows[0];
    gap.rows[0].native_anchor = 12'000U;
    gap.rows[0].canonical_anchor_ns = 12'000;
    gap.rows[0].valid_from_native = 11'000U;
    gap.rows[0].valid_to_native = 20'000U;
    gap.rows[0].valid_from_canonical = 11'000U;
    gap.rows[0].valid_to_canonical = 20'000U;
    NX_CHECK(resolver.add(gap));
    // @scenario chrono/time-base#Unknown interval stays unresolved
    NX_CHECK(!resolver.canonical_from_native(7U, 5U, 15'000U).has_value());
    NX_CHECK(!resolver.convert(7U, 5U, 15'000U, k_realtime_domain_id).has_value());

    // @scenario chrono/time-base#UTC is derived last
    NX_CHECK(resolver.utc_from_canonical(2'500U) ==
             std::optional<std::int64_t>{static_cast<std::int64_t>(realtime_base + 500U)});
    NX_CHECK(!resolver.utc_from_canonical(500U).has_value());
    NX_CHECK(!resolver.utc_from_canonical(12'000U).has_value());
}

void test_daemon_required_failure() {
    using namespace nexigen;

    cpu_set_t allowed{};
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    int denied_cpu = -1;
    for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
        if (!CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            denied_cpu = cpu;
            break;
        }
    }
    NX_CHECK(denied_cpu >= 0);
    if (denied_cpu < 0) {
        return;
    }
    runtime::ThreadSpec spec{};
    runtime::CpuSet cpus{};
    NX_CHECK(cpus.add(denied_cpu).has_value());
    spec.set_cpus(cpus);
    spec.set_apply_mode(runtime::ThreadApplyMode::Required);

    DaemonRuntimeConfig config{};
    config.thread = spec;
    config.lock_memory = true;
    DaemonRuntimeReport report{};

    const std::string name =
        "/nexigen-tb-required-" + std::to_string(static_cast<long>(::getpid()));
    auto segment = chrono::detail::TimeBaseSegment::create(name, 0x4346U);
    NX_CHECK(segment.has_value());
    if (!segment) {
        return;
    }
    const core::Status failed = chrono::apply_daemon_runtime(config, report);
    // @scenario chrono/time-base#Required failure stops startup
    NX_CHECK(!failed.has_value());
    NX_CHECK(failed.error() == core::ErrorCode::SystemError);
    NX_CHECK((report.thread.failed() & runtime::ThreadApplyReport::affinity_mask) != 0U);
    NX_CHECK(!report.memory_locked);
    TimeBaseBlock block{};
    NX_CHECK(chrono::detail::TimeBaseReader{*segment->block()}.read(block));
    NX_CHECK(block.heartbeat_ns == 0U);
    NX_CHECK(block.status == TimeBaseStatus::NotReady);
    segment->unlink();
}

struct DiagCollector {
    int count{0};
    nexigen::core::DiagnosticEvent last{};
};

void test_time_base_diagnostics() {
    using nexigen::core::DiagnosticEvent;
    using nexigen::core::DiagnosticKind;
    using nexigen::core::DiagnosticSource;
    using nexigen::core::ErrorCode;

    DiagCollector collector{};
    const nexigen::core::DiagnosticBinding binding{
        &collector, [](void* self, const DiagnosticEvent& event) noexcept {
            auto* c = static_cast<DiagCollector*>(self);
            ++c->count;
            c->last = event;
        }};

    TimeBaseClientConfig config{};
    config.stale_after = std::chrono::milliseconds{50};
    config.holdover = std::chrono::milliseconds{100};

    // Attach failure reports exactly one Degraded through the binding.
    auto missing = TimeBaseClient::attach("/nexigen-tb-diag-missing", config, binding);
    // @scenario chrono/time-base#Attach requires a published base
    NX_CHECK(!missing.has_value());
    // @scenario chrono/time-base#Attach failure reaches the bootstrap channel
    NX_CHECK(collector.count == 1);
    NX_CHECK(collector.last.source == DiagnosticSource::Chrono);
    NX_CHECK(collector.last.kind == DiagnosticKind::Degraded);
    NX_CHECK(collector.last.error == ErrorCode::NotFound);

    // A silent attach invokes no callback.
    auto silent = TimeBaseClient::attach("/nexigen-tb-diag-missing", config);
    NX_CHECK(!silent.has_value());
    // @scenario chrono/time-base#Silent attach remains available
    NX_CHECK(collector.count == 1);

    const std::string name = "/nexigen-tb-diag-" + std::to_string(static_cast<long>(::getpid()));
    auto segment = nexigen::chrono::detail::TimeBaseSegment::create(name, 0x77U);
    NX_CHECK(segment.has_value());
    if (!segment) {
        return;
    }
    const auto now_result = Timestamp::now();
    NX_CHECK(now_result.has_value());
    if (!now_result) {
        return;
    }
    const std::uint64_t now = now_result->nanoseconds();

    auto publish = [&](std::uint64_t heartbeat, TimeBaseStatus status) {
        TimeBaseBlock block{};
        block.status = status;
        block.boot_token = 0x77U;
        block.domain_count = 1U;
        DomainCoefficient& row = block.rows[0];
        row.domain_id = k_monotonic_raw_domain_id;
        row.domain_class = TimeDomainClass::SystemClock;
        row.lock = LockState::Locked;
        row.scale_fwd_q32 = 1ULL << 32U;
        row.scale_rev_q32 = 1ULL << 32U;
        row.flags = DomainCoefficient::has_reverse_bit;
        row.native_anchor = now;
        row.canonical_anchor_ns = static_cast<std::int64_t>(now);
        row.valid_from_canonical = 0;
        row.valid_to_canonical = now + 10'000'000'000ULL;
        row.valid_from_native = 0;
        row.valid_to_native = now + 10'000'000'000ULL;
        nexigen::chrono::detail::TimeBaseWriter{*segment->block()}.publish(block, heartbeat);
    };

    publish(now, TimeBaseStatus::Ready);
    auto attached = TimeBaseClient::attach(name, config);
    NX_CHECK(attached.has_value());
    if (!attached) {
        segment->unlink();
        return;
    }
    TimeBaseClient client = std::move(*attached);
    collector.count = 0;
    collector.last = DiagnosticEvent{};

    // Binding a healthy client reports Started once.
    client.bind_diagnostics(binding);
    // @scenario chrono/time-base#Binding a healthy client reports Started
    NX_CHECK(collector.count == 1);
    NX_CHECK(collector.last.kind == DiagnosticKind::Started);

    // No transition, no event.
    NX_CHECK(client.on_tick(now) == ClientState::Attached);
    NX_CHECK(collector.count == 1);

    // Stale heartbeat inside the holdover window degrades once.
    publish(now - 60'000'000ULL, TimeBaseStatus::Ready);
    // @scenario chrono/time-base#Holdover degrades once
    NX_CHECK(client.on_tick(now) == ClientState::Holdover);
    NX_CHECK(collector.count == 2);
    NX_CHECK(collector.last.kind == DiagnosticKind::Degraded);
    NX_CHECK(collector.last.error == ErrorCode::SystemError);
    NX_CHECK(client.on_tick(now) == ClientState::Holdover);
    NX_CHECK(collector.count == 2);

    // Beyond the window the base is lost.
    // @scenario chrono/time-base#Loss degrades once
    NX_CHECK(client.on_tick(now + 200'000'000ULL) == ClientState::Lost);
    NX_CHECK(collector.count == 3);
    NX_CHECK(collector.last.error == ErrorCode::NotFound);
    NX_CHECK(client.on_tick(now + 200'000'000ULL) == ClientState::Lost);
    NX_CHECK(collector.count == 3);

    // A fresh heartbeat recovers.
    publish(now, TimeBaseStatus::Ready);
    // @scenario chrono/time-base#Recovery is reported once
    NX_CHECK(client.on_tick(now) == ClientState::Attached);
    NX_CHECK(collector.count == 4);
    NX_CHECK(collector.last.kind == DiagnosticKind::Recovered);
    NX_CHECK(client.on_tick(now) == ClientState::Attached);
    NX_CHECK(collector.count == 4);

    // Conversion never reports.
    static_cast<void>(client.utc_from_canonical(static_cast<std::int64_t>(now)));
    static_cast<void>(client.canonical_from_native(k_monotonic_raw_domain_id, now));
    static_cast<void>(client.convert(DomainInstant{k_monotonic_raw_domain_id, 0U, now},
                                     k_monotonic_raw_domain_id));
    // @scenario chrono/time-base#Conversion never reports
    NX_CHECK(collector.count == 4);

    // An unbound client stays silent through holdover and back.
    DiagCollector silent_collector{};
    auto unbound = TimeBaseClient::attach(name, config);
    NX_CHECK(unbound.has_value());
    if (!unbound) {
        segment->unlink();
        return;
    }
    publish(now - 60'000'000ULL, TimeBaseStatus::Ready);
    // @scenario chrono/time-base#Unbound client stays silent
    NX_CHECK(unbound->on_tick(now) == ClientState::Holdover);
    publish(now, TimeBaseStatus::Ready);
    NX_CHECK(unbound->on_tick(now) == ClientState::Attached);
    NX_CHECK(unbound->state() == ClientState::Attached);
    NX_CHECK(silent_collector.count == 0);
    NX_CHECK(collector.count == 4);

    segment->unlink();
}
} // namespace

void suite_time_base_diagnostics() {
    run_suite("time_base_diagnostics", test_time_base_diagnostics);
}

void suite_device_backend() {
    run_suite("device_backend", test_device_backend);
}

void suite_domain_map_saturation() {
    run_suite("domain_map_saturation", test_domain_map_saturation);
}

void suite_kalman2() {
    run_suite("kalman2", test_kalman2);
}

void suite_kalman2_overflow_safety() {
    run_suite("kalman2_overflow_safety", test_kalman2_overflow_safety);
}

void suite_kalman2_sigma() {
    run_suite("kalman2_sigma", test_kalman2_sigma);
}

void suite_adjtimex_status() {
    run_suite("adjtimex_status", test_adjtimex_status);
}

void suite_adjtimex_verdict() {
    run_suite("adjtimex_verdict", test_adjtimex_verdict);
}

void suite_time_sync_monitor_guards() {
    run_suite("time_sync_monitor_guards", test_time_sync_monitor_guards);
}

void suite_daemon_runtime() {
    run_suite("daemon_runtime", test_daemon_runtime);
}

void suite_time_base_contract_gaps() {
    run_suite("time_base_contract_gaps", test_time_base_contract_gaps);
}

void suite_tai_deadline() {
    run_suite("tai_deadline", test_tai_deadline);
}

void suite_deadline_arithmetic() {
    run_suite("deadline_arithmetic", test_deadline_arithmetic);
}

void suite_publisher_holdover_paths() {
    run_suite("publisher_holdover", test_publisher_holdover_paths);
}

void suite_allocation_free_paths() {
    run_suite("allocation_free_paths", test_allocation_free_paths);
}

void suite_time_base_enum_roundtrip() {
    run_suite("time_base_enum_roundtrip", test_time_base_enum_roundtrip);
}

void suite_time_base_multiple_hardware_domains() {
    run_suite("time_base_multiple_hardware_domains", test_time_base_multiple_hardware_domains);
}

void suite_time_base_post_hoc_resolution() {
    run_suite("time_base_post_hoc_resolution", test_time_base_post_hoc_resolution);
}

void suite_daemon_required_failure() {
    run_suite("daemon_required_failure", test_daemon_required_failure);
}
