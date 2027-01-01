// Split from app_test.cpp: nexigen::app telemetry layout resolution.

#include <nexigen/chrono/time_base_client.hpp>
#include <nexigen/app/telemetry_layout.hpp>
#include "app_test_support.hpp"
#include "telemetry_core_test_support.hpp"

void test_telemetry_layout() {
    EnvGuard run_id_env{"NEXIGEN_RUN_ID"};
    EnvGuard run_dir_env{"NEXIGEN_EXEC_DIR"};
    EnvGuard instance_id_env{"NEXIGEN_INSTANCE_ID"};
    EnvGuard instance_dir_env{"NEXIGEN_INSTANCE_DIR"};
    run_id_env.clear();
    run_dir_env.clear();
    instance_id_env.clear();
    instance_dir_env.clear();

    // Unset environment yields an empty, valid identity.
    {
        // @scenario app/telemetry-layout#Missing variables do not fail the load
        const app::RunIdentity empty = app::load_run_identity();
        NX_CHECK(empty.run_id.empty());
        NX_CHECK(empty.run_dir.empty());
        NX_CHECK(empty.instance_id.empty());
        NX_CHECK(empty.instance_dir.empty());
        // @scenario app/telemetry-layout#Empty identity is valid
        NX_CHECK(app::validate_run_identity(empty).has_value());
    }

    // The identity serializes its app name and app id for cold diagnostics
    // (ADR 0033 moved the definition into the compiled unit).
    {
        app::TelemetryIdentity identity{};
        identity.app_name = "controller";
        const auto id = core::AppId::create("controller");
        NX_CHECK(id.has_value());
        identity.app_id = *id;
        nlohmann::json identity_json;
        app::to_json(identity_json, identity);
        NX_CHECK(identity_json["app_name"] == "controller");
        NX_CHECK(identity_json["app_id"].is_string());
    }

    // Partial environment preserves only the supplied fields.
    instance_id_env.set("i42");
    {
        // @scenario app/telemetry-layout#Partial environment is preserved
        const app::RunIdentity partial = app::load_run_identity();
        NX_CHECK(partial.run_id.empty());
        NX_CHECK(partial.run_dir.empty());
        NX_CHECK(partial.instance_id == "i42");
        NX_CHECK(partial.instance_dir.empty());
    }

    // The instance directory is derived from a separately supplied app name.
    // @scenario app/telemetry-layout#Derived instance directory
    NX_CHECK(app::derive_instance_dir("/var/nexigen/runs/r1", "controller", "i42") ==
             "/var/nexigen/runs/r1/controller/i42");

    // A trailing slash on the run directory does not double the separator.
    NX_CHECK(app::derive_instance_dir("/var/nexigen/runs/r1/", "controller", "i42") ==
             "/var/nexigen/runs/r1/controller/i42");

    // A trailing slash on an explicit instance directory is trimmed before the
    // telemetry filename is appended.
    {
        app::RunIdentity trailing{};
        trailing.instance_dir = "/var/nexigen/runs/r1/controller/i42/";
        app::TelemetryPaths trimmed{};
        NX_CHECK(app::resolve_telemetry_paths(trailing, "", "", trimmed).has_value());
        NX_CHECK(trimmed.metrics == "/var/nexigen/runs/r1/controller/i42/metrics.jsonl");
        NX_CHECK(trimmed.traces == "/var/nexigen/runs/r1/controller/i42/traces.jsonl");
    }

    // An explicit instance directory is read as-is.
    run_id_env.set("r1");
    run_dir_env.set("/var/nexigen/runs/r1");
    instance_dir_env.set("/tmp/explicit-instance");
    {
        const app::RunIdentity explicit_identity = app::load_run_identity();
        // @scenario app/telemetry-layout#Explicit instance directory wins
        NX_CHECK(explicit_identity.instance_dir == "/tmp/explicit-instance");
    }
    run_id_env.clear();
    run_dir_env.clear();
    instance_dir_env.clear();

    // Validation: safe ids and absolute directories pass.
    const app::RunIdentity valid{"r1", "/var/nexigen/runs/r1", "i42",
                                 "/var/nexigen/runs/r1/controller/i42"};
    // @scenario app/telemetry-layout#Safe identity validates
    NX_CHECK(app::validate_run_identity(valid).has_value());

    // Unsafe ids and relative directories are rejected.
    {
        app::RunIdentity bad = valid;
        bad.instance_id = "i..42";
        // @scenario app/telemetry-layout#Path separator in an id is rejected
        NX_CHECK(!app::validate_run_identity(bad).has_value());
    }
    {
        app::RunIdentity bad = valid;
        bad.run_id = "..";
        NX_CHECK(!app::validate_run_identity(bad).has_value());
    }
    {
        app::RunIdentity bad = valid;
        bad.run_id = std::string(129, 'a');
        NX_CHECK(!app::validate_run_identity(bad).has_value());
    }
    {
        app::RunIdentity bad = valid;
        bad.run_dir = "relative/runs";
        // @scenario app/telemetry-layout#Relative directory is rejected
        NX_CHECK(!app::validate_run_identity(bad).has_value());
    }
    {
        app::RunIdentity bad = valid;
        bad.instance_dir = "relative/instance";
        NX_CHECK(!app::validate_run_identity(bad).has_value());
    }

    // Per-signal precedence: explicit path, instance fallback, then empty.
    {
        app::TelemetryPaths paths{};
        NX_CHECK(app::resolve_telemetry_paths(valid, "", "", paths).has_value());
        // @scenario app/telemetry-layout#Instance fallback fills an absent path
        NX_CHECK(paths.metrics == "/var/nexigen/runs/r1/controller/i42/metrics.jsonl");
        NX_CHECK(paths.traces == "/var/nexigen/runs/r1/controller/i42/traces.jsonl");

        NX_CHECK(
            app::resolve_telemetry_paths(valid, "/explicit/metrics.jsonl", "", paths).has_value());
        NX_CHECK(paths.metrics == "/explicit/metrics.jsonl");
        NX_CHECK(paths.traces == "/var/nexigen/runs/r1/controller/i42/traces.jsonl");

        NX_CHECK(
            app::resolve_telemetry_paths(valid, "", "/explicit/traces.jsonl", paths).has_value());
        // @scenario app/telemetry-layout#Signals resolve independently
        NX_CHECK(paths.metrics == "/var/nexigen/runs/r1/controller/i42/metrics.jsonl");
        NX_CHECK(paths.traces == "/explicit/traces.jsonl");
    }

    // The settings overload reads each sink path.
    {
        metrics::Settings metrics{};
        tracing::Settings tracing{};
        {
            auto file = metrics.sinks().file();
            file.path = "/settings/metrics.jsonl";
            metrics = metrics.with_sinks(metrics.sinks().with_file(std::move(file)));
        }
        {
            auto file = tracing.sinks().file();
            file.path = "";
            tracing = tracing.with_sinks(tracing.sinks().with_file(std::move(file)));
        }
        app::TelemetryPaths paths{};
        NX_CHECK(app::resolve_telemetry_paths(valid, metrics, tracing, paths).has_value());
        // @scenario app/telemetry-layout#Explicit settings path wins
        NX_CHECK(paths.metrics == "/settings/metrics.jsonl");
        NX_CHECK(paths.traces == "/var/nexigen/runs/r1/controller/i42/traces.jsonl");
    }

    // Empty identity and no explicit paths yield empty paths.
    {
        app::TelemetryPaths paths{};
        NX_CHECK(app::resolve_telemetry_paths(app::RunIdentity{}, "", "", paths).has_value());
        // @scenario app/telemetry-layout#No identity and no explicit path yields empty paths
        NX_CHECK(paths.metrics.empty() && paths.traces.empty());
    }

    // Invalid identity is rejected before output is touched.
    {
        app::RunIdentity bad = valid;
        bad.instance_id = "bad id";
        app::TelemetryPaths untouched{"keep-metrics", "keep-traces"};
        const core::Status status = app::resolve_telemetry_paths(bad, "/x", "", untouched);
        // @scenario app/telemetry-layout#Invalid identity is rejected before resolution
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(untouched.metrics == "keep-metrics");
        NX_CHECK(untouched.traces == "keep-traces");
    }

    // Resolution is pure: a non-existent instance directory is not created.
    {
        const std::string missing = unique_path("telemetry_layout_missing") + "/controller/i1";
        app::RunIdentity absent{"r1", "/tmp", "i1", missing};
        app::TelemetryPaths paths{};
        NX_CHECK(app::resolve_telemetry_paths(absent, "", "", paths).has_value());
        NX_CHECK(paths.metrics == missing + "/metrics.jsonl");
        // @scenario app/telemetry-layout#Resolution has no I/O side effects
        NX_CHECK(::access(missing.c_str(), F_OK) != 0);
    }

    // Serialization round-trip and formatter equality.
    {
        nlohmann::json json;
        app::to_json(json, valid);
        app::RunIdentity back{};
        app::from_json(json, back);
        // @scenario app/telemetry-layout#Run identity round-trips through JSON
        NX_CHECK(back.run_id == valid.run_id && back.run_dir == valid.run_dir);
        NX_CHECK(back.instance_id == valid.instance_id);
        NX_CHECK(back.instance_dir == valid.instance_dir);
        // @scenario app/telemetry-layout#Values format through std::format
        NX_CHECK(std::format("{}", valid) == valid.to_string());
        NX_CHECK(app::to_string(valid) == valid.to_string());

        // @scenario app/telemetry-layout#Hostile JSON leaves identity unchanged
        app::from_json(nlohmann::json::array(), back);
        NX_CHECK(back.run_id == valid.run_id);
        app::from_json(nlohmann::json{{"run_id", 5}, {"extra", true}}, back);
        NX_CHECK(back.run_id == valid.run_id);
        NX_CHECK(back.instance_dir == valid.instance_dir);

        app::TelemetryPaths paths{"/m", "/t"};
        nlohmann::json paths_json;
        app::to_json(paths_json, paths);
        app::TelemetryPaths paths_back{};
        app::from_json(paths_json, paths_back);
        // @scenario app/telemetry-layout#Telemetry paths round-trip through JSON
        NX_CHECK(paths_back.metrics == "/m" && paths_back.traces == "/t");
        NX_CHECK(std::format("{}", paths) == paths.to_string());

        app::from_json(nlohmann::json::array(), paths);
        NX_CHECK(paths.metrics == "/m");
        app::from_json(nlohmann::json{{"metrics", 1}, {"traces", false}}, paths);
        NX_CHECK(paths.metrics == "/m" && paths.traces == "/t");
    }

    // Complete environment populates every identity field.
    run_id_env.set("r1");
    run_dir_env.set("/var/nexigen/runs/r1");
    instance_id_env.set("i42");
    instance_dir_env.set("/var/nexigen/runs/r1/controller/i42");
    {
        const app::RunIdentity complete = app::load_run_identity();
        // @scenario app/telemetry-layout#Complete environment populates every field
        NX_CHECK(complete.run_id == "r1");
        NX_CHECK(complete.run_dir == "/var/nexigen/runs/r1");
        NX_CHECK(complete.instance_id == "i42");
        NX_CHECK(complete.instance_dir == "/var/nexigen/runs/r1/controller/i42");
    }
    run_id_env.clear();
    run_dir_env.clear();
    instance_id_env.clear();
    instance_dir_env.clear();

    // Incomplete derivation inputs leave the loaded instance directory empty.
    run_dir_env.set("/var/nexigen/runs/r1");
    instance_id_env.set("i42");
    {
        const app::RunIdentity incomplete = app::load_run_identity();
        // @scenario app/telemetry-layout#Incomplete inputs leave the directory empty
        NX_CHECK(incomplete.instance_dir.empty());
    }
    run_dir_env.clear();
    instance_id_env.clear();
}

void test_telemetry_layout_infrastructure() {
    EnvGuard run_id_env{"NEXIGEN_RUN_ID"};
    EnvGuard run_dir_env{"NEXIGEN_EXEC_DIR"};
    EnvGuard instance_id_env{"NEXIGEN_INSTANCE_ID"};
    EnvGuard instance_dir_env{"NEXIGEN_INSTANCE_DIR"};
    run_id_env.set("run-layout");
    run_dir_env.set("/tmp/opencode");
    instance_id_env.set("i1");

    const std::string instance_dir = unique_path("telemetry_instance");
    make_dir(instance_dir);
    instance_dir_env.set(instance_dir.c_str());

    const app::RunIdentity identity = app::load_run_identity();
    NX_CHECK(identity.instance_dir == instance_dir);

    app::Settings settings{};
    NX_CHECK(app::load_app_settings(app::AppSettingsPaths{}, settings).has_value());
    settings = settings.with_chrono(
        settings.chrono().with_segment_name(std::string(DefaultTimeBaseFixture::name())));
    settings = settings.with_logging(settings.logging().with_sinks(
        settings.logging().sinks().with_file(logging::FileSinkSettings{instance_dir})));
    settings = settings.with_app_name("layout-app");

    app::TelemetryPaths resolved{};
    NX_CHECK(
        app::resolve_telemetry_paths(identity, settings.metrics(), settings.tracing(), resolved)
            .has_value());
    NX_CHECK(resolved.metrics == instance_dir + "/metrics.jsonl");
    NX_CHECK(resolved.traces == instance_dir + "/traces.jsonl");
    {
        auto file = settings.metrics().sinks().file();
        file.path = resolved.metrics;
        settings = settings.with_metrics(
            settings.metrics().with_sinks(settings.metrics().sinks().with_file(std::move(file))));
    }
    nexigen::tracing::Settings tracing = settings.tracing();
    {
        auto file = tracing.sinks().file();
        file.path = resolved.traces;
        tracing = tracing.with_sinks(tracing.sinks().with_file(std::move(file)));
    }
    settings = settings.with_tracing(std::move(tracing));

    auto infra = make_test_infra<ResolvedPathPolicy>();
    NX_CHECK(infra != nullptr);
    if (infra == nullptr) {
        return;
    }
    NX_CHECK(infra->initialize(settings).has_value());
    (*infra->logger())->info("layout integration record");

    const auto meter = infra->meter("layout", "1.0");
    NX_CHECK(meter.has_value());
    if (meter.has_value()) {
        const auto counter = (*meter)
                                 ->create_counter<metrics::ConcurrencyPolicy::MultiThreaded,
                                                  metrics::AccessPolicy::Readable>("ticks");
        NX_CHECK(counter.has_value());
        if (counter.has_value()) {
            (*counter)->inc();
        }
    }
    NX_CHECK((*infra->metrics())->collect_now().has_value());
    const auto base_now = chrono::Timestamp::now();
    NX_CHECK(base_now.has_value());
    if (base_now) {
        NX_CHECK(infra->chrono().on_tick(base_now->nanoseconds()) != chrono::ClientState::Lost);
    }

    const auto tracer = infra->tracer_for("layout.span");
    NX_CHECK(tracer.has_value());
    if (tracer.has_value()) {
        auto span = (*tracer)->start_span("work", tracing::SpanKind::Internal);
        static_cast<void>(span.set_status(tracing::SpanStatus::Ok));
        static_cast<void>(span.end());
    }
    NX_CHECK(infra->shutdown().has_value());

    const auto non_empty = [](const std::string& path) {
        struct stat st{};
        return ::stat(path.c_str(), &st) == 0 && st.st_size > 0;
    };
    NX_CHECK(non_empty(instance_dir + "/app.jsonl"));
    NX_CHECK(non_empty(resolved.metrics));
    NX_CHECK(non_empty(resolved.traces));

    // Every artefact lives directly under the instance directory; the time-base
    // history is suite-level and produced by nexigen-chronod.

    // Every artefact lives directly under the instance directory.
    DIR* const dir = ::opendir(instance_dir.c_str());
    NX_CHECK(dir != nullptr);
    if (dir != nullptr) {
        int entries = 0;
        while (const dirent* const entry = ::readdir(dir)) {
            const std::string_view name{entry->d_name};
            if (name == "." || name == "..") {
                continue;
            }
            ++entries;
            const bool known =
                name == "app.jsonl" || name == "metrics.jsonl" || name == "traces.jsonl";
            NX_CHECK(known);
        }
        NX_CHECK(entries == 3);
        static_cast<void>(::closedir(dir));
    }

    static_cast<void>(std::remove((instance_dir + "/app.jsonl").c_str()));
    static_cast<void>(std::remove(resolved.metrics.c_str()));
    static_cast<void>(std::remove(resolved.traces.c_str()));
    static_cast<void>(::rmdir(instance_dir.c_str()));
}

void test_telemetry_layout_tick_path() {
    EnvGuard run_id_env{"NEXIGEN_RUN_ID"};
    EnvGuard run_dir_env{"NEXIGEN_EXEC_DIR"};
    EnvGuard instance_id_env{"NEXIGEN_INSTANCE_ID"};
    EnvGuard instance_dir_env{"NEXIGEN_INSTANCE_DIR"};
    run_id_env.set("run-layout-tick");
    run_dir_env.set("/tmp/opencode");
    instance_id_env.set("i1");
    const std::string instance_dir = unique_path("telemetry_layout_tick");
    make_dir(instance_dir);
    instance_dir_env.set(instance_dir.c_str());

    const app::RunIdentity identity = app::load_run_identity();
    app::TelemetryPaths resolved{};
    NX_CHECK(app::resolve_telemetry_paths(identity, "", "", resolved).has_value());
    NX_CHECK(resolved.metrics == instance_dir + "/metrics.jsonl");
    NX_CHECK(resolved.traces == instance_dir + "/traces.jsonl");

    const std::string core_header =
        telemetry_core_test_support::read_source_file("include/nexigen/app/telemetry_core.hpp");
    const std::string core_source =
        telemetry_core_test_support::read_source_file("src/app/telemetry_core.cpp");
    NX_CHECK(core_header.find("load_run_identity") == std::string::npos);
    NX_CHECK(core_header.find("resolve_telemetry_paths") == std::string::npos);
    NX_CHECK(core_source.find("load_run_identity") == std::string::npos);
    NX_CHECK(core_source.find("resolve_telemetry_paths") == std::string::npos);
    NX_CHECK(core_source.find("nlohmann") == std::string::npos);

    auto infra = make_test_infra<TestPolicy>();
    NX_CHECK(infra != nullptr);
    if (infra == nullptr) {
        return;
    }
    NX_CHECK(infra->initialize(test_settings()).has_value());
    int ticks = 0;
    [[maybe_unused]] const std::size_t before = ::mallinfo2().uordblks;
    const app::StopReason reason = infra->run([&] {
        ++ticks;
        if (ticks == 1000) {
            infra->request_stop(app::StopReason::Requested);
        }
    });
    [[maybe_unused]] const std::size_t after = ::mallinfo2().uordblks;
    NX_CHECK(reason == app::StopReason::Requested);
    // @scenario app/telemetry-layout#Tick path remains untouched
#ifndef NX_SANITIZER_BUILD
    NX_CHECK(after == before);
#endif
    NX_CHECK(infra->shutdown().has_value());
    static_cast<void>(::rmdir(instance_dir.c_str()));
}

void run_app_telemetry_layout_suites() {
    run_suite("telemetry_layout", test_telemetry_layout);
    run_suite("telemetry_infra", test_telemetry_layout_infrastructure);
    run_suite("telemetry_tick", test_telemetry_layout_tick_path);
}
