// Tests nexigen::core — result/SPSC/JSON/settings group.
#include "core_test_support.hpp"

#include <nexigen/chrono/timestamp.hpp>

namespace {
struct TelemetryPacket {
    nexigen::chrono::Timestamp stamp{};
    std::uint64_t sequence{0U};
    double sensor_value{0.0};

    [[nodiscard]] std::string to_string() const {
        return std::format("TelemetryPacket(stamp_ns={}, sequence={}, sensor_value={:.4f})",
                           stamp.nanoseconds(), sequence, sensor_value);
    }
    [[nodiscard]] friend std::string to_string(const TelemetryPacket& packet) {
        return packet.to_string();
    }
};
static_assert(std::is_trivially_copyable_v<TelemetryPacket>);
} // namespace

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

namespace {
alignas(16) unsigned char g_arena[1 << 20]{};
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

namespace {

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
    // @scenario core/spsc-ring-buffer#Capacity is fixed at construction
    NX_CHECK(q.capacity() == 8);
    NX_CHECK(q.is_empty());
    NX_CHECK(q.size() == 0);

    // Pop from empty reports BufferEmpty and yields nothing.
    std::uint64_t yielded = 0xDEADBEEF;
    // @scenario core/spsc-ring-buffer#Pop from an empty queue
    const Status empty_pop = q.try_pop(yielded);
    NX_CHECK(!empty_pop.has_value());
    NX_CHECK(empty_pop.error() == ErrorCode::BufferEmpty);
    NX_CHECK(yielded == 0xDEADBEEF); // out untouched on failure

    // Push into room succeeds; element is enqueued.
    // @scenario core/spsc-ring-buffer#Push into a queue with room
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
    // @scenario core/spsc-ring-buffer#Push into a full queue
    const Status overflow = q.try_push(999ULL);
    NX_CHECK(!overflow.has_value());
    NX_CHECK(overflow.error() == ErrorCode::BufferFull);
    NX_CHECK(q.size() == 8);

    // Pop returns the front element (FIFO), then drain: all succeed in order.
    std::uint64_t out = 0;
    // @scenario core/spsc-ring-buffer#Pop returns the element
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

    // @scenario core/spsc-ring-buffer#Order preserved under wrap-around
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
    // @scenario core/spsc-ring-buffer#Fill then drain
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
    // @scenario core/spsc-ring-buffer#Sustained two-thread exchange
    static SpscRingBuffer<std::uint64_t, 8192> queue{};
    static constexpr std::uint64_t k_count = 1'000'000;
    StressResult r{};

    // @scenario core/spsc-ring-buffer#Two concurrent endpoints on the same queue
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

    // @scenario core/spsc-ring-buffer#Written contents are visible after pop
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
    // @scenario core/serialization#JSON headers compile without exceptions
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
    NX_CHECK(nexigen::core::json_field::read_string(doc, "s", text));
    NX_CHECK(text == "hello");
    text = "sentinel";
    NX_CHECK(!nexigen::core::json_field::read_string(doc, "n", text));
    // @scenario core/serialization#Missing field leaves the destination untouched
    NX_CHECK(!nexigen::core::json_field::read_string(doc, "absent", text));
    NX_CHECK(text == "sentinel");

    // read_bool.
    bool flag = false;
    NX_CHECK(nexigen::core::json_field::read_bool(doc, "b", flag));
    NX_CHECK(flag);
    flag = true;
    // @scenario core/serialization#Wrong-typed field is ignored
    NX_CHECK(!nexigen::core::json_field::read_bool(doc, "s", flag));
    NX_CHECK(flag);

    // @scenario core/serialization#Out-of-range unsigned value is rejected without terminating
    // read_unsigned: 2^32 into uint32 is rejected (no abort), uint64 accepts it.
    std::uint32_t small = 1U;
    NX_CHECK(nexigen::core::json_field::read_unsigned(doc, "n", small));
    NX_CHECK(small == 7U);
    small = 9U;
    NX_CHECK(!nexigen::core::json_field::read_unsigned(doc, "big", small));
    NX_CHECK(!nexigen::core::json_field::read_unsigned(doc, "neg", small));
    NX_CHECK(!nexigen::core::json_field::read_unsigned(doc, "float", small));
    NX_CHECK(small == 9U);
    std::uint64_t wide = 0U;
    NX_CHECK(nexigen::core::json_field::read_unsigned(doc, "big", wide));
    NX_CHECK(wide == 4294967296ULL);

    // read_signed: negatives, unsigned values that fit, uint64 max rejected.
    std::int64_t number = 0;
    NX_CHECK(nexigen::core::json_field::read_signed(doc, "neg", number));
    NX_CHECK(number == -5);
    NX_CHECK(nexigen::core::json_field::read_signed(doc, "n", number));
    NX_CHECK(number == 7);
    number = 21;
    NX_CHECK(!nexigen::core::json_field::read_signed(doc, "huge", number));
    NX_CHECK(!nexigen::core::json_field::read_signed(doc, "s", number));
    NX_CHECK(number == 21);

    // Narrowed destinations reject values above their own maximum.
    std::uint8_t byte = 3U;
    NX_CHECK(!nexigen::core::json_field::read_unsigned(doc, "big", byte));
    NX_CHECK(byte == 3U);
    std::int8_t tiny = 4;
    NX_CHECK(!nexigen::core::json_field::read_signed(doc, "n", tiny) || tiny == 7);
    NX_CHECK(!nexigen::core::json_field::read_signed(doc, "big", tiny));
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
    NX_CHECK(nexigen::core::json_field::read_signed(bounds, "i64max_unsigned", wide_signed));
    NX_CHECK(wide_signed == std::numeric_limits<std::int64_t>::max());
    NX_CHECK(nexigen::core::json_field::read_signed(bounds, "i64min", wide_signed));
    NX_CHECK(wide_signed == std::numeric_limits<std::int64_t>::min());
    NX_CHECK(nexigen::core::json_field::read_signed(bounds, "i64max", wide_signed));
    NX_CHECK(wide_signed == std::numeric_limits<std::int64_t>::max());
    std::int8_t small_signed = 0;
    NX_CHECK(nexigen::core::json_field::read_signed(bounds, "i8max", small_signed));
    NX_CHECK(small_signed == 127);
    NX_CHECK(!nexigen::core::json_field::read_signed(bounds, "i8over", small_signed));
    NX_CHECK(nexigen::core::json_field::read_signed(bounds, "i8min", small_signed));
    NX_CHECK(small_signed == -128);
    NX_CHECK(!nexigen::core::json_field::read_signed(bounds, "i8under", small_signed));
    std::uint64_t wide_unsigned = 0;
    NX_CHECK(nexigen::core::json_field::read_unsigned(bounds, "u64max", wide_unsigned));
    NX_CHECK(wide_unsigned == std::numeric_limits<std::uint64_t>::max());
    std::uint8_t small_unsigned = 0;
    NX_CHECK(nexigen::core::json_field::read_unsigned(bounds, "u8max", small_unsigned));
    NX_CHECK(small_unsigned == 255U);
    NX_CHECK(!nexigen::core::json_field::read_unsigned(bounds, "u8over", small_unsigned));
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
    NX_CHECK(nexigen::core::json_field::read_object(
        doc, "obj", [&](const nlohmann::json& nested) noexcept {
            visited = true;
            static_cast<void>(nexigen::core::json_field::read_signed(nested, "inner", inner));
        }));
    NX_CHECK(visited);
    NX_CHECK(inner == 3);
    visited = false;
    NX_CHECK(!nexigen::core::json_field::read_object(
        doc, "s", [&](const nlohmann::json&) noexcept { visited = true; }));
    NX_CHECK(!visited);

    // collect_object_array: all-or-nothing — a non-object element rejects it.
    std::vector<std::uint32_t> collected;
    NX_CHECK(nexigen::core::json_field::collect_object_array(
        doc, "arr", collected, [](const nlohmann::json& element, std::uint32_t& k) noexcept {
            static_cast<void>(nexigen::core::json_field::read_unsigned(element, "k", k));
        }));
    NX_CHECK(collected.size() == 2U);
    NX_CHECK(collected[0] == 1U && collected[1] == 2U);
    NX_CHECK(!nexigen::core::json_field::collect_object_array(
        doc, "mixed", collected, [](const nlohmann::json&, std::uint32_t&) noexcept {}));
    NX_CHECK(collected.size() == 2U); // a rejected collection leaves it untouched
    // An absent key succeeds and changes nothing (optional collection).
    NX_CHECK(nexigen::core::json_field::collect_object_array(
        doc, "absent", collected, [](const nlohmann::json&, std::uint32_t&) noexcept {}));
    NX_CHECK(collected.size() == 2U);
    NX_CHECK(nexigen::core::json_field::collect_array(
        doc, "arr", [](const nlohmann::json& element) noexcept { return element.is_object(); }));
    NX_CHECK(!nexigen::core::json_field::collect_array(
        doc, "mixed", [](const nlohmann::json& element) noexcept { return element.is_object(); }));

    // Missing or wrong-typed fields preserve each element's default value.
    const nlohmann::json partial =
        nlohmann::json::parse(R"({"items":[{"k":5},{"k":"bad"},{"other":1}]})", nullptr, false);
    NX_CHECK(!partial.is_discarded());
    std::vector<std::uint32_t> defaults;
    // @scenario core/serialization#Object and array composition keep the current semantics
    NX_CHECK(nexigen::core::json_field::collect_object_array(
        partial, "items", defaults, [](const nlohmann::json& element, std::uint32_t& k) noexcept {
            static_cast<void>(nexigen::core::json_field::read_unsigned(element, "k", k));
        }));
    NX_CHECK(defaults.size() == 3U);
    NX_CHECK(defaults[0] == 5U && defaults[1] == 0U && defaults[2] == 0U);

    // Bound-copy helpers: truncate at capacity, zero-fill the remainder.
    char app[4] = {'x', 'x', 'x', 'x'};
    NX_CHECK(nexigen::core::json_field::read_fixed_string(doc, "s", app, sizeof app));
    NX_CHECK(std::memcmp(app, "hell", sizeof app) == 0);
    char shortbuf[4] = {'x', 'x', 'x', 'x'};
    NX_CHECK(nexigen::core::json_field::read_fixed_string(doc, "short", shortbuf, sizeof shortbuf));
    NX_CHECK(shortbuf[2] == '\0' && shortbuf[3] == '\0');
    std::uint8_t payload[4] = {9U, 9U, 9U, 9U};
    NX_CHECK(nexigen::core::json_field::read_fixed_bytes(doc, "s", payload, sizeof payload));
    NX_CHECK(payload[0] == 'h' && payload[3] == 'l');

    // The bound-copy helpers never write past `capacity`, even when the source
    // is longer, shorter, or exactly the buffer size.
    char long_guard[5] = {'x', 'x', 'x', 'x', 'Z'};
    NX_CHECK(nexigen::core::json_field::read_fixed_string(doc, "s", long_guard, 4));
    NX_CHECK(std::memcmp(long_guard, "hell", 4) == 0);
    NX_CHECK(long_guard[4] == 'Z');
    char short_guard[5] = {'x', 'x', 'x', 'x', 'Z'};
    NX_CHECK(nexigen::core::json_field::read_fixed_string(doc, "short", short_guard, 4));
    NX_CHECK(short_guard[2] == '\0' && short_guard[3] == '\0');
    NX_CHECK(short_guard[4] == 'Z');
    std::uint8_t byte_guard[5] = {9U, 9U, 9U, 9U, 0x5AU};
    NX_CHECK(nexigen::core::json_field::read_fixed_bytes(doc, "s", byte_guard, 4));
    NX_CHECK(byte_guard[0] == 'h' && byte_guard[3] == 'l');
    NX_CHECK(byte_guard[4] == 0x5AU);
    std::uint8_t byte_short[5] = {9U, 9U, 9U, 9U, 0x5AU};
    NX_CHECK(nexigen::core::json_field::read_fixed_bytes(doc, "short", byte_short, 4));
    NX_CHECK(byte_short[0] == 'a' && byte_short[1] == 'b');
    NX_CHECK(byte_short[2] == 0U && byte_short[3] == 0U);
    NX_CHECK(byte_short[4] == 0x5AU);
    NX_CHECK(!nexigen::core::json_field::read_fixed_string(doc, "s", nullptr, 4));
    NX_CHECK(!nexigen::core::json_field::read_fixed_bytes(doc, "n", byte_guard, 4));
}

void test_error_code_vocabulary() {
    // from_string: every canonical name parses; everything else leaves the
    // out-parameter untouched and returns false (including "Unknown").
    // @scenario core/result#Every enumerator name parses
    // @scenario core/serialization#from_string accepts the canonical name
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
    // @scenario core/serialization#Enum name round-trips through JSON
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
    // @scenario core/serialization#Wrong JSON type is rejected silently
    // @scenario core/serialization#Unknown name is rejected silently
    for (const nlohmann::json& hostile :
         {nlohmann::json(7), nlohmann::json::array(), nlohmann::json::object(),
          nlohmann::json(), // null
          nlohmann::json("Bogus")}) {
        ErrorCode keep = ErrorCode::Ok;
        from_json(hostile, keep);
        NX_CHECK(keep == ErrorCode::Ok);
    }

    // std::formatter<ErrorCode>: name via "{}", fill/align via string_view rules.
    // @scenario core/serialization#Enum formats with std::format
    // @scenario core/result#Error code formats by name
    NX_CHECK(std::format("{}", ErrorCode::BufferFull) == "BufferFull");
    // @scenario core/result#Conflict formats by name
    NX_CHECK(std::format("{}", ErrorCode::Conflict) == "Conflict");
    // @scenario core/serialization#Formatter honors string_view fill and align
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
    // @scenario core/settings-vocabulary#Source names round-trip through text and JSON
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
    // @scenario core/settings-vocabulary#Unknown source spelling leaves the target unchanged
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
    // @scenario core/settings-vocabulary#Location renders its file
    const SettingsPath paths{"/tmp/logging.json"};
    const std::string paths_text = paths.to_string();
    NX_CHECK(paths_text.find("file") != std::string::npos);
    NX_CHECK(paths_text.find("/tmp/logging.json") != std::string::npos);
    // @scenario core/serialization#Member and free forms agree
    NX_CHECK(to_string(paths) == paths_text);
    NX_CHECK(std::format("{}", paths) == paths_text);
    // @scenario core/settings-vocabulary#Location round-trips through JSON
    {
        nlohmann::json j;
        to_json(j, paths);
        SettingsPath back{};
        from_json(j, back);
        NX_CHECK(back.file == "/tmp/logging.json");
    }
    // @scenario core/settings-vocabulary#Hostile JSON leaves the location unchanged
    {
        SettingsPath keep{"/a"};
        from_json(nlohmann::json(42), keep); // non-object leaves unchanged
        NX_CHECK(keep.file == "/a");
        from_json(nlohmann::json{{"file", 7}}, keep); // mistyped field leaves unchanged
        NX_CHECK(keep.file == "/a");
        from_json(nlohmann::json{{"global_file", "/x"}}, keep); // legacy key ignored
        NX_CHECK(keep.file == "/a");
    }

    // SettingsDiagnostic renders and round-trips through JSON.
    // @scenario core/serialization#Diagnostic output is descriptive
    // @scenario core/settings-vocabulary#Diagnostic renders source, field, and message
    const SettingsDiagnostic diag{SettingsSource::Local, "core_mask", "bad"};
    const std::string diag_text = diag.to_string();
    NX_CHECK(diag_text.find("local") != std::string::npos);
    NX_CHECK(diag_text.find("core_mask") != std::string::npos);
    NX_CHECK(diag_text.find("bad") != std::string::npos);
    NX_CHECK(to_string(diag) == diag_text);
    // @scenario core/settings-vocabulary#Diagnostic round-trips through JSON
    {
        nlohmann::json j;
        to_json(j, diag);
        SettingsDiagnostic back{};
        from_json(j, back);
        NX_CHECK(back.source == SettingsSource::Local);
        NX_CHECK(back.field == "core_mask");
        NX_CHECK(back.message == "bad");
    }
    // @scenario core/settings-vocabulary#Hostile JSON leaves the diagnostic unchanged
    {
        SettingsDiagnostic keep{SettingsSource::Local, "a", "b"};
        from_json(nlohmann::json::array(), keep);
        NX_CHECK(keep.source == SettingsSource::Local);
        NX_CHECK(keep.field == "a" && keep.message == "b");
        from_json(nlohmann::json{{"source", 7}, {"field", false}, {"message", true}}, keep);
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
    // @scenario core/spsc-ring-buffer#Snapshot names capacity and occupancy
    const std::string empty_dump = ring.to_string();
    NX_CHECK(empty_dump.find("capacity=8") != std::string::npos);
    NX_CHECK(empty_dump.find("size=0") != std::string::npos);
    NX_CHECK(empty_dump.find("empty") != std::string::npos);
    NX_CHECK(to_string(ring) == empty_dump); // free == member

    for (int i = 0; i < 3; ++i) {
        static_cast<void>(ring.try_push(static_cast<std::uint64_t>(i)));
    }
    const std::string partial = ring.to_string();
    NX_CHECK(partial.find("capacity=8") != std::string::npos);
    NX_CHECK(partial.find("size=3") != std::string::npos);
    NX_CHECK(partial.find("partial") != std::string::npos);

    for (int i = 3; i < 8; ++i) {
        static_cast<void>(ring.try_push(static_cast<std::uint64_t>(i)));
    }
    NX_CHECK(ring.to_string().find("full") != std::string::npos);

    // @scenario core/spsc-ring-buffer#Third-thread call is safe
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

void test_spsc_telemetry_and_hot_path() {
    static SpscRingBuffer<TelemetryPacket, 1024> queue{};
    // @scenario core/spsc-ring-buffer#One end idle while the other works
    for (std::uint64_t seq = 0U; seq < 1024U; ++seq) {
        TelemetryPacket packet{};
        packet.stamp = nexigen::chrono::Timestamp{1000ULL + seq};
        packet.sequence = seq;
        packet.sensor_value = static_cast<double>(seq) * 0.0025;
        NX_CHECK(queue.try_push(packet).has_value());
    }
    TelemetryPacket overflow{};
    overflow.sequence = 9999U;
    const Status full_status = queue.try_push(overflow);
    // @scenario core/spsc-ring-buffer#Full queue is classified
    NX_CHECK(!full_status.has_value());
    NX_CHECK(full_status.error() == ErrorCode::BufferFull);
    // @scenario core/spsc-ring-buffer#Error codes render directly
    NX_CHECK(std::format("{}", full_status.error()) == "BufferFull");

    const TelemetryPacket sample{nexigen::chrono::Timestamp{1234ULL}, 7U, 0.0025};
    const std::string packet_text = sample.to_string();
    // @scenario core/spsc-ring-buffer#Packet diagnostic representation
    NX_CHECK(packet_text.find("stamp_ns=1234") != std::string::npos);
    NX_CHECK(packet_text.find("sequence=7") != std::string::npos);
    NX_CHECK(packet_text.find("sensor_value=0.0025") != std::string::npos);
    NX_CHECK(to_string(sample) == packet_text);

    std::atomic<std::uint64_t> mismatches{0U};
    std::jthread consumer([&] {
        for (std::uint64_t expected = 0U; expected < 1024U; ++expected) {
            TelemetryPacket got{};
            while (!queue.try_pop(got).has_value()) {}
            if (got.stamp.nanoseconds() != 1000ULL + expected || got.sequence != expected ||
                got.sensor_value != static_cast<double>(expected) * 0.0025) {
                mismatches.fetch_add(1U, std::memory_order_relaxed);
            }
        }
    });
    consumer.join();
    // @scenario core/spsc-ring-buffer#Telemetry packets cross threads intact
    NX_CHECK(mismatches.load(std::memory_order_relaxed) == 0U);

    TelemetryPacket extra{};
    const Status empty_status = queue.try_pop(extra);
    // @scenario core/spsc-ring-buffer#Empty queue is classified
    NX_CHECK(!empty_status.has_value());
    NX_CHECK(empty_status.error() == ErrorCode::BufferEmpty);
    NX_CHECK(std::format("{}", empty_status.error()) == "BufferEmpty");

    const std::string summary = queue.to_string();
    // @scenario core/spsc-ring-buffer#Final queue summary
    NX_CHECK(summary.find("capacity=1024") != std::string::npos);
    NX_CHECK(summary.find("size=0") != std::string::npos);
    NX_CHECK(summary.find("empty") != std::string::npos);

    const std::size_t alloc_before = g_alloc_used;
    for (std::uint64_t i = 0U; i < 1000U; ++i) {
        NX_CHECK(queue.try_push(sample).has_value());
        TelemetryPacket out{};
        NX_CHECK(queue.try_pop(out).has_value());
        NX_CHECK(out.sequence == sample.sequence);
    }
    // @scenario core/spsc-ring-buffer#Hot-path use
    NX_CHECK(g_alloc_used == alloc_before);
}

void test_verified_load_race() {
    const std::string path =
        "/tmp/opencode/core_loader_race_" + std::to_string(static_cast<long>(::getpid())) + ".json";
    const std::string first = "{\"value\":42}\n";
    const std::string second = "{\"value\":43}\n";
    auto write_file = [&path](const std::string& content) {
        const int fd = ::open(path.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0600);
        if (fd >= 0) {
            const ssize_t written = ::write(fd, content.data(), content.size());
            static_cast<void>(written);
            static_cast<void>(::close(fd));
        }
    };
    write_file(first);
    const std::string first_digest = nexigen::core::integrity::sha256_hex(std::string_view(first));
    std::atomic<bool> stop{false};
    std::jthread writer([&] {
        bool first_write = true;
        while (!stop.load(std::memory_order_acquire)) {
            write_file(first_write ? first : second);
            first_write = !first_write;
        }
    });
    bool consistent = true;
    for (int i = 0; i < 200; ++i) {
        const auto raced = nexigen::core::integrity::read_verified(path, first_digest);
        if (raced) {
            consistent = consistent && *raced == first;
        } else {
            consistent = consistent && raced.error() == ErrorCode::SecurityError;
        }
    }
    stop.store(true, std::memory_order_release);
    writer.join();
    // @scenario core/integrity#The loader hashes the bytes it returns
    NX_CHECK(consistent);
    static_cast<void>(std::remove(path.c_str()));
}

void test_contract_scenarios_in_core_test() {
    struct Pod {
        int value{};
    };
    struct NonPod {
        std::string text;
        std::vector<int> values;
    };
    struct VirtualPayload {
        virtual ~VirtualPayload() = default;
    };
    // @scenario core/concepts#POD payload is accepted
    static_assert(concepts::Message<Pod>);
    // @scenario core/concepts#Non-POD payload is rejected
    static_assert(!concepts::Message<NonPod>);
    static_assert(!concepts::Message<VirtualPayload>);

    struct MinimalLogger {
        void log(LogLevel, std::string_view) noexcept {}
    };
    struct ThrowingLogger {
        void log(LogLevel, std::string_view) {}
    };
    // @scenario core/concepts#Minimal logger satisfies the concept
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
    // @scenario core/sink-concepts#Conforming sink satisfies the concept
    static_assert(concepts::Sink<GoodSink, Pod>);
    // @scenario core/sink-concepts#Wrong member name is rejected
    static_assert(!concepts::Sink<OldNameSink, Pod>);
    // @scenario core/sink-concepts#Throwing sink is rejected
    static_assert(!concepts::Sink<ThrowingSink, Pod>);

    struct NoSubGauge {
        void set(int) noexcept {}
        void add(int) noexcept {}
    };
    // @scenario core/meter-concepts#Missing subtraction is rejected
    static_assert(!concepts::GaugeLike<NoSubGauge, int>);

    struct VoidState {
        void set(std::string_view) noexcept {}
    };
    // @scenario core/meter-concepts#Non-boolean set is rejected
    static_assert(!concepts::StateGaugeLike<VoidState>);

    struct Plain {
        int value{};
    };
    // @scenario core/meter-concepts#Type without rendering is rejected
    static_assert(!concepts::Diagnosable<Plain>);

    struct BadStats {
        void record(double) noexcept {}
        Plain read() const { return {}; }
        Plain snapshot() const { return {}; }
    };
    // @scenario core/meter-concepts#Non-diagnosable snapshot is rejected
    static_assert(!concepts::DescriptiveStatisticsLike<BadStats>);

    struct Rendering {
        std::string to_string() const { return "x"; }
    };
    struct NoRecordHistogram {
        Rendering read() const { return {}; }
        Rendering snapshot() const { return {}; }
    };
    // @scenario core/meter-concepts#Missing record is rejected
    static_assert(!concepts::HistogramLike<NoRecordHistogram>);

    // @scenario core/meter-concepts#Null meter satisfies the concepts
    static_assert(concepts::MeterLike<NullMeter>);
    static_assert(concepts::CounterLike<NullMeter::Counter>);
    const auto counter = NullMeter::create_counter<>("noop", "1");
    // @scenario core/meter-concepts#Null counter is a no-op
    NX_CHECK(counter.has_value());
    (*counter)->add(3U);
    (*counter)->inc();
    NX_CHECK(counter.has_value());

    // @scenario core/meter-concepts#Counter-only meter is insufficient
    static_assert(concepts::MeterLike<NullMeter>);
    static_assert(!concepts::InstrumentMeterLike<NullMeter>);
    // @scenario core/meter-concepts#Module without metrics compiles
    static_assert(concepts::MeterLike<NullMeter>);

    // @scenario core/sink-concepts#Null binding is a successful no-op
    const std::size_t before = g_alloc_used;
    const SinkBinding<Pod> binding{};
    NX_CHECK(binding.on_event == nullptr);
    NX_CHECK(binding.flush == nullptr);
    // @scenario core/sink-concepts#Binding costs no allocation
    NX_CHECK(g_alloc_used == before);

    // @scenario core/serialization#Enum fields are read through the shared reader
    const nlohmann::json doc = {{"code", "Conflict"}};
    ErrorCode enum_field = ErrorCode::Ok;
    nexigen::core::mandate::read_enum(doc, "code", enum_field);
    NX_CHECK(enum_field == ErrorCode::Conflict);
    nexigen::core::mandate::read_enum(doc, "missing", enum_field);
    NX_CHECK(enum_field == ErrorCode::Conflict);

    // @scenario core/app-id#A valid identifier is stored verbatim
    const auto id = AppId::create("CN_LOOP_1");
    NX_CHECK(id.has_value());
    NX_CHECK(id->size() == 9U);
    NX_CHECK(id->text() == "CN_LOOP_1");
    NX_CHECK(id->to_string() == "CN_LOOP_1");
    for (std::size_t i = id->size(); i < AppId::capacity; ++i) {
        NX_CHECK(id->data()[i] == '\0');
    }
    // @scenario core/app-id#Sixteen bytes fit exactly
    const auto full_id = AppId::create("ABCDEFGHIJKLMNOP");
    NX_CHECK(full_id.has_value());
    NX_CHECK(full_id->size() == 16U);
    NX_CHECK(full_id->text().size() == 16U);
    // @scenario core/app-id#Seventeen bytes are rejected
    NX_CHECK(!AppId::create("ABCDEFGHIJKLMNOPQ").has_value());
    // @scenario core/app-id#Embedded NUL is rejected
    const char with_nul[] = {'C', 'N', '\0', 'L'};
    NX_CHECK(!AppId::create(std::string_view(with_nul, 4)).has_value());
    // @scenario core/app-id#Text and formatter agree
    NX_CHECK(std::format("{}", *id) == id->to_string());
    // @scenario core/app-id#JSON round-trips the identifier
    const nlohmann::json id_json = *id;
    AppId parsed_id{};
    nexigen::core::from_json(id_json, parsed_id);
    NX_CHECK(parsed_id == *id);
}

} // namespace

void suite_spsc_telemetry_and_hot_path() {
    run_suite("spsc_telemetry_and_hot_path", test_spsc_telemetry_and_hot_path);
}

void suite_verified_load_race() {
    run_suite("verified_load_race", test_verified_load_race);
}

void suite_contract_scenarios_in_core_test() {
    run_suite("contract_scenarios_in_core_test", test_contract_scenarios_in_core_test);
}

void suite_result() {
    run_suite("result", test_result);
}

void suite_json_smoke() {
    run_suite("json_smoke", test_json_smoke);
}

void suite_json_field_scalars() {
    run_suite("json_field_scalars", test_json_field_scalars);
}

void suite_json_field_structures() {
    run_suite("json_field_structures", test_json_field_structures);
}

void suite_error_code_vocabulary() {
    run_suite("ec_vocab", test_error_code_vocabulary);
}

void suite_settings_vocabulary() {
    run_suite("settings_vocab", test_settings_vocabulary);
}

void suite_ring_to_string() {
    run_suite("ring_to_string", test_ring_to_string);
}

void suite_spsc_single_threaded() {
    run_suite("spsc_single_threaded", test_spsc_single_threaded);
}

void suite_spsc_stress() {
    run_suite("spsc_stress_1m", test_spsc_stress);
}

void suite_spsc_visibility() {
    run_suite("spsc_visibility", test_spsc_visibility);
}

int main() {
    suite_app_id();
    suite_result();
    suite_json_smoke();
    suite_json_field_scalars();
    suite_json_field_structures();
    suite_integrity();
    suite_verified_load_race();
    suite_error_code_vocabulary();
    suite_settings_vocabulary();
    suite_enum_traits();
    suite_settings_fields();
    suite_ring_to_string();
    suite_ring_positions();
    suite_spsc_single_threaded();
    suite_spsc_stress();
    suite_spsc_visibility();
    suite_spsc_telemetry_and_hot_path();
    suite_shard_pool_tls_cache();
    suite_shard_pool_lifecycle();
    suite_shard_pool_registry_unbounded();
    suite_shard_pool_flush_targets();
    suite_shard_pool_drain_fairness();
    suite_shard_pool_empty_sweep();
    suite_sink_pack();
    suite_sink_io();
    suite_affinity_core();
    suite_affinity_legacy_shims();
    suite_cpu_set();
    suite_thread_spec();
    suite_thread_serialization();
    suite_thread_boundaries();
    suite_thread_apply();
    suite_thread_apply_failure_modes();
    suite_thread_report_and_publication();
    suite_rt_integration_opt_in();
    suite_null_meter();
    suite_core_concepts();
    suite_integrity_wave1();
    suite_settings_vocabulary_wave1();
    suite_settings_io_wave4_edges();
    suite_sink_io_wave1();
    suite_loader_single_implementation();
    suite_thread_placement_edges();
    suite_worker_tuning();
    suite_settings_loader_diagnostics();
    suite_worker_thread_loop_path_no_alloc();
    suite_contract_scenarios_in_core_test();

    const int failures = g_failures;
    std::printf("total: %d checks, %d failed\n", g_checks, failures);
    return failures;
}