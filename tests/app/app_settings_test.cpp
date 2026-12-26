// Split from app_test.cpp: nexigen::app settings loaders, sink wiring and full coverage.

#include "app_test_support.hpp"

#include <type_traits>

void test_settings_loaders() {
    EnvGuard interval_env{"NEXIGEN_METRICS_COLLECT_INTERVAL_NS"};
    EnvGuard metrics_mask_env{"NEXIGEN_METRICS_CORE_MASK"};
    EnvGuard trace_mask_env{"NEXIGEN_TRACING_CORE_MASK"};
    EnvGuard tracers_env{"NEXIGEN_TRACING_MAX_TRACERS"};
    EnvGuard spans_env{"NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW"};
    EnvGuard window_env{"NEXIGEN_TRACING_WINDOW_NS"};
    interval_env.clear();
    metrics_mask_env.clear();
    trace_mask_env.clear();
    tracers_env.clear();
    spans_env.clear();
    window_env.clear();

    const std::string base = unique_path("app_settings");
    const std::string metrics_path = base + "_metrics.json";
    const std::string tracing_path = base + "_tracing.json";

    write_text(metrics_path,
               R"({"core_mask":1,"max_counters":128,"collect_interval_ns":50000000})");
    metrics::Settings metrics{};
    NX_CHECK(metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
    NX_CHECK(metrics.loaded);
    NX_CHECK(metrics.options.background_cpus.empty()); // legacy core_mask ignored
    NX_CHECK(metrics.options.capacity.max_counters == 128U);
    NX_CHECK(metrics.options.collect_interval == std::chrono::nanoseconds{50'000'000});

    // The legacy environment mask is ignored too.
    metrics_mask_env.set("4");
    NX_CHECK(metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
    NX_CHECK(metrics.options.background_cpus.empty());
    metrics_mask_env.clear();

    // Malformed file: InvalidArgument, defaults, diagnostics.
    write_text(metrics_path, "{");
    NX_CHECK(
        !metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
    NX_CHECK(!metrics.diagnostics.empty());

    write_text(metrics_path, R"({"max_counters":"many"})");
    NX_CHECK(
        !metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());

    // Sink-vocabulary text pins (dedup-sink-plumbing): the retired `sink`
    // diagnostics name the `sinks.file.*` replacement byte-identically.
    write_text(metrics_path, R"({"sink":{"path":1,"append":"x"}})");
    {
        metrics::Settings probe{};
        NX_CHECK(
            !metrics::load_metrics_settings(core::SettingsPath{metrics_path}, probe).has_value());
        NX_CHECK(probe.diagnostics.size() == 2U);
        NX_CHECK(probe.diagnostics[0].field == "sink.path");
        NX_CHECK(probe.diagnostics[0].message == "retired alias for sinks.file.path");
        NX_CHECK(probe.diagnostics[1].field == "sink.append");
        NX_CHECK(probe.diagnostics[1].message == "retired alias for sinks.file.append");
    }
    write_text(metrics_path, R"({"sink":7})");
    {
        metrics::Settings probe{};
        NX_CHECK(
            !metrics::load_metrics_settings(core::SettingsPath{metrics_path}, probe).has_value());
        NX_CHECK(probe.diagnostics.size() == 1U);
        NX_CHECK(probe.diagnostics[0].field == "sink");
        NX_CHECK(probe.diagnostics[0].message ==
                 "retired alias for sinks.file; expected a JSON object");
    }

    tracing::Settings tracing{};
    write_text(tracing_path, R"({"core_mask":2,"max_tracers":16,)"
                             R"("max_spans_per_window":100,"window_ns":1000})");
    NX_CHECK(tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
    NX_CHECK(tracing.loaded);
    NX_CHECK(tracing.options.background_cpus.empty()); // legacy core_mask ignored
    NX_CHECK(tracing.options.max_tracers == 16U);
    NX_CHECK(tracing.options.max_spans_per_window == 100ULL);
    NX_CHECK(tracing.options.window_ns == 1000ULL);

    tracers_env.set("32");
    NX_CHECK(tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
    NX_CHECK(tracing.options.max_tracers == 32U);
    tracers_env.clear();

    write_text(tracing_path, R"({"max_tracers":100})");
    NX_CHECK(
        !tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
    NX_CHECK(tracing.options.max_tracers == 16U); // default after the rejected file

    write_text(tracing_path, R"({"sink":{"path":[],"max_spans_per_window":"x"}})");
    {
        tracing::Settings probe{};
        NX_CHECK(
            !tracing::load_tracing_settings(core::SettingsPath{tracing_path}, probe).has_value());
        NX_CHECK(probe.diagnostics.size() == 2U);
        NX_CHECK(probe.diagnostics[0].field == "sink.path");
        NX_CHECK(probe.diagnostics[0].message == "retired alias for sinks.file.path");
        NX_CHECK(probe.diagnostics[1].field == "sink.max_spans_per_window");
        NX_CHECK(probe.diagnostics[1].message ==
                 "retired alias for sinks.file.max_spans_per_window");
    }

    // Unreadable supplied path (a directory) -> SystemError.
    NX_CHECK(
        !tracing::load_tracing_settings(core::SettingsPath{"/tmp/opencode"}, tracing).has_value());
    NX_CHECK(tracing.diagnostics.back().source == core::SettingsSource::Local);

    // Aggregation: one unreadable metrics path is SystemError, defaults kept.
    write_text(tracing_path, R"({"core_mask":2,"max_tracers":16,)"
                             R"("max_spans_per_window":100,"window_ns":1000})");
    app::Settings app_settings{};
    app::AppSettingsPaths paths{};
    paths.metrics.file = "/tmp/opencode";
    paths.tracing.file = tracing_path;
    NX_CHECK(!app::load_app_settings(paths, app_settings).has_value());
    NX_CHECK(app_settings.tracing().options.max_tracers == 16U);

    paths.metrics.file = metrics_path;
    write_text(metrics_path, R"({"core_mask":1,"max_counters":128})");
    NX_CHECK(app::load_app_settings(paths, app_settings).has_value());

    // Aggregate file-only mode propagates the flag to every subsystem loader.
    write_text(metrics_path, R"({"collect_interval_ns":50000000,"max_counters":128})");
    interval_env.set("111");
    tracers_env.set("32");
    {
        app::Settings isolated{};
        NX_CHECK(app::load_app_settings(paths, isolated, false).has_value());
        NX_CHECK(isolated.metrics.options.collect_interval == std::chrono::nanoseconds{50'000'000});
        NX_CHECK(isolated.tracing().options.max_tracers == 16U);
        NX_CHECK(isolated.metrics.diagnostics.empty());
        NX_CHECK(isolated.tracing().diagnostics.empty());
        app::Settings applied{};
        NX_CHECK(app::load_app_settings(paths, applied).has_value());
        NX_CHECK(applied.metrics.options.collect_interval == std::chrono::nanoseconds{111});
        NX_CHECK(applied.tracing().options.max_tracers == 32U);
    }
    interval_env.clear();
    tracers_env.clear();

    const std::string text = app_settings.metrics.to_string();
    NX_CHECK(text.find("worker_thread=") == std::string::npos);
    NX_CHECK(std::format("{}", app_settings.metrics) == text);
    nlohmann::json json;
    metrics::to_json(json, app_settings.metrics);
    NX_CHECK(!json.contains("worker_thread") && !json.contains("core_mask"));
    NX_CHECK(app_settings.tracing().to_string().find("max_tracers") != std::string::npos);

    // Serialization with non-empty diagnostics (loop branches).
    {
        metrics::Settings metrics_serialized{};
        metrics_serialized.loaded = true;
        metrics_serialized.diagnostics.push_back({core::SettingsSource::Local, "core_mask", "bad"});
        NX_CHECK(metrics_serialized.to_string().find("bad") != std::string::npos);
        nlohmann::json serialized_json;
        metrics::to_json(serialized_json, metrics_serialized);
        NX_CHECK(serialized_json["diagnostics"].size() == 1U);
        tracing::Settings tracing_serialized{};
        tracing_serialized.loaded = true;
        tracing_serialized.diagnostics.push_back(
            {core::SettingsSource::Local, "max_tracers", "bad"});
        NX_CHECK(tracing_serialized.to_string().find("bad") != std::string::npos);
        tracing::to_json(serialized_json, tracing_serialized);
        NX_CHECK(serialized_json["diagnostics"].size() == 1U);
    }

    // Aggregate InvalidArgument when subsystems load but contain diagnostics.
    {
        write_text(metrics_path, R"({"core_mask":"x"})");
        write_text(tracing_path, R"({"max_tracers":0})");
        app::AppSettingsPaths aggregate_paths{};
        aggregate_paths.metrics.file = metrics_path;
        aggregate_paths.tracing.file = tracing_path;
        app::Settings out{};
        const core::Status status = app::load_app_settings(aggregate_paths, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
    }

    static_cast<void>(std::remove(metrics_path.c_str()));
    static_cast<void>(std::remove(tracing_path.c_str()));
}

void test_settings_sink() {
    EnvGuard interval_env{"NEXIGEN_METRICS_COLLECT_INTERVAL_NS"};
    EnvGuard metrics_mask_env{"NEXIGEN_METRICS_CORE_MASK"};
    EnvGuard trace_mask_env{"NEXIGEN_TRACING_CORE_MASK"};
    EnvGuard tracers_env{"NEXIGEN_TRACING_MAX_TRACERS"};
    EnvGuard spans_env{"NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW"};
    EnvGuard window_env{"NEXIGEN_TRACING_WINDOW_NS"};
    interval_env.clear();
    metrics_mask_env.clear();
    trace_mask_env.clear();
    tracers_env.clear();
    spans_env.clear();
    window_env.clear();

    const std::string base = unique_path("app_settings_sink");
    const std::string metrics_path = base + "_metrics.json";
    const std::string tracing_path = base + "_tracing.json";

    write_text(metrics_path,
               R"({"sinks":{"file":{"path":"/tmp/app-metrics.jsonl","append":false}}})");
    write_text(tracing_path,
               R"({"sinks":{"file":{"path":"/tmp/app-traces.jsonl","rotation":"Hourly",)"
               R"("max_spans_per_window":10,"window_ns":100}}})");
    {
        metrics::Settings metrics{};
        tracing::Settings tracing{};
        NX_CHECK(
            metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
        NX_CHECK(metrics.sinks.file.path == "/tmp/app-metrics.jsonl");
        NX_CHECK(!metrics.sinks.file.append);
        NX_CHECK(
            tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(tracing.sinks.file.path == "/tmp/app-traces.jsonl");
        NX_CHECK(tracing.sinks.file.rotation == tracing::RotationPolicy::Hourly);
        NX_CHECK(tracing.sinks.file.max_spans_per_window == 10ULL);
        NX_CHECK(tracing.sinks.file.window_ns == 100ULL);

        // Provider environment overrides never touch the sink.
        interval_env.set("50000000");
        trace_mask_env.set("3");
        NX_CHECK(
            metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
        NX_CHECK(
            tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(metrics.sinks.file.path == "/tmp/app-metrics.jsonl");
        NX_CHECK(tracing.sinks.file.path == "/tmp/app-traces.jsonl");
        NX_CHECK(tracing.sinks.file.rotation == tracing::RotationPolicy::Hourly);
        interval_env.clear();
        trace_mask_env.clear();
    }

    // Serialization carries nested sink sections and the formatter matches.
    {
        metrics::Settings metrics{};
        tracing::Settings tracing{};
        NX_CHECK(
            metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
        NX_CHECK(
            tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(metrics.to_string().find("JsonFileMetricSinkConfig") != std::string::npos);
        NX_CHECK(metrics.to_string().find("iceoryx2=") != std::string::npos);
        NX_CHECK(tracing.to_string().find("JsonFileTraceSinkConfig") != std::string::npos);
        NX_CHECK(tracing.to_string().find("iceoryx2=") != std::string::npos);
        NX_CHECK(std::format("{}", metrics) == metrics.to_string());
        NX_CHECK(std::format("{}", tracing) == tracing.to_string());

        nlohmann::json json;
        metrics::to_json(json, metrics);
        NX_CHECK(json["sinks"]["file"]["path"] == "/tmp/app-metrics.jsonl");
        NX_CHECK(json["sinks"]["file"]["append"] == false);
        NX_CHECK(json["sinks"].contains("iceoryx2"));
        NX_CHECK(!json.contains("sink"));
        tracing::to_json(json, tracing);
        NX_CHECK(json["sinks"]["file"]["path"] == "/tmp/app-traces.jsonl");
        NX_CHECK(json["sinks"]["file"]["rotation"] == "Hourly");
        NX_CHECK(json["sinks"]["file"]["max_spans_per_window"] == 10U);
        NX_CHECK(json["sinks"]["file"]["window_ns"] == 100U);
        NX_CHECK(json["sinks"].contains("iceoryx2"));
        NX_CHECK(!json.contains("sink"));

        app::Settings aggregate{};
        aggregate.metrics = metrics;
        aggregate.set_tracing(tracing);
        app::to_json(json, aggregate);
        NX_CHECK(json["metrics"]["sinks"]["file"]["path"] == "/tmp/app-metrics.jsonl");
        NX_CHECK(json["tracing"]["sinks"]["file"]["path"] == "/tmp/app-traces.jsonl");
        NX_CHECK(json["tracing"]["sinks"]["file"]["rotation"] == "Hourly");
    }

    // Absent sink blocks leave both sink configurations at their defaults.
    write_text(metrics_path, "{}");
    write_text(tracing_path, "{}");
    {
        metrics::Settings metrics{};
        tracing::Settings tracing{};
        NX_CHECK(
            metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
        NX_CHECK(
            tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(metrics.sinks.file.path.empty());
        NX_CHECK(metrics.sinks.file.append);
        NX_CHECK(metrics.sinks.iceoryx2.service_name.empty());
        NX_CHECK(tracing.sinks.file.path.empty());
        NX_CHECK(tracing.sinks.file.rotation == tracing::RotationPolicy::None);
        NX_CHECK(tracing.sinks.file.max_spans_per_window == 0ULL);
        NX_CHECK(tracing.sinks.file.window_ns == 0ULL);
        NX_CHECK(tracing.sinks.iceoryx2.service_name.empty());
    }

    // An empty path is accepted as "unconfigured", not a diagnostic.
    write_text(metrics_path, R"({"sinks":{"file":{"path":""}}})");
    {
        metrics::Settings metrics{};
        NX_CHECK(
            metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
        NX_CHECK(metrics.sinks.file.path.empty());
        NX_CHECK(metrics.diagnostics.empty());
    }

    // Invalid rotation is a diagnostic and keeps the default policy.
    write_text(tracing_path,
               R"({"sinks":{"file":{"path":"/tmp/a.jsonl","rotation":"Sometimes"}}})");
    {
        tracing::Settings tracing{};
        NX_CHECK(
            !tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(tracing.sinks.file.path == "/tmp/a.jsonl");
        NX_CHECK(tracing.sinks.file.rotation == tracing::RotationPolicy::None);
        NX_CHECK(tracing.diagnostics.size() == 1U);
        NX_CHECK(tracing.diagnostics[0].field == "sinks.file.rotation");
    }

    // A non-object sink reports "sinks.file" and keeps defaults.
    write_text(tracing_path, R"({"sinks":{"file":"not-an-object"}})");
    {
        tracing::Settings tracing{};
        NX_CHECK(
            !tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(tracing.sinks.file.path.empty());
        NX_CHECK(tracing.sinks.file.rotation == tracing::RotationPolicy::None);
        NX_CHECK(tracing.diagnostics[0].field == "sinks.file");
    }

    write_text(metrics_path, R"({"collect_interval_ns":42,"sinks":{"file":"not-an-object"}})");
    {
        metrics::Settings metrics{};
        const core::Status status =
            metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(metrics.options.collect_interval == std::chrono::nanoseconds{42});
        NX_CHECK(metrics.diagnostics.size() == 1U);
        NX_CHECK(metrics.diagnostics[0].field == "sinks.file");
    }

    // Wrong field types name the fields and keep defaults.
    write_text(tracing_path,
               R"({"sinks":{"file":{"max_spans_per_window":"x","window_ns":false}}})");
    {
        tracing::Settings tracing{};
        NX_CHECK(
            !tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(tracing.sinks.file.max_spans_per_window == 0ULL);
        NX_CHECK(tracing.sinks.file.window_ns == 0ULL);
        NX_CHECK(tracing.diagnostics.size() == 2U);
        NX_CHECK(tracing.diagnostics[0].field == "sinks.file.max_spans_per_window");
        NX_CHECK(tracing.diagnostics[1].field == "sinks.file.window_ns");
    }

    static_cast<void>(std::remove(metrics_path.c_str()));
    static_cast<void>(std::remove(tracing_path.c_str()));
}

void test_app_settings_full_coverage() {
    EnvGuard interval_env{"NEXIGEN_METRICS_COLLECT_INTERVAL_NS"};
    EnvGuard metrics_mask_env{"NEXIGEN_METRICS_CORE_MASK"};
    EnvGuard trace_mask_env{"NEXIGEN_TRACING_CORE_MASK"};
    EnvGuard tracers_env{"NEXIGEN_TRACING_MAX_TRACERS"};
    EnvGuard spans_env{"NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW"};
    EnvGuard window_env{"NEXIGEN_TRACING_WINDOW_NS"};
    interval_env.clear();
    metrics_mask_env.clear();
    trace_mask_env.clear();
    tracers_env.clear();
    spans_env.clear();
    window_env.clear();

    const std::string base = unique_path("app_settings_full");
    const std::string metrics_path = base + "_metrics.json";
    const std::string tracing_path = base + "_tracing.json";

    write_text(metrics_path, R"({"collect_interval_ns":123456,"core_mask":3,)"
                             R"("max_meters":1,"max_counters":2,"max_gauges":3,)"
                             R"("max_statistics":4,"max_explicit_histograms":5,)"
                             R"("max_exponential_histograms":6})");
    write_text(tracing_path, R"({"core_mask":7,"max_tracers":64,)"
                             R"("max_spans_per_window":77,"window_ns":88})");
    {
        metrics::Settings metrics{};
        NX_CHECK(
            metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
        NX_CHECK(metrics.options.collect_interval == std::chrono::nanoseconds{123456});
        NX_CHECK(metrics.options.background_cpus.empty());
        NX_CHECK(metrics.options.capacity.max_meters == 1U);
        NX_CHECK(metrics.options.capacity.max_counters == 2U);
        NX_CHECK(metrics.options.capacity.max_gauges == 3U);
        NX_CHECK(metrics.options.capacity.max_statistics == 4U);
        NX_CHECK(metrics.options.capacity.max_explicit_histograms == 5U);
        NX_CHECK(metrics.options.capacity.max_exponential_histograms == 6U);
        tracing::Settings tracing{};
        NX_CHECK(
            tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(tracing.options.background_cpus.empty());
        NX_CHECK(tracing.options.max_tracers == 64U);
        NX_CHECK(tracing.options.max_spans_per_window == 77ULL);
        NX_CHECK(tracing.options.window_ns == 88ULL);
    }

    // Every metrics key wrong type -> diagnostics, defaults.
    write_text(metrics_path, R"({"collect_interval_ns":"x","core_mask":"x","max_meters":"x",)"
                             R"("max_counters":"x","max_gauges":"x","max_statistics":"x",)"
                             R"("max_explicit_histograms":"x","max_exponential_histograms":"x"})");
    {
        metrics::Settings metrics{};
        NX_CHECK(
            !metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
        NX_CHECK(metrics.diagnostics.size() >= 7U);
        NX_CHECK(metrics.options.collect_interval == std::chrono::nanoseconds{0});
    }

    // Tracing invalid values: type errors, max_tracers 0/65, overflow.
    write_text(tracing_path, R"({"core_mask":"x","max_tracers":65,)"
                             R"("max_spans_per_window":"x","window_ns":"x"})");
    {
        tracing::Settings tracing{};
        NX_CHECK(
            !tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(tracing.diagnostics.size() >= 3U);
        // The out-of-range max_tracers diagnostic names the unified 1..64 range.
        bool saw_range = false;
        for (const auto& diagnostic : tracing.diagnostics) {
            if (diagnostic.field == "max_tracers") {
                saw_range = diagnostic.message.find("1..64") != std::string::npos;
            }
        }
        NX_CHECK(saw_range);
    }
    write_text(tracing_path, R"({"max_tracers":0})");
    {
        tracing::Settings tracing{};
        NX_CHECK(
            !tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        // Zero is out of range too, and reports the same unified message.
        bool saw_range = false;
        for (const auto& diagnostic : tracing.diagnostics) {
            if (diagnostic.field == "max_tracers") {
                saw_range = diagnostic.message.find("1..64") != std::string::npos;
            }
        }
        NX_CHECK(saw_range);
    }
    write_text(metrics_path, R"({"collect_interval_ns":18446744073709551615})");
    {
        metrics::Settings metrics{};
        NX_CHECK(
            !metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
    }

    // Unreadable paths on both subsystems.
    {
        metrics::Settings metrics{};
        const core::Status status =
            metrics::load_metrics_settings(core::SettingsPath{"/tmp/opencode"}, metrics);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::SystemError);
        tracing::Settings tracing{};
        const core::Status tracing_status =
            tracing::load_tracing_settings(core::SettingsPath{"/tmp/opencode"}, tracing);
        NX_CHECK(!tracing_status.has_value());
        NX_CHECK(tracing_status.error() == core::ErrorCode::SystemError);
    }

    // Environment: every variable, valid and invalid.
    interval_env.set("50000000");
    metrics_mask_env.set("9");
    trace_mask_env.set("10");
    tracers_env.set("32");
    spans_env.set("100");
    window_env.set("200");
    {
        metrics::Settings metrics{};
        tracing::Settings tracing{};
        NX_CHECK(metrics::load_metrics_settings(core::SettingsPath{}, metrics).has_value());
        NX_CHECK(tracing::load_tracing_settings(core::SettingsPath{}, tracing).has_value());
        NX_CHECK(metrics.options.collect_interval == std::chrono::nanoseconds{50'000'000});
        // Legacy core-mask variables are ignored.
        NX_CHECK(metrics.options.background_cpus.empty());
        NX_CHECK(tracing.options.background_cpus.empty());
        NX_CHECK(tracing.options.max_tracers == 32U);
        NX_CHECK(tracing.options.max_spans_per_window == 100ULL);
        NX_CHECK(tracing.options.window_ns == 200ULL);
    }
    interval_env.set("x");
    metrics_mask_env.set("x");
    trace_mask_env.set("x");
    tracers_env.set("65");
    spans_env.set("x");
    window_env.set("x");
    {
        metrics::Settings metrics{};
        tracing::Settings tracing{};
        NX_CHECK(!metrics::load_metrics_settings(core::SettingsPath{}, metrics).has_value());
        NX_CHECK(!tracing::load_tracing_settings(core::SettingsPath{}, tracing).has_value());
        NX_CHECK(metrics.diagnostics.size() == 1U); // interval only
        NX_CHECK(tracing.diagnostics.size() == 3U); // tracers/spans/window only
    }
    interval_env.clear();
    metrics_mask_env.clear();
    trace_mask_env.clear();
    tracers_env.clear();
    spans_env.clear();
    window_env.clear();

    // Serialization of all four aggregate types.
    app::Settings aggregate{};
    aggregate.metrics = metrics::Settings{};
    aggregate.set_tracing(tracing::Settings{});
    aggregate.logging = logging::Settings{};
    const std::string metrics_text = aggregate.metrics.to_string();
    NX_CHECK(metrics_text.find("Settings") != std::string::npos);
    NX_CHECK(std::format("{}", aggregate.metrics) == metrics_text);
    const std::string tracing_text = aggregate.tracing().to_string();
    NX_CHECK(tracing_text.find("Settings") != std::string::npos);
    NX_CHECK(std::format("{}", aggregate.tracing()) == tracing_text);
    const app::AppSettingsPaths path_texts{{"g-log"}, {"g-met"}, {"g-tra"}, {"g-chr"}, {"g-sup"}};
    NX_CHECK(path_texts.to_string().find("g-met") != std::string::npos);
    NX_CHECK(std::format("{}", path_texts).find("g-tra") != std::string::npos);
    NX_CHECK(aggregate.to_string().find("Settings") != std::string::npos);
    NX_CHECK(std::format("{}", aggregate).find("Settings") != std::string::npos);
    NX_CHECK(aggregate.background_cpus.add(1).has_value());
    NX_CHECK(aggregate.to_string().find("background_cpus") != std::string::npos);
    nlohmann::json json;
    app::to_json(json, aggregate);
    NX_CHECK(json.contains("logging") && json.contains("metrics") && json.contains("tracing"));
    NX_CHECK(json.contains("chrono") && json.contains("supervision"));
    NX_CHECK(json["background_cpus"][0] == 1U);
    app::to_json(json, path_texts);
    NX_CHECK(json["metrics"]["file"] == "g-met");
    NX_CHECK(json["supervision"]["file"] == "g-sup");
    {
        app::AppSettingsPaths round_trip{};
        const nlohmann::json paths_json = path_texts;
        app::from_json(paths_json, round_trip);
        NX_CHECK(round_trip.chrono.file == "g-chr");
        NX_CHECK(round_trip.supervision.file == "g-sup");
    }
    {
        // A non-object document is ignored: the reader leaves the destination
        // unchanged (ADR 0033 moved the body out of the header).
        app::AppSettingsPaths untouched{};
        untouched.metrics.file = "keep-me";
        app::from_json(nlohmann::json{nullptr}, untouched);
        NX_CHECK(untouched.metrics.file == "keep-me");
    }

    // Aggregate worst status: clean logging + unreadable metrics.
    app::AppSettingsPaths worst{};
    worst.metrics.file = "/tmp/opencode";
    app::Settings loaded{};
    const core::Status worst_status = app::load_app_settings(worst, loaded);
    NX_CHECK(!worst_status.has_value());
    NX_CHECK(worst_status.error() == core::ErrorCode::SystemError);

    static_cast<void>(std::remove(metrics_path.c_str()));
    static_cast<void>(std::remove(tracing_path.c_str()));

    // Application-level background pool loader.
    const std::string application_path = base + "_application.json";
    app::Settings application{};
    NX_CHECK(app::load_application_settings(core::SettingsPath{}, application).has_value());
    NX_CHECK(application.background_cpus.empty());
    write_text(application_path, R"({"background_cpus":[1,3]})");
    NX_CHECK(app::load_application_settings(core::SettingsPath{application_path}, application)
                 .has_value());
    NX_CHECK(application.background_cpus.count() == 2U);
    NX_CHECK(application.background_cpus.contains(1U));
    NX_CHECK(application.background_cpus.contains(3U));
    write_text(application_path, R"({"background_cpus":[1,1]})");
    NX_CHECK(!app::load_application_settings(core::SettingsPath{application_path}, application)
                  .has_value());
    write_text(application_path, "{");
    NX_CHECK(!app::load_application_settings(core::SettingsPath{application_path}, application)
                  .has_value());

    // A present directory is FileRead::Failed -> SystemError, not Absent.
    const core::Status failed_status =
        app::load_application_settings(core::SettingsPath{"/tmp/opencode"}, application);
    NX_CHECK(!failed_status.has_value());
    NX_CHECK(failed_status.error() == core::ErrorCode::SystemError);

    // A valid document without `background_cpus` resets the pool to the default.
    application.background_cpus = nexigen::runtime::CpuSet{};
    NX_CHECK(application.background_cpus.add(5).has_value());
    write_text(application_path, R"({"unrelated":true})");
    NX_CHECK(app::load_application_settings(core::SettingsPath{application_path}, application)
                 .has_value());
    NX_CHECK(application.background_cpus.empty());

    application.background_cpus = nexigen::runtime::CpuSet{};
    NX_CHECK(app::load_application_settings(
                 core::SettingsPath{"/tmp/opencode/nexigen-absent-application.json"}, application)
                 .has_value());
    static_cast<void>(std::remove(application_path.c_str()));
}

void test_settings_compatibility() {
    static_assert(std::is_aggregate_v<app::Settings>);
    // Positional initialization keeps the historical field order; the tracing
    // slot is now the opaque storage, so a legacy tracing value travels
    // through `set_tracing` instead of the initializer.
    [[maybe_unused]] app::Settings positional{std::string{"legacy"}, nexigen::logging::Settings{},
                                              nexigen::metrics::Settings{}, nullptr,
                                              nexigen::chrono::Settings{}};
    app::Settings positioned{};
    positioned.set_tracing(nexigen::tracing::Settings{});
    NX_CHECK(!positioned.tracing().loaded);
    // The published value is shared: a copy reads the same immutable object
    // (spec `app/settings`, scenario "A merged tracing value is published
    // before it is read").
    nexigen::tracing::Settings published{};
    published.loaded = true;
    published.options.max_tracers = 7U;
    positioned.set_tracing(published);
    const app::Settings shared_copy = positioned;
    NX_CHECK(&shared_copy.tracing() == &positioned.tracing());
    NX_CHECK(shared_copy.tracing().options.max_tracers == 7U);
    NX_CHECK(app::Settings::create("svc").app_name == "svc");

    app::Settings identified{};
    NX_CHECK(identified.app_id.empty());
    identified.app_id = nexigen::core::AppId::from_literal("CN_LOOP_1");
    NX_CHECK(identified.to_string().find("CN_LOOP_1") != std::string::npos);
    const nlohmann::json document = identified;
    NX_CHECK(document.at("app_id") == "CN_LOOP_1");
}

void test_supervision_settings() {
    // Defaults: every override empty, claim off, not loaded, no diagnostic.
    app::SupervisionSettings settings{};
    NX_CHECK(settings.checkpoint_service.empty());
    NX_CHECK(settings.health_service.empty());
    NX_CHECK(settings.claim.channel.empty());
    NX_CHECK(settings.claim.event.empty());
    NX_CHECK(settings.claim.interval == std::chrono::milliseconds{1000});
    NX_CHECK(!settings.loaded);
    NX_CHECK(settings.diagnostics.empty());

    settings.checkpoint_service = "Nexigen/PHM/SIM_RECV";
    settings.health_service = "Nexigen/PHM/SIM_RECV/health";
    settings.claim.channel = "Nexigen/PHM/Claim";
    settings.claim.event = "Nexigen/PHM/ClaimEvent";
    settings.claim.interval = std::chrono::milliseconds{250};
    settings.function_group = "Simulation";
    settings.trigger_service = "Nexigen/SM/TriggerIn";
    settings.loaded = true;

    const std::string text = settings.to_string();
    for (const std::string_view token :
         {"SupervisionSettings", "checkpoint_service", "health_service", "claim", "function_group",
          "trigger_service", "loaded", "diagnostics"}) {
        NX_CHECK(text.find(token) != std::string::npos);
    }
    NX_CHECK(std::format("{}", settings) == text);
    NX_CHECK(std::format("{}", settings.claim) == settings.claim.to_string());

    nlohmann::json json;
    app::to_json(json, settings);
    NX_CHECK(json["checkpoint_service"] == "Nexigen/PHM/SIM_RECV");
    NX_CHECK(json["health_service"] == "Nexigen/PHM/SIM_RECV/health");
    NX_CHECK(json["claim"]["channel"] == "Nexigen/PHM/Claim");
    NX_CHECK(json["claim"]["event"] == "Nexigen/PHM/ClaimEvent");
    NX_CHECK(json["claim"]["interval_ms"] == 250);
    NX_CHECK(json["function_group"] == "Simulation");
    NX_CHECK(json["trigger_service"] == "Nexigen/SM/TriggerIn");
    NX_CHECK(json["loaded"] == true);

    app::SupervisionSettings round_trip{};
    app::from_json(json, round_trip);
    NX_CHECK(round_trip.checkpoint_service == settings.checkpoint_service);
    NX_CHECK(round_trip.health_service == settings.health_service);
    NX_CHECK(round_trip.claim.channel == settings.claim.channel);
    NX_CHECK(round_trip.claim.event == settings.claim.event);
    NX_CHECK(round_trip.claim.interval == settings.claim.interval);
    NX_CHECK(round_trip.function_group == settings.function_group);
    NX_CHECK(round_trip.trigger_service == settings.trigger_service);

    // Hostile JSON never corrupts the target under JSON_NOEXCEPTION=1.
    const app::SupervisionSettings before = round_trip;
    app::from_json(nlohmann::json{nullptr}, round_trip);
    NX_CHECK(round_trip.to_string() == before.to_string());
    app::from_json(nlohmann::json{{"checkpoint_service", 1}}, round_trip);
    NX_CHECK(round_trip.to_string() == before.to_string());
    app::from_json(nlohmann::json{{"claim", "not-an-object"}}, round_trip);
    NX_CHECK(round_trip.to_string() == before.to_string());
    app::from_json(nlohmann::json{{"claim", {{"interval_ms", -4}}}}, round_trip);
    NX_CHECK(round_trip.to_string() == before.to_string());
    app::from_json(nlohmann::json{{"unknown", 7}}, round_trip);
    NX_CHECK(round_trip.to_string() == before.to_string());
    // All-or-nothing across known fields: one valid and one invalid field
    // leaves every field untouched.
    app::from_json(
        nlohmann::json{{"checkpoint_service", "Nexigen/PHM/PARTIAL"}, {"health_service", 9}},
        round_trip);
    NX_CHECK(round_trip.to_string() == before.to_string());
    // Unknown fields are ignored while every present known field merges.
    app::from_json(nlohmann::json{{"unknown", 7}, {"checkpoint_service", "Nexigen/PHM/MERGED"}},
                   round_trip);
    NX_CHECK(round_trip.checkpoint_service == "Nexigen/PHM/MERGED");
    NX_CHECK(round_trip.health_service == before.health_service);
    // Oversized unsigned interval is rejected without partial claim updates.
    app::from_json(
        nlohmann::json{
            {"claim", {{"channel", "changed"}, {"interval_ms", 18446744073709551615ULL}}}},
        round_trip);
    NX_CHECK(round_trip.claim.channel == before.claim.channel);
    NX_CHECK(round_trip.claim.interval == before.claim.interval);
    // Direct Claim reader keeps the same partial-field and all-or-nothing rules.
    app::SupervisionSettings::Claim claim{};
    app::from_json(nlohmann::json{{"channel", "Nexigen/PHM/Claim"}, {"interval_ms", 250}}, claim);
    NX_CHECK(claim.channel == "Nexigen/PHM/Claim" &&
             claim.interval == std::chrono::milliseconds{250});
    const std::string claim_before = claim.to_string();
    app::from_json(nlohmann::json{{"channel", "changed"}, {"event", 3}}, claim);
    NX_CHECK(claim.to_string() == claim_before);

    // A present claim without interval_ms keeps the prior period; an unsigned
    // interval stores the value and a mistyped one is rejected untouched.
    app::SupervisionSettings::Claim claim_edges{};
    claim_edges.interval = std::chrono::milliseconds{777};
    app::from_json(nlohmann::json{{"channel", "only-channel"}}, claim_edges);
    NX_CHECK(claim_edges.channel == "only-channel");
    NX_CHECK(claim_edges.interval == std::chrono::milliseconds{777});
    app::from_json(nlohmann::json{{"interval_ms", "not-a-number"}}, claim_edges);
    NX_CHECK(claim_edges.interval == std::chrono::milliseconds{777});
    app::from_json(nlohmann::json{{"interval_ms", -5}}, claim_edges);
    NX_CHECK(claim_edges.interval == std::chrono::milliseconds{777});
    app::from_json(nlohmann::json{{"interval_ms", nlohmann::json(321U)}}, claim_edges);
    NX_CHECK(claim_edges.interval == std::chrono::milliseconds{321});
    NX_CHECK(claim_edges.channel == "only-channel");

    // Missing file: unloaded, empty, no diagnostic.
    const std::string base = unique_path("supervision_missing");
    app::SupervisionSettings missing{};
    missing.checkpoint_service = "stale";
    NX_CHECK(
        app::load_supervision_settings(core::SettingsPath{base + ".json"}, missing).has_value());
    NX_CHECK(!missing.loaded);
    NX_CHECK(missing.checkpoint_service.empty());
    NX_CHECK(missing.diagnostics.empty());

    // Present file: every override merged and loaded.
    const std::string path = base + ".json";
    write_text(path, R"({"checkpoint_service":"Nexigen/PHM/OVR",)"
                     R"("health_service":"Nexigen/PHM/OVR/health",)"
                     R"("claim":{"channel":"Nexigen/PHM/Claim","event":"Nexigen/PHM/ClaimEvent",)"
                     R"("interval_ms":321},)"
                     R"("function_group":"Simulation","trigger_service":"Nexigen/SM/TriggerIn"})");
    app::SupervisionSettings loaded{};
    NX_CHECK(app::load_supervision_settings(core::SettingsPath{path}, loaded).has_value());
    NX_CHECK(loaded.loaded);
    NX_CHECK(loaded.checkpoint_service == "Nexigen/PHM/OVR");
    NX_CHECK(loaded.claim.interval == std::chrono::milliseconds{321});
    NX_CHECK(loaded.function_group == "Simulation");
    NX_CHECK(loaded.diagnostics.empty());

    // The aggregate loader delegates to the supervision loader.
    app::AppSettingsPaths aggregate_paths{};
    aggregate_paths.supervision.file = path;
    app::Settings aggregate{};
    NX_CHECK(app::load_app_settings(aggregate_paths, aggregate).has_value());
    NX_CHECK(aggregate.supervision.loaded);
    NX_CHECK(aggregate.supervision.checkpoint_service == "Nexigen/PHM/OVR");

    // A rejected field keeps the previous value and reports InvalidArgument.
    write_text(path, R"({"checkpoint_service":3,"health_service":"Nexigen/PHM/OK/health"})");
    app::SupervisionSettings degraded{};
    const core::Status status = app::load_supervision_settings(core::SettingsPath{path}, degraded);
    NX_CHECK(!status.has_value());
    NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
    NX_CHECK(degraded.checkpoint_service.empty());
    NX_CHECK(degraded.health_service == "Nexigen/PHM/OK/health");
    NX_CHECK(!degraded.diagnostics.empty());
    NX_CHECK(degraded.diagnostics[0].field == "checkpoint_service");

    // A non-object claim reports the expected-object diagnostic.
    write_text(path, R"({"claim":"not-an-object"})");
    app::SupervisionSettings bad_claim{};
    const core::Status claim_status =
        app::load_supervision_settings(core::SettingsPath{path}, bad_claim);
    NX_CHECK(!claim_status.has_value());
    NX_CHECK(claim_status.error() == core::ErrorCode::InvalidArgument);
    NX_CHECK(bad_claim.diagnostics.size() == 1U);
    NX_CHECK(bad_claim.diagnostics[0].field == "claim");
    NX_CHECK(bad_claim.diagnostics[0].message == "expected a JSON object");

    // A non-object document reports the document diagnostic.
    write_text(path, R"("not-an-object")");
    app::SupervisionSettings bad_document{};
    const core::Status document_status =
        app::load_supervision_settings(core::SettingsPath{path}, bad_document);
    NX_CHECK(!document_status.has_value());
    NX_CHECK(document_status.error() == core::ErrorCode::InvalidArgument);
    NX_CHECK(bad_document.diagnostics.size() == 1U);
    NX_CHECK(bad_document.diagnostics[0].field.empty());
    NX_CHECK(bad_document.diagnostics[0].message == "document is not a JSON object");

    // Multiple diagnostics render "; "-separated and serialize as an array.
    app::SupervisionSettings multi{};
    multi.diagnostics.push_back({core::SettingsSource::Local, "first", "one"});
    multi.diagnostics.push_back({core::SettingsSource::Local, "second", "two"});
    const std::string multi_text = multi.to_string();
    NX_CHECK(multi_text.find("one); SettingsDiagnostic") != std::string::npos);
    NX_CHECK(multi_text.find("two") != std::string::npos);
    nlohmann::json multi_json;
    app::to_json(multi_json, multi);
    NX_CHECK(multi_json["diagnostics"].size() == 2U);
    NX_CHECK(multi_json["diagnostics"][0]["field"] == "first");
    NX_CHECK(multi_json["diagnostics"][1]["field"] == "second");

    static_cast<void>(std::remove(path.c_str()));
}

void run_app_settings_suites() {
    run_suite("settings", test_settings_loaders);
    run_suite("settings_sink", test_settings_sink);
    run_suite("settings_full", test_app_settings_full_coverage);
    run_suite("settings_compat", test_settings_compatibility);
    run_suite("settings_supervision", test_supervision_settings);
}
