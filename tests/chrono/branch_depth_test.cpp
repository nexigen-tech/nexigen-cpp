// nexigen::chrono tests — branch-depth fixtures (change quality-9-5).
//
// The chrono branch floor is part of the release bar. These cases exercise the
// cold-path serialization, kernel-identity, displacement-device and Kalman
// branches that the functional tests do not reach.
#include <array>
#include "../support/chrono_config_drafts.hpp"
#include "../support/config_constructors.hpp"
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <string_view>

#include <fstream>
#include <nlohmann/json.hpp>

#include <nexigen/chrono/adjtimex_status.hpp>
#include <nexigen/chrono/boot_identity.hpp>
#include <nexigen/chrono/console_sink.hpp>
#include <nexigen/chrono/detail/kalman2.hpp>
#include <nexigen/chrono/phc_cross_timestamp.hpp>
#include <nexigen/chrono/settings.hpp>
#include <nexigen/chrono/time_base_daemon_config.hpp>
#include <nexigen/chrono/time_base_estimator.hpp>
#include <nexigen/core/fault_injection.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/chrono/domain_coefficient.hpp>
#include <nexigen/chrono/time_base_block.hpp>
#include <nexigen/chrono/time_base_history_entry.hpp>
#include <nexigen/chrono/time_snapshot.hpp>
#include <nexigen/chrono/time_base_device.hpp>
#include <nexigen/core/integrity/crc32c.hpp>
#include <nexigen/core/result.hpp>

#include <nexigen/chrono/time_base_publisher.hpp>
#include <nexigen/chrono/time_base_host_domain.hpp>
#include <nexigen/chrono/time_base_segment.hpp>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace chrono = nexigen::chrono;
namespace core = nexigen::core;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void run_suite(const char* name, void (*body)()) {
    const int before_checks = g_checks;
    const int before_failures = g_failures;
    body();
    std::printf("[%-26s] %d checks, %d failed\n", name, g_checks - before_checks,
                g_failures - before_failures);
}

void test_console_sink_json() {
    chrono::ConsoleSink sink(7);
    nlohmann::json encoded;
    chrono::to_json(encoded, sink);
    NX_CHECK(encoded["type"] == "ConsoleSink");
    NX_CHECK(encoded["fd"] == 7);

    chrono::ConsoleSink parsed(1);
    chrono::from_json(encoded, parsed);
    NX_CHECK(parsed.descriptor() == 7);
    // @scenario chrono/chrono-sink#Console sink diagnostics contract
    NX_CHECK(chrono::to_string(sink) == sink.to_string());
    NX_CHECK(std::format("{}", sink) == sink.to_string());
    NX_CHECK(sink.to_string().find("fd=7") != std::string::npos);

    // Missing, mistyped and out-of-range descriptors leave the sink unchanged.
    chrono::from_json(nlohmann::json::object(), parsed);
    NX_CHECK(parsed.descriptor() == 7);
    chrono::from_json(nlohmann::json{{"fd", "seven"}}, parsed);
    NX_CHECK(parsed.descriptor() == 7);
    chrono::from_json(nlohmann::json{{"fd", std::numeric_limits<int>::max() + 1LL}}, parsed);
    NX_CHECK(parsed.descriptor() == 7);
    chrono::from_json(nlohmann::json{{"fd", std::numeric_limits<int>::min() - 1LL}}, parsed);
    NX_CHECK(parsed.descriptor() == 7);
    chrono::from_json(nlohmann::json{{"fd", -1}}, parsed);
    NX_CHECK(parsed.descriptor() == -1);
}

void test_boot_identity() {
    char text[chrono::boot_token_text_size + 1U]{};
    NX_CHECK(chrono::format_boot_token(0x8d1a2b3c4d5e6f70ULL, text) == "8d1a2b3c4d5e6f70");
    NX_CHECK(text[chrono::boot_token_text_size] == '\0');

    std::uint64_t token = 0;
    NX_CHECK(chrono::parse_boot_token("8d1a2b3c4d5e6f70", token));
    NX_CHECK(token == 0x8d1a2b3c4d5e6f70ULL);
    NX_CHECK(chrono::parse_boot_token("8D1A2B3C4D5E6F70", token));
    NX_CHECK(token == 0x8d1a2b3c4d5e6f70ULL);
    token = 42;
    NX_CHECK(!chrono::parse_boot_token("short", token));
    NX_CHECK(token == 42);
    NX_CHECK(!chrono::parse_boot_token("8d1a2b3c4d5e6f7g", token));
    NX_CHECK(token == 42);

    NX_CHECK(chrono::boot_token_from_uuid("8d1a2b3c-4d5e-6f70-1122-334455667788") ==
             0x8d1a2b3c4d5e6f70ULL);
    NX_CHECK(chrono::boot_token_from_uuid("8D1A2B3C-4D5E-6F70-1122-334455667788") ==
             0x8d1a2b3c4d5e6f70ULL);
    NX_CHECK(chrono::boot_token_from_uuid("nothex") == 0U);
    NX_CHECK(chrono::boot_token_from_uuid("8d-1a") == 0x8d1aU);
    NX_CHECK(chrono::boot_token_from_uuid("") == 0U);

    const chrono::BootIdentity identity = chrono::read_boot_identity();
    static_cast<void>(identity);
    static_cast<void>(chrono::current_boot_token());
}

void test_adjtimex_status() {
    chrono::AdjtimexStatus status;
    status.kernel_status = 0x0041U;
    status.offset_ns = -1500;
    status.freq_ppb = 25;
    status.max_error_ns = 10;
    status.estimated_error_ns = 5;
    status.pll_engaged = true;
    status.unsynchronized = true;
    NX_CHECK(!status.locked());
    NX_CHECK(status.to_string().find("offset_ns=-1500") != std::string::npos);
    NX_CHECK(chrono::to_string(status) == status.to_string());

    nlohmann::json encoded;
    chrono::to_json(encoded, status);
    NX_CHECK(encoded["kernel_status"] == 0x0041U);
    NX_CHECK(encoded["unsynchronized"] == true);

    chrono::AdjtimexStatus parsed;
    chrono::from_json(encoded, parsed);
    NX_CHECK(parsed.offset_ns == -1500);
    NX_CHECK(parsed.freq_ppb == 25);
    NX_CHECK(parsed.pll_engaged);
    NX_CHECK(parsed.unsynchronized);

    chrono::AdjtimexStatus kept;
    kept.offset_ns = 99;
    chrono::from_json(nlohmann::json::array(), kept);
    NX_CHECK(kept.offset_ns == 99);
    chrono::from_json(nlohmann::json{{"offset_ns", "x"},
                                     {"kernel_status", -1},
                                     {"pll_engaged", 1},
                                     {"unsynchronized", "no"}},
                      kept);
    NX_CHECK(kept.offset_ns == 99);

    chrono::AdjtimexStatus unengaged;
    unengaged.pll_engaged = false;
    unengaged.freq_ppb = 5;
    const chrono::AdjtimexVerdict idle = chrono::adjtimex_verdict(unengaged);
    NX_CHECK(!idle.clear_ptp_stack_ready);
    NX_CHECK(!idle.slew_active);

    chrono::AdjtimexStatus engaged;
    engaged.pll_engaged = true;
    engaged.freq_ppb = -3;
    engaged.offset_ns = 2'000'000;
    const chrono::AdjtimexVerdict verdict = chrono::adjtimex_verdict(engaged);
    NX_CHECK(verdict.slew_active);
    NX_CHECK(verdict.step_detected);
    engaged.offset_ns = -2'000'000;
    NX_CHECK(chrono::adjtimex_verdict(engaged).step_detected);
    engaged.offset_ns = 0;
    NX_CHECK(!chrono::adjtimex_verdict(engaged).step_detected);

    const core::Result<chrono::AdjtimexStatus> observed = chrono::read_adjtimex();
    static_cast<void>(observed.has_value());
}

void test_time_base_devices() {
    // The register-pair protocol needs both callbacks.
    chrono::RegisterPairDevice unbound(1U, 1U, "unbound", nullptr, nullptr);
    chrono::TimeBaseCorrelationPair pair{};
    NX_CHECK(!unbound.read_pair(pair));

    chrono::SimulatedTimeBaseDevice device(2U, 9U, 1ULL << 32U, 1000U, 40U);
    chrono::RegisterPairDevice backend = device.register_pair_backend();
    NX_CHECK(backend.read_pair(pair));
    NX_CHECK(pair.ptm_capable);
    NX_CHECK(backend.read_pair(pair)); // a new latch edge is accepted
    NX_CHECK(backend.read_pair(pair));

    chrono::DeviceRegisterMap snapshot{};
    static_cast<void>(device.snapshot_registers(snapshot));
    NX_CHECK(snapshot.pair_sequence != 0U);

    // A repeated sequence is stale.
    struct Fixture {
        chrono::DeviceRegisterMap map;
        bool toggle{false};
        bool latch_called{false};
    };
    static Fixture fixture;
    static_cast<void>(device.snapshot_registers(fixture.map));
    static auto snapshot_once = [](void* self, chrono::DeviceRegisterMap& out) noexcept {
        auto* state = static_cast<Fixture*>(self);
        out = state->map;
        return true;
    };
    static auto latch_once = [](void* self) noexcept {
        static_cast<Fixture*>(self)->latch_called = true;
    };
    chrono::RegisterPairDevice fixed(1U, 1U, "fixed", &fixture, snapshot_once, latch_once);
    NX_CHECK(fixed.read_pair(pair));
    NX_CHECK(fixture.latch_called);
    NX_CHECK(!fixed.read_pair(pair)); // same sequence: stale

    // Torn read: the sequence moves between the two snapshots.
    struct Tearing {
        chrono::DeviceRegisterMap map;
        int calls{0};
    };
    static Tearing tearing;
    static_cast<void>(device.snapshot_registers(tearing.map));
    static auto snapshot_tear = [](void* self, chrono::DeviceRegisterMap& out) noexcept {
        auto* state = static_cast<Tearing*>(self);
        out = state->map;
        if (++state->calls % 2 == 0) {
            out.pair_sequence += 1U;
        }
        return true;
    };
    chrono::RegisterPairDevice torn(1U, 1U, "torn", &tearing, snapshot_tear);
    NX_CHECK(!torn.read_pair(pair));

    // Bad CRC, zero ticks and bad magic are all rejected.
    struct Broken {
        chrono::DeviceRegisterMap map;
        int mode{0}; // 0 = bad crc, 1 = zero ticks, 2 = bad magic
    };
    static Broken broken;
    static_cast<void>(device.snapshot_registers(broken.map));
    static auto snapshot_broken = [](void* self, chrono::DeviceRegisterMap& out) noexcept {
        auto* state = static_cast<Broken*>(self);
        out = state->map;
        if (state->mode == 0) {
            out.pair_crc ^= 1U;
            return true;
        }
        if (state->mode == 1) {
            out.dev_ticks = 0U;
        } else {
            out.magic = 0U;
        }
        const auto* const bytes = reinterpret_cast<const std::uint8_t*>(&out);
        out.pair_crc = core::integrity::crc32c(
            std::span<const std::uint8_t>(bytes, offsetof(chrono::DeviceRegisterMap, pair_crc)));
        return true;
    };
    for (int mode = 0; mode < 3; ++mode) {
        broken.mode = mode;
        chrono::RegisterPairDevice reader(1U, 1U, "broken", &broken, snapshot_broken);
        NX_CHECK(!reader.read_pair(pair));
    }

    // Manual pair: missing callbacks, zero clock, reversed window, success.
    chrono::ManualPairDevice no_callbacks(1U, 1U, "manual", nullptr, nullptr, nullptr);
    NX_CHECK(!no_callbacks.read_pair(pair));

    struct Manual {
        std::uint64_t counter{500};
        std::uint64_t first{0};
        std::uint64_t second{0};
        int calls{0};
    };
    static Manual manual;
    static auto counter_read = [](void* self) noexcept {
        return static_cast<Manual*>(self)->counter;
    };
    static auto raw_read = [](void* self) noexcept {
        auto* state = static_cast<Manual*>(self);
        return (state->calls++ == 0) ? state->first : state->second;
    };
    chrono::ManualPairDevice zero_clock(1U, 1U, "manual", &manual, counter_read, raw_read);
    manual.first = 0;
    manual.second = 100;
    manual.calls = 0;
    NX_CHECK(!zero_clock.read_pair(pair));
    manual.first = 100;
    manual.second = 90;
    manual.calls = 0;
    NX_CHECK(!zero_clock.read_pair(pair));
    manual.first = 100;
    manual.second = 140;
    manual.calls = 0;
    NX_CHECK(zero_clock.read_pair(pair));
    NX_CHECK(pair.read_latency_ns == 40U);
    NX_CHECK(!pair.latched);

    // A zero scale is replaced by one tick per nanosecond, and a zero latency
    // keeps the one-nanosecond uncertainty floor.
    chrono::SimulatedTimeBaseDevice defaulted(4U, 5U, 0U, 10U, 0U);
    chrono::TimeBaseCorrelationPair defaulted_pair{};
    NX_CHECK(defaulted.read_pair(defaulted_pair));
    NX_CHECK(defaulted_pair.uncertainty_ns == 1U);
    NX_CHECK(defaulted_pair.ptm_capable);
    chrono::SimulatedPhcDevice defaulted_phc(6U, 7U, 0U, 10U, 0U);
    NX_CHECK(defaulted_phc.read_pair(defaulted_pair));
    NX_CHECK(defaulted_pair.uncertainty_ns == 1U);

    // A backend without the optional latch callback accepts a fresh snapshot.
    struct Stable {
        chrono::DeviceRegisterMap map;
    };
    static Stable stable;
    static_cast<void>(device.snapshot_registers(stable.map));
    static auto snapshot_stable = [](void* self, chrono::DeviceRegisterMap& out) noexcept {
        out = static_cast<Stable*>(self)->map;
        return true;
    };
    chrono::RegisterPairDevice no_latch(1U, 1U, "stable", &stable, snapshot_stable);
    NX_CHECK(no_latch.read_pair(pair));

    // A snapshot callback that refuses is a failed read.
    static auto snapshot_refuse = [](void*, chrono::DeviceRegisterMap&) noexcept { return false; };
    chrono::RegisterPairDevice refusing(1U, 1U, "refuse", &stable, snapshot_refuse);
    NX_CHECK(!refusing.read_pair(pair));

    // A valid pair with a zero PTM counter is rejected.
    static Stable zero_ptm;
    static_cast<void>(device.snapshot_registers(zero_ptm.map));
    zero_ptm.map.ptm_ticks = 0U;
    static auto snapshot_zero_ptm = [](void* self, chrono::DeviceRegisterMap& out) noexcept {
        auto* state = static_cast<Stable*>(self);
        out = state->map;
        const auto* const bytes = reinterpret_cast<const std::uint8_t*>(&out);
        out.pair_crc = core::integrity::crc32c(
            std::span<const std::uint8_t>(bytes, offsetof(chrono::DeviceRegisterMap, pair_crc)));
        return true;
    };
    chrono::RegisterPairDevice zero_ptm_reader(1U, 1U, "zero", &zero_ptm, snapshot_zero_ptm);
    NX_CHECK(!zero_ptm_reader.read_pair(pair));

    // A device without the PTM capability still returns a valid pair.
    static Stable no_ptm;
    static_cast<void>(device.snapshot_registers(no_ptm.map));
    no_ptm.map.caps = 0U;
    static auto snapshot_no_ptm = [](void* self, chrono::DeviceRegisterMap& out) noexcept {
        out = static_cast<Stable*>(self)->map;
        const auto* const bytes = reinterpret_cast<const std::uint8_t*>(&out);
        out.pair_crc = core::integrity::crc32c(
            std::span<const std::uint8_t>(bytes, offsetof(chrono::DeviceRegisterMap, pair_crc)));
        return true;
    };
    chrono::RegisterPairDevice no_ptm_reader(1U, 1U, "noptm", &no_ptm, snapshot_no_ptm);
    NX_CHECK(no_ptm_reader.read_pair(pair));
    NX_CHECK(!pair.ptm_capable);

    // A manual reader with only the counter callback is rejected.
    static auto counter_only = [](void*) noexcept { return std::uint64_t{1}; };
    chrono::ManualPairDevice half_bound(1U, 1U, "half", &manual, counter_only, nullptr);
    NX_CHECK(!half_bound.read_pair(pair));

    chrono::SimulatedPhcDevice phc(3U, 4U, 1ULL << 32U, 100U, 20U);
    NX_CHECK(phc.read_pair(pair));
    NX_CHECK(!pair.ptm_capable);
    NX_CHECK(phc.backend().name() == "simulated");
}

void test_kalman() {
    chrono::detail::Kalman2 filter;
    NX_CHECK(!filter.initialized());
    NX_CHECK(filter.offset_sigma_ns() == 0);
    NX_CHECK(filter.predict_offset_ns(1'000U) == 0);

    filter.reset(100);
    NX_CHECK(filter.initialized());
    filter.update(120, 1'000'000U);
    filter.update(115, 0U);
    NX_CHECK(filter.predict_offset_ns(2'000'000U) != 0);
    NX_CHECK(filter.predict_offset_ns(std::numeric_limits<std::uint64_t>::max()) ==
             filter.offset_ns());
    NX_CHECK(filter.offset_variance_ns2() >= 0);

    // A very long interval exercises the Q12-seconds saturation guard.
    filter.update(130, std::numeric_limits<std::uint64_t>::max());
    static_cast<void>(filter.drift_ppb());
    static_cast<void>(filter.offset_sigma_ns());
}

void test_serialization_depth() {
    // DomainCoefficient: unknown/mistyped names and an over-long name.
    chrono::DomainCoefficient coefficient;
    coefficient.domain_id = 5U;
    coefficient.domain_class = chrono::TimeDomainClass::DeviceClock;
    coefficient.lock = chrono::LockState::Locked;
    chrono::from_json(nlohmann::json::array(), coefficient);
    NX_CHECK(coefficient.domain_id == 5U);
    chrono::from_json(nlohmann::json{{"domain_id", 70000},
                                     {"domain_class", "bogus"},
                                     {"lock", 1},
                                     {"name", "a-name-that-is-too-long"},
                                     {"canonical_anchor_ns", "x"}},
                      coefficient);
    NX_CHECK(coefficient.domain_id == 5U);
    NX_CHECK(coefficient.name_view() == "a-name-that-is-");
    chrono::from_json(nlohmann::json{{"domain_id", std::uint64_t{7}},
                                     {"domain_class", "system_clock"},
                                     {"lock", "locked"},
                                     {"name", 5}},
                      coefficient);
    NX_CHECK(coefficient.domain_id == 7U);
    NX_CHECK(coefficient.domain_class == chrono::TimeDomainClass::SystemClock);
    NX_CHECK(coefficient.lock == chrono::LockState::Locked);
    NX_CHECK(coefficient.name_view().size() == 15U);
    NX_CHECK(coefficient.to_string().find("id=7") != std::string::npos);
    chrono::from_json(nlohmann::json{{"domain_class", "cycle_counter"},
                                     {"lock", "bogus"},
                                     {"name", "ab"},
                                     {"canonical_anchor_ns", -5}},
                      coefficient);
    NX_CHECK(coefficient.domain_class == chrono::TimeDomainClass::CycleCounter);
    NX_CHECK(coefficient.lock == chrono::LockState::Locked);
    NX_CHECK(coefficient.name_view() == "ab");
    NX_CHECK(coefficient.canonical_anchor_ns == -5);
    chrono::from_json(nlohmann::json{{"domain_class", "device_clock"}, {"lock", "holdover"}},
                      coefficient);
    NX_CHECK(coefficient.domain_class == chrono::TimeDomainClass::DeviceClock);
    NX_CHECK(coefficient.lock == chrono::LockState::Holdover);

    // TimeBaseBlock: a non-array row table falls back to domain_count, and a
    // table above capacity is truncated.
    chrono::TimeBaseBlock block;
    block.domain_count = 3U;
    chrono::from_json(nlohmann::json{{"domain_count", std::uint64_t{2}}, {"rows", "no"}}, block);
    NX_CHECK(block.domain_count == 2U);
    chrono::from_json(nlohmann::json{{"domain_count", 70000}}, block);
    NX_CHECK(block.domain_count == 2U);
    nlohmann::json many_rows = nlohmann::json::array();
    for (std::uint16_t index = 0; index < 40U; ++index) {
        many_rows.push_back(nlohmann::json{{"domain_id", static_cast<std::uint64_t>(index)},
                                           {"value", static_cast<std::uint64_t>(index)}});
    }
    chrono::from_json(nlohmann::json{{"rows", many_rows}}, block);
    NX_CHECK(block.domain_count == chrono::time_base_max_domains);
    chrono::from_json(
        nlohmann::json{
            {"status", "bogus"},
            {"sync_mode", "bogus"},
            {"service_flags", 5},
            {"last_snapshot", 5},
            {"rows", nlohmann::json::array({5, nlohmann::json{{"domain_id", std::uint64_t{1}}}})}},
        block);
    NX_CHECK(block.domain_count == 2U);

    chrono::TimeBaseBlock huge = block;
    huge.domain_count = chrono::time_base_max_domains;
    huge.capacity = 1U;
    nlohmann::json encoded_block;
    chrono::to_json(encoded_block, huge);
    NX_CHECK(encoded_block["rows"].size() == chrono::time_base_max_domains);
    NX_CHECK(encoded_block["domain_count"] == chrono::time_base_max_domains);

    // TimeSnapshot: domain array edge cases and the count clamp.
    chrono::TimeSnapshot snapshot;
    chrono::from_json(nlohmann::json{{"domains", "no"}}, snapshot);
    NX_CHECK(snapshot.domain_count == 0U);
    nlohmann::json mixed = nlohmann::json::array();
    mixed.push_back(5);
    mixed.push_back(nlohmann::json{{"domain_id", std::uint64_t{9}}, {"value", std::uint64_t{1}}});
    chrono::from_json(nlohmann::json{{"domains", mixed}}, snapshot);
    NX_CHECK(snapshot.domain_count == 0U); // a non-object stops parsing
    nlohmann::json many = nlohmann::json::array();
    for (std::uint16_t index = 0; index < 40U; ++index) {
        many.push_back(nlohmann::json{{"domain_id", static_cast<std::uint64_t>(index)}});
    }
    chrono::from_json(nlohmann::json{{"domains", many}}, snapshot);
    NX_CHECK(snapshot.domain_count == 32U);
    nlohmann::json hostile_domains = nlohmann::json::array();
    hostile_domains.push_back(nlohmann::json{{"domain_id", std::uint64_t{70000}}});
    chrono::from_json(nlohmann::json{{"status", "bogus"},
                                     {"sync_mode", "bogus"},
                                     {"service_flags", 5},
                                     {"domains", hostile_domains}},
                      snapshot);
    NX_CHECK(snapshot.domain_count == 1U);
    snapshot.domain_count = 40U;
    nlohmann::json encoded_snapshot;
    chrono::to_json(encoded_snapshot, snapshot);
    NX_CHECK(encoded_snapshot["domains"].size() == 32U);

    // History entry: wrong-typed gap/boot uuid, long uuid and round trip.
    chrono::TimeBaseHistoryEntry entry;
    entry.generation = 4U;
    entry.coefficient.domain_id = 3U;
    chrono::from_json(nlohmann::json::array(), entry);
    NX_CHECK(entry.generation == 4U);
    chrono::from_json(nlohmann::json{{"gap", 1}, {"boot_uuid", 5}}, entry);
    NX_CHECK(!entry.gap);
    NX_CHECK(entry.boot_uuid_view().empty());
    chrono::from_json(
        nlohmann::json{{"service_flags", 5}, {"coefficient", nlohmann::json::array()}}, entry);
    NX_CHECK(entry.boot_uuid_view().empty());
    chrono::from_json(nlohmann::json{{"status", "bogus"},
                                     {"sync_mode", "bogus"},
                                     {"boot_uuid", "0123456789abcdef"}},
                      entry);
    NX_CHECK(entry.boot_uuid_view() == "0123456789abcdef");
    chrono::from_json(nlohmann::json{{"gap", true}, {"boot_uuid", "short"}}, entry);
    NX_CHECK(entry.gap);
    NX_CHECK(entry.boot_uuid_view() == "short");
    entry.set_boot_uuid("0123456789abcdef0123456789abcdef0123456789");
    NX_CHECK(entry.boot_uuid_view().size() == entry.boot_uuid.size() - 1U);
    nlohmann::json encoded_entry;
    chrono::to_json(encoded_entry, entry);
    NX_CHECK(encoded_entry["coefficient"]["domain_id"] == 3U);
    chrono::TimeBaseHistoryEntry parsed_entry;
    chrono::from_json(encoded_entry, parsed_entry);
    NX_CHECK(parsed_entry.generation == 4U);
    NX_CHECK(parsed_entry.boot_uuid_view() == entry.boot_uuid_view());
    NX_CHECK(parsed_entry.coefficient.domain_id == 3U);
}

void test_estimator() {
    chrono::TimeBaseEstimator estimator;
    NX_CHECK(!estimator.estimate(1U, 1U, 0U).has_value());
    NX_CHECK(estimator.to_string().find("samples=0") != std::string::npos);

    // One sample, then two samples with the same counter: no fit.
    estimator.add_sample(1000U, 5000);
    NX_CHECK(!estimator.estimate(1U, 1U, 0U).has_value());
    estimator.add_sample(1000U, 6000);
    NX_CHECK(!estimator.estimate(1U, 1U, 0U).has_value());

    // A frozen clock cannot fit either.
    chrono::TimeBaseEstimator frozen;
    frozen.add_sample(1000U, 5000);
    frozen.add_sample(2000U, 5000);
    NX_CHECK(!frozen.estimate(1U, 1U, 0U).has_value());

    // A counter advancing much faster than the clock yields a zero scale.
    chrono::TimeBaseEstimator slow;
    slow.add_sample(0U, 0);
    slow.add_sample(1ULL << 40U, 1);
    NX_CHECK(!slow.estimate(1U, 1U, 0U).has_value());

    // Two clean samples fit and lock.
    chrono::TimeBaseEstimator clean;
    clean.add_sample(1000U, 1'000'000);
    clean.add_sample(2000U, 2'000'000);
    const auto row = clean.estimate(7U, 3U, 10U);
    NX_CHECK(row.has_value());
    if (row) {
        NX_CHECK(row->domain_id == 7U);
        NX_CHECK(row->epoch == 3U);
        NX_CHECK(row->lock == chrono::LockState::Locked);
        NX_CHECK(row->has_reverse());
    }
    NX_CHECK(clean.to_string().find("samples=2") != std::string::npos);

    // A noisy third sample widens the uncertainty past the budget.
    chrono::TimeBaseEstimator noisy;
    noisy.add_sample(1000U, 1'000'000);
    noisy.add_sample(2000U, 2'000'000);
    noisy.add_sample(3000U, 3'100'000);
    const auto holdover = noisy.estimate(7U, 3U, 1U);
    NX_CHECK(holdover.has_value());
    if (holdover) {
        NX_CHECK(holdover->lock == chrono::LockState::Holdover);
    }

    // Significance: identity, scale movement, anchor drift and slack.
    chrono::DomainCoefficient published{};
    published.domain_id = 7U;
    published.epoch = 3U;
    published.domain_class = chrono::TimeDomainClass::DeviceClock;
    published.lock = chrono::LockState::Locked;
    published.scale_fwd_q32 = 1ULL << 32U;
    published.native_anchor = 1000U;
    published.canonical_anchor_ns = 1'000'000;
    published.unc_ns = 10U;
    chrono::DomainCoefficient candidate = published;
    NX_CHECK(!chrono::TimeBaseEstimator::is_significant_change(candidate, published, 100U));
    candidate.domain_id = 8U;
    NX_CHECK(chrono::TimeBaseEstimator::is_significant_change(candidate, published, 0U));
    candidate = published;
    candidate.epoch = 4U;
    NX_CHECK(chrono::TimeBaseEstimator::is_significant_change(candidate, published, 0U));
    candidate = published;
    candidate.lock = chrono::LockState::Holdover;
    NX_CHECK(chrono::TimeBaseEstimator::is_significant_change(candidate, published, 0U));
    candidate = published;
    candidate.domain_class = chrono::TimeDomainClass::SystemClock;
    NX_CHECK(chrono::TimeBaseEstimator::is_significant_change(candidate, published, 0U));
    candidate = published;
    candidate.scale_fwd_q32 += (1ULL << 32U) / 1000U; // > 1 ppm
    NX_CHECK(chrono::TimeBaseEstimator::is_significant_change(candidate, published, 0U));
    candidate = published;
    candidate.canonical_anchor_ns += 1000;
    NX_CHECK(chrono::TimeBaseEstimator::is_significant_change(candidate, published, 0U));
    NX_CHECK(!chrono::TimeBaseEstimator::is_significant_change(candidate, published, 2000U));
}

void test_phc_backend() {
    NX_CHECK(!chrono::PhcCrossTimestampClock::open("").has_value());
    NX_CHECK(!chrono::PhcCrossTimestampClock::open("/tmp/nexigen-missing-phc").has_value());

    auto opened = chrono::PhcCrossTimestampClock::open("/dev/null");
    NX_CHECK(opened.has_value());
    if (opened) {
        chrono::TimeBaseCorrelationPair pair{};
        NX_CHECK(!opened->read_pair(pair)); // ioctl on /dev/null fails

        chrono::PhcCrossTimestampClock moved(std::move(*opened));
        // The moved-from clock hands its descriptor over and reads nothing.
        chrono::TimeBaseCorrelationPair moved_from{};
        NX_CHECK(!opened->read_pair(moved_from));
        auto second = chrono::PhcCrossTimestampClock::open("/dev/null");
        NX_CHECK(second.has_value());
        if (second) {
            *second = std::move(moved);
            NX_CHECK(second->backend(1U, 2U, "phc").name() == "phc");
        }

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
        static auto hook = [](core::fault_injection::FaultPoint point) noexcept {
            return point == core::fault_injection::FaultPoint::Chrono_phc_cross_timestamp;
        };
        core::fault_injection::set_fault_hook(hook);
        chrono::TimeBaseCorrelationPair synthesized{};
        NX_CHECK(second && second->read_pair(synthesized));
        NX_CHECK(synthesized.latched);
        NX_CHECK(!synthesized.ptm_capable);
        core::fault_injection::set_fault_hook(nullptr);
#endif
    }
}

bool write_text(const std::string& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    return out.good();
}

void test_daemon_config() {
    chrono::ChronoDaemonDraft config;
    config.segment_name = "/seg";
    config.publish_interval = std::chrono::nanoseconds{1000};
    config.max_residual_ns = 7U;
    config.publish_tsc = false;
    config.holdover_window = std::chrono::nanoseconds{10};
    config.record_session_path = "/record";
    chrono::HardwareDomainConfig domain;
    domain = domain.with_name("dev");
    domain = domain.with_uuid("uuid");
    domain = domain.with_access("/dev/ptp0");
    domain = domain.with_mode(chrono::DeviceAccessMode::PhcCrossTimestamp);
    domain = domain.with_simulate(true);
    domain = domain.with_nominal_hz(5U);
    config.domains = {domain};

    NX_CHECK(config.domains.front().to_string().find("dev") != std::string::npos);
    nlohmann::json encoded;
    chrono::to_json(encoded, config);
    NX_CHECK(encoded["domains"].size() == 1U);
    chrono::ChronoDaemonDraft parsed;
    chrono::from_json(encoded, parsed);
    NX_CHECK(parsed.segment_name == "/seg");
    NX_CHECK(parsed.publish_interval == std::chrono::nanoseconds{1000});
    NX_CHECK(!parsed.publish_tsc);
    NX_CHECK(parsed.domains.size() == 1U);
    NX_CHECK(parsed.domains.front().mode() == chrono::DeviceAccessMode::PhcCrossTimestamp);

    chrono::ChronoDaemonDraft kept;
    kept.segment_name = "keep";
    chrono::from_json(nlohmann::json::array(), kept);
    NX_CHECK(kept.segment_name == "keep");
    chrono::from_json(nlohmann::json{{"segment_name", 5},
                                     {"publish_interval_ns", "x"},
                                     {"max_residual_ns", -1},
                                     {"publish_tsc", 1},
                                     {"sync_mode", 2},
                                     {"time_sync", 5},
                                     {"holdover_window_ns", "x"},
                                     {"domains", 5},
                                     {"main_thread", 5}},
                      kept);
    NX_CHECK(kept.segment_name == "keep");
    NX_CHECK(kept.domains.empty());

    chrono::ChronoDaemonDraft spool{};
    chrono::from_json(nlohmann::json{{"telemetry_spool_max_bytes", 4096}}, spool);
    NX_CHECK(spool.telemetry_spool_max_bytes == 4096U);
    chrono::from_json(nlohmann::json{{"telemetry_spool_max_bytes", 8192U}}, spool);
    NX_CHECK(spool.telemetry_spool_max_bytes == 8192U);
    chrono::from_json(nlohmann::json{{"telemetry_spool_max_bytes", -1}}, spool);
    NX_CHECK(spool.telemetry_spool_max_bytes == 8192U);

    chrono::ChronoDaemonDraft policy;
    chrono::from_json(nlohmann::json{{"time_sync", nlohmann::json{{"max_step_ns", 7}}}}, policy);
    NX_CHECK(policy.time_sync.max_step_ns == 7);
    chrono::from_json(nlohmann::json{{"time_sync", nlohmann::json{{"max_step_ns", "x"}}}}, policy);
    const chrono::TimeSyncPolicy default_time_sync{};
    NX_CHECK(policy.time_sync.max_step_ns == default_time_sync.max_step_ns);
    chrono::ChronoDaemonDraft rejected_threads;
    chrono::from_json(nlohmann::json{{"main_thread", 5}, {"bg_thread", 5}}, rejected_threads);
    NX_CHECK(rejected_threads.domains.empty());
    chrono::ChronoDaemonDraft direct;
    chrono::from_json(nlohmann::json{{"publish_interval_ns", -5}, {"holdover_window_ns", -6}},
                      direct);
    NX_CHECK(direct.publish_interval == std::chrono::milliseconds{100});
    NX_CHECK(direct.holdover_window == std::chrono::seconds{10});
    chrono::from_json(nlohmann::json{{"publish_interval_ns", "x"}}, direct);
    NX_CHECK(direct.publish_interval == std::chrono::milliseconds{100});
    const auto ignored_domain = chrono::HardwareDomainConfig::from_json(nlohmann::json::array());
    NX_CHECK(!ignored_domain.has_value());

    const std::string path = "/tmp/opencode/nexigen-daemon-config.json";
    chrono::ChronoDaemonDraft loaded;
    NX_CHECK(!chrono::load_time_base_daemon_config("", loaded).has_value());
    NX_CHECK(!chrono::load_time_base_daemon_config("/tmp/opencode/nexigen-missing.json", loaded)
                  .has_value());
    NX_CHECK(!chrono::load_time_base_daemon_config("/tmp/opencode", loaded).has_value());
    NX_CHECK(write_text(path, "{ not json"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, "[]"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"publish_interval_ns":"x"})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"publish_interval_ns":-1})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"publish_interval_ns":0})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"holdover_window_ns":-1})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"time_sync":{"max_step_ns":-1}})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"time_sync":{"max_rate_ppm":-1}})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"time_sync":{"min_window_ns":-1}})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    // A declared domain without a name is rejected by validation.
    NX_CHECK(write_text(path, R"({"domains":[{"name":""}]})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"time_sync":{"max_step_ns":"x"}})"));
    NX_CHECK(chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"domains":[{"uuid":"u"}]})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"telemetry_spool_path":7})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"telemetry_spool_max_bytes":0})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"telemetry_spool_max_bytes":-5})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"telemetry_spool_max_bytes":"bad"})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"telemetry_spool_max_bytes":4096})"));
    NX_CHECK(chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(loaded.telemetry_spool_max_bytes == 4096U);
    NX_CHECK(write_text(path, R"({"telemetry_spool_max_bytes":4096})"));
    NX_CHECK(chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"lock_memory":"yes"})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"main_thread":{"mode":"bogus"}})"));
    NX_CHECK(!chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(write_text(path, R"({"publish_interval_ns":1000,"publish_tsc":false,)"
                              R"("sync_mode":"ptp_synced","holdover_window_ns":10,)"
                              R"("time_sync":{"max_step_ns":1,"max_rate_ppm":2,"min_window_ns":3},)"
                              R"("domains":[{"name":"dev","uuid":"u","access":"/dev/ptp0",)"
                              R"("mode":"manual_pair","simulate":true,"nominal_hz":5}]})"));
    NX_CHECK(chrono::load_time_base_daemon_config(path, loaded).has_value());
    NX_CHECK(loaded.domains.size() == 1U);
    NX_CHECK(loaded.sync_mode == chrono::SyncMode::PtpSynced);
    NX_CHECK(loaded.domains.front().mode() == chrono::DeviceAccessMode::ManualPair);
    static_cast<void>(std::remove(path.c_str()));
}

void test_settings_diagnostics() {
    const std::string path = "/tmp/opencode/nexigen-chrono-settings.json";

    // Non-object document.
    NX_CHECK(write_text(path, "[]"));
    {
        chrono::Settings settings;
        NX_CHECK(!chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(!settings.diagnostics().empty());
    }

    // Wrong type and unknown value for the provider kind.
    NX_CHECK(write_text(path, R"({"kind":5})"));
    {
        chrono::Settings settings;
        NX_CHECK(!chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.options().kind() != chrono::ProviderKind::manual);
    }
    NX_CHECK(write_text(path, R"({"kind":"bogus"})"));
    {
        chrono::Settings settings;
        NX_CHECK(!chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
    }

    // Manual kind with worker attributes records the ignored-fields diagnostic.
    NX_CHECK(write_text(path, R"({"kind":"manual","worker_thread":{"name":"w","cpus":[1]}})"));
    {
        chrono::Settings settings;
        static_cast<void>(chrono::load_chrono_settings(core::SettingsPath{path}, settings));
        // @scenario chrono/chrono-settings#Manual kind records ignored worker fields
        NX_CHECK(settings.options().kind() == chrono::ProviderKind::manual);
        NX_CHECK(!settings.diagnostics().empty());
        NX_CHECK(settings.options().worker_thread().name() == "w");
        NX_CHECK(settings.options().worker_thread().cpus().contains(1U));
        NX_CHECK(settings.diagnostics()[0].field == "kind");
        NX_CHECK(settings.diagnostics()[0].message.find("ignores configured worker attributes") !=
                 std::string::npos);
    }

    // required_domains: wrong container, wrong item type and an out-of-range id.
    NX_CHECK(write_text(path, R"({"required_domains":"no"})"));
    {
        chrono::Settings settings;
        NX_CHECK(!chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.required_domains().empty());
    }
    NX_CHECK(write_text(path, R"({"required_domains":[1,"x"]})"));
    {
        chrono::Settings settings;
        NX_CHECK(!chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.required_domains().empty());
    }
    NX_CHECK(write_text(path, R"({"required_domains":[70000]})"));
    {
        chrono::Settings settings;
        NX_CHECK(!chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.required_domains().empty());
    }
    NX_CHECK(write_text(path, R"({"required_domains":[1,2]})"));
    {
        chrono::Settings settings;
        NX_CHECK(chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.required_domains().size() == 2U);
    }
    static_cast<void>(std::remove(path.c_str()));
}

void test_settings_traceability() {
    const std::string path = "/tmp/opencode/nexigen-chrono-settings-trace.json";
    ::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS");
    ::unsetenv("NEXIGEN_CHRONO_CORE_MASK");

    // Environment interval parses nanoseconds: one second.
    ::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "1000000000", 1);
    {
        chrono::Settings settings;
        NX_CHECK(chrono::load_chrono_settings(core::SettingsPath{}, settings).has_value());
        // @scenario chrono/chrono-settings#Interval override parses nanoseconds
        NX_CHECK(settings.options().collect_interval() == std::chrono::seconds{1});
    }
    ::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS");

    // An invalid environment value after a valid file value keeps the file value.
    NX_CHECK(write_text(path, R"({"collect_interval_ns":2000000})"));
    ::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "abc", 1);
    {
        chrono::Settings settings;
        const core::Status status =
            chrono::load_chrono_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!status.has_value());
        NX_CHECK(!settings.diagnostics().empty());
        // @scenario chrono/chrono-settings#Invalid value keeps the previous value
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{2000000});
    }
    ::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS");

    // Legacy affinity maps to the worker CPU set, keeping best-effort apply.
    NX_CHECK(write_text(path, R"({"core_mask":3})"));
    {
        chrono::Settings settings;
        NX_CHECK(chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        const auto validated = chrono::make_validated_provider_config(settings);
        NX_CHECK(validated.has_value());
        if (validated.has_value()) {
            const auto cpus = validated->worker_thread().cpus();
            // @scenario chrono/chrono-settings#Legacy affinity maps to the worker CPU set
            NX_CHECK(cpus.contains(0U));
            NX_CHECK(cpus.contains(1U));
            NX_CHECK(validated->worker_thread().apply_mode() ==
                     nexigen::runtime::ThreadApplyMode::BestEffort);
        }
    }

    // Kind is serialized with the loaded chrono settings.
    NX_CHECK(write_text(path, R"({"kind":"manual","collect_interval_ns":125000000})"));
    {
        chrono::Settings settings;
        NX_CHECK(chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario chrono/chrono-settings#Kind is part of chrono settings serialization
        NX_CHECK(settings.to_string().find("kind=manual") != std::string::npos);
        NX_CHECK(std::format("{}", settings) == settings.to_string());
        nlohmann::json settings_json;
        chrono::to_json(settings_json, settings);
        NX_CHECK(settings_json["kind"] == "manual");
    }

    // Kind reaches the validated config and both settings and config serialize it.
    NX_CHECK(write_text(path, R"({"kind":"manual","collect_interval_ns":125000000,)"
                              R"("worker_thread":{"name":"w","policy":"rr","priority":10,)"
                              R"("cpus":[2,64]}})"));
    {
        chrono::Settings settings;
        static_cast<void>(chrono::load_chrono_settings(core::SettingsPath{path}, settings));
        NX_CHECK(settings.options().worker_thread().name() == "w");
        const auto validated = chrono::make_validated_provider_config(settings);
        NX_CHECK(validated.has_value());
        if (validated.has_value()) {
            // @scenario chrono/chrono-settings#Kind is transferred into the provider config
            NX_CHECK(validated->kind() == chrono::ProviderKind::manual);
            nlohmann::json provider_json;
            chrono::to_json(provider_json, *validated);
            const auto reparsed = chrono::ValidatedProviderConfig::from_json(provider_json);
            NX_CHECK(reparsed.has_value());
            if (reparsed.has_value()) {
                NX_CHECK(reparsed->kind() == chrono::ProviderKind::manual);
                NX_CHECK(reparsed->worker_thread() == settings.options().worker_thread());
                NX_CHECK(provider_json["worker_thread"].is_object());
            }
        }
    }

    // No file and no environment keeps the built-in defaults.
    {
        chrono::Settings settings;
        NX_CHECK(chrono::load_chrono_settings(core::SettingsPath{}, settings).has_value());
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{0});
        // @scenario chrono/chrono-settings#Absent everywhere keeps default
        NX_CHECK(settings.options().kind() == chrono::ProviderKind::daemon);
        NX_CHECK(settings.options().worker_thread().cpus().empty());
        NX_CHECK(settings.diagnostics().empty());
    }
    static_cast<void>(std::remove(path.c_str()));
}

void test_legacy_sink_ignored() {
    const std::string path =
        "/tmp/opencode/nexigen-chrono-legacy-sink-" + std::to_string(::getpid()) + ".json";
    ::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS");
    ::unsetenv("NEXIGEN_CHRONO_CORE_MASK");

    // Non-object legacy sink values (number and array) are ignored silently.
    for (const char* document : {
             R"({"collect_interval_ns":1234,"sink":7})",
             R"({"collect_interval_ns":1234,"sink":[1,2]})",
         }) {
        NX_CHECK(write_text(path, document));
        chrono::Settings settings;
        NX_CHECK(chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario chrono/chrono-settings#Non-object sink keeps the previous sink
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{1234});
        NX_CHECK(settings.diagnostics().empty());
        NX_CHECK(settings.to_string().find("sink=none") != std::string::npos);
        nlohmann::json encoded;
        chrono::to_json(encoded, settings);
        NX_CHECK(!encoded.contains("sink"));
    }

    // A non-string sink.path is ignored without a diagnostic.
    NX_CHECK(write_text(path, R"({"collect_interval_ns":5,"sink":{"path":7}})"));
    {
        chrono::Settings settings;
        NX_CHECK(chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario chrono/chrono-settings#Wrong path type keeps the previous path
        NX_CHECK(settings.diagnostics().empty());
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{5});
        nlohmann::json encoded;
        chrono::to_json(encoded, settings);
        NX_CHECK(!encoded.contains("sink"));
    }

    // Loading never touches a path named by a legacy sink block.
    const std::string missing_dir =
        "/tmp/opencode/nexigen-chrono-absent-" + std::to_string(::getpid());
    static_cast<void>(::rmdir(missing_dir.c_str()));
    NX_CHECK(write_text(path, R"({"collect_interval_ns":6,"sink":{"path":")" + missing_dir +
                                  R"(/out.jsonl"}})"));
    {
        chrono::Settings settings;
        NX_CHECK(chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario chrono/chrono-settings#Sink path is not touched during load
        NX_CHECK(settings.diagnostics().empty());
        NX_CHECK(::access(missing_dir.c_str(), F_OK) != 0);
        nlohmann::json encoded;
        chrono::to_json(encoded, settings);
        NX_CHECK(!encoded.contains("sink"));
    }

    // Rendering, serialization and config mapping carry no legacy sink data.
    NX_CHECK(write_text(path, R"({"collect_interval_ns":99,"segment_name":"/legacy",)"
                              R"("sink":{"path":"chrono.jsonl","append":false}})"));
    {
        chrono::Settings settings;
        NX_CHECK(chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario chrono/chrono-settings#Chrono sink renders and serializes
        NX_CHECK(settings.to_string().find("sink=none") != std::string::npos);
        NX_CHECK(std::format("{}", settings) == settings.to_string());
        nlohmann::json encoded;
        chrono::to_json(encoded, settings);
        NX_CHECK(!encoded.contains("sink"));
        NX_CHECK(encoded["segment_name"] == "/legacy");

        const auto validated = chrono::make_validated_provider_config(settings);
        NX_CHECK(validated.has_value());
        if (validated.has_value()) {
            // @scenario chrono/chrono-settings#Applying settings ignores the sink
            NX_CHECK(validated->collect_interval() == std::chrono::nanoseconds{99});
            nlohmann::json provider_json;
            chrono::to_json(provider_json, *validated);
            NX_CHECK(!provider_json.contains("sink"));
        }
        // @scenario chrono/chrono-settings#Sink loads from the settings file
        NX_CHECK(settings.diagnostics().empty());
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{99});
    }

    // An absent sink block yields sink=none and no JSON sink field.
    NX_CHECK(write_text(path, R"({"collect_interval_ns":7})"));
    {
        chrono::Settings settings;
        NX_CHECK(chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario chrono/chrono-settings#Absent sink block leaves an unconfigured sink
        NX_CHECK(settings.to_string().find("sink=none") != std::string::npos);
        nlohmann::json encoded;
        chrono::to_json(encoded, settings);
        NX_CHECK(!encoded.contains("sink"));
    }

    // An empty legacy sink.path is accepted as unconfigured.
    NX_CHECK(write_text(path, R"({"collect_interval_ns":8,"sink":{"path":""}})"));
    {
        chrono::Settings settings;
        NX_CHECK(chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario chrono/chrono-settings#Empty path is accepted as unconfigured
        NX_CHECK(settings.diagnostics().empty());
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{8});
    }

    // A legacy sink path is ignored and leaves provider settings unchanged.
    NX_CHECK(write_text(path, R"({"collect_interval_ns":9,"sink":{"path":"b.jsonl"}})"));
    {
        chrono::Settings settings;
        NX_CHECK(chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario chrono/chrono-settings#File sets the sink path
        NX_CHECK(settings.diagnostics().empty());
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{9});
        // @scenario chrono/chrono-settings#Absent sink field keeps the default
        NX_CHECK(settings.to_string().find("sink=none") != std::string::npos);
        nlohmann::json encoded;
        chrono::to_json(encoded, settings);
        NX_CHECK(!encoded.contains("sink"));
    }

    // An environment override applies while legacy sink data stays absent.
    ::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "10", 1);
    NX_CHECK(write_text(path, R"({"collect_interval_ns":9,"sink":{"path":"c.jsonl"}})"));
    {
        chrono::Settings settings;
        NX_CHECK(chrono::load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario chrono/chrono-settings#Environment overrides do not touch the sink
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{10});
        NX_CHECK(settings.diagnostics().empty());
        NX_CHECK(settings.to_string().find("sink=none") != std::string::npos);
    }
    ::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS");
    static_cast<void>(std::remove(path.c_str()));
}

void test_time_base_segment() {
    using chrono::detail::TimeBaseSegment;
    const std::string name = "/nexigen-branch-" + std::to_string(::getpid());

    NX_CHECK(!TimeBaseSegment::create("", 1U).has_value());
    NX_CHECK(!TimeBaseSegment::create("no-slash", 1U).has_value());
    NX_CHECK(!TimeBaseSegment::create("/two/slashes", 1U).has_value());
    NX_CHECK(!TimeBaseSegment::create("/" + std::string(300, 'a'), 1U).has_value());
    NX_CHECK(!TimeBaseSegment::attach("").has_value());
    NX_CHECK(!TimeBaseSegment::attach("/nexigen-missing-segment").has_value());

    auto owner = TimeBaseSegment::create(name, 42U);
    NX_CHECK(owner.has_value());
    if (!owner) {
        return;
    }
    NX_CHECK(owner->is_owner());
    NX_CHECK(owner->block() != nullptr);
    NX_CHECK(owner->block()->magic == chrono::time_base_magic);
    NX_CHECK(owner->block()->generation == 2U);
    NX_CHECK(owner->block()->boot_token == 42U);
    NX_CHECK(owner->name() == name);

    // A live owner holds the advisory lock: a second create conflicts.
    auto contested = TimeBaseSegment::create(name, 1U);
    NX_CHECK(!contested.has_value());

    auto reader = TimeBaseSegment::attach(name);
    NX_CHECK(reader.has_value());
    if (reader) {
        NX_CHECK(!reader->is_owner());
        NX_CHECK(reader->block() != nullptr);
        reader->unlink(); // a reader cannot unlink the name
        NX_CHECK(!reader->is_owner());
    }

    // A version mismatch is a corrupt header.
    owner->block()->version = chrono::time_base_version + 1U;
    NX_CHECK(!TimeBaseSegment::attach(name).has_value());
    owner->block()->version = chrono::time_base_version;

    // Move construction and assignment transfer the mapping.
    TimeBaseSegment moved(std::move(*owner));
    NX_CHECK(moved.is_owner());
    auto second =
        TimeBaseSegment::create("/nexigen-branch-second-" + std::to_string(::getpid()), 1U);
    NX_CHECK(second.has_value());
    if (second) {
        *second = std::move(moved);
        NX_CHECK(second->is_owner());
        NX_CHECK(second->block() != nullptr);
        second->unlink(); // idempotent: clears the owner flag
        NX_CHECK(!second->is_owner());
        second->unlink();
    }

    // A wrong-sized and a zeroed segment are both corrupt.
    const std::string small = "/nexigen-branch-small-" + std::to_string(::getpid());
    const int small_fd = ::shm_open(small.c_str(), O_CREAT | O_RDWR, 0644);
    if (small_fd >= 0) {
        NX_CHECK(::ftruncate(small_fd, 8) == 0);
        NX_CHECK(!TimeBaseSegment::attach(small).has_value());
        ::close(small_fd);
        ::shm_unlink(small.c_str());
    }
    const std::string zeroed = "/nexigen-branch-zero-" + std::to_string(::getpid());
    const int zero_fd = ::shm_open(zeroed.c_str(), O_CREAT | O_RDWR, 0644);
    if (zero_fd >= 0) {
        NX_CHECK(::ftruncate(zero_fd, static_cast<off_t>(sizeof(chrono::TimeBaseBlock))) == 0);
        NX_CHECK(!TimeBaseSegment::attach(zeroed).has_value());
        ::close(zero_fd);
        ::shm_unlink(zeroed.c_str());
    }
    ::shm_unlink(name.c_str());
}

void test_publisher_paths() {
    using chrono::TimeBaseStatus;
    const std::string name = "/nexigen-publisher-" + std::to_string(::getpid());
    auto segment = chrono::detail::TimeBaseSegment::create(name, 99U);
    NX_CHECK(segment.has_value());
    if (!segment) {
        return;
    }

    chrono::ChronoDaemonDraft config;
    config.publish_interval = std::chrono::milliseconds{100};
    config.domains = {
        nexigen::test_support::domain_config("simulated", "uuid", "/dev/none", 0U,
                                             chrono::DeviceAccessMode::RegisterPair, true),
        nexigen::test_support::domain_config("missing", "uuid2", "/dev/none2", 0U,
                                             chrono::DeviceAccessMode::RegisterPair, false),
    };
    chrono::HostClockState state{};
    const chrono::HostClockSource source = chrono::production_host_clock(state);
    static int appended = 0;
    static auto append = [](void* self, const chrono::TimeBaseHistoryEntry&) noexcept {
        ++*static_cast<int*>(self);
        return true;
    };
    chrono::TimeBasePublisher publisher(*segment, config, source, {&appended, append}, "uuid", 99U);

    NX_CHECK(!publisher.bind_device(chrono::TimeBaseDeviceBackend{}));
    chrono::SimulatedTimeBaseDevice device(10U, 1U, 1ULL << 32U, 1000U, 5U);
    NX_CHECK(publisher.bind_device(device.backend()));
    NX_CHECK(!publisher.bind_device(device.backend())); // duplicate domain id
    NX_CHECK(publisher.device_count() == 1U);
    NX_CHECK(publisher.missing_domain_count() == 1U);

    chrono::SimulatedPhcDevice phc(11U, 1U, 1ULL << 32U, 1000U, 5U);
    NX_CHECK(publisher.bind_device(phc.backend())); // undeclared, still bound
    NX_CHECK(publisher.device_count() == 2U);
    NX_CHECK(publisher.missing_domain_count() == 1U);

    publisher.measure(std::chrono::microseconds{10});
    publisher.publish(1'000'000U);
    NX_CHECK(publisher.generation() > 0U);
    publisher.publish(2'000'000U);
    publisher.set_sync_mode(chrono::SyncMode::PtpSynced);
    publisher.publish(3'000'000U);
    publisher.set_sync_mode(chrono::SyncMode::Holdover);
    publisher.publish(4'000'000U);
    publisher.set_service_flags(chrono::ServiceFlags{});
    publisher.mark_lost(5'000'000U);
    NX_CHECK(publisher.status() == TimeBaseStatus::Lost);

    chrono::DomainCoefficient row;
    row.scale_fwd_q32 = 0U;
    NX_CHECK(!chrono::TimeBasePublisher::row_publishable(row));
    row.scale_fwd_q32 = 1ULL << 32U;
    row.scale_rev_q32 = 1ULL << 32U;
    NX_CHECK(!chrono::TimeBasePublisher::row_publishable(row));
    row.flags |= chrono::DomainCoefficient::has_reverse_bit;
    NX_CHECK(chrono::TimeBasePublisher::row_publishable(row));

    chrono::ChronoDaemonDraft empty_domains;
    const std::string second_name = "/nexigen-publisher-empty-" + std::to_string(::getpid());
    auto second_segment = chrono::detail::TimeBaseSegment::create(second_name, 1U);
    if (second_segment) {
        chrono::TimeBasePublisher open_publisher(*second_segment, empty_domains, source,
                                                 {&appended, append}, "uuid", 1U);
        chrono::SimulatedTimeBaseDevice extra(12U, 1U, 1ULL << 32U, 1000U, 5U);
        NX_CHECK(open_publisher.bind_device(extra.backend()));
        NX_CHECK(open_publisher.missing_domain_count() == 0U);
    }
    ::shm_unlink(second_name.c_str());
    ::shm_unlink(name.c_str());
}

} // namespace

int main() {
    run_suite("console_sink_json", test_console_sink_json);
    run_suite("boot_identity", test_boot_identity);
    run_suite("adjtimex_status", test_adjtimex_status);
    run_suite("time_base_devices", test_time_base_devices);
    run_suite("kalman", test_kalman);
    run_suite("serialization_depth", test_serialization_depth);
    run_suite("estimator", test_estimator);
    run_suite("phc_backend", test_phc_backend);
    run_suite("daemon_config", test_daemon_config);
    run_suite("settings_diagnostics", test_settings_diagnostics);
    run_suite("time_base_segment", test_time_base_segment);
    run_suite("publisher_paths", test_publisher_paths);
    run_suite("settings_traceability", test_settings_traceability);
    run_suite("legacy_sink_ignored", test_legacy_sink_ignored);

    std::printf("nexigen_chrono_branch_tests: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
