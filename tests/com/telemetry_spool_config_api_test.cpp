// Tests nexigen::com — validated spool construction config, centralized
// invariants, JSON schema contracts and validated open integration (change
// com-spool-config-validation; spec com/spool-config-api).
#include <bit>
#include <concepts>
#include <cstdint>
#include <cstdio>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/com/telemetry_spool_config.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(...)                                                                                 \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

nexigen::com::TelemetrySpoolConfig usable_config() {
    nexigen::com::TelemetrySpoolConfig config{};
    config.path = "/tmp/opencode/spool-config-api";
    config.max_bytes = 4096U;
    config.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x3ULL));
    return config;
}

nexigen::runtime::ThreadSpec invalid_thread_spec() {
    nexigen::runtime::ThreadSpec spec{};
    spec.set_apply_mode(std::bit_cast<nexigen::runtime::ThreadApplyMode>(
        static_cast<std::underlying_type_t<nexigen::runtime::ThreadApplyMode>>(99)));
    return spec;
}

void test_validated_spool_config() {
    using namespace nexigen::com;

    // @scenario com/spool-config-api#Validated spool type lives in existing header
    static_assert(!std::is_default_constructible_v<ValidatedTelemetrySpoolConfig>);
    static_assert(std::is_copy_constructible_v<ValidatedTelemetrySpoolConfig>);
    static_assert(std::is_move_constructible_v<ValidatedTelemetrySpoolConfig>);
    static_assert(
        std::is_same_v<decltype(std::declval<const ValidatedTelemetrySpoolConfig&>().path()),
                       std::string_view>);
    TelemetrySpoolConfig raw = usable_config();

    // @scenario com/spool-config-api#Valid factory preserves values
    const auto validated = make_validated_telemetry_spool_config(raw);
    CHECK(validated.has_value());
    if (validated) {
        CHECK(validated->path() == raw.path);
        CHECK(validated->max_bytes() == raw.max_bytes);
        CHECK(validated->worker_thread() == raw.worker_thread);
        CHECK(validated->to_string() == raw.to_string());
        CHECK(to_string(*validated) == raw.to_string());
        CHECK(std::format("{}", *validated) == raw.to_string());
    }

    // @scenario com/spool-config-api#Validated values are immutable
    auto mutable_source = raw;
    mutable_source.path = "/tmp/mutated";
    mutable_source.max_bytes = 8192U;
    mutable_source.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x1ULL));
    if (validated) {
        ValidatedTelemetrySpoolConfig copied{*validated};
        ValidatedTelemetrySpoolConfig moved{*validated};
        ValidatedTelemetrySpoolConfig moved_source{*validated};
        moved = std::move(moved_source);
        copied = *validated;
        mutable_source.path = "/tmp/mutated-again";
        mutable_source.max_bytes = 16384U;
        CHECK(copied.path() == "/tmp/opencode/spool-config-api");
        CHECK(copied.max_bytes() == 4096U);
        CHECK(copied.worker_thread() == usable_config().worker_thread);
        CHECK(moved.path() == "/tmp/opencode/spool-config-api");
        CHECK(moved.max_bytes() == 4096U);
    }
    // @scenario com/spool-config-api#Validated spool type exposes no public data fields
    // Compile-time surface: accessors only, no public fields/setters are
    // enforced by check_config_api.py; the factory is the sole constructor.

    // @scenario com/spool-config-api#Invalid configs fail atomically
    // @scenario com/spool-config-api#`validate()` and factory share one rule set
    std::string_view field{};
    auto reject = [&field](TelemetrySpoolConfig bad) mutable {
        field = {};
        const auto result = make_validated_telemetry_spool_config(bad, &field);
        CHECK(!result.has_value());
        if (!result.has_value()) {
            CHECK(result.error() == nexigen::core::ErrorCode::InvalidArgument);
        }
        const nexigen::core::Status raw_status = bad.validate();
        CHECK(!raw_status.has_value());
        if (!raw_status.has_value()) {
            CHECK(raw_status.error() == nexigen::core::ErrorCode::InvalidArgument);
        }
        return field;
    };
    auto bad = raw;
    bad.path.clear();
    CHECK(reject(bad) == "path");
    bad = raw;
    bad.max_bytes = 127U;
    CHECK(reject(bad) == "max_bytes");
    bad = raw;
    bad.worker_thread = invalid_thread_spec();
    CHECK(reject(bad) == "worker_thread");
    bad = raw;
    bad.path.clear();
    bad.max_bytes = 0U;
    bad.worker_thread = invalid_thread_spec();
    CHECK(reject(bad) == "path");

    // Boundary: 128 bytes is the minimum valid budget and an empty worker
    // spec inherits placement.
    TelemetrySpoolConfig boundary{};
    boundary.path = "/tmp/opencode/spool-config-min";
    boundary.max_bytes = 128U;
    CHECK(boundary.validate().has_value());
    const auto boundary_validated = make_validated_telemetry_spool_config(boundary);
    CHECK(boundary_validated.has_value());
    if (boundary_validated) {
        CHECK(boundary_validated->max_bytes() == 128U);
        CHECK(boundary_validated->worker_thread().has_requests() == false);
    }
}

void test_spool_config_json_behavior() {
    using namespace nexigen::com;

    // @scenario com/spool-config-api#JSON dialect stays compatible
    TelemetrySpoolConfig config = usable_config();
    nlohmann::json encoded;
    to_json(encoded, config);
    CHECK(encoded.at("path") == config.path);
    CHECK(encoded.at("max_bytes") == config.max_bytes);
    CHECK(encoded.contains("worker_thread"));
    CHECK(encoded.size() == 3U);

    TelemetrySpoolConfig roundtrip{};
    from_json(encoded, roundtrip);
    CHECK(roundtrip.path == config.path);
    CHECK(roundtrip.max_bytes == config.max_bytes);
    CHECK(roundtrip.worker_thread == config.worker_thread);
    CHECK(roundtrip.to_string() == config.to_string());

    TelemetrySpoolConfig empty_worker{};
    empty_worker.path = "/tmp/opencode/spool-config-empty-worker";
    nlohmann::json minimal;
    to_json(minimal, empty_worker);
    CHECK(!minimal.contains("worker_thread"));
    CHECK(minimal.size() == 2U);

    TelemetrySpoolConfig partial{};
    partial.path = "/tmp/sentinel";
    partial.max_bytes = 8192U;
    from_json(nlohmann::json{{"path", "/tmp/updated"}, {"unknown", 42}}, partial);
    CHECK(partial.path == "/tmp/updated");
    CHECK(partial.max_bytes == 8192U);

    TelemetrySpoolConfig atomic = config;
    from_json(nlohmann::json{{"path", "/tmp/rejected"}, {"max_bytes", "wrong"}}, atomic);
    CHECK(atomic.path == config.path);
    CHECK(atomic.max_bytes == config.max_bytes);
    from_json(nlohmann::json::array(), atomic);
    CHECK(atomic.path == config.path);
    from_json(nlohmann::json{{"worker_thread", {{"priority", 200}}}}, atomic);
    CHECK(atomic.path == config.path);
    CHECK(atomic.worker_thread == config.worker_thread);
    from_json(nlohmann::json{{"worker_thread", {{"cpus", {0, 0}}}}, {"path", "/tmp/rejected"}},
              atomic);
    CHECK(atomic.path == config.path);
    CHECK(atomic.worker_thread == config.worker_thread);
    // A signed non-negative integer value is not the unsigned JSON form
    // accepted by this dialect.
    TelemetrySpoolConfig signed_budget = config;
    from_json(nlohmann::json{{"max_bytes", 8192}}, signed_budget);
    CHECK(signed_budget.path == config.path);
    CHECK(signed_budget.max_bytes == config.max_bytes);

    // clang-format off
    // @scenario com/spool-config-api#Structural validation remains separate from semantic invariants
    // clang-format on
    // JSON parsing accepts missing path / zero budget documents; the factory
    // and open() reject them as semantic config errors.
    TelemetrySpoolConfig semantic{};
    semantic.path = "/tmp/opencode/semantic";
    semantic.max_bytes = 4096U;
    from_json(nlohmann::json{{"max_bytes", 0ULL}}, semantic);
    CHECK(semantic.path == "/tmp/opencode/semantic");
    CHECK(semantic.max_bytes == 0U);
    CHECK(!semantic.validate().has_value());
    TelemetrySpoolConfig missing_path{};
    missing_path.path = "/tmp/opencode/keep-path";
    from_json(nlohmann::json{{"max_bytes", 4096ULL}}, missing_path);
    CHECK(missing_path.path == "/tmp/opencode/keep-path");
    CHECK(missing_path.validate().has_value());
}

void test_spool_validated_open_and_raw_fallback() {
    using namespace nexigen::com;
    const std::string path =
        "/tmp/opencode/spool-config-api-" + std::to_string(static_cast<long>(::getpid())) + ".db";
    std::remove(path.c_str());

    TelemetrySpoolConfig raw = usable_config();
    raw.path = path;
    raw.max_bytes = 4096U;
    raw.worker_thread = {};
    const auto validated = make_validated_telemetry_spool_config(raw);
    CHECK(validated.has_value());
    if (validated.has_value()) {
        // @scenario com/spool-config-api#TelemetrySpool accepts validated config
        TelemetrySpool spool;
        CHECK(spool.open(*validated).has_value());
        CHECK(spool.is_open());
        const char payload_text[] = "validated";
        const auto payload =
            std::as_bytes(std::span<const char>(payload_text, sizeof(payload_text) - 1U));
        TransportHeader header{};
        header.sequence = 7U;
        CHECK(spool.append_record(TelemetryStreamKind::Log, header, payload).has_value());
        CHECK(spool.appended() == 1U);
        spool.close();
        CHECK(!spool.is_open());

        // @scenario com/spool-config-api#Raw open overload delegates safely
        TelemetrySpool reopened;
        CHECK(reopened.open(raw).has_value());
        CHECK(reopened.is_open());
        CHECK(reopened.buffered_records() == 1U);
        TelemetrySpoolConfig invalid = raw;
        invalid.path.clear();
        const nexigen::core::Status rejected = reopened.open(invalid);
        CHECK(!rejected.has_value());
        if (!rejected.has_value()) {
            CHECK(rejected.error() == nexigen::core::ErrorCode::InvalidArgument);
        }
        CHECK(!reopened.is_open());

        TelemetrySpoolConfig missing_dir = raw;
        missing_dir.path = "/tmp/opencode/no-such-spool-config-dir/file.db";
        TelemetrySpool degraded;
        const nexigen::core::Status missing = degraded.open(missing_dir);
        CHECK(!missing.has_value());
        if (!missing.has_value()) {
            CHECK(missing.error() == nexigen::core::ErrorCode::SystemError);
        }
        CHECK(degraded.degraded());
    }
    std::remove(path.c_str());
}

} // namespace

int main() {
    test_validated_spool_config();
    test_spool_config_json_behavior();
    test_spool_validated_open_and_raw_fallback();
    std::printf("telemetry_spool_config_api: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
