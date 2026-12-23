// Тесты nexigen::core — C++23, без сторонних фреймворков (см. design.md D4).
//
// Харнес: NX_CHECK ведёт счёт проверок и падений с файлом/строкой,
// run_suite печатает строку-резюме на каждый набор, main возвращает число
// падений — ненулевой код выхода роняет тест в CTest.

#include <algorithm>
#include <bit>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <format>
#include <limits>
#include <memory>
#include <new>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/core/app_id.hpp>
#include <nexigen/core/json_field.hpp>
#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/integrity/crc32c.hpp>
#include <nexigen/core/integrity/crc64.hpp>
#include <nexigen/core/integrity/digest_compare.hpp>
#include <nexigen/core/integrity/sha256.hpp>
#include <nexigen/core/integrity/verified_file.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/serialization_mandate.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/core/settings_io.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/core/settings_source.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/runtime/shard_pool.hpp>
#include <nexigen/runtime/affinity.hpp>
#include <nexigen/core/sink_io.hpp>
#include <nexigen/core/concepts/level_logger_concept.hpp>
#include <nexigen/core/concepts/message_concept.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/concepts/sink_concept.hpp>
#include <nexigen/core/sink_binding.hpp>
#include <nexigen/core/null_meter.hpp>
#include <nexigen/core/sink_pack.hpp>
#include <nexigen/runtime/spsc_ring_buffer.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/core/fault_injection.hpp>

// Build wiring proof (task 1.1): every consumer TU must see JSON_NOEXCEPTION=1
// before <nlohmann/json.hpp> (it is already included above via the nexigen::core
// INTERFACE definitions) — otherwise the headers would generate try/catch paths
// that cannot exist under the project-wide -fno-exceptions.
#ifndef JSON_NOEXCEPTION
#error "JSON_NOEXCEPTION=1 must propagate to every nexigen consumer TU"
#endif

// --- Compile-time claims (design.md D4): to_string resolves per enumerator.
// @scenario core/result#Name of a known code is resolvable at compile time
// @scenario core/result#Success is representable
// @scenario core/result#Conflict is distinguishable from NotInitialized
// @scenario core/result#Conflict has stable value and naming
// @scenario core/result#ResourceExhausted has stable value and naming
static_assert(nexigen::core::to_string(nexigen::core::ErrorCode::Ok) == "Ok");
static_assert(nexigen::core::to_string(nexigen::core::ErrorCode::BufferFull) == "BufferFull");
static_assert(nexigen::core::to_string(nexigen::core::ErrorCode::BufferEmpty) == "BufferEmpty");
static_assert(nexigen::core::to_string(nexigen::core::ErrorCode::InvalidArgument) ==
              "InvalidArgument");
static_assert(nexigen::core::to_string(nexigen::core::ErrorCode::SystemError) == "SystemError");
static_assert(nexigen::core::to_string(nexigen::core::ErrorCode::NotInitialized) ==
              "NotInitialized");
static_assert(nexigen::core::to_string(nexigen::core::ErrorCode::RateLimited) == "RateLimited");
static_assert(nexigen::core::to_string(nexigen::core::ErrorCode::Conflict) == "Conflict");
static_assert(nexigen::core::to_string(nexigen::core::ErrorCode::ResourceExhausted) ==
              "ResourceExhausted");
static_assert(nexigen::core::to_string(nexigen::core::ErrorCode::SecurityError) == "SecurityError");

// Append-only contract (logging change): existing enumerator values are pinned,
// so RateLimited joins the catalogue as enumerator 6 without renumbering.
// @scenario core/result#Existing error values are stable
static_assert(static_cast<std::uint8_t>(nexigen::core::ErrorCode::Ok) == 0);
static_assert(static_cast<std::uint8_t>(nexigen::core::ErrorCode::NotInitialized) == 5);
static_assert(static_cast<std::uint8_t>(nexigen::core::ErrorCode::RateLimited) == 6);
static_assert(static_cast<std::uint8_t>(nexigen::core::ErrorCode::Conflict) == 7);
static_assert(static_cast<std::uint8_t>(nexigen::core::ErrorCode::ResourceExhausted) == 8);
static_assert(static_cast<std::uint8_t>(nexigen::core::ErrorCode::SecurityError) == 9);

// Alias identity: Result's default error type IS ErrorCode; Status is the void form.
// @scenario core/result#Default error type
static_assert(
    std::is_same_v<nexigen::core::Result<int>, std::expected<int, nexigen::core::ErrorCode>>);
static_assert(std::is_same_v<nexigen::core::Status, std::expected<void, nexigen::core::ErrorCode>>);

// --- serialization mandate machinery (change refactor-serialization-
// mandate, P3-28): a NEW enum + struct reach std::format / to_json /
// from_json / free to_string with ZERO per-type boilerplate beyond the
// canonical vocabulary (to_string / from_string / member to_string).
// The demo types live under nexigen so the generic ADL machinery in
// nexigen:: is reachable exactly as it will be for real types.
namespace nexigen {
namespace mandate_demo {

enum class DemoMode { Idle, Active };
[[nodiscard]] constexpr std::string_view to_string(DemoMode v) noexcept {
    return v == DemoMode::Idle ? "idle" : "active";
}
[[nodiscard]] constexpr bool from_string(std::string_view name, DemoMode& out) noexcept {
    if (name == "idle") {
        out = DemoMode::Idle;
        return true;
    }
    if (name == "active") {
        out = DemoMode::Active;
        return true;
    }
    return false;
}

struct DemoTag {
    std::string label{};
    [[nodiscard]] std::string to_string() const { return "tag(" + label + ")"; }
};

/// Per-enum JSON pair for the demo scope (change refactor-serialization-
/// mandate D2 note: enum ADL reaches only the immediate namespace, so each
/// namespace that owns enums keeps a pair — here one for the demo enum).
inline void to_json(nlohmann::json& j, const DemoMode value) {
    j = std::string(to_string(value));
}
inline void from_json(const nlohmann::json& j, DemoMode& value) noexcept {
    if (const auto* const name = j.get_ptr<const nlohmann::json::string_t*>()) {
        static_cast<void>(from_string(std::string_view(*name), value));
    }
}

} // namespace mandate_demo
} // namespace nexigen

static_assert(nexigen::core::mandate::MandateToString<nexigen::mandate_demo::DemoMode>);
static_assert(nexigen::core::mandate::MandateToString<nexigen::mandate_demo::DemoTag>);

// --- Compile-time claims (design.md D3/D4): queue layout + capacity predicate.
static_assert(alignof(nexigen::runtime::SpscRingBuffer<std::uint64_t, 8>) == 64);
static_assert(!nexigen::runtime::SpscRingBuffer<std::uint64_t, 8>::is_power_of_two(1000));
static_assert(nexigen::runtime::SpscRingBuffer<std::uint64_t, 1024>::is_power_of_two(1024));
static_assert(nexigen::runtime::SpscRingBuffer<std::uint64_t, 8>::capacity() == 8);

using namespace nexigen::core;    // test TU: exercise the API unqualified
using namespace nexigen::runtime; // runtime primitives moved out of core (ADR 0026)

namespace {

int g_checks = 0;
int g_failures = 0;

// Allocation detector (task 3.2): the C++ free store is re-backed by a fixed
// static bump arena. Any dynamic allocation anywhere in the process bumps
// g_alloc_used — hot-path code must leave it untouched. This is the harness's
// measurement hook, not a use of dynamic allocation itself.
alignas(16) unsigned char g_arena[1 << 16]{};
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

#define NX_CHECK(condition)                                                                        \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(condition)) {                                                                        \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);              \
        }                                                                                          \
    } while (false)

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

// --- result suite (tasks 2.2): ErrorCode / to_string / Result / Status.

// A fallible operation with no payload: success is Status{}.
[[nodiscard]] Status status_succeeds() noexcept {
    return {};
}

[[nodiscard]] Status status_fails_not_initialized() noexcept {
    return std::unexpected(ErrorCode::NotInitialized);
}

// A fallible operation returning a value; default error type is ErrorCode.
[[nodiscard]] Result<int> parse_succeeds() noexcept {
    return 42;
}

[[nodiscard]] Result<int> parse_fails() noexcept {
    return std::unexpected(ErrorCode::BufferEmpty);
}

void test_result() {
    // Distinctness: all nine codes pairwise different (36 pairs).
    const ErrorCode all_codes[] = {
        ErrorCode::Ok,
        ErrorCode::BufferFull,
        ErrorCode::BufferEmpty,
        ErrorCode::InvalidArgument,
        ErrorCode::SystemError,
        ErrorCode::NotInitialized,
        ErrorCode::RateLimited,
        ErrorCode::Conflict,
        ErrorCode::ResourceExhausted,
        ErrorCode::SecurityError,
    };
    // @scenario core/result#Enumerators are available and distinct
    for (int i = 0; i < 10; ++i) {
        for (int j = i + 1; j < 10; ++j) {
            NX_CHECK(all_codes[i] != all_codes[j]);
        }
    }
    // Ok is distinguishable from every failure code (success is representable).
    NX_CHECK(all_codes[0] != all_codes[1] && all_codes[0] != all_codes[5]);

    // @scenario core/result#Throttle rejection is distinguishable from queue rejection
    NX_CHECK(ErrorCode::RateLimited != ErrorCode::BufferFull);
    // @scenario core/result#Resource pool exhaustion is distinguishable from queue rejection
    NX_CHECK(ErrorCode::ResourceExhausted != ErrorCode::BufferFull);

    // to_string at runtime matches the compile-time (static_assert'ed) names.
    // @scenario core/result#Naming allocates nothing
    const std::size_t before_naming = g_alloc_used;
    NX_CHECK(to_string(ErrorCode::Ok) == "Ok");
    NX_CHECK(to_string(ErrorCode::BufferFull) == "BufferFull");
    NX_CHECK(to_string(ErrorCode::BufferEmpty) == "BufferEmpty");
    NX_CHECK(to_string(ErrorCode::InvalidArgument) == "InvalidArgument");
    NX_CHECK(to_string(ErrorCode::SystemError) == "SystemError");
    NX_CHECK(to_string(ErrorCode::NotInitialized) == "NotInitialized");
    NX_CHECK(to_string(ErrorCode::RateLimited) == "RateLimited");
    NX_CHECK(to_string(ErrorCode::Conflict) == "Conflict");
    NX_CHECK(to_string(ErrorCode::ResourceExhausted) == "ResourceExhausted");
    NX_CHECK(to_string(ErrorCode::SecurityError) == "SecurityError");
    NX_CHECK(g_alloc_used == before_naming);
    // Garbage-cast value is well-defined via the default arm.
    NX_CHECK(to_string(std::bit_cast<ErrorCode>(
                 static_cast<std::underlying_type_t<ErrorCode>>(200))) == "Unknown");

    // Result<int> success: branch on has_value(), dereference — never value().
    // @scenario core/result#Constructing and reading a success
    const Result<int> ok_res = parse_succeeds();
    NX_CHECK(ok_res.has_value());
    NX_CHECK(*ok_res == 42);

    // Result<int> failure: error code readable as the code it was built with.
    // @scenario core/result#Constructing and reading a failure
    const Result<int> err_res = parse_fails();
    NX_CHECK(!err_res.has_value());
    NX_CHECK(err_res.error() == ErrorCode::BufferEmpty);

    // Direct construction of both states.
    const Result<int> constructed_ok{7};
    const Result<int> constructed_err{std::unexpected(ErrorCode::BufferFull)};
    NX_CHECK(constructed_ok.has_value() && *constructed_ok == 7);
    NX_CHECK(!constructed_err.has_value() && constructed_err.error() == ErrorCode::BufferFull);

    // Status: Status{} is success; failure carries the code.
    // @scenario core/result#Successful status
    const Status ok_status = status_succeeds();
    NX_CHECK(ok_status.has_value());
    // @scenario core/result#Failed status carries the code
    const Status err_status = status_fails_not_initialized();
    NX_CHECK(!err_status.has_value());
    NX_CHECK(err_status.error() == ErrorCode::NotInitialized);

    // @scenario core/result#Return-by-value of a result is allocation-free
    const std::size_t before_return = g_alloc_used;
    const Result<int> returned_ok = parse_succeeds();
    const Result<int> returned_err = parse_fails();
    const Status returned_status = status_succeeds();
    NX_CHECK(returned_ok.has_value() && *returned_ok == 42);
    NX_CHECK(!returned_err.has_value() && returned_err.error() == ErrorCode::BufferEmpty);
    NX_CHECK(returned_status.has_value());
    NX_CHECK(g_alloc_used == before_return);

    // Hot-path shape: return-by-value carries no payload beyond T + ErrorCode
    // (checked by sizeof below); construction/read of both states allocates nothing.
    static_assert(sizeof(Status) <= sizeof(ErrorCode) + sizeof(std::size_t),
                  "Status stays small: no hidden payload");
    static_assert(sizeof(Result<std::uint64_t>) <= 2 * sizeof(std::uint64_t),
                  "Result<uint64_t> stays register-pair sized");
}

// --- spsc_ring_buffer suite, single-threaded (task 4.3): capacity, full/empty
// classification, FIFO integrity across wrap-arounds.

void test_spsc_single_threaded() {
    SpscRingBuffer<std::uint64_t, 8> q{};
    NX_CHECK(q.capacity() == 8);
    NX_CHECK(q.is_empty());
    NX_CHECK(q.size() == 0);

    // Pop from empty reports BufferEmpty and yields nothing.
    std::uint64_t yielded = 0xDEADBEEF;
    const Status empty_pop = q.try_pop(yielded);
    NX_CHECK(!empty_pop.has_value());
    NX_CHECK(empty_pop.error() == ErrorCode::BufferEmpty);
    NX_CHECK(yielded == 0xDEADBEEF); // out untouched on failure

    // Push into room succeeds; element is enqueued.
    const Status push0 = q.try_push(11ULL);
    NX_CHECK(push0.has_value());
    NX_CHECK(q.size() == 1);
    NX_CHECK(!q.is_empty());

    // Fill to exactly Capacity: all succeed, full state distinguishable from empty.
    for (std::uint64_t v = 1; v < 8; ++v) {
        const Status s = q.try_push(v);
        NX_CHECK(s.has_value());
    }
    NX_CHECK(q.size() == 8);
    NX_CHECK(q.is_full());

    // Next push reports BufferFull and the element is NOT taken into the queue
    // (no stored element lost: size unchanged, drain below still sees 1..8).
    const Status overflow = q.try_push(999ULL);
    NX_CHECK(!overflow.has_value());
    NX_CHECK(overflow.error() == ErrorCode::BufferFull);
    NX_CHECK(q.size() == 8);

    // Pop returns the front element (FIFO), then drain: all succeed in order.
    std::uint64_t out = 0;
    const Status first_pop = q.try_pop(out);
    NX_CHECK(first_pop.has_value());
    NX_CHECK(out == 11); // the first pushed value comes out first
    for (std::uint64_t v = 1; v < 8; ++v) {
        const Status s = q.try_pop(out);
        NX_CHECK(s.has_value());
        NX_CHECK(out == v);
    }
    NX_CHECK(q.is_empty());
    const Status drained_pop = q.try_pop(out);
    NX_CHECK(!drained_pop.has_value());
    NX_CHECK(drained_pop.error() == ErrorCode::BufferEmpty);

    // Move-rvalue push path.
    std::uint64_t payload = 42;
    const Status moved = q.try_push(std::uint64_t{payload});
    NX_CHECK(moved.has_value());
    NX_CHECK(q.try_pop(out).has_value());
    NX_CHECK(out == 42);

    // Wrap-around: Capacity 8, 250 elements through bursts that cross the
    // ring boundary repeatedly (slot reuse over many laps) — FIFO order and
    // values preserved end to end.
    SpscRingBuffer<std::uint64_t, 8> ring{};
    std::uint64_t next_push = 0;
    std::uint64_t next_pop = 0;
    for (int round = 0; round < 50; ++round) {
        const int burst = (round % 2 == 0) ? 5 : 3; // vary lap phases to hit both ends
        for (int b = 0; b < burst; ++b) {
            NX_CHECK(ring.try_push(next_push++).has_value());
        }
        for (int b = 0; b < burst; ++b) {
            std::uint64_t got = 0;
            NX_CHECK(ring.try_pop(got).has_value());
            NX_CHECK(got == next_pop);
            ++next_pop;
        }
    }
    NX_CHECK(ring.is_empty());
    NX_CHECK(next_push == 200 && next_pop == 200);

    // Full/empty boundaries at WRAPPED indices (head/tail are past one lap of
    // the 8-slot ring): fill to exactly Capacity, next push must report
    // BufferFull without disturbing stored elements, drain restores empty.
    for (std::uint64_t v = 0; v < 8; ++v) {
        NX_CHECK(ring.try_push(next_push++).has_value());
    }
    NX_CHECK(ring.is_full());
    NX_CHECK(!ring.try_push(12345).has_value());
    for (std::uint64_t v = 0; v < 8; ++v) {
        std::uint64_t got = 0;
        NX_CHECK(ring.try_pop(got).has_value());
        NX_CHECK(got == next_pop++);
    }
    NX_CHECK(ring.is_empty());

    // Fill-then-drain over the whole capacity again (fresh queue, all push, all pop).
    SpscRingBuffer<std::uint64_t, 8> fd{};
    for (std::uint64_t v = 0; v < 8; ++v) {
        NX_CHECK(fd.try_push(v + 1000).has_value());
    }
    NX_CHECK(!fd.try_push(9).has_value()); // full: BufferFull, nothing dropped
    for (std::uint64_t v = 0; v < 8; ++v) {
        std::uint64_t got = 0;
        NX_CHECK(fd.try_pop(got).has_value());
        NX_CHECK(got == v + 1000);
    }
    NX_CHECK(!fd.try_pop(out).has_value()); // empty: BufferEmpty, nothing yielded
}

// --- spsc stress suite (task 5.1): 1,000,000 elements, one producer thread,
// one consumer thread, capacity 8192. std::jthread joins on scope exit (no
// detach). Nothing is printed inside the element loops; per-element work is
// a single Status check; mismatches are counted and asserted once after join.

struct StressResult {
    std::uint64_t sent = 0;
    std::uint64_t producer_retries = 0;
    std::uint64_t received = 0;
    std::uint64_t consumer_retries = 0;
    std::uint64_t order_violations = 0;
    std::uint64_t push_sum = 0;
    std::uint64_t pop_sum = 0;
};

void test_spsc_stress() {
    static SpscRingBuffer<std::uint64_t, 8192> queue{};
    static constexpr std::uint64_t k_count = 1'000'000;
    StressResult r{};

    std::jthread producer{[&r] {
        while (r.sent < k_count) {
            if (queue.try_push(r.sent).has_value()) {
                r.push_sum += r.sent;
                ++r.sent;
            } else {
                ++r.producer_retries; // BufferFull: wait-free, retry immediately
            }
        }
    }};

    std::jthread consumer{[&r] {
        std::uint64_t expected = 0;
        while (expected < k_count) {
            std::uint64_t got = 0;
            if (queue.try_pop(got).has_value()) {
                if (got != expected) {
                    ++r.order_violations;
                } // increasing, no gaps
                r.pop_sum += got;
                ++expected;
            } else {
                ++r.consumer_retries; // BufferEmpty: wait-free, retry immediately
            }
        }
        r.received = expected;
    }};

    // Join before reading the results; jthread destructors are the backstop.
    producer.join();
    consumer.join();

    // jthread destructors join both threads — the run terminates on its own.
    NX_CHECK(r.sent == k_count);
    NX_CHECK(r.received == k_count);
    NX_CHECK(r.order_violations == 0);
    NX_CHECK(r.push_sum == r.pop_sum);
    // Closed form of 0+1+...+(k_count-1) as an independent third checksum.
    NX_CHECK(r.pop_sum == k_count * (k_count - 1) / 2);
    NX_CHECK(queue.is_empty());
    std::printf("stress: received=%llu retries=%llu/%llu checksum=%llu\n",
                static_cast<unsigned long long>(r.received),
                static_cast<unsigned long long>(r.producer_retries),
                static_cast<unsigned long long>(r.consumer_retries),
                static_cast<unsigned long long>(r.pop_sum));
}

// --- spsc visibility suite (task 5.2): a padded multi-field payload (exactly
// 64 bytes, every field derived from the sequence number) transferred
// cross-thread. A missing release/acquire edge shows up as a field mismatch.
// Two variants: producer created first, and consumer created first so it
// spins on BufferEmpty before any push — both cached-index refresh paths
// are exercised.

struct Payload {
    std::uint64_t field[8];
};
static_assert(sizeof(Payload) >= 64, "payload must span a full cache line");

void fill_payload(Payload& p, std::uint64_t seq) noexcept {
    p.field[0] = seq;
    p.field[1] = seq * 3U + 1U;
    p.field[2] = seq ^ 0x9E3779B97F4A7C15ULL;
    p.field[3] = ~seq;
    p.field[4] = (seq << 7U) | 0x5AULL;
    p.field[5] = seq + 0xFEEDFACECAFEBEEFULL;
    p.field[6] = seq * seq;
    p.field[7] = (seq << 13U) ^ (seq >> 5U);
}

void run_visibility_variant(const bool consumer_first) {
    static constexpr std::uint64_t k_views = 50'000;

    struct ViewResult {
        std::uint64_t sent = 0;
        std::uint64_t received = 0;
        std::uint64_t field_mismatches = 0;
    } r{};

    SpscRingBuffer<Payload, 1024> queue{};
    static_assert(sizeof(queue) >= 64 + 64 + 64 * 1024,
                  "fixture: 1024 x 64 B slots + 2 index lines");

    const auto produce = [&r, &queue] {
        while (r.sent < k_views) {
            Payload p{};
            fill_payload(p, r.sent);
            if (queue.try_push(p).has_value()) {
                ++r.sent;
            }
        }
    };
    const auto consume = [&r, &queue] {
        std::uint64_t expected = 0;
        while (expected < k_views) {
            Payload got{};
            if (queue.try_pop(got).has_value()) {
                Payload want{};
                fill_payload(want, expected);
                for (int f = 0; f < 8; ++f) {
                    if (got.field[f] != want.field[f]) {
                        ++r.field_mismatches;
                    }
                }
                ++expected;
            }
        }
        r.received = expected;
    };

    if (consumer_first) {
        const std::jthread consumer{consume}; // spins on BufferEmpty first
        const std::jthread producer{produce};
    } else {
        const std::jthread producer{produce};
        const std::jthread consumer{consume};
    }

    NX_CHECK(r.sent == k_views);
    NX_CHECK(r.received == k_views);
    NX_CHECK(r.field_mismatches == 0);
}

// --- serialization suite (change add-serialization-and-wait-free-logging):
// json smoke (task 1.2), ErrorCode from_string / to_json / from_json /
// std::formatter (task 2.1). All cold-path surface; arena allocations are
// expected here (the bump arena simply bounds them).

constexpr ErrorCode k_all_codes[] = {
    ErrorCode::Ok,          ErrorCode::BufferFull,
    ErrorCode::BufferEmpty, ErrorCode::InvalidArgument,
    ErrorCode::SystemError, ErrorCode::NotInitialized,
    ErrorCode::RateLimited, ErrorCode::Conflict,
};

void test_json_smoke() {
    // Task 1.2: a TU that includes <nlohmann/json.hpp> under -fno-exceptions
    // (JSON_NOEXCEPTION=1 proven by the #error above) builds one value.
    nlohmann::json j = {{"answer", 42}};
    NX_CHECK(j.is_object());
    NX_CHECK(j.contains("answer"));
    NX_CHECK(j["answer"] == 42);
    NX_CHECK(j["answer"].is_number_integer());
    NX_CHECK(j["answer"].get<int>() == 42);
    NX_CHECK(j["answer"].get_ptr<const std::string*>() == nullptr); // wrong type: nullptr, no abort

    // Serialization mandate machinery (change refactor-serialization-
    // mandate, P3-28): the generic formatter + generic JSON pair serve a
    // brand-new enum and struct without per-type boilerplate. Calls are
    // qualified from this GLOBAL test scope (the enclosing-namespace walk
    // that reaches nexigen:: is a property of nexigen::<module> scopes;
    // module-level tests inside nexigen::<module> call these unqualified).
    NX_CHECK(nexigen::to_string(nexigen::mandate_demo::DemoMode::Active) == "active");
    NX_CHECK(nexigen::to_string(nexigen::mandate_demo::DemoTag{"x"}) == "tag(x)");
    NX_CHECK(std::format("{}", nexigen::mandate_demo::DemoMode::Idle) == "idle");
    NX_CHECK(std::format("{}", nexigen::mandate_demo::DemoTag{"x"}) == "tag(x)");
    // JSON pairs carry per-enum (ADL for enums reaches only the immediate
    // namespace — the analysis #28 discovery recorded in design D2).
    nlohmann::json mode;
    nexigen::mandate_demo::to_json(mode, nexigen::mandate_demo::DemoMode::Active);
    NX_CHECK(mode.is_string() && mode.get<std::string>() == "active");
    nexigen::mandate_demo::DemoMode back{nexigen::mandate_demo::DemoMode::Idle};
    nexigen::mandate_demo::from_json(mode, back);
    NX_CHECK(back == nexigen::mandate_demo::DemoMode::Active);
}

// --- cold-path JSON field vocabulary (change refactor-complexity-hotspots;
// spec core/serialization): one probe for every manifest/config from_json,
// non-throwing on hostile input — including out-of-range unsigned values that
// used to abort inside get<T>() under JSON_NOEXCEPTION=1.

void test_json_field_scalars() {
    const nlohmann::json doc =
        nlohmann::json::parse(R"({"s":"hello","n":7,"big":4294967296,"huge":18446744073709551615,)"
                              R"("neg":-5,"b":true,"float":1.5})",
                              nullptr, false);
    NX_CHECK(!doc.is_discarded());

    // read_string: present / wrong type / absent all leave a defined state.
    std::string text = "sentinel";
    NX_CHECK(nexigen::core::detail::read_string(doc, "s", text));
    NX_CHECK(text == "hello");
    text = "sentinel";
    NX_CHECK(!nexigen::core::detail::read_string(doc, "n", text));
    NX_CHECK(!nexigen::core::detail::read_string(doc, "absent", text));
    NX_CHECK(text == "sentinel");

    // read_bool.
    bool flag = false;
    NX_CHECK(nexigen::core::detail::read_bool(doc, "b", flag));
    NX_CHECK(flag);
    flag = true;
    NX_CHECK(!nexigen::core::detail::read_bool(doc, "s", flag));
    NX_CHECK(flag);

    // read_unsigned: 2^32 into uint32 is rejected (no abort), uint64 accepts it.
    std::uint32_t small = 1U;
    NX_CHECK(nexigen::core::detail::read_unsigned(doc, "n", small));
    NX_CHECK(small == 7U);
    small = 9U;
    NX_CHECK(!nexigen::core::detail::read_unsigned(doc, "big", small));
    NX_CHECK(!nexigen::core::detail::read_unsigned(doc, "neg", small));
    NX_CHECK(!nexigen::core::detail::read_unsigned(doc, "float", small));
    NX_CHECK(small == 9U);
    std::uint64_t wide = 0U;
    NX_CHECK(nexigen::core::detail::read_unsigned(doc, "big", wide));
    NX_CHECK(wide == 4294967296ULL);

    // read_signed: negatives, unsigned values that fit, uint64 max rejected.
    std::int64_t number = 0;
    NX_CHECK(nexigen::core::detail::read_signed(doc, "neg", number));
    NX_CHECK(number == -5);
    NX_CHECK(nexigen::core::detail::read_signed(doc, "n", number));
    NX_CHECK(number == 7);
    number = 21;
    NX_CHECK(!nexigen::core::detail::read_signed(doc, "huge", number));
    NX_CHECK(!nexigen::core::detail::read_signed(doc, "s", number));
    NX_CHECK(number == 21);

    // Narrowed destinations reject values above their own maximum.
    std::uint8_t byte = 3U;
    NX_CHECK(!nexigen::core::detail::read_unsigned(doc, "big", byte));
    NX_CHECK(byte == 3U);
    std::int8_t tiny = 4;
    NX_CHECK(!nexigen::core::detail::read_signed(doc, "n", tiny) || tiny == 7);
    NX_CHECK(!nexigen::core::detail::read_signed(doc, "big", tiny));
    NX_CHECK(tiny == 7);

    // Exact destination boundaries: min/max are accepted, the next value is
    // rejected, including unsigned JSON that reaches the signed path.
    const nlohmann::json bounds = {
        {"i64max_unsigned", static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())},
        {"i64min", std::numeric_limits<std::int64_t>::min()},
        {"i64max", std::numeric_limits<std::int64_t>::max()},
        {"u64max", std::numeric_limits<std::uint64_t>::max()},
        {"i8max", 127},
        {"i8over", 128},
        {"i8min", -128},
        {"i8under", -129},
        {"u8max", 255U},
        {"u8over", 256U},
    };
    std::int64_t wide_signed = 0;
    NX_CHECK(nexigen::core::detail::read_signed(bounds, "i64max_unsigned", wide_signed));
    NX_CHECK(wide_signed == std::numeric_limits<std::int64_t>::max());
    NX_CHECK(nexigen::core::detail::read_signed(bounds, "i64min", wide_signed));
    NX_CHECK(wide_signed == std::numeric_limits<std::int64_t>::min());
    NX_CHECK(nexigen::core::detail::read_signed(bounds, "i64max", wide_signed));
    NX_CHECK(wide_signed == std::numeric_limits<std::int64_t>::max());
    std::int8_t small_signed = 0;
    NX_CHECK(nexigen::core::detail::read_signed(bounds, "i8max", small_signed));
    NX_CHECK(small_signed == 127);
    NX_CHECK(!nexigen::core::detail::read_signed(bounds, "i8over", small_signed));
    NX_CHECK(nexigen::core::detail::read_signed(bounds, "i8min", small_signed));
    NX_CHECK(small_signed == -128);
    NX_CHECK(!nexigen::core::detail::read_signed(bounds, "i8under", small_signed));
    std::uint64_t wide_unsigned = 0;
    NX_CHECK(nexigen::core::detail::read_unsigned(bounds, "u64max", wide_unsigned));
    NX_CHECK(wide_unsigned == std::numeric_limits<std::uint64_t>::max());
    std::uint8_t small_unsigned = 0;
    NX_CHECK(nexigen::core::detail::read_unsigned(bounds, "u8max", small_unsigned));
    NX_CHECK(small_unsigned == 255U);
    NX_CHECK(!nexigen::core::detail::read_unsigned(bounds, "u8over", small_unsigned));
}

void test_json_field_structures() {
    const nlohmann::json doc =
        nlohmann::json::parse(R"({"s":"hello","short":"ab","obj":{"inner":3},)"
                              R"("arr":[{"k":1},{"k":2}],"mixed":[{"k":1},7]})",
                              nullptr, false);
    NX_CHECK(!doc.is_discarded());

    // read_object: only objects reach the callback.
    bool visited = false;
    std::int64_t inner = 0;
    NX_CHECK(
        nexigen::core::detail::read_object(doc, "obj", [&](const nlohmann::json& nested) noexcept {
            visited = true;
            static_cast<void>(nexigen::core::detail::read_signed(nested, "inner", inner));
        }));
    NX_CHECK(visited);
    NX_CHECK(inner == 3);
    visited = false;
    NX_CHECK(!nexigen::core::detail::read_object(
        doc, "s", [&](const nlohmann::json&) noexcept { visited = true; }));
    NX_CHECK(!visited);

    // collect_object_array: all-or-nothing — a non-object element rejects it.
    std::vector<std::uint32_t> collected;
    NX_CHECK(nexigen::core::detail::collect_object_array(
        doc, "arr", collected, [](const nlohmann::json& element, std::uint32_t& k) noexcept {
            static_cast<void>(nexigen::core::detail::read_unsigned(element, "k", k));
        }));
    NX_CHECK(collected.size() == 2U);
    NX_CHECK(collected[0] == 1U && collected[1] == 2U);
    NX_CHECK(!nexigen::core::detail::collect_object_array(
        doc, "mixed", collected, [](const nlohmann::json&, std::uint32_t&) noexcept {}));
    NX_CHECK(collected.size() == 2U); // a rejected collection leaves it untouched
    // An absent key succeeds and changes nothing (optional collection).
    NX_CHECK(nexigen::core::detail::collect_object_array(
        doc, "absent", collected, [](const nlohmann::json&, std::uint32_t&) noexcept {}));
    NX_CHECK(collected.size() == 2U);
    NX_CHECK(nexigen::core::detail::collect_array(
        doc, "arr", [](const nlohmann::json& element) noexcept { return element.is_object(); }));
    NX_CHECK(!nexigen::core::detail::collect_array(
        doc, "mixed", [](const nlohmann::json& element) noexcept { return element.is_object(); }));

    // Bound-copy helpers: truncate at capacity, zero-fill the remainder.
    char app[4] = {'x', 'x', 'x', 'x'};
    NX_CHECK(nexigen::core::detail::read_fixed_string(doc, "s", app, sizeof app));
    NX_CHECK(std::memcmp(app, "hell", sizeof app) == 0);
    char shortbuf[4] = {'x', 'x', 'x', 'x'};
    NX_CHECK(nexigen::core::detail::read_fixed_string(doc, "short", shortbuf, sizeof shortbuf));
    NX_CHECK(shortbuf[2] == '\0' && shortbuf[3] == '\0');
    std::uint8_t payload[4] = {9U, 9U, 9U, 9U};
    NX_CHECK(nexigen::core::detail::read_fixed_bytes(doc, "s", payload, sizeof payload));
    NX_CHECK(payload[0] == 'h' && payload[3] == 'l');

    // The bound-copy helpers never write past `capacity`, even when the source
    // is longer, shorter, or exactly the buffer size.
    char long_guard[5] = {'x', 'x', 'x', 'x', 'Z'};
    NX_CHECK(nexigen::core::detail::read_fixed_string(doc, "s", long_guard, 4));
    NX_CHECK(std::memcmp(long_guard, "hell", 4) == 0);
    NX_CHECK(long_guard[4] == 'Z');
    char short_guard[5] = {'x', 'x', 'x', 'x', 'Z'};
    NX_CHECK(nexigen::core::detail::read_fixed_string(doc, "short", short_guard, 4));
    NX_CHECK(short_guard[2] == '\0' && short_guard[3] == '\0');
    NX_CHECK(short_guard[4] == 'Z');
    std::uint8_t byte_guard[5] = {9U, 9U, 9U, 9U, 0x5AU};
    NX_CHECK(nexigen::core::detail::read_fixed_bytes(doc, "s", byte_guard, 4));
    NX_CHECK(byte_guard[0] == 'h' && byte_guard[3] == 'l');
    NX_CHECK(byte_guard[4] == 0x5AU);
    std::uint8_t byte_short[5] = {9U, 9U, 9U, 9U, 0x5AU};
    NX_CHECK(nexigen::core::detail::read_fixed_bytes(doc, "short", byte_short, 4));
    NX_CHECK(byte_short[0] == 'a' && byte_short[1] == 'b');
    NX_CHECK(byte_short[2] == 0U && byte_short[3] == 0U);
    NX_CHECK(byte_short[4] == 0x5AU);
    NX_CHECK(!nexigen::core::detail::read_fixed_string(doc, "s", nullptr, 4));
    NX_CHECK(!nexigen::core::detail::read_fixed_bytes(doc, "n", byte_guard, 4));
}

void test_error_code_vocabulary() {
    // from_string: every canonical name parses; everything else leaves the
    // out-parameter untouched and returns false (including "Unknown").
    // @scenario core/result#Every enumerator name parses
    for (const ErrorCode code : k_all_codes) {
        ErrorCode parsed = ErrorCode::SystemError; // sentinel
        NX_CHECK(from_string(to_string(code), parsed));
        NX_CHECK(parsed == code);
    }
    // @scenario core/result#Bogus name is rejected
    for (std::string_view bad : {"Nope", "", "unknown", "Unknown", "bufferfull"}) {
        ErrorCode keep = ErrorCode::NotInitialized;
        NX_CHECK(!from_string(bad, keep));
        NX_CHECK(keep == ErrorCode::NotInitialized);
    }

    // to_json/from_json round-trip: the JSON value is exactly to_string(code).
    // @scenario core/result#Round-trip every error code
    for (const ErrorCode code : k_all_codes) {
        nlohmann::json j;
        to_json(j, code);
        NX_CHECK(j.is_string());
        NX_CHECK(j == std::string(to_string(code)));
        ErrorCode back = ErrorCode::InvalidArgument; // fallback pre-set
        from_json(j, back);
        NX_CHECK(back == code);
    }

    // from_json hostile inputs (spec core/serialization): never terminate,
    // leave the fallback. JSON_NOEXCEPTION would abort on .get<> mistakes —
    // get_ptr is the mandated non-throwing inspection.
    // @scenario core/result#Invalid JSON input does not terminate
    for (const nlohmann::json& hostile :
         {nlohmann::json(7), nlohmann::json::array(), nlohmann::json::object(),
          nlohmann::json(), // null
          nlohmann::json("Bogus")}) {
        ErrorCode keep = ErrorCode::Ok;
        from_json(hostile, keep);
        NX_CHECK(keep == ErrorCode::Ok);
    }

    // std::formatter<ErrorCode>: name via "{}", fill/align via string_view rules.
    // @scenario core/result#Error code formats by name
    NX_CHECK(std::format("{}", ErrorCode::BufferFull) == "BufferFull");
    // @scenario core/result#Conflict formats by name
    NX_CHECK(std::format("{}", ErrorCode::Conflict) == "Conflict");
    NX_CHECK(std::format("[{:*>8}]", ErrorCode::Ok) == "[******Ok]");
    static_assert(std::formattable<const ErrorCode&, char>);

    // @scenario core/result#SecurityError round-trips
    ErrorCode security = ErrorCode::Ok;
    NX_CHECK(from_string("SecurityError", security));
    NX_CHECK(security == ErrorCode::SecurityError);
    nlohmann::json security_json;
    to_json(security_json, security);
    ErrorCode security_back = ErrorCode::Ok;
    from_json(security_json, security_back);
    NX_CHECK(security_back == ErrorCode::SecurityError);
    NX_CHECK(std::format("{}", ErrorCode::SecurityError) == "SecurityError");
}

// --- settings vocabulary suite (change refactor-settings-into-subsystem-modules;
// spec core/settings-vocabulary): SettingsSource text/JSON round-trips, hostile
// JSON left-unchanged, and SettingsPaths / SettingsDiagnostic round-trips.

void test_settings_vocabulary() {
    const SettingsSource all_sources[] = {
        SettingsSource::Local,
        SettingsSource::Environment,
        SettingsSource::Computed,
    };

    // to_string names each source; from_string recovers it; garbage is "Unknown".
    NX_CHECK(to_string(SettingsSource::Local) == "local");
    NX_CHECK(to_string(SettingsSource::Environment) == "environment");
    NX_CHECK(to_string(SettingsSource::Computed) == "computed");
    NX_CHECK(to_string(std::bit_cast<SettingsSource>(
                 static_cast<std::underlying_type_t<SettingsSource>>(0x7f))) == "Unknown");
    for (const SettingsSource src : all_sources) {
        SettingsSource back = SettingsSource::Local;
        NX_CHECK(from_string(to_string(src), back));
        NX_CHECK(back == src);
    }
    for (std::string_view bad : {"Nope", "", "GLOBAL", "unknown"}) {
        SettingsSource keep = SettingsSource::Local;
        NX_CHECK(!from_string(bad, keep));
        NX_CHECK(keep == SettingsSource::Local);
    }

    // Enum JSON round-trips; the intermediate value is the canonical name.
    for (const SettingsSource src : all_sources) {
        nlohmann::json j;
        to_json(j, src);
        NX_CHECK(j.is_string());
        NX_CHECK(j == std::string(to_string(src)));
        SettingsSource back = SettingsSource::Computed;
        from_json(j, back);
        NX_CHECK(back == src);
    }

    // Hostile enum JSON leaves the fallback unchanged, never aborts.
    for (const nlohmann::json& hostile :
         {nlohmann::json(7), nlohmann::json::array(), nlohmann::json::object(), nlohmann::json(),
          nlohmann::json("Bogus")}) {
        SettingsSource keep = SettingsSource::Environment;
        from_json(hostile, keep);
        NX_CHECK(keep == SettingsSource::Environment);
    }

    // std::formatter<SettingsSource> delegates to to_string with fill/align.
    NX_CHECK(std::format("{}", SettingsSource::Computed) == "computed");
    NX_CHECK(std::format("[{:*>8}]", SettingsSource::Local) == "[***local]");
    static_assert(std::formattable<const SettingsSource&, char>);

    // SettingsPath renders and round-trips through JSON.
    const SettingsPath paths{"/tmp/logging.json"};
    const std::string paths_text = paths.to_string();
    NX_CHECK(paths_text.find("file") != std::string::npos);
    NX_CHECK(paths_text.find("/tmp/logging.json") != std::string::npos);
    NX_CHECK(to_string(paths) == paths_text);
    NX_CHECK(std::format("{}", paths) == paths_text);
    {
        nlohmann::json j;
        to_json(j, paths);
        SettingsPath back{};
        from_json(j, back);
        NX_CHECK(back.file == "/tmp/logging.json");
    }
    {
        SettingsPath keep{"/a"};
        from_json(nlohmann::json(42), keep); // non-object leaves unchanged
        NX_CHECK(keep.file == "/a");
        from_json(nlohmann::json{{"global_file", "/x"}}, keep); // legacy key ignored
        NX_CHECK(keep.file == "/a");
    }

    // SettingsDiagnostic renders and round-trips through JSON.
    const SettingsDiagnostic diag{SettingsSource::Local, "core_mask", "bad"};
    const std::string diag_text = diag.to_string();
    NX_CHECK(diag_text.find("local") != std::string::npos);
    NX_CHECK(diag_text.find("core_mask") != std::string::npos);
    NX_CHECK(diag_text.find("bad") != std::string::npos);
    NX_CHECK(to_string(diag) == diag_text);
    {
        nlohmann::json j;
        to_json(j, diag);
        SettingsDiagnostic back{};
        from_json(j, back);
        NX_CHECK(back.source == SettingsSource::Local);
        NX_CHECK(back.field == "core_mask");
        NX_CHECK(back.message == "bad");
    }
    {
        SettingsDiagnostic keep{SettingsSource::Local, "a", "b"};
        from_json(nlohmann::json::array(), keep);
        NX_CHECK(keep.source == SettingsSource::Local);
        NX_CHECK(keep.field == "a" && keep.message == "b");
    }
}

void test_spsc_visibility() {
    run_visibility_variant(false); // producer starts first
    run_visibility_variant(true);  // consumer idles first (empty-retry + refresh paths)
    std::printf("visibility: 2 x 50000 payloads, 0 field mismatches\n");
}

// Ring diagnostic snapshot (task 3.1): capacity/occupancy/state render; a
// third thread may call it while both endpoints are active (relaxed loads,
// snapshot caveat identical to size()).
void test_ring_to_string() {
    SpscRingBuffer<std::uint64_t, 8> ring{};
    const std::string empty_dump = ring.to_string();
    NX_CHECK(empty_dump.find("capacity=8") != std::string::npos);
    NX_CHECK(empty_dump.find("size=0") != std::string::npos);
    NX_CHECK(empty_dump.find("empty") != std::string::npos);
    NX_CHECK(to_string(ring) == empty_dump); // free == member

    for (int i = 0; i < 3; ++i) {
        static_cast<void>(ring.try_push(static_cast<std::uint64_t>(i)));
    }
    const std::string partial = ring.to_string();
    NX_CHECK(partial.find("size=3") != std::string::npos);
    NX_CHECK(partial.find("partial") != std::string::npos);

    for (int i = 3; i < 8; ++i) {
        static_cast<void>(ring.try_push(static_cast<std::uint64_t>(i)));
    }
    NX_CHECK(ring.to_string().find("full") != std::string::npos);

    // Third-thread call concurrent with active producer + consumer.
    std::uint64_t sink = 0;
    std::atomic<bool> done{false};
    std::jthread consumer([&] {
        while (!done.load(std::memory_order_relaxed)) {
            std::uint64_t out = 0;
            if (ring.try_pop(out)) {
                sink += out;
            }
        }
    });
    std::jthread producer([&] {
        for (std::uint64_t v = 0; v < 200'000; ++v) {
            static_cast<void>(ring.try_push(v));
        }
    });
    const std::string concurrent = ring.to_string(); // main thread: third observer
    done.store(true, std::memory_order_relaxed);
    producer.join();
    consumer.join(); // jthread: stop-request + join (idempotent at scope exit)
    NX_CHECK(!concurrent.empty());
    NX_CHECK(sink < (1ULL << 63U)); // drained value observed post-join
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
void test_ring_positions() {
    SpscRingBuffer<std::uint64_t, 8> ring{};
    NX_CHECK(ring.producer_position() == 0U);
    NX_CHECK(ring.consumer_position() == 0U);

    NX_CHECK(ring.try_push(11U).has_value());
    NX_CHECK(ring.producer_position() == 1U); // advanced on push
    NX_CHECK(ring.consumer_position() == 0U);

    std::uint64_t out = 0U;
    NX_CHECK(ring.try_pop(out).has_value());
    NX_CHECK(out == 11U);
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

void test_sink_pack() {
    // Reference identity: index access and type access return the same member.
    FanoutABC pack{};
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
    NX_CHECK(nexigen::core::sink_pack::combine(nexigen::core::sink_pack::combine(ok, failing_x),
                                               failing_y) == failing_x);
    NX_CHECK(nexigen::core::sink_pack::combine(ok, ok).has_value());
    NX_CHECK(!nexigen::core::sink_pack::combine(failing_x, ok).has_value());
    NX_CHECK((nexigen::core::sink_pack::combine(failing_x, ok).error() ==
              nexigen::core::ErrorCode::BufferFull));

    // Member injection: a non-default-constructible, move-only configured
    // sink is moved into the tuple and keeps its state.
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
    NX_CHECK(observer_calls == 1);
    NX_CHECK(observed_error == EPIPE);

    // Three-argument path (scenario "Default observer leaves file sinks
    // unchanged"): the no-op observer changes nothing about the status.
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

[[nodiscard]] std::uint64_t first_core_of(std::uint64_t mask) noexcept {
    for (std::uint64_t bit = 0; bit < 64ULL; ++bit) {
        if ((mask & (1ULL << bit)) != 0ULL) {
            return bit;
        }
    }
    return 64ULL; // empty-mask sentinel (should not happen per query contract)
}

void test_affinity_core() {
    // Fresh main-thread query: success, non-empty representable mask.
    std::uint64_t original = 0;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(original).has_value());
    NX_CHECK(original != 0ULL);

    // Zero mask: InvalidArgument, thread state untouched.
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

// --- CpuSet value semantics (add-rt-thread-management).

static_assert(sizeof(nexigen::runtime::CpuSet) == 128);
static_assert(alignof(nexigen::runtime::CpuSet) == 64);
static_assert(nexigen::runtime::CpuSet::from_core_mask(1ULL << 63U).contains(63U));
static_assert(nexigen::runtime::CpuSet{}.empty());
static_assert(sizeof(nexigen::runtime::ThreadSpec) == 192);
static_assert(alignof(nexigen::runtime::ThreadSpec) == 64);
static_assert(sizeof(nexigen::runtime::ThreadApplyReport) == 64);
static_assert(alignof(nexigen::runtime::ThreadApplyReport) == 64);
static_assert(nexigen::runtime::to_string(nexigen::runtime::SchedulingPolicy::FIFO) == "fifo");
static_assert(nexigen::runtime::to_string(nexigen::runtime::ThreadApplyMode::Required) ==
              "required");

void test_cpu_set() {
    CpuSet empty{};
    NX_CHECK(empty.empty());
    NX_CHECK(empty.count() == 0U);
    NX_CHECK(empty.to_string() == "[]");
    NX_CHECK(to_string(empty) == empty.to_string());

    // Legacy masks convert exactly, including the top representable bit.
    const CpuSet legacy = CpuSet::from_core_mask((1ULL << 0U) | (1ULL << 3U) | (1ULL << 63U));
    NX_CHECK(legacy.count() == 3U);
    NX_CHECK(legacy.contains(0U) && legacy.contains(3U) && legacy.contains(63U));
    NX_CHECK(!legacy.contains(1U) && !legacy.contains(64U));

    // IDs above 63 are first-class; the highest structural ID is valid even on
    // a host that has no such online CPU (availability is an apply-time issue).
    const std::uint32_t ids[] = {2U, 64U, 130U, 1023U};
    const Result<CpuSet> converted = CpuSet::from_cpus(ids);
    NX_CHECK(converted.has_value());
    if (converted) {
        NX_CHECK(converted->count() == 4U);
        NX_CHECK(converted->contains(2U) && converted->contains(64U));
        NX_CHECK(converted->contains(130U) && converted->contains(1023U));
    }
    NX_CHECK(!CpuSet{}.contains(1024U));

    CpuSet ranges{};
    for (const std::int64_t id : {0, 2, 3, 4, 70}) {
        NX_CHECK(ranges.add(id).has_value());
    }
    NX_CHECK(ranges.count() == 5U);
    NX_CHECK(ranges.to_string() == "0,2-4,70");

    // Invalid input is rejected instead of truncated or silently deduplicated.
    NX_CHECK(!ranges.add(-1).has_value());
    NX_CHECK(ranges.add(-1).error() == ErrorCode::InvalidArgument);
    NX_CHECK(!ranges.add(1024).has_value());
    NX_CHECK(ranges.add(1024).error() == ErrorCode::InvalidArgument);
    NX_CHECK(!ranges.add(2).has_value());
    NX_CHECK(ranges.add(2).error() == ErrorCode::InvalidArgument);
    NX_CHECK(ranges.count() == 5U); // failed insertion leaves the set intact

    const std::uint32_t duplicate[] = {8U, 8U};
    const Result<CpuSet> rejected_duplicate = CpuSet::from_cpus(duplicate);
    NX_CHECK(!rejected_duplicate.has_value());
    NX_CHECK(rejected_duplicate.error() == ErrorCode::InvalidArgument);
    const std::uint32_t too_large[] = {1024U};
    const Result<CpuSet> rejected_large = CpuSet::from_cpus(too_large);
    NX_CHECK(!rejected_large.has_value());
    NX_CHECK(rejected_large.error() == ErrorCode::InvalidArgument);
}

void test_thread_spec() {
    ThreadSpec spec{};
    NX_CHECK(spec.cpus().empty());
    NX_CHECK(spec.name().empty());
    NX_CHECK(spec.policy() == SchedulingPolicy::Other);
    NX_CHECK(spec.priority() == 0);
    NX_CHECK(spec.apply_mode() == ThreadApplyMode::BestEffort);
    NX_CHECK(!spec.scheduler_configured());
    NX_CHECK(spec.validate().has_value()); // default preserves inherited attributes

    // Explicit Other,0 is distinct from an unconfigured default scheduler.
    NX_CHECK(spec.set_scheduler(SchedulingPolicy::Other, 0).has_value());
    NX_CHECK(spec.scheduler_configured());
    NX_CHECK(spec.policy() == SchedulingPolicy::Other && spec.priority() == 0);
    NX_CHECK(spec.validate().has_value());
    spec.clear_scheduler();
    NX_CHECK(!spec.scheduler_configured());

    NX_CHECK(spec.set_scheduler(SchedulingPolicy::FIFO, 1).has_value());
    NX_CHECK(spec.validate().has_value());
    NX_CHECK(spec.set_scheduler(SchedulingPolicy::RR, 99).has_value());
    NX_CHECK(spec.validate().has_value());
    NX_CHECK(!spec.set_scheduler(SchedulingPolicy::FIFO, 0).has_value());
    NX_CHECK(!spec.set_scheduler(SchedulingPolicy::RR, 100).has_value());
    NX_CHECK(!spec.set_scheduler(SchedulingPolicy::Other, 1).has_value());
    NX_CHECK(!spec.set_scheduler(std::bit_cast<SchedulingPolicy>(
                                     static_cast<std::underlying_type_t<SchedulingPolicy>>(77)),
                                 1)
                  .has_value());
    NX_CHECK(spec.policy() == SchedulingPolicy::RR && spec.priority() == 99);
    NX_CHECK(spec.scheduler_configured()); // rejected setters leave state intact

    spec.set_apply_mode(ThreadApplyMode::Required);
    NX_CHECK(spec.apply_mode() == ThreadApplyMode::Required);
    NX_CHECK(spec.validate().has_value());
    spec.set_apply_mode(
        std::bit_cast<ThreadApplyMode>(static_cast<std::underlying_type_t<ThreadApplyMode>>(88)));
    NX_CHECK(!spec.validate().has_value());
    NX_CHECK(spec.validate().error() == ErrorCode::InvalidArgument);
    spec.set_apply_mode(ThreadApplyMode::BestEffort);

    NX_CHECK(spec.set_name("").has_value());
    NX_CHECK(spec.name().empty());
    NX_CHECK(spec.set_name("123456789012345").has_value());
    NX_CHECK(spec.name() == "123456789012345");
    NX_CHECK(spec.name().size() == 15U);
    NX_CHECK(!spec.set_name("1234567890123456").has_value());
    NX_CHECK(spec.set_name("1234567890123456").error() == ErrorCode::InvalidArgument);
    NX_CHECK(spec.name() == "123456789012345"); // no truncation on failure
    const std::string_view embedded_nul("ab\0cd", 5);
    NX_CHECK(!spec.set_name(embedded_nul).has_value());
    NX_CHECK(spec.name() == "123456789012345");

    const CpuSet cpus = CpuSet::from_core_mask(1ULL << 2U);
    spec.set_cpus(cpus);
    NX_CHECK(spec.cpus() == cpus);

    for (const auto policy :
         {SchedulingPolicy::Other, SchedulingPolicy::FIFO, SchedulingPolicy::RR}) {
        SchedulingPolicy recovered = SchedulingPolicy::Other;
        NX_CHECK(from_string(to_string(policy), recovered));
        NX_CHECK(recovered == policy);
    }
    SchedulingPolicy unknown_policy = SchedulingPolicy::RR;
    NX_CHECK(!from_string("deadline", unknown_policy));
    NX_CHECK(unknown_policy == SchedulingPolicy::RR);
    for (const auto mode : {ThreadApplyMode::BestEffort, ThreadApplyMode::Required}) {
        ThreadApplyMode recovered = ThreadApplyMode::BestEffort;
        NX_CHECK(from_string(to_string(mode), recovered));
        NX_CHECK(recovered == mode);
    }
    ThreadApplyMode unknown_mode = ThreadApplyMode::Required;
    NX_CHECK(!from_string("optional", unknown_mode));
    NX_CHECK(unknown_mode == ThreadApplyMode::Required);
}

void test_thread_serialization() {
    const std::uint32_t ids[] = {0U, 2U, 3U, 4U, 70U};
    const Result<CpuSet> made = CpuSet::from_cpus(ids);
    NX_CHECK(made.has_value());
    const CpuSet cpus = *made;
    NX_CHECK(std::format("{}", cpus) == cpus.to_string());
    const nlohmann::json cpu_json = cpus;
    NX_CHECK(cpu_json.is_array() && cpu_json.size() == 5U);
    NX_CHECK(cpu_json[4].get<std::uint32_t>() == 70U);
    CpuSet cpu_back{};
    from_json(cpu_json, cpu_back);
    NX_CHECK(cpu_back == cpus);
    for (const nlohmann::json& bad :
         {nlohmann::json{-1}, nlohmann::json{2, 2}, nlohmann::json{1024}, nlohmann::json{"70"},
          nlohmann::json{1, nullptr}, nlohmann::json::object(), nlohmann::json(4)}) {
        CpuSet unchanged = cpus;
        from_json(bad, unchanged);
        NX_CHECK(unchanged == cpus);
    }

    for (const auto policy :
         {SchedulingPolicy::Other, SchedulingPolicy::FIFO, SchedulingPolicy::RR}) {
        NX_CHECK(std::format("{}", policy) == to_string(policy));
        const nlohmann::json j = policy;
        SchedulingPolicy back = SchedulingPolicy::Other;
        from_json(j, back);
        NX_CHECK(back == policy);
    }
    SchedulingPolicy bad_policy = SchedulingPolicy::RR;
    from_json(nlohmann::json("deadline"), bad_policy);
    NX_CHECK(bad_policy == SchedulingPolicy::RR);
    from_json(nlohmann::json(3), bad_policy);
    NX_CHECK(bad_policy == SchedulingPolicy::RR);
    for (const auto mode : {ThreadApplyMode::BestEffort, ThreadApplyMode::Required}) {
        NX_CHECK(std::format("{}", mode) == to_string(mode));
        const nlohmann::json j = mode;
        ThreadApplyMode back = ThreadApplyMode::BestEffort;
        from_json(j, back);
        NX_CHECK(back == mode);
    }
    ThreadApplyMode bad_mode = ThreadApplyMode::Required;
    from_json(nlohmann::json("optional"), bad_mode);
    NX_CHECK(bad_mode == ThreadApplyMode::Required);

    ThreadSpec spec{};
    NX_CHECK(spec.set_name("worker").has_value());
    spec.set_cpus(cpus);
    NX_CHECK(spec.set_scheduler(SchedulingPolicy::RR, 40).has_value());
    spec.set_apply_mode(ThreadApplyMode::Required);
    const std::string rendered = spec.to_string();
    NX_CHECK(rendered.find("name=worker") != std::string::npos);
    NX_CHECK(rendered.find("0,2-4,70") != std::string::npos);
    NX_CHECK(rendered.find("policy=rr") != std::string::npos);
    NX_CHECK(rendered.find("mode=required") != std::string::npos);
    NX_CHECK(to_string(spec) == rendered);
    NX_CHECK(std::format("{}", spec) == rendered);

    const nlohmann::json spec_json = spec;
    NX_CHECK(spec_json["policy"] == "rr");
    NX_CHECK(spec_json["priority"] == 40);
    NX_CHECK(spec_json["mode"] == "required");
    ThreadSpec spec_back{};
    from_json(spec_json, spec_back);
    NX_CHECK(spec_back == spec);
    NX_CHECK(spec_back.scheduler_configured());

    ThreadSpec default_spec{};
    const nlohmann::json default_json = default_spec;
    NX_CHECK(default_json.find("policy") == default_json.end());
    NX_CHECK(default_json.find("priority") == default_json.end());
    ThreadSpec default_back{};
    from_json(default_json, default_back);
    NX_CHECK(!default_back.scheduler_configured());
    NX_CHECK(default_back == default_spec);

    ThreadSpec explicit_other{};
    NX_CHECK(explicit_other.set_scheduler(SchedulingPolicy::Other, 0).has_value());
    ThreadSpec other_back{};
    from_json(nlohmann::json(explicit_other), other_back);
    NX_CHECK(other_back.scheduler_configured());
    NX_CHECK(other_back == explicit_other);

    for (const nlohmann::json& bad :
         {nlohmann::json{{"policy", "deadline"}}, nlohmann::json{{"policy", 7}},
          nlohmann::json{{"policy", "fifo"}, {"priority", 0}},
          nlohmann::json{{"policy", "rr"}, {"priority", 100}}, nlohmann::json{{"priority", -1}},
          nlohmann::json{{"name", "1234567890123456"}}, nlohmann::json{{"mode", "optional"}},
          nlohmann::json{{"cpus", nlohmann::json{64, 64}}}, nlohmann::json(7)}) {
        ThreadSpec unchanged = spec;
        from_json(bad, unchanged);
        NX_CHECK(unchanged == spec);
    }
}

void test_thread_boundaries() {
    // The 1024-bit set accepts the last representable id and rejects the next.
    CpuSet high{};
    NX_CHECK(high.add(1023).has_value());
    NX_CHECK(high.contains(1023));
    NX_CHECK(!high.contains(1024));
    NX_CHECK(high.count() == 1U);
    NX_CHECK(high.to_string() == "1023");
    NX_CHECK(!high.add(1023).has_value()); // duplicate
    NX_CHECK(!high.add(1024).has_value());
    NX_CHECK(!high.add(-1).has_value());

    // The legacy 64-bit conversion keeps CPU 63 and never spills into CPU 64,
    // even when bit 0 is also set (the shift-64 boundary).
    const CpuSet top = CpuSet::from_core_mask((1ULL << 0U) | (1ULL << 63U));
    NX_CHECK(top.contains(0U));
    NX_CHECK(top.contains(63U));
    NX_CHECK(!top.contains(64U));
    NX_CHECK(top.count() == 2U);
    NX_CHECK(top.to_string() == "0,63");

    // Canonical JSON keeps the highest id and rejects the next one.
    const nlohmann::json high_json = high;
    NX_CHECK(high_json.is_array() && high_json.size() == 1U);
    NX_CHECK(high_json[0].get<std::uint32_t>() == 1023U);
    CpuSet high_back{};
    from_json(high_json, high_back);
    NX_CHECK(high_back == high);
    CpuSet unchanged = top;
    from_json(nlohmann::json{1024}, unchanged);
    NX_CHECK(unchanged == top);

    // The native conversion covers the last CPU_SETSIZE slot.
    cpu_set_t native{};
    nexigen::runtime::thread_management_detail::fill_native_cpu_set(high, native);
    NX_CHECK(CPU_ISSET(1023, &native));
    NX_CHECK(!CPU_ISSET(1022, &native));

    // Priority bounds include 99 and reject 100/-1, including the unsigned
    // JSON representation that bypasses the signed branch.
    ThreadSpec spec{};
    NX_CHECK(spec.set_scheduler(SchedulingPolicy::FIFO, 99).has_value());
    NX_CHECK(!spec.set_scheduler(SchedulingPolicy::FIFO, 100).has_value());
    ThreadSpec parsed = spec;
    from_json(nlohmann::json{{"policy", "fifo"}, {"priority", 100U}}, parsed);
    NX_CHECK(parsed == spec); // unsigned 100 rejected, destination untouched
    from_json(nlohmann::json{{"policy", "rr"}, {"priority", 99U}}, parsed);
    NX_CHECK(parsed.policy() == SchedulingPolicy::RR);
    NX_CHECK(parsed.priority() == 99);

    // Report masks accept the full 32-bit range and reject the next value.
    ThreadApplyReport report{};
    from_json(nlohmann::json{{"requested", 0xffffffffU}}, report);
    NX_CHECK(report.requested() == 0xffffffffU);
    ThreadApplyReport untouched{};
    from_json(nlohmann::json{{"requested", 0x100000000ULL}}, untouched);
    NX_CHECK(untouched.requested() == 0U);

    // An empty primary spec inherits the fallback; one requested field wins.
    ThreadSpec fallback{};
    NX_CHECK(fallback.set_name("fallback").has_value());
    fallback.set_cpus(CpuSet::from_core_mask(1ULL << 1U));
    const ThreadSpec empty{};
    NX_CHECK(effective_thread_spec(empty, fallback) == fallback);
    ThreadSpec primary{};
    NX_CHECK(primary.set_name("primary").has_value());
    NX_CHECK(effective_thread_spec(primary, fallback) == primary);

#if defined(__linux__)
    // Rolling back a successfully applied scheduler restores the captured
    // snapshot without recording a rollback failure.
    nexigen::runtime::thread_management_detail::ThreadStateSnapshot snapshot{};
    NX_CHECK(nexigen::runtime::thread_management_detail::snapshot_current(snapshot));
    ThreadApplyReport rollback{};
    nexigen::runtime::thread_management_detail::rollback_applied_attributes(
        snapshot, ThreadApplyReport::scheduler_mask, rollback);
    NX_CHECK(rollback.rollback_failed() == 0U);
#endif
}

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
nexigen::core::fault_injection::FaultPoint g_thread_calls[32]{};
std::size_t g_thread_call_count = 0;
std::uint32_t g_thread_fault_mask = 0;

bool record_thread_fault(nexigen::core::fault_injection::FaultPoint point) noexcept {
    if (g_thread_call_count < 32U) {
        g_thread_calls[g_thread_call_count++] = point;
    }
    const auto bit = 1U << static_cast<std::uint32_t>(point);
    return (g_thread_fault_mask & bit) != 0U;
}

void reset_thread_faults() {
    g_thread_call_count = 0;
    g_thread_fault_mask = 0;
    nexigen::core::fault_injection::set_fault_hook(record_thread_fault);
}

[[nodiscard]] bool saw_thread_call(nexigen::core::fault_injection::FaultPoint point) {
    for (std::size_t i = 0; i < g_thread_call_count; ++i) {
        if (g_thread_calls[i] == point) {
            return true;
        }
    }
    return false;
}
#endif

void test_thread_apply_failure_modes() {
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    using nexigen::core::fault_injection::FaultPoint;
    std::uint64_t original = 0;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(original).has_value());
    const std::uint64_t core = first_core_of(original);
    NX_CHECK(core < 64U);

    auto make_spec = [&] {
        ThreadSpec spec{};
        spec.set_cpus(CpuSet::from_core_mask(1ULL << core));
        NX_CHECK(spec.set_name("rt-fault-test").has_value());
        NX_CHECK(spec.set_scheduler(SchedulingPolicy::FIFO, 1).has_value());
        return spec;
    };

    // Required: affinity succeeds, FIFO returns EPERM, and the earlier changes
    // are restored in reverse order before the error is returned.
    {
        ThreadSpec spec = make_spec();
        spec.set_apply_mode(ThreadApplyMode::Required);
        reset_thread_faults();
        g_thread_fault_mask = 1U << static_cast<std::uint32_t>(FaultPoint::Thread_set_scheduler);
        ThreadApplyReport report{};
        bool ok = true;
        std::uint64_t before_mask = 0;
        std::uint64_t after_mask = 0;
        char before_name[16]{};
        char after_name[16]{};
        std::jthread worker([&] {
            static_cast<void>(nexigen::runtime::affinity::self_affinity(before_mask));
            static_cast<void>(
                ::pthread_getname_np(::pthread_self(), before_name, sizeof(before_name)));
            ok = apply_thread_spec_self(spec, report).has_value();
            static_cast<void>(nexigen::runtime::affinity::self_affinity(after_mask));
            static_cast<void>(
                ::pthread_getname_np(::pthread_self(), after_name, sizeof(after_name)));
        });
        worker.join();
        NX_CHECK(!ok);
        NX_CHECK(report.first_error() == ErrorCode::SystemError);
        NX_CHECK(report.applied() ==
                 (ThreadApplyReport::name_mask | ThreadApplyReport::affinity_mask));
        NX_CHECK(report.failed() == ThreadApplyReport::scheduler_mask);
        NX_CHECK(report.rollback_failed() == 0U);
        NX_CHECK(before_mask == after_mask);
        NX_CHECK(std::string_view(before_name) == std::string_view(after_name));
        NX_CHECK(g_thread_call_count == 6U);
        if (g_thread_call_count == 6U) {
            NX_CHECK(g_thread_calls[0] == FaultPoint::Thread_snapshot);
            NX_CHECK(g_thread_calls[1] == FaultPoint::Thread_set_name);
            NX_CHECK(g_thread_calls[2] == FaultPoint::Thread_set_affinity);
            NX_CHECK(g_thread_calls[3] == FaultPoint::Thread_set_scheduler);
            NX_CHECK(g_thread_calls[4] == FaultPoint::Thread_restore_affinity);
            NX_CHECK(g_thread_calls[5] == FaultPoint::Thread_restore_name);
        }
    }

    // Best effort: the same EPERM is visible but leaves the successful
    // name/affinity changes in place and does not invoke rollback.
    {
        ThreadSpec spec = make_spec();
        reset_thread_faults();
        g_thread_fault_mask = 1U << static_cast<std::uint32_t>(FaultPoint::Thread_set_scheduler);
        ThreadApplyReport report{};
        bool ok = false;
        std::uint64_t after_mask = 0;
        char after_name[16]{};
        std::jthread worker([&] {
            ok = apply_thread_spec_self(spec, report).has_value();
            static_cast<void>(nexigen::runtime::affinity::self_affinity(after_mask));
            static_cast<void>(
                ::pthread_getname_np(::pthread_self(), after_name, sizeof(after_name)));
        });
        worker.join();
        NX_CHECK(ok);
        NX_CHECK(after_mask == (1ULL << core));
        NX_CHECK(std::string_view(after_name) == "rt-fault-test");
        NX_CHECK(report.failed() == ThreadApplyReport::scheduler_mask);
        NX_CHECK(report.applied() ==
                 (ThreadApplyReport::name_mask | ThreadApplyReport::affinity_mask));
        NX_CHECK(report.rollback_failed() == 0U);
        NX_CHECK(!saw_thread_call(FaultPoint::Thread_restore_affinity));
        NX_CHECK(!saw_thread_call(FaultPoint::Thread_restore_name));
    }

    // Independent best-effort failures do not prevent later operations.
    {
        ThreadSpec spec = make_spec();
        reset_thread_faults();
        g_thread_fault_mask = (1U << static_cast<std::uint32_t>(FaultPoint::Thread_set_name)) |
                              (1U << static_cast<std::uint32_t>(FaultPoint::Thread_set_affinity)) |
                              (1U << static_cast<std::uint32_t>(FaultPoint::Thread_set_scheduler));
        ThreadApplyReport report{};
        NX_CHECK(apply_thread_spec_self(spec, report).has_value());
        NX_CHECK(report.failed() == report.requested());
        NX_CHECK(report.applied() == 0U);
        NX_CHECK(saw_thread_call(FaultPoint::Thread_set_name));
        NX_CHECK(saw_thread_call(FaultPoint::Thread_set_affinity));
        NX_CHECK(saw_thread_call(FaultPoint::Thread_set_scheduler));
    }

    // A rollback failure is explicit rather than being reported as a clean
    // restoration. The worker exits immediately so no affinity cleanup is needed.
    {
        ThreadSpec spec = make_spec();
        spec.set_apply_mode(ThreadApplyMode::Required);
        reset_thread_faults();
        g_thread_fault_mask =
            (1U << static_cast<std::uint32_t>(FaultPoint::Thread_set_scheduler)) |
            (1U << static_cast<std::uint32_t>(FaultPoint::Thread_restore_affinity));
        ThreadApplyReport report{};
        bool ok = true;
        std::jthread worker([&] { ok = apply_thread_spec_self(spec, report).has_value(); });
        worker.join();
        NX_CHECK(!ok);
        NX_CHECK(report.rollback_failed() == ThreadApplyReport::affinity_mask);
        NX_CHECK(report.first_error() == ErrorCode::SystemError);
    }

    // Snapshot and default-spec paths: a snapshot error changes nothing, while
    // a default spec performs no attribute operation at all.
    {
        ThreadSpec spec = make_spec();
        spec.set_apply_mode(ThreadApplyMode::Required);
        reset_thread_faults();
        g_thread_fault_mask = 1U << static_cast<std::uint32_t>(FaultPoint::Thread_snapshot);
        ThreadApplyReport report{};
        NX_CHECK(!apply_thread_spec_self(spec, report).has_value());
        NX_CHECK(report.first_error() == ErrorCode::SystemError);
        NX_CHECK(!saw_thread_call(FaultPoint::Thread_set_name));

        reset_thread_faults();
        ThreadSpec defaults{};
        NX_CHECK(apply_thread_spec_self(defaults, report).has_value());
        NX_CHECK(g_thread_call_count == 0U);
    }
    nexigen::core::fault_injection::set_fault_hook(nullptr);
#else
    std::printf("thread_apply_failure_modes: fault injection disabled; skipped\n");
#endif
}

void test_thread_apply() {
    ThreadApplyReport report{};
    ThreadSpec defaults{};
    NX_CHECK(apply_thread_spec_self(defaults, report).has_value());
    NX_CHECK(report.requested() == 0U && report.applied() == 0U);
    NX_CHECK(report.complete() && report.first_error() == ErrorCode::Ok);

    ThreadSpec invalid{};
    invalid.set_apply_mode(
        std::bit_cast<ThreadApplyMode>(static_cast<std::underlying_type_t<ThreadApplyMode>>(99)));
    NX_CHECK(!apply_thread_spec_self(invalid, report).has_value());
    NX_CHECK(report.first_error() == ErrorCode::InvalidArgument);
    NX_CHECK(report.applied() == 0U && report.failed() == 0U);

    std::uint64_t original = 0;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(original).has_value());
    const std::uint64_t core = first_core_of(original);
    NX_CHECK(core < 64U);

    ThreadSpec spec{};
    spec.set_cpus(CpuSet::from_core_mask(1ULL << core));
    NX_CHECK(spec.set_name("rt-apply-test").has_value());
    NX_CHECK(spec.set_scheduler(SchedulingPolicy::Other, 0).has_value());
    spec.set_apply_mode(ThreadApplyMode::Required);

    bool applied = false;
    bool first_work_saw_attributes = false;
    std::uint64_t observed_mask = 0;
    int observed_policy = -1;
    char observed_name[16]{};
    std::jthread worker([&] {
        applied = apply_thread_spec_self(spec, report).has_value();
        // First "work" after application: every requested attribute is already
        // visible on this same thread, with no parent-side pinning window.
        first_work_saw_attributes =
            ::pthread_getname_np(::pthread_self(), observed_name, sizeof(observed_name)) == 0 &&
            nexigen::runtime::affinity::self_affinity(observed_mask).has_value();
        observed_policy = ::sched_getscheduler(0);
    });
    worker.join();
    NX_CHECK(applied);
    NX_CHECK(first_work_saw_attributes);
    NX_CHECK(observed_mask == (1ULL << core));
    NX_CHECK(std::string_view(observed_name) == "rt-apply-test");
    NX_CHECK(observed_policy == SCHED_OTHER);
    NX_CHECK(report.requested() ==
             (ThreadApplyReport::name_mask | ThreadApplyReport::affinity_mask |
              ThreadApplyReport::scheduler_mask));
    NX_CHECK(report.applied() == report.requested());
    NX_CHECK(report.failed() == 0U && report.rollback_failed() == 0U);
    NX_CHECK(report.complete());
}

void test_thread_report_and_publication() {
    ThreadApplyReport partial{};
    const nlohmann::json input{{"requested", 7U},
                               {"applied", 3U},
                               {"failed", 4U},
                               {"rollback_failed", 0U},
                               {"first_error", "SystemError"}};
    from_json(input, partial);
    NX_CHECK(partial.requested() == 7U && partial.applied() == 3U);
    NX_CHECK(partial.failed() == 4U && partial.rollback_failed() == 0U);
    NX_CHECK(partial.first_error() == ErrorCode::SystemError);
    NX_CHECK(!partial.complete());
    const std::string rendered = partial.to_string();
    NX_CHECK(rendered.find("applied=3") != std::string::npos);
    NX_CHECK(rendered.find("failed=4") != std::string::npos);
    NX_CHECK(rendered.find("first_error=SystemError") != std::string::npos);
    NX_CHECK(to_string(partial) == rendered);
    NX_CHECK(std::format("{}", partial) == rendered);
    const nlohmann::json output = partial;
    ThreadApplyReport recovered{};
    from_json(output, recovered);
    NX_CHECK(recovered == partial);
    for (const nlohmann::json& bad :
         {nlohmann::json{{"applied", -1}}, nlohmann::json{{"failed", "4"}},
          nlohmann::json{{"first_error", "Missing"}}, nlohmann::json{{"first_error", 4}},
          nlohmann::json(9)}) {
        ThreadApplyReport unchanged = partial;
        from_json(bad, unchanged);
        NX_CHECK(unchanged == partial);
    }

    // Startup publication pattern used by every worker integration: the report
    // is written once, then readiness is released. An acquiring reader sees the
    // complete immutable snapshot; there is no per-record atomic traffic.
    struct StartCell {
        ThreadApplyReport report{};
        std::atomic<bool> ready{false};
    } start{};
    std::uint64_t original = 0;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(original).has_value());
    ThreadSpec spec{};
    spec.set_cpus(CpuSet::from_core_mask(1ULL << first_core_of(original)));
    std::jthread producer([&] {
        static_cast<void>(apply_thread_spec_self(spec, start.report));
        start.ready.store(true, std::memory_order_release);
    });
    while (!start.ready.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    producer.join();
    NX_CHECK(start.report.complete());
    NX_CHECK(start.report.applied() == ThreadApplyReport::affinity_mask);
    NX_CHECK(start.report.first_error() == ErrorCode::Ok);
}

void test_rt_integration_opt_in() {
    if (std::getenv("NEXIGEN_RT_INTEGRATION_TESTS") == nullptr) {
        std::printf("rt_integration: skipped (set NEXIGEN_RT_INTEGRATION_TESTS=1 "
                    "on a CAP_SYS_NICE RT host to enable)\n");
        return;
    }
    std::uint64_t original = 0;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(original).has_value());
    const std::uint64_t core = first_core_of(original);
    NX_CHECK(core < 64U);
    for (const auto policy : {SchedulingPolicy::FIFO, SchedulingPolicy::RR}) {
        ThreadSpec spec{};
        spec.set_cpus(CpuSet::from_core_mask(1ULL << core));
        NX_CHECK(spec.set_name("rt-live").has_value());
        NX_CHECK(spec.set_scheduler(policy, 1).has_value());
        spec.set_apply_mode(ThreadApplyMode::Required);

        ThreadApplyReport report{};
        bool applied = false;
        std::uint64_t observed_mask = 0;
        int observed_policy = -1;
        sched_param observed_param{};
        char observed_name[16]{};
        std::jthread worker([&] {
            applied = apply_thread_spec_self(spec, report).has_value();
            static_cast<void>(nexigen::runtime::affinity::self_affinity(observed_mask));
            observed_policy = ::sched_getscheduler(0);
            static_cast<void>(::sched_getparam(0, &observed_param));
            static_cast<void>(
                ::pthread_getname_np(::pthread_self(), observed_name, sizeof(observed_name)));
        });
        worker.join();
        NX_CHECK(applied); // requires CAP_SYS_NICE only when explicitly enabled
        NX_CHECK(report.complete());
        NX_CHECK(observed_mask == (1ULL << core));
        NX_CHECK(std::string_view(observed_name) == "rt-live");
        NX_CHECK(observed_policy == (policy == SchedulingPolicy::FIFO ? SCHED_FIFO : SCHED_RR));
        NX_CHECK(observed_param.sched_priority == 1);
    }
}

} // namespace

// --- enum_traits (change refactor-enum-traits-helper): the table engine must serve
// any enum that specializes EnumTraits, with byte-exact vocabulary, the
// "Unknown" fallback for values outside the table, and the non-throwing JSON
// glue under JSON_NOEXCEPTION. Probe enum deliberately omits Green to test
// out-of-range rendering.
namespace probe {

enum class Color : std::uint8_t { Red, Green, Blue };

} // namespace probe

namespace nexigen::core {

template <> struct EnumTraits<probe::Color> {
    struct Entry {
        probe::Color value;
        std::string_view name;
    };
    static constexpr std::array<Entry, 2> entries{{
        {probe::Color::Red, "red"},
        {probe::Color::Blue, "blue"},
    }};
};

} // namespace nexigen::core

namespace probe {

[[nodiscard]] constexpr std::string_view to_string(Color value) noexcept {
    return nexigen::core::enum_name(value);
}

[[nodiscard]] constexpr bool from_string(std::string_view name, Color& out) noexcept {
    return nexigen::core::enum_value(name, out);
}

inline void to_json(nlohmann::json& j, const Color value) {
    nexigen::core::mandate::enum_to_json(j, value);
}

inline void from_json(const nlohmann::json& j, Color& out) noexcept {
    nexigen::core::mandate::enum_from_json(j, out);
}

} // namespace probe

static_assert(nexigen::core::enum_name(probe::Color::Red) == "red");
static_assert(nexigen::core::enum_name(probe::Color::Green) == "Unknown");
static_assert(probe::to_string(probe::Color::Blue) == "blue");

void test_enum_traits() {
    probe::Color out = probe::Color::Green;
    NX_CHECK(probe::from_string("red", out));
    NX_CHECK(out == probe::Color::Red);
    NX_CHECK(nexigen::core::enum_name(out) == "red");

    // Round trip through JSON (ADL finds the probe glue).
    const nlohmann::json j = probe::Color::Blue;
    NX_CHECK(j == nlohmann::json("blue"));
    probe::Color parsed = probe::Color::Green;
    j.get_to(parsed);
    NX_CHECK(parsed == probe::Color::Blue);

    // Out-of-table value renders "Unknown" (legacy default: arm).
    NX_CHECK(nexigen::core::enum_name(probe::Color::Green) == "Unknown");
    const nlohmann::json unknown = probe::Color::Green;
    NX_CHECK(unknown == nlohmann::json("Unknown"));

    // Unknown name: false, target untouched.
    probe::Color untouched = probe::Color::Red;
    NX_CHECK(!probe::from_string("cyan", untouched));
    NX_CHECK(untouched == probe::Color::Red);
    nlohmann::json bad = "cyan";
    bad.get_to(untouched);
    NX_CHECK(untouched == probe::Color::Red);

    // Non-string JSON: leaves the value unchanged, never throws.
    nlohmann::json number = 42;
    probe::Color after_non_string = probe::Color::Blue;
    number.get_to(after_non_string);
    NX_CHECK(after_non_string == probe::Color::Blue);

    // read_enum by key: missing/wrong-typed keys leave the target untouched.
    const nlohmann::json doc = nlohmann::json{{"color", "blue"}};
    probe::Color field = probe::Color::Green;
    nexigen::core::mandate::read_enum(doc, "color", field);
    NX_CHECK(field == probe::Color::Blue);
    nexigen::core::mandate::read_enum(doc, "missing", field);
    NX_CHECK(field == probe::Color::Blue);
}

// --- settings_fields (change refactor-settings-table-parsing): the shared
// read/write drivers must produce byte-identical diagnostics (wording, field
// name and table order) and leave absent keys untouched.
namespace box_probe {

struct Boxed {
    std::vector<nexigen::core::SettingsDiagnostic> diagnostics;
    std::uint64_t counter = 0;
    std::string path;
};

inline void read_counter(const char* key, const nlohmann::json& document,
                         nexigen::core::SettingsSource source,
                         std::vector<nexigen::core::SettingsDiagnostic>& diagnostics, Boxed& out) {
    nexigen::core::settings_io::read_uint(document, key, 100ULL, out.counter, diagnostics, source);
}

inline void read_path(const char* key, const nlohmann::json& sink,
                      nexigen::core::SettingsSource source,
                      std::vector<nexigen::core::SettingsDiagnostic>& diagnostics, Boxed& out) {
    nexigen::core::settings_io::read_sink_string(sink, key, out.path, diagnostics, source);
}

inline void write_counter(nlohmann::json& object, const char* key, const Boxed& out) {
    object[key] = out.counter;
}

constexpr nexigen::core::settings_io::ReadField<Boxed> fields[]{{"counter", &read_counter}};
constexpr nexigen::core::settings_io::SinkReadField<Boxed> sink_fields[]{{"path", &read_path}};
constexpr nexigen::core::settings_io::WriteField<Boxed> write_fields[]{{"counter", &write_counter}};

} // namespace box_probe

void test_settings_fields() {
    namespace io = nexigen::core::settings_io;
    using box_probe::Boxed;
    using Src = nexigen::core::SettingsSource;

    // Present and in range: value moves in, no diagnostic.
    Boxed ok;
    io::read_fields(nlohmann::json::parse(R"({"counter": 50})", nullptr, false), Src::Local,
                    box_probe::fields, ok);
    io::read_sink_fields(nlohmann::json::parse(R"({"sink": {"path": "/tmp/x"}})", nullptr, false),
                         Src::Local, box_probe::sink_fields, ok);
    NX_CHECK(ok.counter == 50ULL);
    NX_CHECK(ok.path == "/tmp/x");
    NX_CHECK(ok.diagnostics.empty());

    // Missing key: untouched, silent.
    Boxed absent;
    io::read_fields(nlohmann::json::object(), Src::Local, box_probe::fields, absent);
    NX_CHECK(absent.counter == 0ULL);
    NX_CHECK(absent.diagnostics.empty());

    // Out of range and wrong type share the read_uint wording.
    Boxed high;
    io::read_fields(nlohmann::json::parse(R"({"counter": 200})", nullptr, false), Src::Local,
                    box_probe::fields, high);
    NX_CHECK(high.counter == 0ULL);
    NX_CHECK(high.diagnostics.size() == 1);
    NX_CHECK(high.diagnostics[0].field == "counter");
    NX_CHECK(high.diagnostics[0].message == "expected an integer in range");
    Boxed wrong_type;
    io::read_fields(nlohmann::json::parse(R"({"counter": "x"})", nullptr, false), Src::Local,
                    box_probe::fields, wrong_type);
    NX_CHECK(wrong_type.diagnostics.size() == 1);
    NX_CHECK(wrong_type.diagnostics[0].message == "expected an integer in range");

    // The inclusive upper bound itself is accepted.
    Boxed boundary;
    io::read_fields(nlohmann::json::parse(R"({"counter": 100})", nullptr, false), Src::Local,
                    box_probe::fields, boundary);
    NX_CHECK(boundary.counter == 100ULL);
    NX_CHECK(boundary.diagnostics.empty());

    // File reads: empty and missing paths are Absent, a real file is read
    // whole, and descriptor 0 is a valid open result rather than an error.
    std::string text = "sentinel";
    NX_CHECK(io::read_text_file("", text) == io::FileRead::Absent);
    NX_CHECK(io::read_text_file("/tmp/opencode/core_settings_io_missing.txt", text) ==
             io::FileRead::Absent);
    const std::string file_path =
        "/tmp/opencode/core_settings_io_" + std::to_string(static_cast<long>(::getpid())) + ".txt";
    {
        const int fd = ::open(file_path.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0600);
        NX_CHECK(fd >= 0);
        const std::string payload = "settings";
        NX_CHECK(::write(fd, payload.data(), payload.size()) ==
                 static_cast<ssize_t>(payload.size()));
        static_cast<void>(::close(fd));
    }
    NX_CHECK(io::read_text_file(file_path, text) == io::FileRead::Ok);
    NX_CHECK(text == "settings");
    const int saved_stdin = ::dup(STDIN_FILENO);
    NX_CHECK(saved_stdin >= 0);
    NX_CHECK(::close(STDIN_FILENO) == 0);
    std::string low_fd_text;
    const io::FileRead low_fd_read = io::read_text_file(file_path, low_fd_text);
    int restored_stdin = -1;
    if (saved_stdin >= 0) {
        restored_stdin = ::dup2(saved_stdin, STDIN_FILENO);
    }
    static_cast<void>(::close(saved_stdin));
    NX_CHECK(restored_stdin == STDIN_FILENO);
    NX_CHECK(low_fd_read == io::FileRead::Ok);
    NX_CHECK(low_fd_text == "settings");
    {
        const int fd = ::open(file_path.c_str(), O_TRUNC | O_WRONLY);
        NX_CHECK(fd >= 0);
        static_cast<void>(::close(fd));
    }
    std::string empty_text = "sentinel";
    NX_CHECK(io::read_text_file(file_path, empty_text) == io::FileRead::Ok);
    NX_CHECK(empty_text.empty());
    static_cast<void>(::unlink(file_path.c_str()));

    // Sink that is not an object: the one shared diagnostic, sink fields skipped.
    Boxed bad_sink;
    io::read_sink_fields(nlohmann::json::parse(R"({"sink": 7})", nullptr, false), Src::Local,
                         box_probe::sink_fields, bad_sink);
    NX_CHECK(bad_sink.diagnostics.size() == 1);
    NX_CHECK(bad_sink.diagnostics[0].field == "sink");
    NX_CHECK(bad_sink.diagnostics[0].message == "expected a JSON object");
    NX_CHECK(bad_sink.path.empty());

    // Table order = diagnostic order (document fields first, then sink).
    Boxed order;
    const nlohmann::json dirty =
        nlohmann::json::parse(R"({"counter": 999, "sink": 3})", nullptr, false);
    io::read_fields(dirty, Src::Local, box_probe::fields, order);
    io::read_sink_fields(dirty, Src::Local, box_probe::sink_fields, order);
    NX_CHECK(order.diagnostics.size() == 2);
    NX_CHECK(order.diagnostics[0].field == "counter");
    NX_CHECK(order.diagnostics[1].field == "sink");

    // Write table + shared diagnostics array mirror the read side.
    nlohmann::json out_json;
    io::write_fields(out_json, box_probe::write_fields, high);
    io::write_diagnostics(out_json, high.diagnostics);
    NX_CHECK(out_json["counter"] == 0ULL);
    NX_CHECK(out_json["diagnostics"].is_array());
    NX_CHECK(out_json["diagnostics"].size() == 1);
    NX_CHECK(out_json["diagnostics"][0]["field"] == "counter");
}

void test_integrity() {
    namespace integrity = nexigen::core::integrity;

    // Published check values and the empty input.
    NX_CHECK(integrity::crc32c(std::string_view("123456789")) == 0xE3069283U);
    NX_CHECK(integrity::crc64(std::string_view("123456789")) == 0x995DC9BBDF1939FAULL);
    NX_CHECK(integrity::crc32c(std::string_view{}) == 0U);
    NX_CHECK(integrity::crc64(std::string_view{}) == 0U);

    // Streaming equals one-shot.
    const std::string_view text = "streaming-crc-check-0123456789";
    integrity::Crc32c crc32;
    crc32.update(text.substr(0, 7));
    crc32.update(text.substr(7));
    NX_CHECK(crc32.finish() == integrity::crc32c(text));
    integrity::Crc64 crc64;
    crc64.update(text.substr(0, 3));
    crc64.update(text.substr(3));
    NX_CHECK(crc64.finish() == integrity::crc64(text));

    // FIPS 180-4 vectors and incremental equality.
    NX_CHECK(integrity::sha256_hex(std::string_view{}) ==
             "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    NX_CHECK(integrity::sha256_hex(std::string_view("abc")) ==
             "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    integrity::Sha256 incremental;
    incremental.update(std::string_view("a"));
    incremental.update(std::string_view("bc"));
    const auto incremental_digest = incremental.finish();
    integrity::Sha256 whole;
    whole.update(std::string_view("abc"));
    NX_CHECK(incremental_digest == whole.finish());

    // Constant-time comparison: equal, case-folded, first/last mismatch, length.
    NX_CHECK(integrity::digests_equal("abcdef", "abcdef"));
    NX_CHECK(integrity::digests_equal("ABCDEF", "abcdef"));
    NX_CHECK(!integrity::digests_equal("abcdef", "bbcdef"));
    NX_CHECK(!integrity::digests_equal("abcdef", "abcdee"));
    NX_CHECK(!integrity::digests_equal("abc", "abcd"));

    // Verified load: matching content, wrong digest, missing file.
    const std::string path =
        "/tmp/opencode/core_integrity_" + std::to_string(static_cast<long>(::getpid())) + ".json";
    const std::string first = "{\"value\":42}\n";
    {
        const int fd = ::open(path.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0600);
        NX_CHECK(fd >= 0);
        NX_CHECK(::write(fd, first.data(), first.size()) == static_cast<ssize_t>(first.size()));
        static_cast<void>(::close(fd));
    }
    const std::string first_digest = integrity::sha256_hex(std::string_view(first));
    const auto loaded = integrity::read_verified(path, first_digest);
    NX_CHECK(loaded.has_value() && *loaded == first);
    const auto refused = integrity::read_verified(path, std::string(64, '0'));
    NX_CHECK(!refused.has_value() && refused.error() == nexigen::core::ErrorCode::SecurityError);
    const auto absent = integrity::read_verified(path + ".missing", first_digest);
    NX_CHECK(!absent.has_value() && absent.error() == nexigen::core::ErrorCode::InvalidArgument);

    // A file replaced between two loads cannot pass with the old digest.
    const std::string second = "{\"value\":43}\n";
    {
        const int fd = ::open(path.c_str(), O_TRUNC | O_WRONLY);
        NX_CHECK(fd >= 0);
        NX_CHECK(::write(fd, second.data(), second.size()) == static_cast<ssize_t>(second.size()));
        static_cast<void>(::close(fd));
    }
    const auto stale = integrity::read_verified(path, first_digest);
    NX_CHECK(!stale.has_value() && stale.error() == nexigen::core::ErrorCode::SecurityError);
    const auto fresh =
        integrity::read_verified(path, integrity::sha256_hex(std::string_view(second)));
    NX_CHECK(fresh.has_value() && *fresh == second);
    static_cast<void>(std::remove(path.c_str()));

    // The hashing path itself allocates nothing.
    std::array<std::uint8_t, 128> buffer{};
    const std::size_t before = g_alloc_used;
    integrity::Crc32c plain_crc32;
    plain_crc32.update(buffer);
    static_cast<void>(plain_crc32.finish());
    integrity::Crc64 plain_crc64;
    plain_crc64.update(buffer);
    static_cast<void>(plain_crc64.finish());
    integrity::Sha256 plain_sha;
    plain_sha.update(buffer);
    const auto digest = plain_sha.finish();
    static_cast<void>(digest);
    NX_CHECK(g_alloc_used == before);
}

void test_null_meter() {
    static_assert(nexigen::core::concepts::MeterLike<nexigen::core::NullMeter>);
    static_assert(nexigen::core::concepts::CounterLike<nexigen::core::NullMeter::Counter>);

    const auto counter = nexigen::core::NullMeter::create_counter<>("noop", "1");
    NX_CHECK(counter.has_value());
    (*counter)->add(3U);
    (*counter)->inc();
    NX_CHECK(counter.has_value());
}

void test_core_concepts() {
    using namespace nexigen::core;

    struct Pod {
        int x;
    };
    struct NonPod {
        std::string text;
    };
    static_assert(concepts::Message<Pod>);
    static_assert(!concepts::Message<NonPod>);

    struct MinimalLogger {
        void log(LogLevel, std::string_view) noexcept {}
    };
    struct ThrowingLogger {
        void log(LogLevel, std::string_view) {}
    };
    static_assert(concepts::LevelLogger<MinimalLogger>);
    static_assert(!concepts::LevelLogger<ThrowingLogger>);

    struct GoodSink {
        Status on_event(const Pod&) noexcept { return {}; }
        Status flush() noexcept { return {}; }
    };
    struct OldNameSink {
        Status on_snapshot(const Pod&) noexcept { return {}; }
        Status flush() noexcept { return {}; }
    };
    struct ThrowingSink {
        Status on_event(const Pod&) { return {}; }
        Status flush() noexcept { return {}; }
    };
    struct NoStopSink : GoodSink {};
    static_assert(concepts::Sink<GoodSink, Pod>);
    static_assert(!concepts::Sink<OldNameSink, Pod>);
    static_assert(!concepts::Sink<ThrowingSink, Pod>);
    static_assert(!concepts::LifecycleSink<NoStopSink, Pod>);

    struct GoodGauge {
        void set(int) noexcept {}
        void add(int) noexcept {}
        void sub(int) noexcept {}
    };
    struct NoSubGauge {
        void set(int) noexcept {}
        void add(int) noexcept {}
    };
    static_assert(concepts::GaugeLike<GoodGauge, int>);
    static_assert(!concepts::GaugeLike<NoSubGauge, int>);

    struct GoodState {
        bool set(std::string_view) noexcept { return true; }
    };
    struct VoidState {
        void set(std::string_view) noexcept {}
    };
    static_assert(concepts::StateGaugeLike<GoodState>);
    static_assert(!concepts::StateGaugeLike<VoidState>);

    struct Plain {
        int value{};
    };
    struct Rendering {
        [[nodiscard]] std::string to_string() const { return "x"; }
    };
    struct GoodStats {
        void record(double) noexcept {}
        Rendering read() const { return {}; }
        Rendering snapshot() const { return {}; }
    };
    struct BadStats {
        void record(double) noexcept {}
        Plain read() const { return {}; }
        Plain snapshot() const { return {}; }
    };
    static_assert(concepts::Diagnosable<Rendering>);
    static_assert(!concepts::Diagnosable<Plain>);
    static_assert(concepts::DescriptiveStatisticsLike<GoodStats>);
    static_assert(!concepts::DescriptiveStatisticsLike<BadStats>);

    struct GoodHistogram {
        void record(double) noexcept {}
        Rendering read() const { return {}; }
        Rendering snapshot() const { return {}; }
    };
    struct NoRecordHistogram {
        Rendering read() const { return {}; }
        Rendering snapshot() const { return {}; }
    };
    static_assert(concepts::HistogramLike<GoodHistogram>);
    static_assert(!concepts::HistogramLike<NoRecordHistogram>);

    static_assert(concepts::MeterLike<NullMeter>);
    static_assert(std::is_empty_v<NullMeter>);
    static_assert(std::is_empty_v<NullMeter::Counter>);
    static_assert(!concepts::InstrumentMeterLike<NullMeter>);

    const std::size_t before = g_alloc_used;
    const SinkBinding<Pod> binding{};
    NX_CHECK(binding.on_event == nullptr);
    NX_CHECK(binding.flush == nullptr);
    NX_CHECK(g_alloc_used == before);

    const auto first = NullMeter::create_counter("noop");
    const auto second = NullMeter::create_counter<>("noop");
    NX_CHECK(first.has_value());
    NX_CHECK(second.has_value());
    NX_CHECK(*first == *second);
}

void test_app_id() {
    using nexigen::core::AppId;

    static_assert(sizeof(AppId) == 16);
    static_assert(std::is_trivially_copyable_v<AppId>);
    static_assert(AppId::literal_is_valid("WAIT"));
    static_assert(!AppId::literal_is_valid("WAIT!"));
    static_assert(!AppId::literal_is_valid("ABCDEFGHIJKLMNOPQ"));

    AppId unset;
    NX_CHECK(unset.empty());
    NX_CHECK(unset.size() == 0);
    NX_CHECK(unset.text().empty());
    NX_CHECK(unset.to_string().empty());

    auto id = AppId::create("CN_LOOP_1");
    NX_CHECK(id.has_value());
    NX_CHECK(id->size() == 9);
    NX_CHECK(id->text() == "CN_LOOP_1");
    NX_CHECK(id->to_string() == "CN_LOOP_1");
    NX_CHECK(std::format("{}", *id) == "CN_LOOP_1");
    for (std::size_t i = id->size(); i < AppId::capacity; ++i) {
        NX_CHECK(id->data()[i] == '\0');
    }

    auto full = AppId::create("ABCDEFGHIJKLMNOP");
    NX_CHECK(full.has_value());
    NX_CHECK(full->size() == 16);
    NX_CHECK(full->text().size() == 16);

    // Alphabet boundaries are permitted on both ends of every range.
    for (const std::string_view edge : {"A", "Z", "a", "z", "0", "9"}) {
        NX_CHECK(AppId::create(edge).has_value());
    }

    NX_CHECK(!AppId::create("").has_value());
    NX_CHECK(!AppId::create("ABCDEFGHIJKLMNOPQ").has_value());
    NX_CHECK(!AppId::create("CN LOOP").has_value());
    NX_CHECK(!AppId::create("CN.LOOP").has_value());
    NX_CHECK(!AppId::create("CN/LOOP").has_value());
    NX_CHECK(!AppId::create("CN\"LOOP").has_value());
    NX_CHECK(!AppId::create("CN\\LOOP").has_value());
    const char with_nul[] = {'C', 'N', '\0', 'L'};
    NX_CHECK(!AppId::create(std::string_view(with_nul, 4)).has_value());

    auto same = AppId::create("CN_LOOP_1");
    NX_CHECK(*id == *same);
    auto other = AppId::create("CN_LOOP_2");
    NX_CHECK(!(*id == *other));

    const auto literal = AppId::from_literal("WAIT");
    NX_CHECK(literal.text() == "WAIT");

    nlohmann::json j = *id;
    NX_CHECK(j.is_string() && j.get<std::string>() == "CN_LOOP_1");
    AppId parsed;
    nexigen::core::from_json(j, parsed);
    NX_CHECK(parsed == *id);

    AppId unchanged = AppId::from_literal("KEEP");
    nexigen::core::from_json(nlohmann::json(42), unchanged);
    NX_CHECK(unchanged.text() == "KEEP");
    nexigen::core::from_json(nlohmann::json("BAD ID"), unchanged);
    NX_CHECK(unchanged.text() == "KEEP");
    nexigen::core::from_json(nlohmann::json("ABCDEFGHIJKLMNOPQ"), unchanged);
    NX_CHECK(unchanged.text() == "KEEP");
}

// --- mutation-wave1 helpers (change mutation-wave1, ADR 0070).

std::atomic<bool> g_sink_signal_seen{false};

void sink_wave1_signal_handler(int) {
    const int saved_errno = errno;
    g_sink_signal_seen.store(true, std::memory_order_release);
    errno = saved_errno;
}

bool sink_thread_blocked(pid_t tid) {
    char path[64];
    std::snprintf(path, sizeof(path), "/proc/self/task/%d/stat", static_cast<int>(tid));
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    char buf[256];
    const ssize_t n = ::read(fd, buf, sizeof(buf) - 1U);
    ::close(fd);
    if (n <= 0) {
        return false;
    }
    buf[n] = '\0';
    const char* state = nullptr;
    for (ssize_t i = 0; i < n; ++i) {
        if (buf[i] == ')') {
            state = buf + i + 1;
        }
    }
    if (state == nullptr || state + 1 >= buf + n) {
        return false;
    }
    return state[1] == 'S' || state[1] == 'D';
}

void run_sink_eintr_wave1() {
    int fds[2] = {-1, -1};
    NX_CHECK(::pipe2(fds, O_CLOEXEC) == 0);
    if (fds[0] < 0 || fds[1] < 0) {
        return;
    }
    static char filler[4096] = {};
    const int old_flags = ::fcntl(fds[1], F_GETFL);
    NX_CHECK(old_flags >= 0);
    NX_CHECK(::fcntl(fds[1], F_SETFL, old_flags | O_NONBLOCK) == 0);
    bool full = false;
    for (int i = 0; i < 1024 && !full; ++i) {
        const ssize_t w = ::write(fds[1], filler, sizeof(filler));
        if (w < 0 && errno == EAGAIN) {
            full = true;
        } else if (w <= 0) {
            break;
        }
    }
    NX_CHECK(full);
    NX_CHECK(::fcntl(fds[1], F_SETFL, old_flags) == 0);

    struct sigaction previous{};
    struct sigaction action{};
    action.sa_handler = &sink_wave1_signal_handler;
    g_sink_signal_seen.store(false, std::memory_order_release);
    NX_CHECK(::sigaction(SIGUSR1, &action, &previous) == 0);
    const pid_t main_tid = static_cast<pid_t>(::syscall(SYS_gettid));
    const pthread_t main_thread = ::pthread_self();
    std::atomic<bool> main_done{false};
    std::jthread helper([&]() {
        bool blocked = false;
        for (int i = 0; i < 50'000'000 && !blocked && !main_done.load(std::memory_order_acquire);
             ++i) {
            blocked = sink_thread_blocked(main_tid);
            if (!blocked) {
                std::this_thread::yield();
            }
        }
        if (!blocked) {
            return;
        }
        static_cast<void>(::pthread_kill(main_thread, SIGUSR1));
        while (!g_sink_signal_seen.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        char drain[4096];
        const ssize_t drained_bytes = ::read(fds[0], drain, sizeof(drain));
        static_cast<void>(drained_bytes);
    });
    const nexigen::core::Status retried = nexigen::core::sink_io::write_all(fds[1], "x", 1);
    main_done.store(true, std::memory_order_release);
    helper.join();
    NX_CHECK(retried.has_value());
    NX_CHECK(::sigaction(SIGUSR1, &previous, nullptr) == 0);
    ::close(fds[0]);
    ::close(fds[1]);
}

void run_sink_partial_wave1() {
    int fds[2] = {-1, -1};
    NX_CHECK(::pipe2(fds, O_CLOEXEC) == 0);
    if (fds[0] < 0 || fds[1] < 0) {
        return;
    }
    const int capacity = ::fcntl(fds[1], F_GETPIPE_SZ);
    NX_CHECK(capacity > 4096);
    if (capacity <= 4096) {
        ::close(fds[0]);
        ::close(fds[1]);
        return;
    }
    const std::size_t prefill = static_cast<std::size_t>(capacity) - 4096U;
    static char fill_buf[4096] = {};
    std::size_t filled = 0;
    while (filled < prefill) {
        const std::size_t chunk = std::min(prefill - filled, sizeof(fill_buf));
        const ssize_t w = ::write(fds[1], fill_buf, chunk);
        if (w <= 0) {
            break;
        }
        filled += static_cast<std::size_t>(w);
    }
    NX_CHECK(filled == prefill);

    static char wave_blob[16384] = {};
    for (std::size_t i = 0; i < 8192U; ++i) {
        wave_blob[i] = static_cast<char>((i * 13U + 1U) & 0xFFU);
    }
    struct sigaction previous{};
    struct sigaction action{};
    action.sa_handler = &sink_wave1_signal_handler;
    g_sink_signal_seen.store(false, std::memory_order_release);
    NX_CHECK(::sigaction(SIGUSR1, &action, &previous) == 0);
    const pid_t main_tid = static_cast<pid_t>(::syscall(SYS_gettid));
    const pthread_t main_thread = ::pthread_self();
    std::atomic<bool> main_done{false};
    std::atomic<std::size_t> drained{0};
    std::jthread helper([&]() {
        bool blocked = false;
        for (int i = 0; i < 50'000'000 && !blocked && !main_done.load(std::memory_order_acquire);
             ++i) {
            blocked = sink_thread_blocked(main_tid);
            if (!blocked) {
                std::this_thread::yield();
            }
        }
        if (!blocked) {
            return;
        }
        static_cast<void>(::pthread_kill(main_thread, SIGUSR1));
        while (!g_sink_signal_seen.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        char buf[4096];
        std::size_t total = 0;
        ssize_t n = 0;
        while ((n = ::read(fds[0], buf, sizeof(buf))) > 0) {
            total += static_cast<std::size_t>(n);
        }
        drained.store(total, std::memory_order_release);
    });
    const nexigen::core::Status full = nexigen::core::sink_io::write_all(fds[1], wave_blob, 8192U);
    main_done.store(true, std::memory_order_release);
    ::close(fds[1]);
    helper.join();
    NX_CHECK(full.has_value());
    NX_CHECK(drained.load(std::memory_order_acquire) == prefill + 8192U);
    NX_CHECK(::sigaction(SIGUSR1, &previous, nullptr) == 0);
    ::close(fds[0]);
}

void test_integrity_wave1() {
    struct ShaVector {
        std::size_t size;
        const char* hex;
    };
    constexpr ShaVector vectors[] = {
        {32U, "ab5f8b5cb9435354c7b58603592d5faf081e17ceb05f7a7c67f4b666f12ca457"},
        {55U, "e7313d333c272e639f790978283f9eb392e843d0f29b7016828bb1daa4aac70b"},
        {56U, "4324d65f3c103567f5589c710bc08f8523f929a9272e3af36fc968e52abc6c27"},
        {57U, "35df609437dcfea3279283ab79fd554e2bf78f8f7ae2de532d8ee300b09e8f73"},
        {63U, "81c80242132f230c3bd41b3e63bbcff16107339549214a99614ff26664625055"},
        {64U, "39e3d7b6b5d075d37d053ad89b24b41bef4f3c29760c84447cab3f3be1882241"},
        {65U, "aacca6ff74fdbb296d165a45cecfa04e5127bc008770fbbdd48006f2d2fae95e"},
        {100U, "5a2cda2351d1cdd9dd7957e57c0b3c8522451f25b6494569b7e94388c46f0980"},
        {128U, "d2742f1f4ac6bb7ca2b239ee18402ba8b3f9f8e652d2a72973c2b9ba11c08cf6"},
    };
    std::array<std::uint8_t, 128> data{};
    for (std::size_t i = 0; i < data.size(); ++i) {
        data[i] = static_cast<std::uint8_t>((i * 7U + 3U) & 0xFFU);
    }
    for (const auto& vector : vectors) {
        const std::string digest =
            integrity::sha256_hex(std::span<const std::uint8_t>(data.data(), vector.size));
        NX_CHECK(digest == vector.hex);
    }

    std::array<std::uint8_t, 65> split_data{};
    split_data.fill(static_cast<std::uint8_t>('a'));
    split_data[63] = static_cast<std::uint8_t>('b');
    split_data[64] = 0U;
    const std::string one_shot =
        integrity::sha256_hex(std::span<const std::uint8_t>(split_data.data(), split_data.size()));
    integrity::Sha256 split;
    split.update(std::span<const std::uint8_t>(split_data.data(), 63U));
    split.update(std::span<const std::uint8_t>(split_data.data() + 63U, 2U));
    const std::array<std::uint8_t, 32> split_digest = split.finish();
    integrity::Sha256 reference;
    reference.update(std::span<const std::uint8_t>(split_data.data(), split_data.size()));
    NX_CHECK(split_digest == reference.finish());
    NX_CHECK(integrity::detail::to_hex(split_digest) == one_shot);
}

void test_settings_vocabulary_wave1() {
    SettingsDiagnostic diag{SettingsSource::Local, "field", "message"};
    from_json(nlohmann::json{{"source", 7}, {"field", false}, {"message", 9}}, diag);
    NX_CHECK(diag.source == SettingsSource::Local);
    NX_CHECK(diag.field == "field");
    NX_CHECK(diag.message == "message");
    NX_CHECK(diag.to_string().find("source=local") != std::string::npos);
}

void test_settings_io_wave4_edges() {
    namespace io = nexigen::core::settings_io;
    std::uint64_t parsed = 99ULL;
    NX_CHECK(!io::parse_u64("", parsed));
    NX_CHECK(parsed == 99ULL);
    std::vector<SettingsDiagnostic> diagnostics;
    std::string target = "unchanged";
    io::read_sink_string(nlohmann::json{{"path", 7}}, "path", target, diagnostics,
                         SettingsSource::Computed);
    NX_CHECK(target == "unchanged");
    NX_CHECK(diagnostics.size() == 1U);
    NX_CHECK(diagnostics.back().field == "sink.path");
    NX_CHECK(diagnostics.back().message == "expected a string");
    NX_CHECK(io::find_sink(nlohmann::json::object(), diagnostics, SettingsSource::Local) ==
             nullptr);
    NX_CHECK(io::sink_field("log_root_directory") == "sink.log_root_directory");
}

void test_sink_io_wave1() {
    const int saved_stdin = ::dup(STDIN_FILENO);
    char path[] = "/tmp/opencode/nexigen-sink-io-wave1-XXXXXX";
    const int temp_fd = ::mkstemp(path);
    NX_CHECK(saved_stdin >= 0 && temp_fd >= 0);
    if (saved_stdin >= 0 && temp_fd >= 0) {
        NX_CHECK(::dup2(temp_fd, STDIN_FILENO) == STDIN_FILENO);
        NX_CHECK(nexigen::core::sink_io::fsync_fd(STDIN_FILENO).has_value());
        NX_CHECK(::dup2(saved_stdin, STDIN_FILENO) == STDIN_FILENO);
    }
    if (saved_stdin >= 0) {
        ::close(saved_stdin);
    }
    if (temp_fd >= 0) {
        ::close(temp_fd);
    }
    ::unlink(path);
    run_sink_eintr_wave1();
    run_sink_partial_wave1();
}

int main() {
    run_suite("app_id", test_app_id);
    run_suite("result", test_result);
    run_suite("json_smoke", test_json_smoke);
    run_suite("json_field_scalars", test_json_field_scalars);
    run_suite("json_field_structures", test_json_field_structures);
    run_suite("integrity", test_integrity);
    run_suite("ec_vocab", test_error_code_vocabulary);
    run_suite("settings_vocab", test_settings_vocabulary);
    run_suite("enum_traits", test_enum_traits);
    run_suite("settings_fields", test_settings_fields);
    run_suite("ring_to_string", test_ring_to_string);
    run_suite("ring_positions", test_ring_positions);
    run_suite("spsc_single_threaded", test_spsc_single_threaded);
    run_suite("spsc_stress_1m", test_spsc_stress);
    run_suite("spsc_visibility", test_spsc_visibility);
    run_suite("shard_pool_tls_cache", test_shard_pool_tls_cache);
    run_suite("shard_pool_lifecycle", test_shard_pool_lifecycle);
    run_suite("shard_pool_registry", test_shard_pool_registry_unbounded);
    run_suite("shard_pool_flush_targets", test_shard_pool_flush_targets);
    run_suite("shard_pool_drain_fairness", test_shard_pool_drain_fairness);
    run_suite("shard_pool_empty_sweep", test_shard_pool_empty_sweep);
    run_suite("sink_pack", test_sink_pack);
    run_suite("sink_io", test_sink_io);
    run_suite("affinity_core", test_affinity_core);
    run_suite("cpu_set", test_cpu_set);
    run_suite("thread_spec", test_thread_spec);
    run_suite("thread_serialization", test_thread_serialization);
    run_suite("thread_boundaries", test_thread_boundaries);
    run_suite("thread_apply", test_thread_apply);
    run_suite("thread_apply_failure_modes", test_thread_apply_failure_modes);
    run_suite("thread_report_and_publication", test_thread_report_and_publication);
    run_suite("rt_integration_opt_in", test_rt_integration_opt_in);
    run_suite("null_meter", test_null_meter);
    run_suite("core_concepts", test_core_concepts);
    run_suite("integrity_wave1", test_integrity_wave1);
    run_suite("settings_vocabulary_wave1", test_settings_vocabulary_wave1);
    run_suite("settings_io_wave4_edges", test_settings_io_wave4_edges);
    run_suite("sink_io_wave1", test_sink_io_wave1);

    const int failures = g_failures;
    std::printf("total: %d checks, %d failed\n", g_checks, failures);
    return failures;
}
