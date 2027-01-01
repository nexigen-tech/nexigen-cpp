// Split from tracing_test.cpp: nexigen::tracing settings and worker-thread startup.

#include "tracing_test_support.hpp"
#include "../support/tracing_config_drafts.hpp"
#include "../support/schema_example.hpp"

#include <nexigen/core/app_id.hpp>
#include <nexigen/core/fault_injection.hpp>
#include <nexigen/tracing/com_trace_sink_config.hpp>
#include <nexigen/tracing/trace_daemon_config.hpp>

namespace {

using nexigen::test_support::load_schema_example;
using nexigen::test_support::schema_shape_matches;

template <typename T>
concept HasTracingFromJson =
    requires(const nlohmann::json& json, T& value) { from_json(json, value); };
// @scenario tracing/tracing-settings#Loader output has no from_json
static_assert(!HasTracingFromJson<tracing::Settings>);

void test_tracing_nested_sink_settings() {
    char path[256];
    std::snprintf(path, sizeof path, "/tmp/opencode/tracing-settings-%d.json", ::getpid());
    auto write = [](const char* target, std::string_view text) {
        std::ofstream file(target, std::ios::binary | std::ios::trunc);
        file << text;
        NX_CHECK(file.good());
    };

    write(path, R"({"sinks":{"com":{"service_name":"Nexigen/Tracing/demo",)"
                R"("subscriber_max_buffer_depth":64}}})");
    {
        tracing::Settings settings{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario tracing/tracing-settings#COM-only tracing profile loads
        NX_CHECK(settings.sinks().com().service_name == "Nexigen/Tracing/demo");
        NX_CHECK(settings.sinks().com().subscriber_max_buffer_depth == 64ULL);
        NX_CHECK(settings.sinks().file().path.empty());
        NX_CHECK(settings.diagnostics().empty());
    }

    write(path, R"({"sinks":{"file":{"path":"traces.jsonl","rotation":"Hourly",)"
                R"("max_spans_per_window":10,"window_ns":20}}})");
    {
        tracing::Settings settings{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario tracing/tracing-settings#File sink settings are nested
        // @scenario tracing/tracing-settings#Tracing sink loads from the settings file
        NX_CHECK(settings.sinks().file().path == "traces.jsonl");
        NX_CHECK(settings.sinks().file().rotation == tracing::RotationPolicy::Hourly);
        NX_CHECK(settings.sinks().file().max_spans_per_window == 10ULL);
        NX_CHECK(settings.sinks().file().window_ns == 20ULL);
        NX_CHECK(settings.diagnostics().empty());
    }

    write(path, R"({"max_spans_per_window":100,"window_ns":1000,)"
                R"("sinks":{"file":{"path":"traces.jsonl","max_spans_per_window":10,)"
                R"("window_ns":20}}})");
    {
        tracing::Settings settings{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario tracing/tracing-settings#Provider and file budgets are independent
        NX_CHECK(settings.options().max_spans_per_window() == 100ULL);
        NX_CHECK(settings.options().window_ns() == 1000ULL);
        NX_CHECK(settings.sinks().file().max_spans_per_window == 10ULL);
        NX_CHECK(settings.sinks().file().window_ns == 20ULL);
    }

    write(path, R"({"sinks":{"com":{"service_name":"Nexigen/Tracing/only",)"
                R"("subscriber_max_buffer_depth":32,"max_spans_per_window":5}}})");
    {
        tracing::Settings settings{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario tracing/tracing-settings#COM sink has no separate rate-limit fields
        NX_CHECK(settings.sinks().com().service_name == "Nexigen/Tracing/only");
        NX_CHECK(settings.options().max_spans_per_window() == 0ULL);
        NX_CHECK(settings.diagnostics().empty());
    }

    write(path, R"({"max_tracers":4})");
    {
        tracing::Settings settings{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario tracing/tracing-settings#Missing sink section is valid
        // @scenario tracing/tracing-settings#Absent sink block leaves an unconfigured sink
        NX_CHECK(settings.sinks().file().path.empty());
        NX_CHECK(settings.sinks().com().service_name.empty());
        NX_CHECK(settings.diagnostics().empty());
    }

    write(path, R"({"sinks":{"file":{"path":"b.jsonl"}}})");
    {
        tracing::Settings settings{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario tracing/tracing-settings#File sets the sink path
        // @scenario tracing/tracing-settings#Absent sink field keeps the default
        NX_CHECK(settings.sinks().file().path == "b.jsonl");
        NX_CHECK(settings.sinks().file().rotation == tracing::RotationPolicy::None);
        NX_CHECK(settings.sinks().file().max_spans_per_window == 0ULL);
        NX_CHECK(settings.sinks().file().window_ns == 0ULL);
        NX_CHECK(settings.diagnostics().empty());
    }

    write(path, R"({"sink":{"path":"/tmp/legacy-trace.jsonl","rotation":"Hourly",)"
                R"("max_spans_per_window":4,"window_ns":5}})");
    {
        tracing::Settings settings{};
        const auto status = load_tracing_settings(core::SettingsPath{path}, settings);
        // @scenario tracing/tracing-settings#Retired sink object is rejected
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks().file().path.empty());
        NX_CHECK(settings.sinks().file().rotation == tracing::RotationPolicy::None);
        NX_CHECK(settings.sinks().file().max_spans_per_window == 0ULL);
        NX_CHECK(settings.sinks().file().window_ns == 0ULL);
        NX_CHECK(settings.diagnostics().size() == 4U);
        NX_CHECK(settings.diagnostics()[0].field == "sink.path");
        NX_CHECK(settings.diagnostics()[0].message.find("sinks.file.path") != std::string::npos);
        NX_CHECK(settings.diagnostics()[1].field == "sink.rotation");
        NX_CHECK(settings.diagnostics()[1].message.find("sinks.file.rotation") !=
                 std::string::npos);
        NX_CHECK(settings.diagnostics()[2].field == "sink.max_spans_per_window");
        NX_CHECK(settings.diagnostics()[2].message.find("sinks.file.max_spans_per_window") !=
                 std::string::npos);
        NX_CHECK(settings.diagnostics()[3].field == "sink.window_ns");
        NX_CHECK(settings.diagnostics()[3].message.find("sinks.file.window_ns") !=
                 std::string::npos);
    }

    write(path, R"({"sink":{"path":"/tmp/legacy.jsonl"},)"
                R"("sinks":{"file":{"path":"/tmp/nested.jsonl"}}})");
    {
        tracing::Settings settings{};
        const auto status = load_tracing_settings(core::SettingsPath{path}, settings);
        // @scenario tracing/tracing-settings#Nested file sink wins while retired sink is rejected
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks().file().path == "/tmp/nested.jsonl");
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "sink.path");
        NX_CHECK(settings.diagnostics()[0].message.find("sinks.file.path") != std::string::npos);
    }

    write(path, R"({"sinks":{"file":{"rotation":"Sometimes"}}})");
    {
        tracing::Settings settings{};
        const auto status = load_tracing_settings(core::SettingsPath{path}, settings);
        // @scenario tracing/tracing-settings#Unknown rotation name keeps the previous policy
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks().file().rotation == tracing::RotationPolicy::None);
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "sinks.file.rotation");
    }

    write(path, R"({"sinks":{"com":{"service_name":"Nexigen/Tracing/keep",)"
                R"("subscriber_max_buffer_depth":"bad"}}})");
    {
        tracing::Settings settings{};
        const auto status = load_tracing_settings(core::SettingsPath{path}, settings);
        // @scenario tracing/tracing-settings#Invalid COM sink keeps siblings
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks().com().service_name == "Nexigen/Tracing/keep");
        NX_CHECK(settings.sinks().com().subscriber_max_buffer_depth == 1024ULL);
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "sinks.com.subscriber_max_buffer_depth");
    }

    const std::string missing = "/tmp/opencode/tracing-missing-dir/traces.jsonl";
    write(path, std::string{R"({"sinks":{"file":{"path":")"} + missing + R"("}}})");
    {
        tracing::Settings settings{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario tracing/tracing-settings#Sink path is not touched during load
        NX_CHECK(settings.sinks().file().path == missing);
        NX_CHECK(::access(missing.c_str(), F_OK) != 0);
    }

    write(path, R"({"sinks":{"file":{"path":""}}})");
    {
        tracing::Settings settings{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario tracing/tracing-settings#Empty path is accepted as unconfigured
        NX_CHECK(settings.sinks().file().path.empty());
        NX_CHECK(settings.diagnostics().empty());
    }

    {
        tracing::Settings settings{};
        settings = settings.with_loaded(true);
        auto iceoryx2 = settings.sinks().com();
        iceoryx2.service_name = "Nexigen/Tracing/demo";
        auto file = settings.sinks().file();
        file.path = "/tmp/traces.jsonl";
        file.rotation = tracing::RotationPolicy::Hourly;
        settings = settings.with_sinks(
            settings.sinks().with_com(std::move(iceoryx2)).with_file(std::move(file)));
        NX_CHECK(settings.to_string().find("Sinks(") != std::string::npos);
        NX_CHECK(settings.to_string().find("Nexigen/Tracing/demo") != std::string::npos);
        NX_CHECK(settings.to_string().find("/tmp/traces.jsonl") != std::string::npos);
        NX_CHECK(std::format("{}", settings) == settings.to_string());
        nlohmann::json json;
        to_json(json, settings);
        {
            const nlohmann::json golden =
                load_schema_example("tracing-config/valid/with-file-sink.json");
            NX_CHECK(!golden.is_discarded());
            NX_CHECK(schema_shape_matches(json, golden));
        }
        // @scenario tracing/tracing-settings#Tracing sink renders and serializes
        // @scenario tracing/tracing-settings#Nested sink sections render and serialize
        NX_CHECK(json["sinks"]["com"]["service_name"] == "Nexigen/Tracing/demo");
        NX_CHECK(json["sinks"]["file"]["path"] == "/tmp/traces.jsonl");
        NX_CHECK(json["sinks"]["file"]["rotation"] == "Hourly");
        NX_CHECK(!json.contains("sink"));
    }

    {
        NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);
        tracing::TraceSinkDraft config{};
        // @scenario tracing/com-trace-sink#Unscoped default service name
        NX_CHECK(config.service_name == "Nexigen/Tracing/nexigen");
        NX_CHECK(::setenv("NEXIGEN_RUN_ID", "run-1", 1) == 0);
        tracing::TraceSinkDraft scoped{};
        // @scenario tracing/com-trace-sink#Run-scoped default service name
        NX_CHECK(scoped.service_name == "Nexigen/run-1/Tracing");
        NX_CHECK(scoped.validate().has_value());
        tracing::TraceSinkDraft scoped_explicit{};
        scoped_explicit.service_name = "Nexigen/run-1/CustomTracing";
        // @scenario tracing/com-trace-sink#Scoped explicit trace service name is accepted
        NX_CHECK(scoped_explicit.validate().has_value());
        for (const char* rejected : {"Nexigen/custom/Tracing", "Nexigen/run-7/Tracing"}) {
            tracing::TraceSinkDraft invalid_scope{};
            invalid_scope.service_name = rejected;
            // @scenario tracing/com-trace-sink#Out-of-scope trace service name is rejected
            const auto result = invalid_scope.validate();
            NX_CHECK(!result.has_value() && result.error() == core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);
        tracing::TraceSinkDraft explicit_config{};
        explicit_config.service_name = "Nexigen/custom/Tracing";
        explicit_config.app_id = core::AppId::from_literal("TRCE");
        explicit_config.subscriber_max_buffer_depth = 32;
        // @scenario tracing/com-trace-sink#Explicit service name overrides the default
        NX_CHECK(explicit_config.service_name == "Nexigen/custom/Tracing");
        NX_CHECK(explicit_config.validate().has_value());
        NX_CHECK(explicit_config.app_id.text() == "TRCE");
        NX_CHECK(explicit_config.subscriber_max_buffer_depth == 32U);
    }

    static_cast<void>(std::remove(path));
}

void test_tracing_worker_thread_settings() {
    char path[256];
    std::snprintf(path, sizeof path, "/tmp/opencode/tracing-worker-%d.json", ::getpid());
    auto write = [](const char* target, std::string_view text) {
        std::ofstream file(target, std::ios::binary | std::ios::trunc);
        file << text;
        NX_CHECK(file.good());
    };
    // Legacy placement inputs are ignored; the app-level pool is not a tracing
    // settings field.
    write(path, R"({"core_mask":5,"worker_thread":{"name":"trace-worker",)"
                R"("policy":"rr","priority":40,"mode":"required","cpus":[64,65]}})");

    tracing::Settings merged{};
    NX_CHECK(load_tracing_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.loaded());
    NX_CHECK(merged.diagnostics().empty());
    NX_CHECK(merged.options().background_cpus().empty());

    NX_CHECK(::setenv("NEXIGEN_TRACING_CORE_MASK", "3", 1) == 0);
    NX_CHECK(load_tracing_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.diagnostics().empty());
    NX_CHECK(merged.options().background_cpus().empty());
    NX_CHECK(::unsetenv("NEXIGEN_TRACING_CORE_MASK") == 0);

    // File-only mode skips the documented environment overrides.
    NX_CHECK(::setenv("NEXIGEN_TRACING_MAX_TRACERS", "32", 1) == 0);
    {
        tracing::Settings file_only{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, file_only, false).has_value());
        NX_CHECK(file_only.options().max_tracers() == 16U);
        NX_CHECK(file_only.diagnostics().empty());
    }
    NX_CHECK(load_tracing_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.options().max_tracers() == 32U);
    NX_CHECK(::unsetenv("NEXIGEN_TRACING_MAX_TRACERS") == 0);

    nlohmann::json json;
    to_json(json, merged);
    NX_CHECK(!json.contains("worker_thread"));
    NX_CHECK(!json.contains("core_mask"));

    static_cast<void>(std::remove(path));
}

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
nexigen::core::fault_injection::FaultPoint g_tracing_fault_point =
    nexigen::core::fault_injection::FaultPoint::Thread_set_affinity;
bool tracing_fault_hook(nexigen::core::fault_injection::FaultPoint point) noexcept {
    return point == g_tracing_fault_point;
}
#endif

void test_tracing_required_thread_failure() {
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    using Provider = tracing::TracerProvider<64, 32>;
    std::uint64_t allowed = 0ULL;
    NX_CHECK(tracing::detail::self_affinity(allowed).has_value());
    const std::uint64_t core = allowed != 0ULL ? (allowed & (~allowed + 1ULL)) : 0ULL;
    NX_CHECK(core != 0ULL);

    // Background placement is affinity-only and best-effort: a rejected
    // affinity call is published on the start snapshot while the consumer
    // keeps running.
    {
        tracing::NullTraceSink sink{};
        tracing::TraceProviderDraft config{};
        config.background_cpus = nexigen::runtime::CpuSet::from_core_mask(core);
        alignas(Provider) static std::byte storage[sizeof(Provider)];
        auto* provider = new (static_cast<void*>(storage)) Provider(config, sink);
        g_tracing_fault_point = nexigen::core::fault_injection::FaultPoint::Thread_set_affinity;
        nexigen::core::fault_injection::set_fault_hook(tracing_fault_hook);
        NX_CHECK(provider->initialize().has_value());
        for (int i = 0; i < 2000 && !provider->worker_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        NX_CHECK(provider->worker_started());
        NX_CHECK(provider->worker_start_code() == core::ErrorCode::SystemError);
        NX_CHECK(provider->worker_thread_report().failed() ==
                 nexigen::runtime::ThreadApplyReport::affinity_mask);
        NX_CHECK(provider->flush().has_value());
        std::destroy_at(provider);
    }
#else
    std::printf("tracing_required_thread_failure: fault injection disabled; skipped\n");
#endif
}

} // namespace

void test_tracing_settings_wave4_edges() {
    // Typed sink settings round-trip and malformed-input guards.
    {
        tracing::ComTraceSinkSettings settings{};
        settings.service_name = "Nexigen/Tracing/edge";
        settings.subscriber_max_buffer_depth = 64U;
        NX_CHECK(tracing::to_string(settings) == settings.to_string());
        NX_CHECK(settings.to_string().find("Nexigen/Tracing/edge") != std::string::npos);
        NX_CHECK(std::format("{}", settings) == settings.to_string());
        nlohmann::json j;
        tracing::to_json(j, settings);
        tracing::ComTraceSinkSettings back{};
        tracing::from_json(j, back);
        NX_CHECK(back.service_name == settings.service_name);
        NX_CHECK(back.subscriber_max_buffer_depth == 64U);

        tracing::ComTraceSinkSettings keep{};
        keep.service_name = "keep";
        keep.subscriber_max_buffer_depth = 9U;
        tracing::from_json(nlohmann::json(5), keep);
        NX_CHECK(keep.service_name == "keep");
        tracing::from_json(nlohmann::json{{"service_name", 5}}, keep);
        NX_CHECK(keep.service_name == "keep");
        tracing::from_json(nlohmann::json{{"subscriber_max_buffer_depth", "bad"}}, keep);
        NX_CHECK(keep.subscriber_max_buffer_depth == 9U);
        tracing::from_json(nlohmann::json{{"service_name", "Updated"}, {"unknown", 1}}, keep);
        NX_CHECK(keep.service_name == "Updated");
        NX_CHECK(keep.subscriber_max_buffer_depth == 9U);
    }

    char path[256];
    std::snprintf(path, sizeof path, "/tmp/opencode/tracing-edges-%d.json", ::getpid());
    auto write = [](const char* target, std::string_view text) {
        std::ofstream file(target, std::ios::binary | std::ios::trunc);
        file << text;
        NX_CHECK(file.good());
    };

    write(path, "[]");
    {
        tracing::Settings settings{};
        NX_CHECK(!load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics().back().field.empty());
    }
    write(path, R"({"sinks":5})");
    {
        tracing::Settings settings{};
        NX_CHECK(!load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics().back().field == "sinks");
    }
    write(path, R"({"sinks":{"com":5,"file":5,"extra":5}})");
    {
        tracing::Settings settings{};
        NX_CHECK(!load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics().size() == 3U);
        NX_CHECK(settings.diagnostics()[0].field == "sinks.com");
        NX_CHECK(settings.diagnostics()[1].field == "sinks.file");
        NX_CHECK(settings.diagnostics()[2].field == "sinks.extra");
        NX_CHECK(settings.to_string().find("; ") != std::string::npos);
        NX_CHECK(std::format("{}", settings) == settings.to_string());
    }
    write(path, R"({"sinks":{"com":{},"file":{"path":5,"rotation":5}}})");
    {
        tracing::Settings settings{};
        NX_CHECK(!load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics().size() == 2U);
        NX_CHECK(settings.diagnostics()[0].field == "sinks.file.path");
        NX_CHECK(settings.diagnostics()[1].field == "sinks.file.rotation");
    }
    write(path, R"({"sinks":{"com":{"service_name":5}}})");
    {
        tracing::Settings settings{};
        NX_CHECK(!load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "sinks.com.service_name");
    }
    write(path, R"({"sink":5})");
    {
        tracing::Settings settings{};
        NX_CHECK(!load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "sink");
        NX_CHECK(settings.diagnostics()[0].message.find("expected a JSON object") !=
                 std::string::npos);
    }
    write(path, R"({"sink":{"rotation":5}})");
    {
        tracing::Settings settings{};
        NX_CHECK(!load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "sink.rotation");
        NX_CHECK(settings.diagnostics()[0].message.find("sinks.file.rotation") !=
                 std::string::npos);
    }
    write(path, R"({"sink":{"rotation":"Bogus"}})");
    {
        tracing::Settings settings{};
        NX_CHECK(!load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "sink.rotation");
    }
    // @scenario tracing/tracing-settings#Retired iceoryx2 sink key is rejected
    write(path, R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/retired/Tracing"}}})");
    {
        tracing::Settings settings{};
        const auto status = load_tracing_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(settings.sinks().com().service_name.empty());
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "sinks.iceoryx2");
        NX_CHECK(settings.diagnostics()[0].message.find("sinks.com") != std::string::npos);
    }
    // @scenario tracing/tracing-settings#Canonical COM sink wins while retired key is rejected
    write(path, R"({"sinks":{"com":{"service_name":"Nexigen/canonical/Tracing"},)"
                R"("iceoryx2":{"service_name":"Nexigen/retired/Tracing"}}})");
    {
        tracing::Settings settings{};
        const auto status = load_tracing_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks().com().service_name == "Nexigen/canonical/Tracing");
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "sinks.iceoryx2");
    }
    // @scenario tracing/tracing-settings#Retired nested key is rejected
    write(path, R"({"sinks":{"iceoryx2":{"subscriber_max_buffer_depth":7}}})");
    {
        tracing::Settings settings{};
        const auto status = load_tracing_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks().com().subscriber_max_buffer_depth == 1024ULL);
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].message.find("sinks.com") != std::string::npos);
    }
    write(path, R"({"sinks":{"com":{"service_name":"Nexigen/roundtrip/Tracing"}}})");
    {
        tracing::Settings settings{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.sinks().com().service_name == "Nexigen/roundtrip/Tracing");
        nlohmann::json json;
        to_json(json, settings);
        NX_CHECK(json["sinks"].contains("com"));
        NX_CHECK(!json["sinks"].contains("iceoryx2"));
        NX_CHECK(settings.to_string().find("sinks.iceoryx2") == std::string::npos);
    }
    static_cast<void>(std::remove(path));
}

void test_validated_tracing_configs_non_com() {
    using namespace nexigen::core;

    tracing::TraceDaemonDraft daemon{};
    daemon.dump_directory = "/tmp/nexigen_validated_daemon_non_com";
    NX_CHECK(daemon.validate().has_value());
    const auto validated_daemon = tracing::make_validated_trace_daemon_config(daemon);
    NX_CHECK(validated_daemon.has_value());
    if (validated_daemon) {
        NX_CHECK(validated_daemon->service_name() == daemon.service_name);
        NX_CHECK(validated_daemon->recovery_service_name() == daemon.recovery_service_name);
        NX_CHECK(validated_daemon->recovery_event_name() == daemon.recovery_event_name);
        NX_CHECK(validated_daemon->subscriber_max_buffer_depth() ==
                 daemon.subscriber_max_buffer_depth);
        NX_CHECK(validated_daemon->drain_interval_ms() == daemon.drain_interval_ms);
        NX_CHECK(validated_daemon->ring_capacity_records() == daemon.ring_capacity_records);
        NX_CHECK(validated_daemon->dump_directory() == daemon.dump_directory);
        NX_CHECK(validated_daemon->max_dump_files() == daemon.max_dump_files);
        NX_CHECK(validated_daemon->trigger_on_recovery() == daemon.trigger_on_recovery);
        NX_CHECK(validated_daemon->app_name() == daemon.app_name);
        NX_CHECK(validated_daemon->time_base_segment_name() == daemon.time_base_segment_name);
        NX_CHECK(validated_daemon->bg_cpu_affinity() == daemon.bg_cpu_affinity);
        NX_CHECK(validated_daemon->to_string() == daemon.to_string());
        auto validated_copy = *validated_daemon;
        tracing::ValidatedTraceDaemonConfig moved{std::move(validated_copy)};
        NX_CHECK(moved.dump_directory() == daemon.dump_directory);
        const tracing::ValidatedTraceDaemonConfig copy{moved};
        static_cast<void>(copy);
    }

    std::string_view field{};
    auto reject_daemon = [&field](tracing::TraceDaemonDraft bad) {
        field = {};
        const auto result = tracing::make_validated_trace_daemon_config(bad, &field);
        NX_CHECK(!result.has_value());
        NX_CHECK(result.error() == ErrorCode::InvalidArgument);
        NX_CHECK(!bad.validate().has_value());
        return field;
    };
    auto bad = daemon;
    bad.service_name.clear();
    NX_CHECK(reject_daemon(bad) == "service_name");
    bad = daemon;
    bad.service_name = std::string(256U, 's');
    NX_CHECK(reject_daemon(bad) == "service_name");
    bad = daemon;
    bad.recovery_service_name.clear();
    NX_CHECK(reject_daemon(bad) == "recovery_service_name");
    bad = daemon;
    bad.recovery_service_name = std::string(256U, 's');
    NX_CHECK(reject_daemon(bad) == "recovery_service_name");
    bad = daemon;
    bad.recovery_event_name.clear();
    NX_CHECK(reject_daemon(bad) == "recovery_event_name");
    bad = daemon;
    bad.recovery_event_name = std::string(256U, 's');
    NX_CHECK(reject_daemon(bad) == "recovery_event_name");
    bad = daemon;
    bad.app_name.clear();
    NX_CHECK(reject_daemon(bad) == "app_name");
    bad = daemon;
    bad.app_name = std::string(64U, 'a');
    NX_CHECK(reject_daemon(bad) == "app_name");
    bad = daemon;
    bad.time_base_segment_name.clear();
    NX_CHECK(reject_daemon(bad) == "time_base_segment_name");
    bad = daemon;
    bad.time_base_segment_name = "relative";
    NX_CHECK(reject_daemon(bad) == "time_base_segment_name");
    bad = daemon;
    bad.time_base_segment_name = "/" + std::string(255U, 't');
    NX_CHECK(reject_daemon(bad) == "time_base_segment_name");
    bad = daemon;
    bad.drain_interval_ms = 4U;
    NX_CHECK(reject_daemon(bad) == "drain_interval_ms");
    bad = daemon;
    bad.drain_interval_ms = 1001U;
    NX_CHECK(reject_daemon(bad) == "drain_interval_ms");
    bad = daemon;
    bad.ring_capacity_records = 0U;
    NX_CHECK(reject_daemon(bad) == "ring_capacity_records");
    bad = daemon;
    bad.dump_directory.clear();
    NX_CHECK(reject_daemon(bad) == "dump_directory");
    bad = daemon;
    bad.dump_directory = "relative";
    NX_CHECK(reject_daemon(bad) == "dump_directory");
    bad = daemon;
    bad.max_dump_files = 0U;
    NX_CHECK(reject_daemon(bad) == "max_dump_files");

    // Malformed background affinity stays best-effort at startup, matching
    // historical daemon validation acceptance.
    auto malformed_affinity = daemon;
    malformed_affinity.bg_cpu_affinity.set_apply_mode(
        static_cast<nexigen::runtime::ThreadApplyMode>(7));
    NX_CHECK(!malformed_affinity.bg_cpu_affinity.validate().has_value());
    NX_CHECK(malformed_affinity.validate().has_value());
    NX_CHECK(tracing::make_validated_trace_daemon_config(malformed_affinity).has_value());

    tracing::TraceSinkDraft sink{};
    sink.service_name = "Nexigen/Test/NonComTraceSink";
    sink.app_id = core::AppId::from_literal("TRCE");
    sink.subscriber_max_buffer_depth = 33U;
    NX_CHECK(sink.validate().has_value());
    const auto validated_sink = tracing::make_validated_com_trace_sink_config(sink);
    NX_CHECK(validated_sink.has_value());
    if (validated_sink) {
        NX_CHECK(validated_sink->service_name() == sink.service_name);
        NX_CHECK(validated_sink->app_id() == sink.app_id);
        NX_CHECK(validated_sink->subscriber_max_buffer_depth() == 33U);
        NX_CHECK(validated_sink->to_string() == sink.to_string());
        auto validated_copy = *validated_sink;
        tracing::ValidatedComTraceSinkConfig moved{std::move(validated_copy)};
        NX_CHECK(moved.service_name() == sink.service_name);
        const tracing::ValidatedComTraceSinkConfig copy{moved};
        static_cast<void>(copy);
    }
    auto reject_sink = [&field](tracing::TraceSinkDraft invalid_sink) {
        field = {};
        const auto result = tracing::make_validated_com_trace_sink_config(invalid_sink, &field);
        NX_CHECK(!result.has_value());
        NX_CHECK(result.error() == ErrorCode::InvalidArgument);
        NX_CHECK(!invalid_sink.validate().has_value());
        return field;
    };
    auto bad_sink = sink;
    bad_sink.service_name.clear();
    NX_CHECK(reject_sink(bad_sink) == "service_name");
    bad_sink = sink;
    bad_sink.service_name.assign(251U, 's');
    NX_CHECK(reject_sink(bad_sink) == "service_name");
    bad_sink = sink;
    bad_sink.app_id = core::AppId{};
    NX_CHECK(reject_sink(bad_sink) == "app_id");
    NX_CHECK(::setenv("NEXIGEN_RUN_ID", "run-1", 1) == 0);
    bad_sink = sink;
    bad_sink.service_name = "Nexigen/other/Tracing";
    NX_CHECK(reject_sink(bad_sink) == "service_name");
    NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);
}

void test_tracing_settings_builder_edges() {
    tracing::Settings::Options seed{};
    tracing::Settings::Options::Builder options_builder(seed);
    options_builder.set_background_cpus(nexigen::runtime::CpuSet::from_core_mask(0x1ULL))
        .set_max_tracers(8U)
        .set_max_spans_per_window(10U)
        .set_window_ns(1000U)
        .set_worker_poll_interval_us(2000U);
    std::string_view field{};
    const auto options = options_builder.build(&field);
    NX_CHECK(options.has_value());
    if (!options) {
        return;
    }
    tracing::Sinks::Builder sinks_builder(tracing::Sinks{});
    tracing::ComTraceSinkSettings ice{};
    ice.service_name = "Nexigen/Test/TracingEdge";
    sinks_builder.set_com(ice).set_file(tracing::JsonFileTraceSinkConfig{});
    const auto sinks = sinks_builder.build(&field);
    NX_CHECK(sinks.has_value());
    if (!sinks) {
        return;
    }
    tracing::Settings::Builder settings_builder(tracing::Settings{});
    settings_builder.set_options(*options).set_sinks(*sinks).set_loaded(true).set_diagnostics(
        {{nexigen::core::SettingsSource::Local, "f", "msg"}});
    const auto settings = settings_builder.build(&field);
    NX_CHECK(settings.has_value());
    if (settings) {
        NX_CHECK(settings->loaded());
        NX_CHECK(settings->diagnostics().size() == 1U);
        NX_CHECK(settings->options().max_tracers() == 8U);
        NX_CHECK(settings->options().background_cpus().count() == 1U);
        NX_CHECK(settings->sinks().com().service_name == "Nexigen/Test/TracingEdge");
    }
}

void test_tracing_settings_spec_closure() {
    struct EnvVar {
        const char* name;
        bool had_value{false};
        std::string old_value;
        explicit EnvVar(const char* variable) : name(variable) {
            if (const char* value = std::getenv(name); value != nullptr) {
                had_value = true;
                old_value = value;
            }
            ::unsetenv(name);
        }
        ~EnvVar() {
            if (had_value) {
                ::setenv(name, old_value.c_str(), 1);
            } else {
                ::unsetenv(name);
            }
        }
        void set(const char* value) { ::setenv(name, value, 1); }
        void clear() { ::unsetenv(name); }
    };
    EnvVar tracers("NEXIGEN_TRACING_MAX_TRACERS");
    EnvVar spans("NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW");
    EnvVar window("NEXIGEN_TRACING_WINDOW_NS");
    EnvVar legacy_mask("NEXIGEN_TRACING_CORE_MASK");

    char path[256];
    std::snprintf(path, sizeof path, "/tmp/opencode/tracing-settings-closure-%d.json", ::getpid());
    auto write = [](const char* target, std::string_view text) {
        std::ofstream file(target, std::ios::binary | std::ios::trunc);
        file << text;
        NX_CHECK(file.good());
    };

    write(path, R"({"max_tracers":8,"max_spans_per_window":100,"window_ns":1000})");
    {
        tracing::Settings settings{};
        const auto status = load_tracing_settings(core::SettingsPath{path}, settings);
        // @scenario tracing/tracing-settings#Caller supplies the path
        NX_CHECK(status.has_value());
        NX_CHECK(settings.loaded());
        // @scenario tracing/tracing-settings#Tracing fields load from the settings file
        NX_CHECK(settings.options().max_tracers() == 8U);
        NX_CHECK(settings.options().max_spans_per_window() == 100ULL);
        NX_CHECK(settings.options().window_ns() == 1000ULL);
    }

    write(path, "{}");
    {
        tracing::Settings settings{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario tracing/tracing-settings#Rate budget defaults to unlimited
        NX_CHECK(settings.options().max_spans_per_window() == 0ULL);
        NX_CHECK(settings.options().window_ns() == 0ULL);
    }

    write(path, "{");
    {
        tracing::Settings settings{};
        const auto status = load_tracing_settings(core::SettingsPath{path}, settings);
        // @scenario tracing/tracing-settings#Malformed tracing JSON keeps defaults
        NX_CHECK(!status.has_value());
        NX_CHECK(!settings.diagnostics().empty());
        NX_CHECK(settings.diagnostics().back().source == core::SettingsSource::Local);
        NX_CHECK(settings.options().max_tracers() == 16U);
        NX_CHECK(settings.options().max_spans_per_window() == 0ULL);
        NX_CHECK(settings.options().window_ns() == 0ULL);
    }

    write(path, R"({"max_tracers":65})");
    {
        tracing::Settings settings{};
        const auto status = load_tracing_settings(core::SettingsPath{path}, settings);
        // @scenario tracing/tracing-settings#Out-of-range value is rejected
        NX_CHECK(!status.has_value());
        NX_CHECK(!settings.diagnostics().empty());
        NX_CHECK(settings.diagnostics()[0].field == "max_tracers");
        NX_CHECK(settings.diagnostics()[0].message.find("1..64") != std::string::npos);
        NX_CHECK(settings.options().max_tracers() == 16U);
    }

    write(path, R"({"max_tracers":0})");
    {
        tracing::Settings settings{};
        const auto status = load_tracing_settings(core::SettingsPath{path}, settings);
        // @scenario tracing/tracing-settings#Zero max_tracers is rejected
        NX_CHECK(!status.has_value());
        NX_CHECK(!settings.diagnostics().empty());
        NX_CHECK(settings.diagnostics()[0].field == "max_tracers");
        NX_CHECK(settings.diagnostics()[0].message.find("1..64") != std::string::npos);
        NX_CHECK(settings.options().max_tracers() == 16U);
    }

    write(path, R"({"max_tracers":8})");
    tracers.set("many");
    {
        tracing::Settings settings{};
        const auto status = load_tracing_settings(core::SettingsPath{path}, settings);
        // @scenario tracing/tracing-settings#Invalid override is a diagnostic
        NX_CHECK(!status.has_value());
        bool saw_environment_diagnostic = false;
        for (const core::SettingsDiagnostic& diagnostic : settings.diagnostics()) {
            if (diagnostic.source == core::SettingsSource::Environment &&
                diagnostic.field == "max_tracers") {
                saw_environment_diagnostic = true;
            }
        }
        NX_CHECK(saw_environment_diagnostic);
        NX_CHECK(settings.options().max_tracers() == 8U);
    }

    write(path, R"({"max_tracers":1})");
    tracers.set("4");
    {
        tracing::Settings settings{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario tracing/tracing-settings#Environment overrides the file
        NX_CHECK(settings.options().max_tracers() == 4U);
    }
    tracers.clear();

    write(path, R"({"max_tracers":7})");
    {
        tracing::Settings settings{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario tracing/tracing-settings#Absent environment keeps the file value
        NX_CHECK(settings.options().max_tracers() == 7U);
    }

    const std::string missing_path =
        "/tmp/opencode/tracing-missing-source-" + std::to_string(::getpid()) + ".json";
    static_cast<void>(::unlink(missing_path.c_str()));
    tracers.set("9");
    {
        tracing::Settings settings{};
        const auto status =
            load_tracing_settings(core::SettingsPath{missing_path.c_str()}, settings);
        // @scenario tracing/tracing-settings#Missing source is not a failure
        NX_CHECK(status.has_value());
        NX_CHECK(!settings.loaded());
        NX_CHECK(settings.diagnostics().empty());
        NX_CHECK(settings.options().max_tracers() == 9U);
    }
    tracers.clear();

    {
        tracing::Settings settings{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{}, settings).has_value());
        // @scenario tracing/tracing-settings#Empty path yields defaults
        NX_CHECK(!settings.loaded());
        const auto validated = make_validated_tracer_provider_config(settings);
        NX_CHECK(validated.has_value());
        if (validated.has_value()) {
            NX_CHECK(validated->max_tracers() == 16U);
            NX_CHECK(validated->max_spans_per_window() == 0ULL);
            NX_CHECK(validated->window_ns() == 0ULL);
            NX_CHECK(validated->background_cpus().empty());
            NX_CHECK(validated->worker_poll_interval_us() ==
                     nexigen::runtime::WorkerTuning::default_poll_interval_us);
        }
    }

    write(path, R"({"max_tracers":2,"max_spans_per_window":50,"window_ns":1000})");
    {
        tracing::Settings settings{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, settings).has_value());
        const auto validated = make_validated_tracer_provider_config(settings);
        NX_CHECK(validated.has_value());
        if (validated.has_value()) {
            using Provider = tracing::TracerProvider<64, 4>;
            tracing::NullTraceSink sink{};
            alignas(Provider) static std::byte storage[sizeof(Provider)];
            auto* provider = new (static_cast<void*>(storage)) Provider(*validated, sink);
            NX_CHECK(provider->initialize().has_value());
            const auto tracer = provider->get_tracer("span-path");
            NX_CHECK(tracer.has_value());
            if (tracer.has_value()) {
                const std::size_t arena_before = arena_used();
                const std::size_t heap_before = heap_in_use();
                for (int i = 0; i < 128; ++i) {
                    auto span = (*tracer)->start_span("path", tracing::SpanKind::Internal);
                    static_cast<void>(span);
                }
                // @scenario tracing/tracing-settings#Span path is untouched
                NX_CHECK(arena_used() == arena_before);
                NX_CHECK(heap_in_use() == heap_before);
            }
            NX_CHECK(provider->flush().has_value());
            std::destroy_at(provider);
        }
    }

    static_cast<void>(std::remove(path));
}

void suite_tracing_required_thread_failure() {
    run_suite("tracing_required_thread_failure", test_tracing_required_thread_failure);
}

void suite_tracing_worker_thread_settings() {
    run_suite("tracing_worker_thread_settings", test_tracing_worker_thread_settings);
    run_suite("tracing_nested_sink_settings", test_tracing_nested_sink_settings);
    run_suite("tracing_settings_wave4_edges", test_tracing_settings_wave4_edges);
    run_suite("validated_configs_non_com", test_validated_tracing_configs_non_com);
    run_suite("tracing_settings_builder_edges", test_tracing_settings_builder_edges);
    run_suite("tracing_settings_closure", test_tracing_settings_spec_closure);
}
