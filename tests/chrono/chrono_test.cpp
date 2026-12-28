// Tests nexigen::chrono — timestamp, format, domain/map, JSON and sinks group.
#include "chrono_test_support.hpp"

namespace {
alignas(16) unsigned char g_arena[4 << 20]{};
} // namespace

std::size_t g_alloc_used = 0;

[[noreturn]] void arena_exhausted() {
    std::abort();
}

void* operator new(std::size_t size) {
    const std::size_t rounded = (size + 15U) & ~static_cast<std::size_t>(15U);
    if (g_alloc_used + rounded > sizeof(g_arena)) {
        arena_exhausted();
    }
    void* p = g_arena + g_alloc_used;
    g_alloc_used += rounded;
    return p;
}

void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete(void* ptr) noexcept {
    static_cast<void>(ptr);
}
void operator delete(void* ptr, std::size_t) noexcept {
    static_cast<void>(ptr);
}
void operator delete[](void* ptr) noexcept {
    static_cast<void>(ptr);
}
void operator delete[](void* ptr, std::size_t) noexcept {
    static_cast<void>(ptr);
}

// --- Compile-time claims (relocated with the type): Timestamp shape.
// @scenario chrono/timestamp#Register-sized value
static_assert(sizeof(nexigen::chrono::Timestamp) == 8);
static_assert(std::is_trivially_copyable_v<nexigen::chrono::Timestamp>);

// A component that declares a non-default time domain (spec chrono/time-domain
// "Compile-time domain declaration"); the specialization lives at global scope
// because the primary template is a member of nexigen::chrono.
struct HostCounterComponent {};
template <>
inline constexpr nexigen::chrono::TimeDomain nexigen::chrono::time_domain<HostCounterComponent> =
    nexigen::chrono::TimeDomain::HostCounter;

namespace {

// --- timestamp suite (moved from tests/core/core_test.cpp): value shape,
// clock sourcing, arithmetic.

void test_timestamp() {
    // Construct / read-back: the raw count round-trips exactly.
    // @scenario chrono/timestamp#Wrapping a raw count
    const Timestamp t{1'234'567'890ULL};
    NX_CHECK(t.nanoseconds() == 1'234'567'890ULL);
    NX_CHECK(Timestamp{}.nanoseconds() == 0);

    // @scenario chrono/timestamp#Copy and compare of plain values
    // Copy preserves the count; comparison reflects only the count.
    const Timestamp copy = t;
    NX_CHECK(copy.nanoseconds() == t.nanoseconds());
    NX_CHECK(copy == t);

    // @scenario chrono/timestamp#Ordering for deadline checks
    // Ordering for deadline checks compares nanoseconds directly.
    NX_CHECK(Timestamp{10} < Timestamp{20});
    NX_CHECK(Timestamp{20} > Timestamp{10});
    NX_CHECK(Timestamp{10} == Timestamp{10});

    // Elapsed interval: a - b equals the stored nanosecond difference exactly.
    const Timestamp early{1000};
    const Timestamp late{1500};
    // @scenario chrono/timestamp#Elapsed interval
    NX_CHECK((late - early).nanoseconds() == late.nanoseconds() - early.nanoseconds());
    NX_CHECK((late - early).nanoseconds() == 500);

    // @scenario chrono/timestamp#Saturating backwards difference
    // Saturating delta: b > a yields 0, never a wrapped ~584-year interval.
    NX_CHECK((early - late).nanoseconds() == 0);

    // Offset arithmetic for deadlines.
    NX_CHECK((early + 500ULL).nanoseconds() == 1500);
    NX_CHECK((late - 500ULL).nanoseconds() == 1000);
    NX_CHECK((early - 999'999ULL).nanoseconds() == 0); // offset subtraction saturates too

    // now(): engaged Result on every read; successive reads never decrease.
    const Result<Timestamp> first = Timestamp::now();
    NX_CHECK(first.has_value());

    volatile std::uint64_t work = 0; // "work performed in between" (spec scenario)
    for (int i = 0; i < 10'000; ++i) {
        work += static_cast<std::uint64_t>(i);
    }
    static_cast<void>(work);

    const Result<Timestamp> second = Timestamp::now();
    NX_CHECK(second.has_value());
    if (first.has_value() && second.has_value()) {
        // @scenario chrono/timestamp#Time advances
        NX_CHECK(*second >= *first); // monotonic: never lower than the previous read
        NX_CHECK((*second - *first).nanoseconds() == second->nanoseconds() - first->nanoseconds());
    }

    // Clock discipline: a Timestamp::now() read lands within the bracketed
    // raw monotonic clock read and does not depend on the wall clock domain.
    timespec raw_before{};
    timespec raw_after{};
    NX_CHECK(::clock_gettime(CLOCK_MONOTONIC_RAW, &raw_before) == 0);
    const Result<Timestamp> disciplined = Timestamp::now();
    NX_CHECK(::clock_gettime(CLOCK_MONOTONIC_RAW, &raw_after) == 0);
    NX_CHECK(disciplined.has_value());
    if (disciplined.has_value()) {
        const std::uint64_t before_ns =
            static_cast<std::uint64_t>(raw_before.tv_sec) * 1'000'000'000ULL +
            static_cast<std::uint64_t>(raw_before.tv_nsec);
        const std::uint64_t after_ns =
            static_cast<std::uint64_t>(raw_after.tv_sec) * 1'000'000'000ULL +
            static_cast<std::uint64_t>(raw_after.tv_nsec);
        // @scenario chrono/timestamp#Clock discipline
        NX_CHECK(disciplined->nanoseconds() >= before_ns);
        NX_CHECK(disciplined->nanoseconds() <= after_ns);
    }

    // Repeated reads allocate nothing: the arena bump-counter (operator new
    // hook) must not move across 1000 now() calls. Clock failure is non-fatal:
    // every iteration returns (no abort) with the Result engaged.
    const std::size_t arena_before = g_alloc_used;
    int engaged_reads = 0;
    for (int i = 0; i < 1000; ++i) {
        const Result<Timestamp> r = Timestamp::now();
        if (r.has_value()) {
            ++engaged_reads;
        }
    }
    NX_CHECK(engaged_reads == 1000);
    // @scenario chrono/timestamp#Repeated reads allocate nothing
    NX_CHECK(g_alloc_used == arena_before);

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    core::fault_injection::set_fault_hook(chrono_fault_hook);
    g_clock_fault = true;
    g_clock_fault_for_test = true;
    const Result<Timestamp> failed = Timestamp::now();
    // @scenario chrono/timestamp#Clock failure is non-fatal
    NX_CHECK(!failed.has_value());
    NX_CHECK(failed.error() == ErrorCode::SystemError);
    g_clock_fault = false;
    g_clock_fault_for_test = false;
    core::fault_injection::set_fault_hook(nullptr);
#endif
}

// --- stamp suite (moved from tests/logging/logging_test.cpp; task 3.2 /
// logging design D6 / spec chrono/stamp-source).
void test_stamp() {
    StampSource src{};
    NX_CHECK(src.calibrate().has_value());

    // Non-decreasing per source object (spec scenario "Stamps are
    // non-decreasing per source object").
    Timestamp prev = src.sample();
    int regressions = 0;
    for (int i = 0; i < 1000; ++i) {
        const Timestamp t = src.sample();
        if (t < prev) {
            ++regressions;
        }
        prev = t;
    }
    // @scenario chrono/stamp-source#Stamps are non-decreasing per source object
    NX_CHECK(regressions == 0);

    // Duration fidelity: a 20 ms sleep must read back 20 ms ±30 %
    // (spec scenario "Stamps reflect real elapsed time").
    const Timestamp a = src.sample();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const Timestamp b = src.sample();
    const std::uint64_t delta_ns = (b - a).nanoseconds();
    // @scenario chrono/stamp-source#Stamps reflect real elapsed time
    NX_CHECK(delta_ns >= 14'000'000ULL && delta_ns <= 26'000'000ULL);
    std::printf("stamp: 20ms window measured as %.3f ms\n",
                static_cast<double>(delta_ns) / 1'000'000.0);

    // Independent sources keep independent clamps (each logger owns one).
    // @scenario chrono/stamp-source#Independent sources keep independent state
    StampSource other{};
    NX_CHECK(other.calibrate().has_value());
    NX_CHECK(other.sample() >= a); // both monotonic on the same clock domain

    // Two sources sampled interleaved keep two independent non-decreasing series.
    Timestamp src_prev = src.sample();
    Timestamp other_prev = other.sample();
    int independent_regressions = 0;
    for (int i = 0; i < 200; ++i) {
        const Timestamp src_now = src.sample();
        const Timestamp other_now = other.sample();
        if (src_now < src_prev || other_now < other_prev) {
            ++independent_regressions;
        }
        src_prev = src_now;
        other_prev = other_now;
    }
    NX_CHECK(independent_regressions == 0);

    // Steady-state sampling allocates nothing after calibration.
    const std::size_t sample_alloc_before = g_alloc_used;
    for (int i = 0; i < 200; ++i) {
        static_cast<void>(src.sample());
    }
    // @scenario chrono/stamp-source#Steady-state sampling allocates nothing
    NX_CHECK(g_alloc_used == sample_alloc_before);

    // The uncalibrated source stays on the direct-clock fallback and remains
    // non-decreasing there too.
    StampSource fallback{};
    NX_CHECK(fallback.to_string().find("calibrated=false") != std::string::npos);
    Timestamp prev_fallback = fallback.sample();
    for (int i = 0; i < 100; ++i) {
        const Timestamp t = fallback.sample();
        NX_CHECK(!(t < prev_fallback));
        prev_fallback = t;
    }

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    core::fault_injection::set_fault_hook(chrono_fault_hook);
    g_clock_fault = true;
    g_clock_fault_for_test = true;
    StampSource failed_calibration{};
    const Status calibration = failed_calibration.calibrate();
    // @scenario chrono/stamp-source#Calibration failure is reported, not fatal
    NX_CHECK(!calibration.has_value());
    NX_CHECK(calibration.error() == ErrorCode::SystemError);
    g_clock_fault = false;
    g_clock_fault_for_test = false;
    const Timestamp after_calibration = failed_calibration.sample();
    const Timestamp after_calibration_2 = failed_calibration.sample();
    NX_CHECK(!(after_calibration_2 < after_calibration));

    StampSource failed_sampling{};
    const Timestamp previous = failed_sampling.sample();
    g_clock_fault = true;
    g_clock_fault_for_test = true;
    const Timestamp held = failed_sampling.sample();
    // @scenario chrono/stamp-source#Clock read failure during sampling
    NX_CHECK(held == previous);
    g_clock_fault = false;
    g_clock_fault_for_test = false;
    core::fault_injection::set_fault_hook(nullptr);
#endif
}

void test_stamp_source_reanchor() {
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    // The fast path must not re-anchor before the window expires; the <=
    // mutant would re-anchor on the first sample.
    StampSource stable{};
    stable.set_test_state(0U, std::numeric_limits<std::uint64_t>::max(), 42U, 1ULL << 20U, 42U,
                          true);
    static_cast<void>(stable.sample());
    NX_CHECK(stable.mono_anchor_ns_for_test() == 42U);

    // Crossing the window re-anchors through CLOCK_MONOTONIC_RAW. The anchor
    // must land inside the bracketed clock read, the fast path must stay armed,
    // and the returned stamp must not regress below the new anchor.
    timespec before{};
    do {
        NX_CHECK(::clock_gettime(CLOCK_MONOTONIC_RAW, &before) == 0);
    } while (before.tv_nsec < 1'000'000);
    StampSource reanchored{};
    reanchored.set_test_state(0U, 0U, 42U, 1ULL << 20U, 42U, true);
    const Timestamp stamp = reanchored.sample();
    timespec after{};
    NX_CHECK(::clock_gettime(CLOCK_MONOTONIC_RAW, &after) == 0);
    const std::uint64_t before_ns = static_cast<std::uint64_t>(before.tv_sec) * 1'000'000'000ULL +
                                    static_cast<std::uint64_t>(before.tv_nsec);
    const std::uint64_t after_ns = static_cast<std::uint64_t>(after.tv_sec) * 1'000'000'000ULL +
                                   static_cast<std::uint64_t>(after.tv_nsec);
    const std::uint64_t anchor = reanchored.mono_anchor_ns_for_test();
    NX_CHECK(anchor >= before_ns);
    NX_CHECK(anchor <= after_ns);
    NX_CHECK(reanchored.calibrated_for_test());
    NX_CHECK(stamp.nanoseconds() >= anchor);

    // The fallback path also clamps a stale stamp to the last emitted value.
    StampSource fallback{};
    fallback.set_test_state(0U, 0U, 42U, 1ULL << 20U, std::numeric_limits<std::uint64_t>::max(),
                            false);
    NX_CHECK(fallback.sample().nanoseconds() == std::numeric_limits<std::uint64_t>::max());
#else
    std::printf("stamp_source_reanchor: fault injection disabled; skipped\n");
#endif
}

// --- utc_offset suite (spec chrono/stamp-source "UTC offset snapshot
// calibration" / "Monotonic-to-UTC conversion": public surface since the
// extract-chrono-module relocation).

// now() helper for the harness: branch on has_value(), never call .value().
[[nodiscard]] Timestamp mono_now_or_zero() noexcept {
    const Result<Timestamp> r = Timestamp::now();
    return r ? *r : Timestamp{0};
}

// Whole-process wall reading for the bracket check (libc-std only here,
// never in the library itself).
[[nodiscard]] std::int64_t system_clock_ns() noexcept {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

void test_utc_offset() {
    std::int64_t off1 = 0;
    std::int64_t off2 = 0;
    // @scenario chrono/stamp-source#Offset sampled successfully
    NX_CHECK(sample_utc_offset(off1).has_value());
    NX_CHECK(sample_utc_offset(off2).has_value());

    // Both snapshots measure (REALTIME - MONOTONIC_RAW) on the same machine:
    // back-to-back samples may differ only by NTP slew/settime drift.
    const std::int64_t drift = off2 > off1 ? off2 - off1 : off1 - off2;
    NX_CHECK(drift < 1'000'000'000LL);

    // Deterministic conversion: same inputs, same output; later monotonic
    // counts convert to later UTC (order-preserving, pure arithmetic).
    const Timestamp mono_a = mono_now_or_zero();
    const std::int64_t u1 = utc_from_mono_ns(mono_a.nanoseconds(), off1);
    const std::int64_t u2 = utc_from_mono_ns(mono_a.nanoseconds(), off1);
    // @scenario chrono/stamp-source#Deterministic conversion
    NX_CHECK(u1 == u2);
    volatile std::uint64_t spin = 0; // tiny work between stamps
    for (int i = 0; i < 1000; ++i) {
        spin += static_cast<std::uint64_t>(i);
    }
    static_cast<void>(spin);
    const Timestamp mono_b = mono_now_or_zero();
    NX_CHECK(utc_from_mono_ns(mono_b.nanoseconds(), off1) >= u1);

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    core::fault_injection::set_fault_hook(chrono_fault_hook);
    g_clock_fault = true;
    g_clock_fault_for_test = true;
    std::int64_t failed_clock_offset = 42;
    const Status failed_offset = sample_utc_offset(failed_clock_offset);
    // @scenario chrono/stamp-source#Offset sampling on a failed clock
    NX_CHECK(!failed_offset.has_value());
    NX_CHECK(failed_offset.error() == ErrorCode::SystemError);
    NX_CHECK(failed_clock_offset == 42);
    g_clock_fault = false;
    g_clock_fault_for_test = false;
    core::fault_injection::set_fault_hook(nullptr);
#endif

    // The converted stamp lands inside the wall-clock bracket taken around
    // the whole sequence: the offset's (rt, mono) pair lags its realtime read
    // by a couple of clock-read latencies, and CLOCK_REALTIME itself may slew
    // microseconds while the test runs — 1 ms bounds both effects (spec
    // "Offset sampled successfully": reproduce wall time within the two-read
    // latency).
    const std::int64_t wall_before = system_clock_ns();
    NX_CHECK(sample_utc_offset(off1).has_value());
    const Timestamp mono = mono_now_or_zero();
    const std::int64_t wall_after = system_clock_ns();
    const std::int64_t utc = utc_from_mono_ns(mono.nanoseconds(), off1);
    NX_CHECK(utc >= wall_before - 1'000'000LL && utc <= wall_after + 1'000'000LL);
    std::printf("utc_offset: offset=%lld ns, utc=%lld in [%lld, %lld]\n",
                static_cast<long long>(off1), static_cast<long long>(utc),
                static_cast<long long>(wall_before), static_cast<long long>(wall_after));
}

// --- time format suite (moved from tests/logging/logging_test.cpp; task 5.1 /
// logging design D10/D11): byte-exact fixtures for known epochs, leap day,
// pre-epoch floor division.
void test_time_format() {
    char buf[31]{};
    format_utc_iso8601_ns(1'784'850'120'321'841'133LL, buf);
    NX_CHECK(std::strcmp(buf, "2026-07-23T23:42:00.321841133Z") == 0);
    NX_CHECK(buf[30] == '\0');
    format_utc_iso8601_ns(0LL, buf);
    NX_CHECK(std::strcmp(buf, "1970-01-01T00:00:00.000000000Z") == 0);
    format_utc_iso8601_ns(1'709'164'800'000'000'000LL, buf); // leap day
    NX_CHECK(std::strcmp(buf, "2024-02-29T00:00:00.000000000Z") == 0);
    format_utc_iso8601_ns(1'704'067'199'999'999'999LL, buf); // year end
    NX_CHECK(std::strcmp(buf, "2023-12-31T23:59:59.999999999Z") == 0);
    format_utc_iso8601_ns(-1LL, buf); // pre-epoch floor division
    NX_CHECK(std::strcmp(buf, "1969-12-31T23:59:59.999999999Z") == 0);

    const CivilTime ct = civil_from_utc_ns(1'784'850'120'321'841'133LL);
    NX_CHECK(ct.year == 2026 && ct.month == 7 && ct.day == 23);
    NX_CHECK(ct.hour == 23 && ct.minute == 42 && ct.second == 0);
    NX_CHECK(ct.nanosecond == 321'841'133U);

    // Every rendered timestamp has the exact field layout (30 visible chars).
    for (const std::int64_t probe : {-1LL, 0LL, 999'999'999LL, 1'784'851'199'999'999'999LL}) {
        format_utc_iso8601_ns(probe, buf);
        NX_CHECK(std::strlen(buf) == 30);
    }

    // A negative civil year keeps its sign instead of zero-padding.
    CivilTime pre{};
    pre.year = -1;
    pre.month = 1;
    pre.day = 1;
    NX_CHECK(pre.to_string().find("-1-01-01") != std::string::npos);
}

// --- diagnostics suite (change add-serialization-and-wait-free-logging, task
// 3.2): universal to_string() const + free helper for Timestamp, StampSource,
// CivilTime. Cold-path strings land in the bump arena; member==free always.

void test_diag_strings() {
    // Timestamp: ns count rendered (sec.ns9) and exact.
    const Timestamp ts{1'000'000'001ULL};
    // @scenario chrono/timestamp#Value appears in the text
    const std::string ts_dump = ts.to_string();
    NX_CHECK(ts_dump.find("1.000000001") != std::string::npos);
    NX_CHECK(ts_dump.find("monotonic") != std::string::npos);
    // @scenario chrono/timestamp#Member and free forms agree
    NX_CHECK(to_string(ts) == ts_dump); // free == member
    NX_CHECK(Timestamp{0}.to_string().find("0.000000000") != std::string::npos);
    // A full nine-digit fraction skips the left-pad branch.
    NX_CHECK(Timestamp{123'456'789ULL}.to_string().find(".123456789") != std::string::npos);

    // StampSource: uncalibrated state is identifiable before calibrate().
    StampSource src{};
    const std::string pre = src.to_string();
    // @scenario chrono/stamp-source#Uncalibrated source is identifiable
    NX_CHECK(pre.find("calibrated=false") != std::string::npos);
    NX_CHECK(to_string(src) == pre);
    const Status calibrated = src.calibrate(); // cold sleep ~2 ms
    NX_CHECK(calibrated.has_value());
    static_cast<void>(src.sample());
    static_cast<void>(src.sample());
    const std::string post = src.to_string();
    NX_CHECK(post.find("calibrated=true") != std::string::npos);
    NX_CHECK(post.find("last_ns=") != std::string::npos);
    // @scenario chrono/stamp-source#Calibrated source reports its anchors
    NX_CHECK(post.find("mono_anchor_ns=") != std::string::npos);
    NX_CHECK(to_string(src) == post);

    // CivilTime: full field decomposition renders.
    const CivilTime ct = civil_from_utc_ns(1'784'850'120'321'841'133LL);
    const std::string ct_dump = ct.to_string();
    NX_CHECK(ct_dump.find("2026-07-23") != std::string::npos);
    NX_CHECK(ct_dump.find("23:42:00") != std::string::npos);
    NX_CHECK(ct_dump.find("321841133") != std::string::npos);
    NX_CHECK(ct_dump.find("UTC") != std::string::npos);
    NX_CHECK(to_string(ct) == ct_dump);

    std::printf("diag_strings: Timestamp/StampSource/CivilTime dumps verified\n");
}

void test_time_domain() {
    NX_CHECK(to_string(TimeDomainClass::SystemClock) == "system_clock");
    NX_CHECK(to_string(TimeDomainClass::CycleCounter) == "cycle_counter");
    NX_CHECK(to_string(TimeDomainClass::DeviceClock) == "device_clock");
    for (const TimeDomainClass value : {TimeDomainClass::SystemClock, TimeDomainClass::CycleCounter,
                                        TimeDomainClass::DeviceClock}) {
        TimeDomainClass back{};
        NX_CHECK(from_string(to_string(value), back));
        NX_CHECK(back == value);
        nlohmann::json j;
        to_json(j, value);
        TimeDomainClass decoded{};
        from_json(j, decoded);
        NX_CHECK(decoded == value);
        NX_CHECK(std::format("{}", value) == to_string(value));
    }

    NX_CHECK(to_string(TimeDomain::MonotonicRaw) == "monotonic_raw");
    NX_CHECK(to_string(TimeDomain::Monotonic) == "monotonic");
    NX_CHECK(to_string(TimeDomain::Tai) == "tai");
    NX_CHECK(to_string(TimeDomain::Realtime) == "realtime");
    NX_CHECK(to_string(TimeDomain::HostCounter) == "host_counter");
    for (const TimeDomain domain :
         {TimeDomain::MonotonicRaw, TimeDomain::Monotonic, TimeDomain::Tai, TimeDomain::Realtime,
          TimeDomain::HostCounter}) {
        TimeDomain back{};
        NX_CHECK(from_string(to_string(domain), back));
        NX_CHECK(back == domain);
        nlohmann::json j;
        to_json(j, domain);
        TimeDomain decoded{};
        from_json(j, decoded);
        NX_CHECK(decoded == domain);
        NX_CHECK(std::format("{}", domain) == to_string(domain));
    }
    TimeDomain untouched = TimeDomain::Realtime;
    NX_CHECK(!from_string("bogus", untouched));
    NX_CHECK(untouched == TimeDomain::Realtime);
    from_json(nlohmann::json{42}, untouched);
    NX_CHECK(untouched == TimeDomain::Realtime);

    NX_CHECK(time_domain<int> == TimeDomain::MonotonicRaw);
    NX_CHECK(time_domain<HostCounterComponent> == TimeDomain::HostCounter);
    NX_CHECK(device_domain_id(0U) == 16U);
    NX_CHECK(device_domain_id(31U) == 47U);
    NX_CHECK(domain_class(TimeDomain::Tai) == TimeDomainClass::SystemClock);
    NX_CHECK(domain_class(TimeDomain::HostCounter) == TimeDomainClass::CycleCounter);
}

void test_int128_and_maps() {
    using nexigen::core::detail::divide_u128_u64;
    using nexigen::core::detail::make_u128;
    using nexigen::core::detail::multiply_u64;
    using nexigen::core::detail::mul_shift_i64;
    using nexigen::core::detail::shift_right_u128;
    using nexigen::chrono::map_forward;
    using nexigen::chrono::map_reverse;
    using nexigen::chrono::reciprocal_scale_q32;

    const auto product = multiply_u64(0xFFFF'FFFF'FFFF'FFFFULL, 2U);
    NX_CHECK(shift_right_u128(product, 0U) == 0xFFFF'FFFF'FFFF'FFFEULL);
    NX_CHECK(shift_right_u128(product, 64U) == 1U);
    NX_CHECK(divide_u128_u64(make_u128(1U, 0U), 1ULL << 32U) == (1ULL << 32U));
    NX_CHECK(mul_shift_i64(1'000'000'000LL, 1ULL << 32U, 32U) == 1'000'000'000LL);
    NX_CHECK(mul_shift_i64(-1'000'000'000LL, 1ULL << 32U, 32U) == -1'000'000'000LL);

    // Normal anchored conversion in both directions, including negative deltas
    // and the exact saturation boundaries.
    NX_CHECK(map_forward(150U, 100U, 1000, 1ULL << 32U) == 1050);
    NX_CHECK(map_forward(100U, 150U, 1000, 1ULL << 32U) == 950);
    NX_CHECK(map_forward(100U, 150U, std::numeric_limits<std::int64_t>::max(), 1ULL << 32U) ==
             std::numeric_limits<std::int64_t>::max() - 50);
    NX_CHECK(map_forward(100U, 150U, std::numeric_limits<std::int64_t>::min() + 10, 1ULL << 32U) ==
             std::numeric_limits<std::int64_t>::min());
    NX_CHECK(map_reverse(1050, 1000, 100U, 1ULL << 32U) == 150U);
    NX_CHECK(map_reverse(950, 1000, 100U, 1ULL << 32U) == 50U);
    NX_CHECK(map_reverse(950, 1000, 10U, 1ULL << 32U) == 0U);
    NX_CHECK(map_reverse(1050, 1000, std::numeric_limits<std::uint64_t>::max() - 10U,
                         1ULL << 32U) == std::numeric_limits<std::uint64_t>::max());

    // 100 MHz device counter: 10 ns per tick, Q32.
    constexpr std::uint64_t scale_fwd = 10ULL << 32U;
    constexpr std::uint64_t scale_rev = 429496729ULL; // 0.1 tick/ns in Q32
    constexpr std::uint64_t native_anchor = 1'000U;
    constexpr std::int64_t canonical_anchor = 5'000'000LL;
    const std::int64_t hub =
        map_forward(native_anchor + 1234U, native_anchor, canonical_anchor, scale_fwd);
    NX_CHECK(hub == canonical_anchor + 12'340LL);
    const std::uint64_t native = map_reverse(hub, canonical_anchor, native_anchor, scale_rev);
    NX_CHECK(native >= native_anchor + 1233U && native <= native_anchor + 1235U);
    NX_CHECK(reciprocal_scale_q32(scale_fwd) == scale_rev);
}

void test_enum_contracts() {
    // Rendering an out-of-range enumerator is well-defined ("Unknown").
    NX_CHECK(to_string(std::bit_cast<TimeDomain>(
                 static_cast<std::underlying_type_t<TimeDomain>>(0x7f))) == "Unknown");

    // core::SettingsSource: all values round-trip; unknown spellings are
    // rejected without touching the out-parameter.
    for (const core::SettingsSource src :
         {core::SettingsSource::Local, core::SettingsSource::Environment,
          core::SettingsSource::Computed}) {
        core::SettingsSource back{};
        NX_CHECK(from_string(to_string(src), back));
        NX_CHECK(back == src);
    }
    NX_CHECK(to_string(core::SettingsSource::Environment) == "environment");
    NX_CHECK(to_string(core::SettingsSource::Computed) == "computed");
    NX_CHECK(to_string(std::bit_cast<core::SettingsSource>(
                 static_cast<std::underlying_type_t<core::SettingsSource>>(0x7f))) == "Unknown");
    core::SettingsSource source = core::SettingsSource::Local;
    NX_CHECK(!from_string("bogus", source));
    NX_CHECK(source == core::SettingsSource::Local);

    // JSON source: strings round-trip; non-strings are ignored.
    {
        nlohmann::json j = "environment";
        core::SettingsSource parsed = core::SettingsSource::Local;
        from_json(j, parsed);
        NX_CHECK(parsed == core::SettingsSource::Environment);
        to_json(j, parsed);
        NX_CHECK(j == "environment");
        from_json(nlohmann::json{42}, parsed);
        NX_CHECK(parsed == core::SettingsSource::Environment);
        NX_CHECK(std::format("{}", parsed) == "environment");
    }

    // ProviderKind: every name, unknown handling, JSON trio and formatter.
    for (const ProviderKind kind : {ProviderKind::daemon, ProviderKind::manual}) {
        ProviderKind back{};
        NX_CHECK(from_string(to_string(kind), back));
        NX_CHECK(back == kind);
        nlohmann::json j;
        to_json(j, kind);
        NX_CHECK(j == std::string(to_string(kind)));
        ProviderKind parsed = ProviderKind::daemon;
        from_json(j, parsed);
        NX_CHECK(parsed == kind);
    }
    ProviderKind kind = ProviderKind::daemon;
    NX_CHECK(!from_string("bogus", kind));
    NX_CHECK(kind == ProviderKind::daemon);
    from_json(nlohmann::json{42}, kind);
    NX_CHECK(kind == ProviderKind::daemon);
    NX_CHECK(to_string(std::bit_cast<ProviderKind>(
                 static_cast<std::underlying_type_t<ProviderKind>>(0x7f))) == "Unknown");
    NX_CHECK(std::format("{}", ProviderKind::manual) == "manual");
}

void test_json_vocabulary_wave1() {
    // Converted pairs (change json-out-of-line-modules, ADR 0032): the
    // declaration is in the vocabulary header and the definition in the module
    // archive, so these calls also prove the out-of-line split is linkable.
    for (const ServiceFlag flag : {ServiceFlag::PhcPresent, ServiceFlag::TaiSynchronized}) {
        nlohmann::json j;
        to_json(j, flag);
        NX_CHECK(j.is_string());
        ServiceFlag back{};
        from_json(j, back);
        NX_CHECK(back == flag);
        from_json(nlohmann::json{7}, back);
        NX_CHECK(back == flag);
    }
    for (const TimeSyncStatus status :
         {TimeSyncStatus::Ok, TimeSyncStatus::Stepped, TimeSyncStatus::GoingBackwards,
          TimeSyncStatus::RateExceeded}) {
        nlohmann::json j;
        to_json(j, status);
        TimeSyncStatus back = TimeSyncStatus::Ok;
        from_json(j, back);
        NX_CHECK(back == status);
    }
    for (const TimeDomainClass cls : {TimeDomainClass::SystemClock, TimeDomainClass::CycleCounter,
                                      TimeDomainClass::DeviceClock}) {
        nlohmann::json j;
        to_json(j, cls);
        TimeDomainClass back = TimeDomainClass::SystemClock;
        from_json(j, back);
        NX_CHECK(back == cls);
    }

    char tmpl[] = "/tmp/nexigen_chrono_json_XXXXXX";
    const int fd = ::mkstemp(tmpl);
    NX_CHECK(fd >= 0);
    ::close(fd);
    ::unlink(tmpl);
    JsonFileSinkConfig config;
    config.path = tmpl;
    config.append = true;
    {
        JsonFileSink sink{config};
        NX_CHECK(sink.is_open());
        nlohmann::json j;
        to_json(j, sink);
        NX_CHECK(j["type"] == "JsonFileSink");
        NX_CHECK(j["open"] == true);
    }
    {
        TimeBaseHistoryWriter writer{config};
        NX_CHECK(writer.is_open());
        nlohmann::json j;
        to_json(j, writer);
        NX_CHECK(j["type"] == "TimeBaseHistoryWriter");
        NX_CHECK(j["open"] == true);
    }
    ::unlink(tmpl);
}

void test_snapshot() {
    // Register-sized, trivially copyable.
    static_assert(sizeof(Snapshot) == 16);
    static_assert(std::is_trivially_copyable_v<Snapshot>);

    // Construct / read-back.
    const Snapshot original{Timestamp{1'000'000'000ULL}, 42};
    NX_CHECK(original.stamp.nanoseconds() == 1'000'000'000ULL);
    NX_CHECK(original.realtime_offset_ns == 42);

    // Copy preserves the value.
    const Snapshot copy = original;
    NX_CHECK(copy.stamp == original.stamp);
    NX_CHECK(copy.realtime_offset_ns == original.realtime_offset_ns);

    // Re-binding: stamp + offset reproduces wall-clock time.
    NX_CHECK(static_cast<std::int64_t>(original.stamp.nanoseconds()) +
                 original.realtime_offset_ns ==
             1'000'000'042LL);

    // Serialization round-trips, including a negative offset.
    const Snapshot negative{Timestamp{5ULL}, -7};
    nlohmann::json j;
    to_json(j, negative);
    // @scenario chrono/provider#boottime is not recorded
    NX_CHECK(!j.contains("boottime"));
    NX_CHECK(j.size() == 2U);
    NX_CHECK(j.contains("stamp_ns"));
    NX_CHECK(j.contains("realtime_offset_ns"));
    Snapshot back{};
    from_json(j, back);
    NX_CHECK(back.stamp == negative.stamp);
    NX_CHECK(back.realtime_offset_ns == -7);

    // to_string member == free; formatter == to_string.
    const std::string text = original.to_string();
    NX_CHECK(text.find("stamp_ns") != std::string::npos);
    NX_CHECK(text.find("realtime_offset_ns") != std::string::npos);
    NX_CHECK(to_string(original) == text);
    NX_CHECK(std::format("{}", original) == text);
}

void test_snapshot_edges() {
    // from_json: non-object and mistyped members leave the snapshot unchanged;
    // absent members preserve the existing field.
    Snapshot out{Timestamp{7ULL}, -9};
    from_json(nlohmann::json::array(), out);
    NX_CHECK(out.stamp.nanoseconds() == 7ULL);
    NX_CHECK(out.realtime_offset_ns == -9);

    from_json(nlohmann::json{{"stamp_ns", "nope"}, {"realtime_offset_ns", "nope"}}, out);
    NX_CHECK(out.stamp.nanoseconds() == 7ULL);
    NX_CHECK(out.realtime_offset_ns == -9);

    from_json(nlohmann::json{{"stamp_ns", 11ULL}}, out);
    NX_CHECK(out.stamp.nanoseconds() == 11ULL);
    NX_CHECK(out.realtime_offset_ns == -9); // absent offset is preserved

    from_json(nlohmann::json{{"realtime_offset_ns", 12}}, out);
    NX_CHECK(out.stamp.nanoseconds() == 11ULL);
    NX_CHECK(out.realtime_offset_ns == 12);
}

void test_sinks() {
    // Concept membership (compile-time).
    static_assert(nexigen::chrono::concepts::Sink<NullSink>);
    static_assert(nexigen::chrono::concepts::Sink<ConsoleSink>);
    static_assert(nexigen::chrono::concepts::Sink<JsonFileSink>);
    static_assert(nexigen::chrono::concepts::Sink<CompositeSink<>>);

    // Null sink: no-op, no allocation, diagnostics contract.
    {
        NullSink sink;
        NX_CHECK(sink.on_event(Snapshot{}).has_value());
        NX_CHECK(sink.flush().has_value());
        NX_CHECK(sink.to_string() == "NullSink()");
        NX_CHECK(to_string(sink) == sink.to_string());
        nlohmann::json j;
        to_json(j, sink);
        NullSink back{};
        from_json(j, back);
        NX_CHECK(std::format("{}", sink) == sink.to_string());
    }

    // Console sink: render + write to a pipe; write-error reporting.
    {
        int fds[2];
        NX_CHECK(::pipe(fds) == 0);
        {
            ConsoleSink sink{fds[1]};
            NX_CHECK(sink.on_event(Snapshot{Timestamp{1000ULL}, 500}).has_value());
            NX_CHECK(sink.flush().has_value());
            NX_CHECK(sink.descriptor() == fds[1]);
            NX_CHECK(sink.to_string().find("fd=") != std::string::npos);
        }
        ::close(fds[1]);
        char buf[128]{};
        const ssize_t got = ::read(fds[0], buf, sizeof(buf) - 1);
        ::close(fds[0]);
        NX_CHECK(got > 0);
        const std::string_view text(buf, static_cast<std::size_t>(got));
        NX_CHECK(text.find("stamp_ns=1000") != std::string_view::npos);
        NX_CHECK(text.find("realtime_offset_ns=500") != std::string_view::npos);
    }
    {
        ConsoleSink bad{-1};
        NX_CHECK(!bad.on_event(Snapshot{}).has_value());
    }

    // JSON-file sink: JSON-lines output, append, flush, config round-trip,
    // open/write failure surfacing.
    char tmpl[] = "/tmp/nexigen_chrono_sink_XXXXXX";
    const int mfd = ::mkstemp(tmpl);
    NX_CHECK(mfd >= 0);
    ::close(mfd);
    ::unlink(tmpl); // the sink re-creates it
    {
        JsonFileSinkConfig config;
        config.path = tmpl;
        config.append = true;
        JsonFileSink sink{config};
        NX_CHECK(sink.is_open());
        NX_CHECK(sink.on_event(Snapshot{Timestamp{111ULL}, 222}).has_value());
        NX_CHECK(sink.on_event(Snapshot{Timestamp{333ULL}, -444}).has_value());
        NX_CHECK(sink.flush().has_value());

        // Config serialization round-trip.
        nlohmann::json j;
        to_json(j, config);
        JsonFileSinkConfig back{};
        from_json(j, back);
        NX_CHECK(back.path == config.path);
        NX_CHECK(back.append == config.append);
        NX_CHECK(std::format("{}", config).find("path=") != std::string::npos);
    }
    {
        const std::string content = read_all(tmpl);
        // Two independent JSON lines.
        std::size_t lines = 0;
        std::size_t pos = 0;
        bool stamp_ok = false;
        bool negative_ok = false;
        while (pos < content.size()) {
            const std::size_t nl = content.find('\n', pos);
            const std::string_view line(content.data() + pos,
                                        (nl == std::string::npos ? content.size() : nl) - pos);
            if (!line.empty()) {
                const nlohmann::json parsed =
                    nlohmann::json::parse(std::string(line), nullptr, false);
                NX_CHECK(!parsed.is_discarded());
                if (!parsed.is_discarded() && parsed.is_object()) {
                    if (parsed.value("stamp_ns", 0ULL) == 111ULL) {
                        stamp_ok = parsed.value("realtime_offset_ns", 0LL) == 222LL;
                    }
                    if (parsed.value("stamp_ns", 0ULL) == 333ULL) {
                        negative_ok = parsed.value("realtime_offset_ns", 0LL) == -444LL;
                    }
                }
                ++lines;
            }
            if (nl == std::string::npos) {
                break;
            }
            pos = nl + 1;
        }
        NX_CHECK(lines == 2);
        NX_CHECK(stamp_ok);
        NX_CHECK(negative_ok);
    }
    ::unlink(tmpl);
    {
        JsonFileSinkConfig bad;
        bad.path = "/nonexistent_dir_nexigen/no_file.jsonl";
        JsonFileSink sink{bad};
        NX_CHECK(!sink.is_open());
        NX_CHECK(!sink.on_event(Snapshot{}).has_value());
        NX_CHECK(!sink.flush().has_value());
    }

    // Composite sink: fan-out, first-failure aggregation, typed/indexed access.
    {
        CompositeSink<CountSink, CountSink, CountSink> comp{CountSink{}, CountSink{}, CountSink{}};
        NX_CHECK(comp.on_event(Snapshot{}).has_value());
        NX_CHECK(comp.get<0>().count == 1);
        NX_CHECK(comp.get<1>().count == 1);
        NX_CHECK(comp.get<2>().count == 1);
        NX_CHECK(comp.to_string().find("members=3") != std::string::npos);
    }
    {
        // First failure does not starve the rest.
        CompositeSink<FailSink, CountSink, CountSink> comp{FailSink{}, CountSink{}, CountSink{}};
        const Status s = comp.on_event(Snapshot{});
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::SystemError);
        NX_CHECK(comp.get<1>().count == 1);
        NX_CHECK(comp.get<2>().count == 1);
        const Status fs = comp.flush();
        NX_CHECK(!fs.has_value());
    }
    {
        CompositeSink<NullSink, CountSink> typed{NullSink{}, CountSink{}};
        NX_CHECK(typed.get<NullSink>().to_string() == "NullSink()");
        NX_CHECK(typed.get<CountSink>().count == 0);
        NX_CHECK(typed.get<1>().count == 0);
    }
}

void test_sink_edges() {
    // Config: append=false rendering, JSON edge cases and formatter.
    {
        JsonFileSinkConfig config;
        config.path = "/tmp/nexigen_chrono_sink_edges.jsonl";
        config.append = false;
        NX_CHECK(config.to_string().find("append=false") != std::string::npos);
        NX_CHECK(std::format("{}", config) == config.to_string());

        JsonFileSinkConfig out;
        out.path = "/keep";
        out.append = true;
        from_json(nlohmann::json::array(), out);
        NX_CHECK(out.path == "/keep" && out.append);
        from_json(nlohmann::json{{"path", 1}, {"append", "yes"}}, out);
        NX_CHECK(out.path == "/keep" && out.append);
        from_json(nlohmann::json{{"path", "/new"}, {"append", false}}, out);
        NX_CHECK(out.path == "/new" && !out.append);
        from_json(nlohmann::json::object(), out);
        NX_CHECK(out.path == "/new" && !out.append);
    }

    // append=false truncates an existing file instead of appending.
    char tmpl[] = "/tmp/nexigen_chrono_trunc_XXXXXX";
    const int mfd = ::mkstemp(tmpl);
    NX_CHECK(mfd >= 0);
    NX_CHECK(write_file(tmpl, "stale-content-that-must-disappear"));
    ::close(mfd);
    {
        JsonFileSinkConfig config;
        config.path = tmpl;
        config.append = false;
        JsonFileSink sink{config};
        NX_CHECK(sink.is_open());
        NX_CHECK(sink.on_event(Snapshot{Timestamp{5ULL}, 6}).has_value());
        NX_CHECK(sink.flush().has_value());
    }
    {
        const std::string content = read_all(tmpl);
        NX_CHECK(content.find("stale") == std::string::npos);
        NX_CHECK(content.find("\"stamp_ns\":5") != std::string::npos);
    }
    ::unlink(tmpl);

    // fsync failure: /dev/null opens but cannot be synced.
    {
        JsonFileSinkConfig config;
        config.path = "/dev/null";
        config.append = false;
        JsonFileSink sink{config};
        NX_CHECK(sink.is_open());
        NX_CHECK(sink.on_event(Snapshot{}).has_value());
        NX_CHECK(!sink.flush().has_value());
    }

    // Write failure: /dev/full reports ENOSPC on every write.
    {
        JsonFileSinkConfig config;
        config.path = "/dev/full";
        config.append = false;
        JsonFileSink sink{config};
        NX_CHECK(sink.is_open());
        NX_CHECK(!sink.on_event(Snapshot{}).has_value());
    }
    {
        const int fd = ::open("/dev/full", O_WRONLY | O_CLOEXEC);
        NX_CHECK(fd >= 0);
        ConsoleSink sink{fd};
        NX_CHECK(!sink.on_event(Snapshot{}).has_value());
        ::close(fd);
    }
}
} // namespace

void suite_timestamp() {
    run_suite("timestamp", test_timestamp);
}

void suite_stamp() {
    run_suite("stamp", test_stamp);
}

void suite_stamp_source_reanchor() {
    run_suite("stamp_source_reanchor", test_stamp_source_reanchor);
}

void suite_utc_offset() {
    run_suite("utc_offset", test_utc_offset);
}

void suite_time_format() {
    run_suite("time_format", test_time_format);
}

void suite_diag_strings() {
    run_suite("diag_strings", test_diag_strings);
}

void suite_enum_contracts() {
    run_suite("enum_contracts", test_enum_contracts);
}

void suite_json_vocabulary_wave1() {
    run_suite("json_vocabulary_wave1", test_json_vocabulary_wave1);
}

void suite_time_domain() {
    run_suite("time_domain", test_time_domain);
}

void suite_int128_and_maps() {
    run_suite("int128_and_maps", test_int128_and_maps);
}

void suite_snapshot() {
    run_suite("snapshot", test_snapshot);
}

void suite_snapshot_edges() {
    run_suite("snapshot_edges", test_snapshot_edges);
}

void suite_sinks() {
    run_suite("sinks", test_sinks);
}

void suite_sink_edges() {
    run_suite("sink_edges", test_sink_edges);
}

int main() {
    suite_timestamp();
    suite_stamp();
    suite_stamp_source_reanchor();
    suite_utc_offset();
    suite_time_format();
    suite_diag_strings();
    suite_enum_contracts();
    suite_json_vocabulary_wave1();
    suite_time_domain();
    suite_int128_and_maps();
    suite_snapshot();
    suite_snapshot_edges();
    suite_sinks();
    suite_sink_edges();
    suite_provider();
    suite_provider_config_edges();
    suite_affinity_edges();
    suite_chrono_required_thread_failure();
    suite_settings();
    suite_chrono_worker_thread_settings();
    suite_settings_sink();
    suite_settings_edges();
    suite_time_sync();
    suite_time_sync_monitor_classification();
    suite_wave1_domain_coefficient_json();
    suite_wave1_timebase_serialization();
    suite_wave1_time_sync_monitor();
    suite_wave1_provider();
    suite_wave1_sinks_and_writer();
    suite_wave1_flags_civil_and_config();
    suite_wave1_stamp_source();
    suite_wave1_provider_authority_and_config();
    suite_wave1_worker_lifecycle_edges();
    const int failures = g_failures;
    std::printf("total: %d checks, %d failed\n", g_checks, failures);
    return failures;
}