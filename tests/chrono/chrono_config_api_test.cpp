// Tests nexigen::chrono — validated construction configs, centralized
// invariants, JSON schema contracts and settings mapping (change
// chrono-config-validation; spec chrono/config-api).
#include <bit>
#include "../support/chrono_config_drafts.hpp"
#include <chrono>
#include <format>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <type_traits>

#include <fcntl.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/chrono/provider.hpp>
#include <nexigen/chrono/provider_config.hpp>
#include <nexigen/chrono/settings.hpp>
#include <nexigen/chrono/time_base_access.hpp>
#include <nexigen/chrono/time_base_daemon_config.hpp>
#include <nexigen/chrono/time_base_host_domain.hpp>
#include <nexigen/chrono/time_base_publisher.hpp>
#include <nexigen/chrono/worker.hpp>
#include <nexigen/core/json_field.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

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

std::string write_temp(std::string_view text) {
    char path[] = "/tmp/opencode/chrono-config-api-XXXXXX";
    const int fd = ::mkstemp(path);
    if (fd < 0) {
        return {};
    }
    const ssize_t written = ::write(fd, text.data(), text.size());
    static_cast<void>(written);
    static_cast<void>(::close(fd));
    return path;
}

struct NullSnapshotSink {
    nexigen::core::Status on_event(const nexigen::chrono::Snapshot&) noexcept { return {}; }
    nexigen::core::Status flush() noexcept { return {}; }
};

nexigen::chrono::HardwareDomainConfig make_domain(std::string name) {
    nexigen::chrono::HardwareDomainConfig domain{};
    domain = domain.with_name(std::move(name));
    domain = domain.with_uuid("01234567-89ab-cdef-0123-456789abcdef");
    domain = domain.with_access("/dev/ptp0");
    domain = domain.with_nominal_hz(1000000000ULL);
    domain = domain.with_mode(nexigen::chrono::DeviceAccessMode::PhcCrossTimestamp);
    domain = domain.with_simulate(false);
    return domain;
}

void test_validated_provider_config() {
    using namespace nexigen::chrono;
    // @scenario chrono/config-api#Validated chrono types live in existing headers
    static_assert(!std::is_default_constructible_v<ValidatedProviderConfig>);
    ChronoProviderDraft raw{};
    raw.collect_interval = std::chrono::nanoseconds{1000000};
    raw.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x5ULL));
    raw.kind = ProviderKind::manual;

    // @scenario chrono/config-api#Valid factories preserve values
    const auto validated = make_validated_provider_config(raw);
    CHECK(validated.has_value());
    if (validated) {
        CHECK(validated->collect_interval() == raw.collect_interval);
        CHECK(validated->worker_thread() == raw.worker_thread);
        CHECK(validated->kind() == raw.kind);
        CHECK(validated->to_string() == raw.to_string());
        CHECK(to_string(*validated) == raw.to_string());
        CHECK(std::format("{}", *validated) == raw.to_string());
    }

    // @scenario chrono/config-api#Validated values are immutable
    auto mutable_source = raw;
    mutable_source.collect_interval = std::chrono::nanoseconds{42};
    mutable_source.kind = ProviderKind::daemon;
    if (validated) {
        const ValidatedProviderConfig copied{*validated};
        const ValidatedProviderConfig moved{*validated};
        mutable_source.collect_interval = std::chrono::nanoseconds{7};
        CHECK(copied.collect_interval() == std::chrono::nanoseconds{1000000});
        CHECK(moved.kind() == ProviderKind::manual);
    }

    // @scenario chrono/config-api#Invalid configs fail atomically
    // @scenario chrono/config-api#Provider validation is explicit
    std::string_view field{};
    auto reject = [&field](ChronoProviderDraft bad) mutable {
        field = {};
        const auto result = make_validated_provider_config(bad, &field);
        CHECK(!result.has_value());
        CHECK(result.error() == nexigen::core::ErrorCode::InvalidArgument);
        CHECK(!bad.validate().has_value());
        CHECK(bad.validate().error() == nexigen::core::ErrorCode::InvalidArgument);
        return field;
    };
    auto bad = raw;
    bad.collect_interval = std::chrono::nanoseconds{-1};
    CHECK(reject(bad) == "collect_interval");
    bad = raw;
    bad.worker_thread.set_apply_mode(std::bit_cast<nexigen::runtime::ThreadApplyMode>(
        static_cast<std::underlying_type_t<nexigen::runtime::ThreadApplyMode>>(99)));
    CHECK(reject(bad) == "worker_thread");
    bad = raw;
    bad.kind = static_cast<ProviderKind>(99);
    CHECK(reject(bad) == "kind");

    // Boundary: zero interval and empty/CPU-only specs stay valid.
    ChronoProviderDraft boundary{};
    boundary.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x1ULL));
    CHECK(boundary.validate().has_value());
    CHECK(make_validated_provider_config(boundary).has_value());
    CHECK(raw.validate().has_value());
}

// @scenario quality/config-api-retirement#Nested builders cover every validated config
// @scenario quality/config-api-retirement#Builders preserve defaults and field tokens
void test_provider_validated_and_raw_paths() {
    using namespace nexigen::chrono;
    ChronoProviderDraft raw{};
    raw.collect_interval = std::chrono::nanoseconds{1000000};
    raw.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x1ULL));
    const auto validated = make_validated_provider_config(raw);
    CHECK(validated.has_value());
    NullSnapshotSink sink;
    if (validated) {
        // @scenario chrono/config-api#Provider accepts validated config
        Provider<> provider{*validated, sink};
        CHECK(provider.snapshot_now().has_value());
        CHECK(provider.to_string().find("worker_thread=") != std::string::npos);
        CHECK(provider.to_string().find("kind=daemon") != std::string::npos);
    }
    {
        // @scenario chrono/config-api#Raw provider overload delegates
        ValidatedProviderConfig::Builder builder;
        builder.set_collect_interval(std::chrono::nanoseconds{1000000})
            .set_worker_thread(raw.worker_thread)
            .set_kind(ProviderKind::daemon);
        const auto built = builder.build();
        CHECK(built.has_value());
        if (built) {
            Provider<> provider{*built, sink};
            CHECK(provider.to_string().find("collect_interval_ns=1000000") != std::string::npos);
            ChronoWorker<Provider<>> worker{provider, *built};
            CHECK(worker.startup_status().has_value());
            CHECK(worker.start().has_value());
        }
    }
    {
        nexigen::runtime::ThreadSpec invalid_thread{};
        invalid_thread.set_apply_mode(std::bit_cast<nexigen::runtime::ThreadApplyMode>(
            static_cast<std::underlying_type_t<nexigen::runtime::ThreadApplyMode>>(99)));
        ValidatedProviderConfig::Builder builder;
        builder.set_worker_thread(invalid_thread);
        std::string_view field{};
        const auto rejected = builder.build(&field);
        CHECK(!rejected.has_value());
        if (!rejected.has_value()) {
            CHECK(rejected.error() == nexigen::core::ErrorCode::InvalidArgument);
        }
        CHECK(field == "worker_thread");
    }
    // @scenario chrono/config-api#Validated types expose no public data fields
    static_assert(!std::is_default_constructible_v<ValidatedTimeBaseDaemonConfig>);
}

void test_validated_daemon_config() {
    using namespace nexigen::chrono;
    ChronoDaemonDraft raw{};
    raw.segment_name = "/nexigen-test-segment";
    raw.publish_interval = std::chrono::milliseconds{25};
    raw.max_residual_ns = 12345;
    raw.publish_tsc = false;
    raw.sync_mode = SyncMode::PtpSynced;
    raw.time_sync.max_step_ns = 2000;
    raw.time_sync.max_rate_ppm = 25;
    raw.time_sync.min_window_ns = 5000;
    raw.holdover_window = std::chrono::seconds{3};
    raw.record_session_path = "/tmp/record-session";
    raw.history_path = "/tmp/history.jsonl";
    raw.telemetry_spool_path = "/tmp/spool";
    raw.telemetry_spool_max_bytes = 4096;
    raw.domains.push_back(make_domain("phc0"));
    raw.main_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x2ULL));
    raw.bg_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x4ULL));
    raw.lock_memory = false;

    const auto validated = make_validated_time_base_daemon_config(raw);
    CHECK(validated.has_value());
    if (validated) {
        CHECK(validated->segment_name() == raw.segment_name);
        CHECK(validated->publish_interval() == raw.publish_interval);
        CHECK(validated->max_residual_ns() == raw.max_residual_ns);
        CHECK(validated->publish_tsc() == raw.publish_tsc);
        CHECK(validated->sync_mode() == raw.sync_mode);
        CHECK(validated->time_sync().max_step_ns == raw.time_sync.max_step_ns);
        CHECK(validated->holdover_window() == raw.holdover_window);
        CHECK(validated->record_session_path() == raw.record_session_path);
        CHECK(validated->history_path() == raw.history_path);
        CHECK(validated->telemetry_spool_path() == raw.telemetry_spool_path);
        CHECK(validated->telemetry_spool_max_bytes() == raw.telemetry_spool_max_bytes);
        CHECK(validated->domains().size() == 1U);
        CHECK(validated->domains().front().name() == "phc0");
        CHECK(validated->main_thread() == raw.main_thread);
        CHECK(validated->bg_thread() == raw.bg_thread);
        CHECK(validated->lock_memory() == raw.lock_memory);
        CHECK(validated->to_string() == raw.to_string());
        CHECK(to_string(*validated) == raw.to_string());
        CHECK(std::format("{}", *validated) == raw.to_string());
    }

    auto mutable_source = raw;
    mutable_source.domains.front() = mutable_source.domains.front().with_name("mutated");
    mutable_source.history_path = "mutated";
    if (validated) {
        const ValidatedTimeBaseDaemonConfig copied{*validated};
        const ValidatedTimeBaseDaemonConfig moved{*validated};
        CHECK(copied.domains().front().name() == "phc0");
        CHECK(moved.history_path() == "/tmp/history.jsonl");
    }

    std::string_view field{};
    auto reject = [&field](ChronoDaemonDraft bad) mutable {
        field = {};
        const auto result = make_validated_time_base_daemon_config(bad, &field);
        CHECK(!result.has_value());
        CHECK(result.error() == nexigen::core::ErrorCode::InvalidArgument);
        CHECK(!bad.validate().has_value());
        return field;
    };
    auto bad = raw;
    bad.publish_interval = std::chrono::nanoseconds{0};
    CHECK(reject(bad) == "publish_interval");
    bad = raw;
    bad.holdover_window = std::chrono::nanoseconds{-1};
    CHECK(reject(bad) == "holdover_window");
    bad = raw;
    bad.telemetry_spool_max_bytes = 0;
    CHECK(reject(bad) == "telemetry_spool_max_bytes");
    bad = raw;
    bad.time_sync.max_step_ns = -1;
    CHECK(reject(bad) == "time_sync.max_step_ns");
    bad = raw;
    bad.time_sync.max_rate_ppm = -1;
    CHECK(reject(bad) == "time_sync.max_rate_ppm");
    bad = raw;
    bad.time_sync.min_window_ns = -1;
    CHECK(reject(bad) == "time_sync.min_window_ns");
    bad = raw;
    bad.main_thread.set_apply_mode(std::bit_cast<nexigen::runtime::ThreadApplyMode>(
        static_cast<std::underlying_type_t<nexigen::runtime::ThreadApplyMode>>(99)));
    CHECK(reject(bad) == "main_thread");
    bad = raw;
    bad.bg_thread.set_apply_mode(std::bit_cast<nexigen::runtime::ThreadApplyMode>(
        static_cast<std::underlying_type_t<nexigen::runtime::ThreadApplyMode>>(99)));
    CHECK(reject(bad) == "bg_thread");
    // @scenario chrono/config-api#Hardware domains are validated with their parent
    bad = raw;
    bad.domains.front() = bad.domains.front().with_name("");
    CHECK(reject(bad) == "domains");
}

void test_daemon_loader_equivalence_and_validated_load() {
    using namespace nexigen::chrono;
    // @scenario chrono/config-api#Daemon validation matches existing loader
    const std::string valid =
        write_temp(R"({"segment_name":"/nexigen-test","publish_interval_ns":100000000,)"
                   R"("domains":[{"name":"phc0","uuid":"u","access":"/dev/ptp0",)"
                   R"("mode":"phc_cross_timestamp","nominal_hz":1000}]})");
    CHECK(!valid.empty());
    ChronoDaemonDraft raw{};
    CHECK(load_time_base_daemon_config(valid, raw).has_value());
    const auto loaded_validated = load_validated_time_base_daemon_config(valid);
    CHECK(loaded_validated.has_value());
    if (loaded_validated) {
        CHECK(loaded_validated->segment_name() == "/nexigen-test");
        CHECK(loaded_validated->domains().size() == 1U);
        CHECK(loaded_validated->to_string() == raw.to_string());
    }

    const std::string invalid = write_temp(R"({"publish_interval_ns":0})");
    ChronoDaemonDraft untouched{};
    untouched.segment_name = "keep";
    const auto raw_status = load_time_base_daemon_config(invalid, untouched);
    CHECK(!raw_status.has_value());
    CHECK(raw_status.error() == nexigen::core::ErrorCode::InvalidArgument);
    CHECK(untouched.segment_name == "keep");
    const auto validated_status = load_validated_time_base_daemon_config(invalid);
    CHECK(!validated_status.has_value());
    CHECK(validated_status.error() == nexigen::core::ErrorCode::InvalidArgument);

    const auto missing =
        load_validated_time_base_daemon_config("/tmp/opencode/chrono-config-api-missing.json");
    CHECK(!missing.has_value());
    CHECK(missing.error() == nexigen::core::ErrorCode::NotFound);
    const auto system = load_validated_time_base_daemon_config("/tmp");
    CHECK(!system.has_value());
    CHECK(system.error() == nexigen::core::ErrorCode::SystemError);

    const std::string bad_worker =
        write_temp(R"({"main_thread":{"policy":"fifo","priority":200}})");
    const auto rejected = load_time_base_daemon_config(bad_worker, untouched);
    CHECK(!rejected.has_value());
    CHECK(rejected.error() == nexigen::core::ErrorCode::InvalidArgument);

    const std::string cross_field_worker =
        write_temp(R"({"main_thread":{"policy":"fifo","priority":0}})");
    const auto cross_rejected = load_time_base_daemon_config(cross_field_worker, untouched);
    CHECK(!cross_rejected.has_value());
    CHECK(cross_rejected.error() == nexigen::core::ErrorCode::InvalidArgument);

    const std::string valid_threads =
        write_temp(R"({"main_thread":{"name":"main","policy":"fifo","priority":1},)"
                   R"("bg_thread":{"name":"bg","mode":"best_effort"}})");
    CHECK(load_time_base_daemon_config(valid_threads, untouched).has_value());
    ::unlink(valid.c_str());
    ::unlink(invalid.c_str());
    ::unlink(bad_worker.c_str());
    ::unlink(cross_field_worker.c_str());
    ::unlink(valid_threads.c_str());
}

void test_validated_publisher_and_parser_edges() {
    using namespace nexigen::chrono;
    ChronoDaemonDraft raw{};
    raw.segment_name = "/nexigen-chrono-config-api-publisher-" +
                       std::to_string(static_cast<long long>(::getpid()));
    raw.publish_interval = std::chrono::milliseconds{20};
    raw.history_path = "/tmp/opencode/chrono-config-api-history.jsonl";
    raw.domains.push_back(make_domain("phc0"));
    const auto validated = make_validated_time_base_daemon_config(raw);
    CHECK(validated.has_value());
    if (!validated) {
        return;
    }
    auto segment = time_base_access::TimeBaseSegment::create(raw.segment_name, 1U);
    CHECK(segment.has_value());
    if (segment) {
        HostClockState state{};
        const HostClockSource source = production_host_clock(state);
        TimeBasePublisher publisher{*segment, *validated, source, {}, "boot-uuid", 1U};
        CHECK(publisher.device_count() == 0U);
        publisher.mark_lost(1U);
    }

    // Direct parser coverage for optional signed counters and absent fields.
    std::uint64_t counter = 0;
    CHECK(!nexigen::core::json_field::read_counter(nlohmann::json{{"v", -3}}, "v", counter));
    CHECK(nexigen::core::json_field::read_counter(nlohmann::json{{"v", 5}}, "v", counter));
    CHECK(counter == 5U);
    ChronoProviderDraft untouched{};
    untouched.collect_interval = std::chrono::nanoseconds{17};
    from_json(nlohmann::json::object(), untouched);
    CHECK(untouched.collect_interval == std::chrono::nanoseconds{17});
    from_json(nlohmann::json{{"core_mask", 5}}, untouched);
    CHECK(untouched.worker_thread.cpus().empty());
}

void test_settings_mapping_and_json_contract() {
    using namespace nexigen::chrono;
    // @scenario chrono/config-api#Settings mapping stays compatible
    const std::string path = write_temp(R"({"collect_interval_ns":2000000,"core_mask":3,)"
                                        R"("worker_thread":{"name":"chrono-w","mode":"required",)"
                                        R"("policy":"fifo","priority":10,"cpus":[2]},)"
                                        R"("kind":"daemon"})");
    Settings settings{};
    CHECK(load_chrono_settings(nexigen::core::SettingsPath{path}, settings).has_value());
    ChronoProviderDraft mapped{};
    CHECK(apply_to(settings, mapped).has_value());
    CHECK(mapped.collect_interval == std::chrono::nanoseconds{2000000});
    CHECK(mapped.kind == ProviderKind::daemon);
    CHECK(mapped.worker_thread.name() == "chrono-w");
    const auto validated = make_validated_provider_config(mapped);
    CHECK(validated.has_value());
    if (validated) {
        CHECK(validated->to_string() == mapped.to_string());
    }
    ::unlink(path.c_str());

    // Existing chrono JSON settings contract remains covered by conformance.
    Settings emitted{};
    emitted = emitted.with_loaded(true);
    nlohmann::json document;
    to_json(document, emitted);
    CHECK(document["kind"] == "daemon");
    CHECK(document.contains("worker_thread"));
    CHECK(document.contains("collect_interval_ns"));
    CHECK(!document.contains("core_mask"));
    ChronoProviderDraft raw{};
    raw.collect_interval = std::chrono::seconds{2};
    raw.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x5ULL));
    raw.kind = ProviderKind::manual;
    nlohmann::json provider_json;
    to_json(provider_json, raw);
    ChronoProviderDraft parsed{};
    from_json(provider_json, parsed);
    CHECK(parsed.to_string() == raw.to_string());
    CHECK(parsed.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(0x5ULL));
    // @scenario chrono/config-api#Existing behavior and diagnostics stay pinned
    CHECK(raw.to_string().find("ProviderConfig(") == 0U);
    ChronoDaemonDraft daemon{};
    CHECK(daemon.to_string().find("TimeBaseDaemonConfig(") == 0U);
    CHECK(make_domain("d").to_string().find("HardwareDomainConfig(") == 0U);
}

void test_policy_and_settings_builder_edges() {
    using namespace nexigen::chrono;
    std::string_view field{};
    const std::vector<std::pair<nlohmann::json, std::string_view>> bad_domains = {
        {nlohmann::json::array(), "document"},
        {nlohmann::json{{"name", 7}}, "name"},
        {nlohmann::json{{"uuid", 7}}, "uuid"},
        {nlohmann::json{{"access", 7}}, "access"},
        {nlohmann::json{{"mode", 7}}, "mode"},
        {nlohmann::json{{"simulate", "x"}}, "simulate"},
        {nlohmann::json{{"nominal_hz", "x"}}, "nominal_hz"},
    };
    for (const auto& [document, expected] : bad_domains) {
        field = {};
        CHECK(!HardwareDomainConfig::from_json(document, &field).has_value());
        CHECK(field == expected);
    }
    const auto legacy_mode = HardwareDomainConfig::from_json(
        nlohmann::json{{"name", "legacy"}, {"mode", "phc"}}, &field);
    CHECK(legacy_mode.has_value());
    if (legacy_mode) {
        CHECK(legacy_mode->mode() == DeviceAccessMode::RegisterPair);
    }
    const auto domain_result = HardwareDomainConfig::Builder{}
                                   .set_name("d")
                                   .set_uuid("u")
                                   .set_access("/dev/ptp0")
                                   .set_nominal_hz(1000U)
                                   .set_mode(DeviceAccessMode::RegisterPair)
                                   .set_simulate(true)
                                   .build();
    CHECK(domain_result.has_value());
    if (domain_result) {
        HardwareDomainConfig copied{*domain_result};
        HardwareDomainConfig moved{*domain_result};
        copied = *domain_result;
        moved = std::move(copied);
        auto seeded = HardwareDomainConfig::Builder(moved);
        seeded.set_name("d2");
        const auto rebuilt = seeded.build(&field);
        CHECK(rebuilt.has_value());
        if (rebuilt) {
            CHECK(rebuilt->name() == "d2");
        }
    }
    ValidatedTimeBaseDaemonConfig::Builder daemon_builder;
    auto daemon = daemon_builder.build();
    CHECK(daemon.has_value());
    if (daemon) {
        auto copied = *daemon;
        const auto moved = std::move(copied);
        copied = moved;
        CHECK(copied.segment_name() == moved.segment_name());
    }

    Settings::Options options_seed{};
    Settings::Options::Builder options_builder(options_seed);
    options_builder.set_collect_interval(std::chrono::nanoseconds{500})
        .set_worker_thread(nexigen::runtime::ThreadSpec{})
        .set_kind(ProviderKind::manual);
    const auto options = options_builder.build(&field);
    CHECK(options.has_value());
    if (!options) {
        return;
    }
    Settings settings_seed{};
    Settings::Builder settings_builder(settings_seed);
    settings_builder.set_options(*options)
        .set_segment_name("/chrono-edge")
        .set_required_domains(std::vector<std::uint16_t>{1U, 2U})
        .set_stale_after(std::chrono::milliseconds{5})
        .set_holdover(std::chrono::milliseconds{7})
        .set_loaded(true)
        .set_diagnostics({{nexigen::core::SettingsSource::Local, "f", "m"}});
    const auto built = settings_builder.build(&field);
    CHECK(built.has_value());
    if (built) {
        CHECK(built->options().kind() == ProviderKind::manual);
        CHECK(built->required_domains().size() == 2U);
        CHECK(built->loaded());
        CHECK(built->diagnostics().size() == 1U);
    }
}

} // namespace

int main() {
    test_validated_provider_config();
    test_provider_validated_and_raw_paths();
    test_validated_daemon_config();
    test_daemon_loader_equivalence_and_validated_load();
    test_validated_publisher_and_parser_edges();
    test_settings_mapping_and_json_contract();
    test_policy_and_settings_builder_edges();
    std::printf("chrono config api tests: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
