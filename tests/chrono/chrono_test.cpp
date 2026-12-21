// Тесты nexigen::chrono — C++23, без сторонних фреймворков (харнес как в
// core_test.cpp / design.md D4): NX_CHECK ведёт счёт проверок и падений с
// файлом/строкой, run_suite печатает строку-резюме на набор, main возвращает
// число падений (ненулевой код выхода роняет тест в CTest).
//
// Наборы: timestamp (переехал из tests/core/core_test.cpp), stamp и time_format
// (переехали из tests/logging/logging_test.cpp), utc_offset (публичный контракт
// sample_utc_offset/utc_from_mono_ns, открытый переездом из logging::detail).
//
// Правило Result (core/result.hpp): ветвиться по has_value(), никогда не
// звать .value().

#include <bit>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../support/test_temp.hpp"

#include <nexigen/core/fault_injection.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/chrono/provider.hpp>
#include <nexigen/chrono/provider_config.hpp>
#include <nexigen/chrono/provider_kind.hpp>
#include <nexigen/chrono/time_sync_monitor.hpp>
#include <nexigen/chrono/time_sync_sample.hpp>
#include <nexigen/chrono/time_sync_status.hpp>
#include <nexigen/chrono/worker.hpp>
#include <nexigen/chrono/settings.hpp>
#include <nexigen/chrono/snapshot.hpp>
#include <nexigen/chrono/time_domain.hpp>
#include <nexigen/chrono/domain_map.hpp>
#include <nexigen/core/int128.hpp>
#include <nexigen/chrono/composite_sink.hpp>
#include <nexigen/chrono/concepts/logger_concept.hpp>
#include <nexigen/chrono/concepts/provider_concept.hpp>
#include <nexigen/chrono/concepts/sink_concept.hpp>
#include <nexigen/chrono/concepts/stamper_concept.hpp>
#include <nexigen/chrono/console_sink.hpp>
#include <nexigen/runtime/affinity.hpp>
#include <nexigen/chrono/json_file_sink.hpp>
#include <nexigen/chrono/null_sink.hpp>
#include <nexigen/chrono/service_flags.hpp>
#include <nexigen/chrono/time_base_history_writer.hpp>
#include <nexigen/chrono/stamp_source.hpp>
#include <nexigen/chrono/civil_time.hpp>
#include <nexigen/chrono/utc_offset.hpp>
#include <nexigen/chrono/timestamp.hpp>

// --- Compile-time claims (relocated with the type): Timestamp shape.
static_assert(sizeof(nexigen::chrono::Timestamp) == 8);
static_assert(std::is_trivially_copyable_v<nexigen::chrono::Timestamp>);

using namespace nexigen::core;   // test TU: exercise the error model unqualified
using namespace nexigen::chrono; // test TU: exercise the API unqualified
namespace core = nexigen::core;  // also allow explicit core:: qualification in fixtures

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
bool g_clock_fault = false;
bool chrono_fault_hook(core::fault_injection::FaultPoint point) noexcept {
    return g_clock_fault && point == core::fault_injection::FaultPoint::Chrono_clock_gettime;
}
#endif

// Loader-produced Settings have no from_json; pin that contract.
template <class T, class = void> struct has_from_json : std::false_type {};
template <class T>
struct has_from_json<
    T, std::void_t<decltype(from_json(std::declval<const nlohmann::json&>(), std::declval<T&>()))>>
    : std::true_type {};

static_assert(!has_from_json<Settings>::value);

namespace {

int g_checks = 0;
int g_failures = 0;

// Allocation detector (перенесён из core_test.cpp): the C++ free store is
// re-backed by a fixed static bump arena. Any dynamic allocation anywhere in
// the process bumps g_alloc_used — hot-path code must leave it untouched.
// This is the harness's measurement hook, not a use of dynamic allocation
// itself.
alignas(16) unsigned char g_arena[4 << 20]{};
std::size_t g_alloc_used = 0;

} // namespace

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

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

// A component that declares a non-default time domain (spec chrono/time-domain
// "Compile-time domain declaration"); the specialization lives at global scope
// because the primary template is a member of nexigen::chrono.
struct HostCounterComponent {};
template <>
inline constexpr nexigen::chrono::TimeDomain nexigen::chrono::time_domain<HostCounterComponent> =
    nexigen::chrono::TimeDomain::HostCounter;

namespace {

void run_suite(const char* suite_name, void (*body)()) {
    const int checks_before = g_checks;
    const int failures_before = g_failures;

    body();

    const int suite_checks = g_checks - checks_before;
    const int suite_failures = g_failures - failures_before;
    std::printf("[%-24s] %s (%d checks, %d failed)\n", suite_name,
                suite_failures == 0 ? "OK" : "FAILED", suite_checks, suite_failures);
}

// --- timestamp suite (moved from tests/core/core_test.cpp): value shape,
// clock sourcing, arithmetic.

void test_timestamp() {
    // Construct / read-back: the raw count round-trips exactly.
    const Timestamp t{1'234'567'890ULL};
    NX_CHECK(t.nanoseconds() == 1'234'567'890ULL);
    NX_CHECK(Timestamp{}.nanoseconds() == 0);

    // Copy preserves the count; comparison reflects only the count.
    const Timestamp copy = t;
    NX_CHECK(copy.nanoseconds() == t.nanoseconds());
    NX_CHECK(copy == t);

    // Ordering for deadline checks compares nanoseconds directly.
    NX_CHECK(Timestamp{10} < Timestamp{20});
    NX_CHECK(Timestamp{20} > Timestamp{10});
    NX_CHECK(Timestamp{10} == Timestamp{10});

    // Elapsed interval: a - b equals the stored nanosecond difference exactly.
    const Timestamp early{1000};
    const Timestamp late{1500};
    NX_CHECK((late - early).nanoseconds() == late.nanoseconds() - early.nanoseconds());
    NX_CHECK((late - early).nanoseconds() == 500);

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
        NX_CHECK(*second >= *first); // monotonic: never lower than the previous read
        NX_CHECK((*second - *first).nanoseconds() == second->nanoseconds() - first->nanoseconds());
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
    NX_CHECK(g_alloc_used == arena_before);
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
    NX_CHECK(regressions == 0);

    // Duration fidelity: a 20 ms sleep must read back 20 ms ±30 %
    // (spec scenario "Stamps reflect real elapsed time").
    const Timestamp a = src.sample();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const Timestamp b = src.sample();
    const std::uint64_t delta_ns = (b - a).nanoseconds();
    NX_CHECK(delta_ns >= 14'000'000ULL && delta_ns <= 26'000'000ULL);
    std::printf("stamp: 20ms window measured as %.3f ms\n",
                static_cast<double>(delta_ns) / 1'000'000.0);

    // Independent sources keep independent clamps (each logger owns one).
    StampSource other{};
    NX_CHECK(other.calibrate().has_value());
    NX_CHECK(other.sample() >= a); // both monotonic on the same clock domain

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
    NX_CHECK(u1 == u2);
    volatile std::uint64_t spin = 0; // tiny work between stamps
    for (int i = 0; i < 1000; ++i) {
        spin += static_cast<std::uint64_t>(i);
    }
    static_cast<void>(spin);
    const Timestamp mono_b = mono_now_or_zero();
    NX_CHECK(utc_from_mono_ns(mono_b.nanoseconds(), off1) >= u1);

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
    const std::string ts_dump = ts.to_string();
    NX_CHECK(ts_dump.find("1.000000001") != std::string::npos);
    NX_CHECK(ts_dump.find("monotonic") != std::string::npos);
    NX_CHECK(to_string(ts) == ts_dump); // free == member
    NX_CHECK(Timestamp{0}.to_string().find("0.000000000") != std::string::npos);
    // A full nine-digit fraction skips the left-pad branch.
    NX_CHECK(Timestamp{123'456'789ULL}.to_string().find(".123456789") != std::string::npos);

    // StampSource: uncalibrated state is identifiable before calibrate().
    StampSource src{};
    const std::string pre = src.to_string();
    NX_CHECK(pre.find("calibrated=false") != std::string::npos);
    NX_CHECK(to_string(src) == pre);
    const Status calibrated = src.calibrate(); // cold sleep ~2 ms
    NX_CHECK(calibrated.has_value());
    static_cast<void>(src.sample());
    static_cast<void>(src.sample());
    const std::string post = src.to_string();
    NX_CHECK(post.find("calibrated=true") != std::string::npos);
    NX_CHECK(post.find("last_ns=") != std::string::npos);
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

// --- clock service suites: Snapshot, sinks, Provider, ChronoWorker, Settings.

[[nodiscard]] bool write_file(const char* path, std::string_view content) {
    const int fd = ::open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) {
        return false;
    }
    const ssize_t written = ::write(fd, content.data(), content.size());
    ::close(fd);
    return written == static_cast<ssize_t>(content.size());
}

[[nodiscard]] std::string read_all(const char* path) {
    std::string out;
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return out;
    }
    char buf[256];
    ssize_t n;
    while ((n = ::read(fd, buf, sizeof(buf))) > 0) {
        out.append(buf, static_cast<std::size_t>(n));
    }
    ::close(fd);
    return out;
}

/// Records every snapshot and the worker's observed affinity at delivery.
struct RecordingSink {
    std::vector<Snapshot> snapshots{};
    int expected_cpu{-1};
    std::vector<bool> affinity_ok{};
    Status snapshot_status{};
    Status flush_status{};
    int flushes{0};

    Status on_event(const Snapshot& snapshot) noexcept {
        snapshots.push_back(snapshot);
        cpu_set_t set;
        CPU_ZERO(&set);
        affinity_ok.push_back(
            ::pthread_getaffinity_np(::pthread_self(), sizeof(set), &set) == 0 &&
            (expected_cpu < 0 ||
             (CPU_COUNT(&set) == 1 && CPU_ISSET(static_cast<std::size_t>(expected_cpu), &set))));
        return snapshot_status;
    }
    Status flush() noexcept {
        ++flushes;
        return flush_status;
    }
};

struct CountSink {
    int count{0};
    Status on_event(const Snapshot&) noexcept {
        ++count;
        return {};
    }
    Status flush() noexcept { return {}; }
    std::string to_string() const { return "CountSink(count=" + std::to_string(count) + ")"; }
};

struct FailSink {
    Status on_event(const Snapshot&) noexcept { return std::unexpected(ErrorCode::SystemError); }
    Status flush() noexcept { return std::unexpected(ErrorCode::SystemError); }
    std::string to_string() const { return "FailSink()"; }
};

/// Records the core::LogLevel diagnostics a worker emits through a logger.
struct RecordingClockLogger {
    std::vector<std::pair<core::LogLevel, std::string>> messages{};
    void log(core::LogLevel level, std::string_view message) noexcept {
        messages.push_back({level, std::string(message)});
    }
};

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

void test_provider_config_roundtrip() {
    // Config serialization round-trip + diagnostics.
    {
        ProviderConfig config;
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        config.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x3));
        config.kind = ProviderKind::manual;
        nlohmann::json j;
        to_json(j, config);
        NX_CHECK(j["collect_interval_ns"] == 1'000'000);
        NX_CHECK(j["worker_thread"]["cpus"].size() == 2U);
        NX_CHECK(j["kind"] == "manual");
        ProviderConfig back{};
        from_json(j, back);
        NX_CHECK(back.collect_interval == config.collect_interval);
        NX_CHECK(back.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(0x3));
        NX_CHECK(back.kind == ProviderKind::manual);
        NX_CHECK(config.to_string().find("worker_thread=") != std::string::npos);
        // Real hex render (P2-17): decimal 10 → `0xa`, never the old
        // "0x<decimal>" artifact.
        {
            ProviderConfig hex_probe{};
            hex_probe.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0xA));
            const std::string hex_text = hex_probe.to_string();
            NX_CHECK(hex_text.find("worker_thread=") != std::string::npos);
            NX_CHECK(hex_text.find("core_mask=") == std::string::npos);
        }
        NX_CHECK(std::format("{}", config) == config.to_string());
    }
}

void test_provider_manual_snapshot() {
    // Manual snapshot is deterministic, allocation-free on the steady path,
    // and reports a sane monotonic/offset pair.
    {
        NullSink sink;
        ProviderConfig config{}; // zero interval: no background worker
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        NX_CHECK(worker.startup_status().has_value());
        const std::size_t before = g_alloc_used;
        for (int i = 0; i < 1000; ++i) {
            NX_CHECK(provider.snapshot_now().has_value());
        }
        NX_CHECK(g_alloc_used == before); // steady-state sampling allocates nothing
    }
    {
        RecordingSink sink;
        ProviderConfig config{};
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        NX_CHECK(provider.snapshot_now().has_value());
        NX_CHECK(sink.snapshots.size() == 1U);
        NX_CHECK(sink.snapshots[0].stamp.nanoseconds() > 0);
        // Re-binding stamp + offset reproduces the wall clock: positive and
        // within a sane range (after 2017, before 2100).
        const std::int64_t wall = static_cast<std::int64_t>(sink.snapshots[0].stamp.nanoseconds()) +
                                  sink.snapshots[0].realtime_offset_ns;
        NX_CHECK(wall > 1'500'000'000'000'000'000LL);
        NX_CHECK(wall < 4'100'000'000'000'000'000LL);
        NX_CHECK(provider.to_string().find("Provider(") != std::string::npos);
    }
}

void test_provider_destructor_drain() {
    // Zero interval disables background delivery; destructor drains + flushes.
    {
        RecordingSink sink;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            std::this_thread::sleep_for(std::chrono::milliseconds{30});
            NX_CHECK(sink.snapshots.empty());
        } // destructor: one final snapshot + flush
        NX_CHECK(sink.snapshots.size() == 1U);
        NX_CHECK(sink.flushes >= 1);
    }
}

void test_provider_deferred_start() {
    // Deferred start: construction does not start the worker; start() is
    // idempotent; a zero interval makes start() a no-op.
    {
        RecordingSink sink;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{5'000'000}; // 5 ms
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            std::this_thread::sleep_for(std::chrono::milliseconds{30});
            NX_CHECK(sink.snapshots.empty()); // not started yet
            NX_CHECK(worker.start().has_value());
            NX_CHECK(worker.start().has_value()); // idempotent
            std::this_thread::sleep_for(std::chrono::milliseconds{30});
        } // destructor: final snapshot + flush
        NX_CHECK(sink.snapshots.size() >= 1U); // worker delivered after start()
    }
    {
        RecordingSink sink;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0}; // zero interval
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start().has_value()); // no-op
            std::this_thread::sleep_for(std::chrono::milliseconds{30});
            NX_CHECK(sink.snapshots.empty()); // no worker, nothing delivered
        }
        NX_CHECK(sink.snapshots.size() == 1U); // only the destructor's final snapshot
    }
}

void test_provider_worker_logging() {
    // Worker logging: start(Logger&) binds a logger; start() runs silent.
    {
        RecordingClockLogger logger;
        NullSink sink;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000}; // 1 ms
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start(logger).has_value());
            std::this_thread::sleep_for(std::chrono::milliseconds{20});
        } // destructor stops the worker, which logs its shutdown
        NX_CHECK(!logger.messages.empty());
    }
    // Double-start guard (spec chrono/chrono-provider "Optional worker
    // logger", analysis #12): a start(Logger&) on a running provider returns
    // Conflict and does NOT rebind — the first logger keeps its diagnostics.
    {
        RecordingClockLogger first;
        RecordingClockLogger second;
        NullSink sink;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start(first).has_value());
            std::this_thread::sleep_for(std::chrono::milliseconds{5});
            const core::Status rebound = worker.start(second);
            NX_CHECK(rebound.has_value() == false && rebound.error() == core::ErrorCode::Conflict);
            std::this_thread::sleep_for(std::chrono::milliseconds{20});
        } // destructor stops the worker
        NX_CHECK(!first.messages.empty());
        NX_CHECK(second.messages.empty()); // never rebound
    }
    {
        RecordingClockLogger logger;
        NullSink sink;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start().has_value()); // no logger
            std::this_thread::sleep_for(std::chrono::milliseconds{20});
        }
        NX_CHECK(logger.messages.empty()); // no logging calls
    }
}

void test_provider_worker_period() {
    // Background worker honors the period.
    {
        RecordingSink sink;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{10'000'000}; // 10 ms
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start().has_value());
            std::this_thread::sleep_for(std::chrono::milliseconds{120});
        } // destructor joins the worker before the sink is read again
        NX_CHECK(sink.snapshots.size() >= 3U);
    }
}

void test_provider_affinity() {
    // CPU affinity: the worker pins itself; startup_status reports failure for
    // a denied core; zero mask inherits process affinity.
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    int first_cpu = -1;
    int denied_cpu = -1;
    for (int cpu = 0; cpu < 64; ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            if (first_cpu < 0) {
                first_cpu = cpu;
            }
        } else if (denied_cpu < 0) {
            denied_cpu = cpu;
        }
    }
    NX_CHECK(first_cpu >= 0);
    {
        RecordingSink sink;
        sink.expected_cpu = first_cpu;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000}; // 1 ms
        config.worker_thread.set_cpus(
            nexigen::runtime::CpuSet::from_core_mask(std::uint64_t{1} << first_cpu));
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.startup_status().has_value());
            NX_CHECK(worker.start().has_value());
            for (int i = 0; i < 200 && worker.worker_mask() == 0ULL; ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
            NX_CHECK(worker.worker_mask() == (std::uint64_t{1} << first_cpu));
            NX_CHECK((worker.worker_thread_report().applied() &
                      nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
            NX_CHECK(worker.worker_thread_report().failed() == 0U);
            std::this_thread::sleep_for(std::chrono::milliseconds{30});
        }
        // Every background snapshot ran on the pinned core (the final drain on
        // the caller thread is excluded).
        bool affinity_ok = sink.affinity_ok.size() > 1U;
        for (std::size_t i = 0; i + 1U < sink.affinity_ok.size(); ++i) {
            affinity_ok = affinity_ok && sink.affinity_ok[i];
        }
        NX_CHECK(affinity_ok);
    }
    if (denied_cpu >= 0) {
        RecordingSink sink;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        config.worker_thread.set_cpus(
            nexigen::runtime::CpuSet::from_core_mask(std::uint64_t{1} << denied_cpu));
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        NX_CHECK(worker.start().has_value());
        for (int i = 0; i < 200 && worker.startup_status().has_value(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        const Status startup = worker.startup_status();
        NX_CHECK(!startup.has_value());
        NX_CHECK(startup.error() == ErrorCode::SystemError);
    }
    {
        RecordingSink sink;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        config.worker_thread = nexigen::runtime::ThreadSpec{};
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        NX_CHECK(worker.startup_status().has_value());
    }
}

void test_provider_control_plane() {
    // Control plane: flush-failure propagation and usability after a failed
    // snapshot.
    {
        RecordingSink sink;
        sink.snapshot_status = std::unexpected(ErrorCode::SystemError);
        sink.flush_status = std::unexpected(ErrorCode::SystemError);
        ProviderConfig config{};
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        const Status snap = provider.snapshot_now();
        NX_CHECK(!snap.has_value());
        NX_CHECK(snap.error() == ErrorCode::SystemError);
        const Status fl = provider.flush();
        NX_CHECK(!fl.has_value());
        // Still usable after failure: reset the sink status and retry.
        sink.snapshot_status = {};
        NX_CHECK(provider.snapshot_now().has_value());
    }
}

void test_provider_delivery_warnings() {
    // Worker delivery failures are logged as warnings.
    {
        RecordingClockLogger logger;
        FailSink sink;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start(logger).has_value());
            std::this_thread::sleep_for(std::chrono::milliseconds{20});
        }
        bool warned = false;
        for (const auto& [level, message] : logger.messages) {
            if (level == core::LogLevel::Warning &&
                message.find("delivery failed") != std::string::npos) {
                warned = true;
            }
        }
        NX_CHECK(warned);
    }
}

void test_provider_slow_sink() {
    // A sink slower than the period rebases the schedule instead of chasing
    // the backlog.
    {
        struct SlowSink {
            std::atomic<int> count{0};
            Status on_event(const Snapshot&) noexcept {
                std::this_thread::sleep_for(std::chrono::milliseconds{5});
                count.fetch_add(1, std::memory_order_relaxed);
                return {};
            }
            Status flush() noexcept { return {}; }
            std::string to_string() const { return "SlowSink()"; }
        };
        SlowSink sink;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{1};
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start().has_value());
            std::this_thread::sleep_for(std::chrono::milliseconds{30});
        }
        NX_CHECK(sink.count.load(std::memory_order_relaxed) >= 2);
    }
}

// --- concept fixtures (task 2.2): a deterministic fake provider + stamper
// prove the concepts admit non-clock implementations for deterministic tests.

struct FakeStamper {
    std::uint64_t counter{0};
    Timestamp sample() noexcept { return Timestamp{counter++}; }
};

struct FakeProvider {
    using Stamper = FakeStamper;
    FakeStamper stamper_{};
    core::Result<Stamper*> acquire() noexcept { return &stamper_; }
    std::int64_t utc_offset() noexcept { return 0; }
    std::int64_t utc_now_ns() noexcept { return 0; }
    core::Status snapshot_now() noexcept { return {}; }
    core::Status flush() noexcept { return {}; }
    std::string to_string() { return "FakeProvider()"; }
};

static_assert(nexigen::chrono::concepts::Stamper<FakeStamper>);
static_assert(nexigen::chrono::concepts::Stamper<StampSource>);
static_assert(nexigen::chrono::concepts::Provider<FakeProvider>);
static_assert(nexigen::chrono::concepts::Provider<Provider<>>);

void test_provider_issuance() {
    // Issuance: prepare gates acquire, distinct sources, exhaustion, zero
    // allocation on the issuance path.
    NullSink sink;
    ProviderConfig config{};
    Provider<> provider{config, sink};

    // acquire() before prepare() reports NotInitialized.
    {
        const core::Result<Provider<>::Stamper*> before = provider.acquire();
        NX_CHECK(!before.has_value());
        NX_CHECK(before.error() == ErrorCode::NotInitialized);
    }

    // prepare() calibrates the bank; issuance then succeeds.
    NX_CHECK(provider.prepare().has_value());

    // Distinct sources keep independent non-decreasing series.
    {
        const auto src_a = provider.acquire();
        const auto src_b = provider.acquire();
        NX_CHECK(src_a.has_value() && src_b.has_value());
        StampSource& a = *(*src_a);
        StampSource& b = *(*src_b);
        const Timestamp a0 = a.sample();
        static_cast<void>(b.sample());
        NX_CHECK(a.sample() >= a0);
    }

    // Issuance allocates nothing.
    {
        const std::size_t before = g_alloc_used;
        for (int i = 0; i < 10; ++i) {
            const auto src = provider.acquire();
            NX_CHECK(src.has_value());
            static_cast<void>((*src)->sample());
        }
        NX_CHECK(g_alloc_used == before);
    }

    // Full bank + one more reports ResourceExhausted.
    {
        bool exhausted = false;
        for (std::size_t i = 0; i < 64; ++i) {
            const auto src = provider.acquire();
            if (!src.has_value()) {
                exhausted = (src.error() == ErrorCode::ResourceExhausted);
                break;
            }
        }
        NX_CHECK(exhausted);
        const auto again = provider.acquire();
        NX_CHECK(!again.has_value() && again.error() == ErrorCode::ResourceExhausted);
    }

    // Cold authority API is plausible.
    NX_CHECK(provider.utc_now_ns() > 0);
    NX_CHECK(provider.to_string().find("capacity=64") != std::string::npos);
}

void test_provider_concurrent_snapshot() {
    // Two threads calling snapshot_now() against one recording sink never
    // interleave: the provider serializes delivery, so each snapshot is
    // complete and the count is exact.
    RecordingSink sink;
    ProviderConfig config{};
    Provider<> provider{config, sink};
    std::atomic<bool> start{false};
    std::thread t1([&] {
        while (!start.load(std::memory_order_acquire)) {}
        for (int i = 0; i < 500; ++i) {
            static_cast<void>(provider.snapshot_now());
        }
    });
    std::thread t2([&] {
        while (!start.load(std::memory_order_acquire)) {}
        for (int i = 0; i < 500; ++i) {
            static_cast<void>(provider.snapshot_now());
        }
    });
    start.store(true, std::memory_order_release);
    t1.join();
    t2.join();
    NX_CHECK(sink.snapshots.size() == 1000U);
}

void test_worker_diagnostics() {
    // Worker + provider diagnostics: to_string / free helper / formatter render
    // the same text.
    NullSink sink;
    ProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{1'000'000};
    config.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x1));
    Provider<> provider{config, sink};
    ChronoWorker worker{provider, config};

    const std::string wtext = worker.to_string();
    NX_CHECK(wtext.find("ChronoWorker(") != std::string::npos);
    NX_CHECK(wtext.find("worker_thread=") != std::string::npos);
    NX_CHECK(std::format("{}", worker) == wtext);

    const std::string ptext = provider.to_string();
    NX_CHECK(ptext.find("Provider(") != std::string::npos);
    NX_CHECK(ptext.find("capacity=64") != std::string::npos);
    NX_CHECK(std::format("{}", provider) == ptext);
}

void test_provider() {
    test_provider_config_roundtrip();

    test_provider_manual_snapshot();

    test_provider_destructor_drain();

    test_provider_deferred_start();

    test_provider_worker_logging();

    test_provider_worker_period();

    test_provider_affinity();

    test_provider_control_plane();

    test_provider_delivery_warnings();

    test_provider_slow_sink();

    test_provider_issuance();

    test_provider_concurrent_snapshot();

    test_worker_diagnostics();
}

void test_provider_config_edges() {
    ProviderConfig config;
    config.collect_interval = std::chrono::nanoseconds{5};
    config.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(7));

    // Non-object and empty-object documents leave the config untouched.
    from_json(nlohmann::json::array(), config);
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{5});
    NX_CHECK(config.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(7));
    from_json(nlohmann::json::object(), config);
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{5});
    NX_CHECK(config.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(7));

    // Mistyped and negative members are ignored individually.
    from_json(nlohmann::json{{"collect_interval_ns", -1}, {"core_mask", "bad"}}, config);
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{5});
    NX_CHECK(config.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(7));
    from_json(nlohmann::json{{"collect_interval_ns", "bad"}}, config);
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{5});
    from_json(nlohmann::json{{"core_mask", -1}}, config);
    NX_CHECK(config.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(7));

    // Valid members replace the previous values.
    from_json(nlohmann::json{{"collect_interval_ns", 9}, {"core_mask", 3ULL}}, config);
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{9});
    NX_CHECK(config.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(3));
}

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
bool chrono_fail_point(nexigen::core::fault_injection::FaultPoint point) noexcept {
    return point == nexigen::core::fault_injection::FaultPoint::Thread_set_affinity ||
           point == nexigen::core::fault_injection::FaultPoint::Thread_set_scheduler;
}
#endif

void test_chrono_required_thread_failure() {
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    int first_cpu = -1;
    for (int cpu = 0; cpu < 64 && first_cpu < 0; ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            first_cpu = cpu;
        }
    }
    NX_CHECK(first_cpu >= 0);

    // Required failure joins the worker; the same provider can start again.
    {
        RecordingSink sink;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        config.worker_thread.set_cpus(
            nexigen::runtime::CpuSet::from_core_mask(std::uint64_t{1} << first_cpu));
        NX_CHECK(config.worker_thread.set_name("chrono-worker").has_value());
        config.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        nexigen::core::fault_injection::set_fault_hook(chrono_fail_point);
        const Status failed = worker.start();
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        NX_CHECK(!failed.has_value());
        NX_CHECK(failed.error() == ErrorCode::SystemError);
        NX_CHECK(!worker.startup_status().has_value());
        NX_CHECK(worker.worker_thread_report().failed() ==
                 nexigen::runtime::ThreadApplyReport::affinity_mask);
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
        NX_CHECK(sink.snapshots.empty());

        NX_CHECK(worker.start().has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds{20});
        NX_CHECK(!sink.snapshots.empty());
    }

    // Best effort exposes a scheduler failure but keeps snapshots flowing.
    {
        RecordingSink sink;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        NX_CHECK(config.worker_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 1)
                     .has_value());
        config.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::BestEffort);
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        nexigen::core::fault_injection::set_fault_hook(chrono_fail_point);
        NX_CHECK(worker.start().has_value());
        for (int i = 0; i < 100 && worker.startup_status().has_value(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        NX_CHECK(!worker.startup_status().has_value());
        NX_CHECK(worker.worker_thread_report().failed() ==
                 nexigen::runtime::ThreadApplyReport::scheduler_mask);
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
        NX_CHECK(!sink.snapshots.empty());
    }

    // Zero interval skips worker creation and attribute application.
    {
        RecordingSink sink;
        ProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        NX_CHECK(config.worker_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 1)
                     .has_value());
        config.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        nexigen::core::fault_injection::set_fault_hook(chrono_fail_point);
        NX_CHECK(worker.start().has_value());
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        NX_CHECK(worker.worker_thread_report().requested() == 0U);
        NX_CHECK(sink.snapshots.empty());
    }
#else
    std::printf("chrono_required_thread_failure: fault injection disabled; skipped\n");
#endif
}

void test_affinity_edges() {
    // Zero mask is rejected before touching the thread affinity.
    const Status zero = nexigen::runtime::affinity::pin_self(0);
    NX_CHECK(!zero.has_value());
    NX_CHECK(zero.error() == ErrorCode::InvalidArgument);

    // self_affinity reports the current mask.
    std::uint64_t mask = 0;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(mask).has_value());
    NX_CHECK(mask != 0ULL);

    // Pinning to a core outside the process's allowed set fails. Some
    // containers expose every CPU 0..63, in which case the failure path is
    // simply not observable; skip the assertion rather than fake it.
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    int denied = -1;
    for (int cpu = 0; cpu < 64; ++cpu) {
        if (!CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            denied = cpu;
            break;
        }
    }
    if (denied >= 0) {
        std::atomic<int> result{-1};
        std::thread worker([denied, &result] {
            const Status pinned = nexigen::runtime::affinity::pin_self(std::uint64_t{1} << denied);
            result.store(pinned.has_value() ? 0 : static_cast<int>(pinned.error()),
                         std::memory_order_relaxed);
        });
        worker.join();
        NX_CHECK(result.load() == static_cast<int>(ErrorCode::SystemError));
    }
}

void test_chrono_worker_thread_settings() {
    char path[256];
    std::snprintf(path, sizeof path, "/tmp/opencode/chrono-worker-%d.json", ::getpid());

    // Canonical worker fields and a legacy mask in one document: canonical wins.
    NX_CHECK(write_file(path, R"({"collect_interval_ns":1000000,"core_mask":5,)"
                              R"("worker_thread":{"name":"chrono-worker","policy":"rr",)"
                              R"("priority":40,"mode":"required","cpus":[64,65]}})"));
    Settings merged{};
    NX_CHECK(load_chrono_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.loaded);
    NX_CHECK(merged.options.worker_thread.name() == "chrono-worker");
    NX_CHECK(merged.options.worker_thread.policy() == nexigen::runtime::SchedulingPolicy::RR);
    NX_CHECK(merged.options.worker_thread.priority() == 40);
    NX_CHECK(merged.options.worker_thread.apply_mode() ==
             nexigen::runtime::ThreadApplyMode::Required);
    NX_CHECK(merged.options.worker_thread.cpus().contains(64U));
    NX_CHECK(merged.options.worker_thread.cpus().contains(65U));
    NX_CHECK(merged.options.worker_thread.cpus().count() == 2U);
    ProviderConfig config{};
    NX_CHECK(apply_to(merged, config).has_value());
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{1'000'000});
    NX_CHECK(config.worker_thread == merged.options.worker_thread);

    // Explicitly empty canonical CPUs clear the legacy mask pin.
    NX_CHECK(write_file(path, R"({"core_mask":5,"worker_thread":{"cpus":[]}})"));
    NX_CHECK(load_chrono_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.options.worker_thread.cpus().empty());

    // Environment affinity overrides the file.
    NX_CHECK(::setenv("NEXIGEN_CHRONO_CORE_MASK", "3", 1) == 0);
    NX_CHECK(load_chrono_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.options.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(3));
    NX_CHECK(::unsetenv("NEXIGEN_CHRONO_CORE_MASK") == 0);

    nlohmann::json json;
    to_json(json, merged);
    NX_CHECK(json.contains("worker_thread"));
    NX_CHECK(!json.contains("core_mask"));
    NX_CHECK(json.contains("loaded"));

    NX_CHECK(write_file(path, R"({"worker_thread":{"cpus":[64,64]}})"));
    NX_CHECK(!load_chrono_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(write_file(path, R"({"worker_thread":{"policy":"fifo","priority":0}})"));
    NX_CHECK(!load_chrono_settings(core::SettingsPath{path}, merged).has_value());

    static_cast<void>(std::remove(path));
}

void test_settings() {
    const char* path = "/tmp/nexigen_chrono_settings.json";

    // A present file is parsed and reports loaded.
    NX_CHECK(write_file(path, "{\"collect_interval_ns\": 2000000, \"core_mask\": 3}"));
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.loaded);
        NX_CHECK(settings.options.collect_interval == std::chrono::nanoseconds{2000000});
        NX_CHECK(settings.options.worker_thread.cpus() ==
                 nexigen::runtime::CpuSet::from_core_mask(0x3));
        NX_CHECK(settings.diagnostics.empty());
    }

    // Environment has highest priority.
    ::setenv("NEXIGEN_CHRONO_CORE_MASK", "5", 1);
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.options.worker_thread.cpus() ==
                 nexigen::runtime::CpuSet::from_core_mask(5));
    }
    ::unsetenv("NEXIGEN_CHRONO_CORE_MASK");

    // Malformed JSON: InvalidArgument, defaults, one diagnostic.
    NX_CHECK(write_file(path, "{ not json"));
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
        NX_CHECK(!settings.diagnostics.empty());
        NX_CHECK(settings.options.collect_interval == std::chrono::nanoseconds{0});
    }

    // Invalid value keeps the default and records the shared wording.
    NX_CHECK(write_file(path, "{\"collect_interval_ns\": \"abc\"}"));
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(settings.options.collect_interval == std::chrono::nanoseconds{0});
        NX_CHECK(settings.diagnostics.size() == 1U);
        NX_CHECK(settings.diagnostics[0].field == "collect_interval_ns");
        NX_CHECK(settings.diagnostics[0].message == "expected an integer in range");
        NX_CHECK(settings.diagnostics[0].source == core::SettingsSource::Local);
    }

    // Empty path yields defaults with no diagnostics.
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{}, settings).has_value());
        NX_CHECK(!settings.loaded);
        NX_CHECK(settings.options.collect_interval == std::chrono::nanoseconds{0});
        NX_CHECK(settings.options.worker_thread.cpus().empty());
        NX_CHECK(settings.diagnostics.empty());
    }

    // A missing file is not an error and produces no diagnostics.
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{"/tmp/nexigen_chrono_nonexistent.json"},
                                      settings)
                     .has_value());
        NX_CHECK(!settings.loaded);
        NX_CHECK(settings.diagnostics.empty());
    }

    // Provider kind is file-only: default, file value, invalid, env untouched.
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{}, settings).has_value());
        NX_CHECK(settings.options.kind == ProviderKind::daemon);
    }
    NX_CHECK(write_file(path, R"({"kind":"manual"})"));
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.options.kind == ProviderKind::manual);
    }
    NX_CHECK(write_file(path, R"({"kind":"bogus"})"));
    {
        Settings settings;
        NX_CHECK(!load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.options.kind == ProviderKind::daemon);
        NX_CHECK(!settings.diagnostics.empty());
        NX_CHECK(settings.diagnostics[0].field == "kind");
    }
    NX_CHECK(write_file(path, R"({"kind":"manual"})"));
    NX_CHECK(::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "5", 1) == 0);
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.options.kind == ProviderKind::manual);
    }
    NX_CHECK(::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS") == 0);

    // apply_to maps every field.
    {
        Settings settings;
        settings.options.collect_interval = std::chrono::nanoseconds{3'000'000};
        settings.options.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x7));
        ProviderConfig config;
        NX_CHECK(apply_to(settings, config).has_value());
        NX_CHECK(config.collect_interval == settings.options.collect_interval);
        NX_CHECK(config.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(0x7));
    }

    // Settings, diagnostic and location serialization.
    {
        Settings settings;
        settings.options.collect_interval = std::chrono::nanoseconds{1};
        settings.options.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x3));
        nlohmann::json j;
        to_json(j, settings);
        NX_CHECK(j["worker_thread"]["cpus"].size() == 2U);
        NX_CHECK(j["collect_interval_ns"] == 1);
        NX_CHECK(std::format("{}", settings) == settings.to_string());

        core::SettingsDiagnostic diag{core::SettingsSource::Local, "core_mask", "bad"};
        nlohmann::json dj;
        to_json(dj, diag);
        core::SettingsDiagnostic back{};
        from_json(dj, back);
        NX_CHECK(back.source == core::SettingsSource::Local);
        NX_CHECK(back.field == "core_mask");
        NX_CHECK(back.message == "bad");

        core::SettingsPath location{"/a"};
        nlohmann::json pj;
        to_json(pj, location);
        core::SettingsPath pback{};
        from_json(pj, pback);
        NX_CHECK(pback.file == "/a");
    }

    ::unlink(path);
}

void test_settings_sink() {
    ::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS");
    ::unsetenv("NEXIGEN_CHRONO_CORE_MASK");

    const std::string path =
        "/tmp/opencode/chrono_sink_" + std::to_string(static_cast<long long>(::getpid())) + ".json";

    // The file carries the time-base client settings.
    NX_CHECK(write_file(path.c_str(), R"({"collect_interval_ns":1,)"
                                      R"("segment_name":"/local-timebase",)"
                                      R"("holdover_ns":2000})"));
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.options.collect_interval == std::chrono::nanoseconds{1});
        NX_CHECK(settings.segment_name == "/local-timebase");
        NX_CHECK(settings.holdover == std::chrono::nanoseconds{2000});
    }

    // Environment overrides the interval and leaves the client settings alone.
    ::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "42", 1);
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.options.collect_interval == std::chrono::nanoseconds{42});
        NX_CHECK(settings.segment_name == "/local-timebase");
    }
    ::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS");

    // Serialization carries the client settings and no per-instance sink.
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(std::format("{}", settings) == settings.to_string());
        nlohmann::json j;
        to_json(j, settings);
        NX_CHECK(j["segment_name"] == "/local-timebase");
        NX_CHECK(j.contains("sink") == false);

        ProviderConfig config;
        NX_CHECK(apply_to(settings, config).has_value());
        NX_CHECK(config.collect_interval == settings.options.collect_interval);
        NX_CHECK(config.worker_thread == settings.options.worker_thread);
    }

    // A legacy `sink` object is ignored, not diagnosed.
    NX_CHECK(write_file(path.c_str(),
                        R"({"sink":{"path":"/tmp/legacy-chrono.jsonl"},"segment_name":"/s"})"));
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.segment_name == "/s");
        NX_CHECK(settings.diagnostics.empty());
    }

    ::unlink(path.c_str());
}

void test_settings_edges() {
    ::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS");
    ::unsetenv("NEXIGEN_CHRONO_CORE_MASK");

    // Diagnostics and locations render through member/free/formatter.
    {
        core::SettingsDiagnostic diag{core::SettingsSource::Computed, "field", "message"};
        const std::string text = diag.to_string();
        NX_CHECK(text.find("source=computed") != std::string::npos);
        NX_CHECK(text.find("field=field") != std::string::npos);
        NX_CHECK(to_string(diag) == text);
        NX_CHECK(std::format("{}", diag) == text);

        core::SettingsPath location{"/settings"};
        NX_CHECK(location.to_string().find("/settings") != std::string::npos);
        NX_CHECK(std::format("{}", location) == location.to_string());
    }

    // Settings render the loaded flag and a multi-entry diagnostic list.
    {
        Settings settings;
        settings.loaded = true;
        settings.options.collect_interval = std::chrono::nanoseconds{4};
        settings.options.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(2));
        settings.diagnostics.push_back({core::SettingsSource::Local, "a", "b"});
        settings.diagnostics.push_back({core::SettingsSource::Environment, "c", "d"});
        const std::string text = settings.to_string();
        NX_CHECK(text.find("loaded=true") != std::string::npos);
        NX_CHECK(text.find("; ") != std::string::npos);
        NX_CHECK(std::format("{}", settings) == text);

        nlohmann::json j;
        to_json(j, settings);
        NX_CHECK(j["diagnostics"].size() == 2U);
    }

    // from_json edge cases: non-objects and mistyped members are ignored.
    {
        core::SettingsPath location{"/keep"};
        from_json(nlohmann::json::array(), location);
        NX_CHECK(location.file == "/keep");
        from_json(nlohmann::json{{"file", 1}}, location);
        NX_CHECK(location.file == "/keep");
        from_json(nlohmann::json{{"global_file", "/x"}}, location);
        NX_CHECK(location.file == "/keep");
        from_json(nlohmann::json::object(), location);
        NX_CHECK(location.file == "/keep");

        core::SettingsDiagnostic diag{core::SettingsSource::Local, "keep", "keep"};
        from_json(nlohmann::json::array(), diag);
        NX_CHECK(diag.source == core::SettingsSource::Local);
        from_json(nlohmann::json{{"source", 1}, {"field", 2}, {"message", 3}}, diag);
        NX_CHECK(diag.source == core::SettingsSource::Local);
        NX_CHECK(diag.field == "keep");
        NX_CHECK(diag.message == "keep");
        from_json(nlohmann::json{{"source", "bogus"}}, diag);
        NX_CHECK(diag.source == core::SettingsSource::Local);
    }

    const char* path = "/tmp/nexigen_chrono_edge.json";

    // A non-object document is one InvalidArgument with a diagnostic.
    NX_CHECK(write_file(path, "[]"));
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
        NX_CHECK(settings.loaded);
        NX_CHECK(settings.diagnostics.size() == 1U);
        const std::string text = settings.to_string();
        NX_CHECK(text.find("diagnostics=[") != std::string::npos);
    }

    // A directory opens but cannot be read: SystemError, not "absent".
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{"/tmp"}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::SystemError);
        NX_CHECK(settings.diagnostics.size() == 1U);
        NX_CHECK(settings.diagnostics[0].message.find("could not be read") != std::string::npos);
        NX_CHECK(settings.diagnostics[0].source == core::SettingsSource::Local);
    }

    // Malformed JSON is a diagnostic and InvalidArgument.
    NX_CHECK(write_file(path, "{ not json"));
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
        NX_CHECK(settings.loaded);
        NX_CHECK(settings.diagnostics.size() == 1U);
        NX_CHECK(settings.diagnostics[0].message.find("malformed JSON") != std::string::npos);
    }

    // An unreadable file (EACCES, not ENOENT) is a SystemError. Skip when the
    // test runs as root, where mode 000 is not restrictive.
    if (::geteuid() != 0) {
        const char* unreadable_path = "/tmp/nexigen_chrono_unreadable.json";
        NX_CHECK(write_file(unreadable_path, "{}"));
        NX_CHECK(::chmod(unreadable_path, 0) == 0);
        {
            Settings settings;
            const Status s = load_chrono_settings(core::SettingsPath{unreadable_path}, settings);
            NX_CHECK(!s.has_value());
            NX_CHECK(s.error() == ErrorCode::SystemError);
        }
        NX_CHECK(::chmod(unreadable_path, 0644) == 0);
        ::unlink(unreadable_path);
    }

    // Environment interval: valid, invalid and > INT64_MAX.
    ::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "4242", 1);
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{}, settings).has_value());
        NX_CHECK(settings.options.collect_interval == std::chrono::nanoseconds{4242});
    }
    ::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "-1", 1);
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
        NX_CHECK(settings.diagnostics.size() == 1U);
        NX_CHECK(settings.diagnostics[0].source == core::SettingsSource::Environment);
    }
    ::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "9223372036854775808", 1);
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
    }
    ::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "12abc", 1);
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
    }
    ::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS");

    // Environment core mask: invalid spelling is a diagnostic.
    ::setenv("NEXIGEN_CHRONO_CORE_MASK", "not-a-number", 1);
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
        NX_CHECK(settings.diagnostics.size() == 1U);
    }
    ::unsetenv("NEXIGEN_CHRONO_CORE_MASK");

    // JSON range checks: interval above INT64_MAX and a max-width core mask.
    NX_CHECK(write_file(path, "{\"collect_interval_ns\": 9223372036854775808}"));
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
    }
    NX_CHECK(write_file(path, "{\"core_mask\": 18446744073709551615}"));
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(
            settings.options.worker_thread.cpus() ==
            nexigen::runtime::CpuSet::from_core_mask(std::numeric_limits<std::uint64_t>::max()));
    }

    ::unlink(path);
}

} // namespace

void test_time_sync() {
    using nexigen::chrono::TimeSyncMonitor;
    using nexigen::chrono::TimeSyncPolicy;
    using nexigen::chrono::TimeSyncSample;
    using nexigen::chrono::TimeSyncStatus;

    // Status vocabulary.
    for (const TimeSyncStatus status :
         {TimeSyncStatus::Ok, TimeSyncStatus::Stepped, TimeSyncStatus::GoingBackwards,
          TimeSyncStatus::RateExceeded}) {
        const std::string_view name = nexigen::chrono::to_string(status);
        NX_CHECK(!name.empty());
        TimeSyncStatus back{};
        NX_CHECK(nexigen::chrono::from_string(name, back));
        NX_CHECK(back == status);
        nlohmann::json j;
        nexigen::chrono::to_json(j, status);
        NX_CHECK(j == std::string(name));
        NX_CHECK(std::format("{}", status) == std::string(name));
    }

    const TimeSyncPolicy policy{};
    NX_CHECK(TimeSyncMonitor::classify(1000, 1100, 1'000'000, policy) == TimeSyncStatus::Ok);
    NX_CHECK(TimeSyncMonitor::classify(0, 2'000'000, 1'000'000, policy) == TimeSyncStatus::Stepped);
    NX_CHECK(TimeSyncMonitor::classify(10'000'000, 0, 1'000'000, policy) ==
             TimeSyncStatus::GoingBackwards);
    NX_CHECK(TimeSyncMonitor::classify(0, 500'000, 100'000'000, policy) ==
             TimeSyncStatus::RateExceeded);
    // Below the window the rate is not evaluated.
    NX_CHECK(TimeSyncMonitor::classify(0, 500'000, 10'000'000, policy) == TimeSyncStatus::Ok);

    // A wall-clock jump of days: a step, and the ppm product must not overflow.
    NX_CHECK(TimeSyncMonitor::classify(0, 10LL * 24 * 3600 * 1'000'000'000, 100'000'000, policy) ==
             TimeSyncStatus::Stepped);
    NX_CHECK(TimeSyncMonitor::classify(10LL * 24 * 3600 * 1'000'000'000, 0, 100'000'000, policy) ==
             TimeSyncStatus::GoingBackwards);
    // A pathological tolerance takes the scale-down branch instead of
    // multiplying an enormous step by one million.
    const TimeSyncPolicy unbounded{std::numeric_limits<std::int64_t>::max(), 500, 1};
    NX_CHECK(TimeSyncMonitor::classify(0, 3'000'000'000'000, 100'000'000'000, unbounded) ==
             TimeSyncStatus::RateExceeded);
    // A negative tolerance clamps to zero instead of negating INT64_MIN.
    const TimeSyncPolicy negative_step{-5, 500, 1'000'000};
    NX_CHECK(TimeSyncMonitor::classify(0, 1, 1'000'000, negative_step) == TimeSyncStatus::Stepped);

    const TimeSyncPolicy tight{100'000, 50, 1'000'000};
    NX_CHECK(TimeSyncMonitor::classify(0, 200'000, 1'000'000, tight) == TimeSyncStatus::Stepped);

    const TimeSyncSample sample{TimeSyncStatus::Stepped, 123, 456, 789};
    NX_CHECK(sample.to_string().find("stepped") != std::string::npos);
    NX_CHECK(std::format("{}", sample) == sample.to_string());
    NX_CHECK(policy.to_string().find("max_step_ns=1000000") != std::string::npos);

    TimeSyncMonitor monitor{policy};
    const auto first = monitor.sample();
    NX_CHECK(first.has_value());
    NX_CHECK(first.has_value() && first->status == TimeSyncStatus::Ok);
    const auto second = monitor.sample();
    NX_CHECK(second.has_value());
    NX_CHECK(second.has_value() && second->status == TimeSyncStatus::Ok);
    monitor.reset();
    NX_CHECK(monitor.sample().has_value());

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    // A failed clock read is part of the contract: no sample, no baseline move.
    core::fault_injection::set_fault_hook(chrono_fault_hook);
    g_clock_fault = true;
    NX_CHECK(!TimeSyncMonitor{}.sample().has_value());
    g_clock_fault = false;
    core::fault_injection::set_fault_hook(nullptr);
#endif
}

void test_time_sync_monitor_classification() {
    using nexigen::chrono::TimeSyncMonitor;
    using nexigen::chrono::TimeSyncPolicy;
    using nexigen::chrono::TimeSyncStatus;

    TimeSyncPolicy policy{};
    policy.max_step_ns = 1'000'000; // 1 ms
    policy.min_window_ns = 1;       // evaluate the rate for any positive window
    policy.max_rate_ppm = 2'000'000'000;

    // The first sample only establishes the baseline; the second exposes the
    // offset, step, and rate through the public result.
    TimeSyncMonitor monitor{policy};
    const auto first = monitor.sample(5'000'000'000LL, 1'000'000'000ULL);
    NX_CHECK(first.has_value());
    NX_CHECK(first->offset_ns == 4'000'000'000LL);
    NX_CHECK(first->step_ns == 0 && first->rate_ppm == 0);
    NX_CHECK(first->status == TimeSyncStatus::Ok);

    const auto second = monitor.sample(5'000'002'000LL, 1'000'001'000ULL);
    NX_CHECK(second.has_value());
    NX_CHECK(second->offset_ns == 4'000'001'000LL);
    NX_CHECK(second->step_ns == 1'000);
    // 1000 ns over 1000 ns is 1e6 ppm.
    NX_CHECK(second->rate_ppm == 1'000'000LL);
    NX_CHECK(second->status == TimeSyncStatus::Ok);

    // A step exactly at the tolerance still passes; one nanosecond more is a
    // step, which wins over the rate check.
    TimeSyncPolicy edge{};
    edge.max_step_ns = 1'000;
    edge.min_window_ns = 1;
    edge.max_rate_ppm = 1'000'000;
    NX_CHECK(TimeSyncMonitor::classify(0, 1'000, 1'000'000'000LL, edge) == TimeSyncStatus::Ok);
    NX_CHECK(TimeSyncMonitor::classify(0, -1'000, 1'000'000'000LL, edge) == TimeSyncStatus::Ok);
    NX_CHECK(TimeSyncMonitor::classify(0, 1'001, 1'000'000'000LL, edge) == TimeSyncStatus::Stepped);
    NX_CHECK(TimeSyncMonitor::classify(0, -1'001, 1'000'000'000LL, edge) ==
             TimeSyncStatus::GoingBackwards);

    // Rate boundaries are inclusive; one ppm beyond is rejected.
    edge.max_step_ns = 1'000'000;
    edge.max_rate_ppm = 1'000;
    NX_CHECK(TimeSyncMonitor::classify(0, 1'000, 1'000'000, edge) == TimeSyncStatus::Ok);
    NX_CHECK(TimeSyncMonitor::classify(0, -1'000, 1'000'000, edge) == TimeSyncStatus::Ok);
    NX_CHECK(TimeSyncMonitor::classify(0, 1'001, 1'000'000, edge) == TimeSyncStatus::RateExceeded);
    NX_CHECK(TimeSyncMonitor::classify(0, -1'001, 1'000'000, edge) == TimeSyncStatus::RateExceeded);

    // A zero window suppresses the rate entirely.
    NX_CHECK(TimeSyncMonitor::classify(0, 500, 0, edge) == TimeSyncStatus::Ok);

    // A step exactly at the tolerance is still evaluated for the sample rate.
    TimeSyncPolicy sample_edge{};
    sample_edge.max_step_ns = 1'000;
    sample_edge.min_window_ns = 1;
    sample_edge.max_rate_ppm = 1'000'000;
    TimeSyncMonitor sample_monitor{sample_edge};
    NX_CHECK(sample_monitor.sample(10'000'000'000LL, 1'000'000'000ULL).has_value());
    const auto at_edge = sample_monitor.sample(11'000'001'000LL, 2'000'000'000ULL);
    NX_CHECK(at_edge.has_value());
    NX_CHECK(at_edge->step_ns == 1'000);
    NX_CHECK(at_edge->rate_ppm == 1); // 1000 ns over 1e9 ns
    NX_CHECK(at_edge->status == TimeSyncStatus::Ok);

    // A repeated monotonic value is ordered (not backwards) and accepted.
    TimeSyncMonitor repeat{policy};
    NX_CHECK(repeat.sample(1'000'000LL, 5'000'000ULL).has_value());
    const auto same_mono = repeat.sample(1'000'100LL, 5'000'000ULL);
    NX_CHECK(same_mono.has_value());
    NX_CHECK(same_mono->step_ns == 100);

    // A negative step beyond the tolerance takes the GoingBackwards branch
    // and skips the rate calculation.
    TimeSyncPolicy negative_edge{};
    negative_edge.max_step_ns = 1'000;
    negative_edge.min_window_ns = 1;
    negative_edge.max_rate_ppm = 1'000'000;
    TimeSyncMonitor negative_monitor{negative_edge};
    NX_CHECK(negative_monitor.sample(10'000'000'000LL, 1'000'000'000ULL).has_value());
    const auto backwards = negative_monitor.sample(10'999'998'999LL, 2'000'000'000LL);
    NX_CHECK(backwards.has_value());
    NX_CHECK(backwards->step_ns == -1'001);
    NX_CHECK(backwards->status == TimeSyncStatus::GoingBackwards);
    NX_CHECK(backwards->rate_ppm == 0);

    // The largest representable monotonic value is accepted; only the next
    // value is rejected.
    TimeSyncMonitor max_mono{policy};
    NX_CHECK(
        max_mono.sample(0, static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
            .has_value());

    // The clock-backed path reports REALTIME - MONOTONIC_RAW. That offset is
    // positive here but strictly smaller than the wall clock itself, so an
    // accidental addition (realtime + monotonic) is visible.
    TimeSyncMonitor wall{policy};
    const auto wall_sample = wall.sample();
    const auto after_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                              std::chrono::system_clock::now().time_since_epoch())
                              .count();
    NX_CHECK(wall_sample.has_value());
    NX_CHECK(wall_sample->offset_ns > 0);
    NX_CHECK(wall_sample->offset_ns < after_ns);
}

int main() {
    run_suite("timestamp", test_timestamp);
    run_suite("stamp", test_stamp);
    run_suite("stamp_source_reanchor", test_stamp_source_reanchor);
    run_suite("utc_offset", test_utc_offset);
    run_suite("time_format", test_time_format);
    run_suite("diag_strings", test_diag_strings);
    run_suite("enum_contracts", test_enum_contracts);
    run_suite("json_vocabulary_wave1", test_json_vocabulary_wave1);
    run_suite("time_domain", test_time_domain);
    run_suite("int128_and_maps", test_int128_and_maps);
    run_suite("snapshot", test_snapshot);
    run_suite("snapshot_edges", test_snapshot_edges);
    run_suite("sinks", test_sinks);
    run_suite("sink_edges", test_sink_edges);
    run_suite("provider", test_provider);
    run_suite("provider_config_edges", test_provider_config_edges);
    run_suite("affinity_edges", test_affinity_edges);
    run_suite("chrono_required_thread_failure", test_chrono_required_thread_failure);
    run_suite("settings", test_settings);
    run_suite("chrono_worker_thread_settings", test_chrono_worker_thread_settings);
    run_suite("settings_sink", test_settings_sink);
    run_suite("settings_edges", test_settings_edges);
    run_suite("time_sync", test_time_sync);
    run_suite("time_sync_monitor_classification", test_time_sync_monitor_classification);

    const int failures = g_failures;
    std::printf("total: %d checks, %d failed\n", g_checks, failures);
    return failures;
}
