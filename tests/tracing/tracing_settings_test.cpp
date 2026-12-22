// Split from tracing_test.cpp: nexigen::tracing settings and worker-thread startup.

#include "tracing_test_support.hpp"

#include <nexigen/core/fault_injection.hpp>

namespace {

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
    NX_CHECK(merged.loaded);
    NX_CHECK(merged.diagnostics.empty());
    NX_CHECK(merged.options.background_cpus.empty());

    NX_CHECK(::setenv("NEXIGEN_TRACING_CORE_MASK", "3", 1) == 0);
    NX_CHECK(load_tracing_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.diagnostics.empty());
    NX_CHECK(merged.options.background_cpus.empty());
    NX_CHECK(::unsetenv("NEXIGEN_TRACING_CORE_MASK") == 0);

    // File-only mode skips the documented environment overrides.
    NX_CHECK(::setenv("NEXIGEN_TRACING_MAX_TRACERS", "32", 1) == 0);
    {
        tracing::Settings file_only{};
        NX_CHECK(load_tracing_settings(core::SettingsPath{path}, file_only, false).has_value());
        NX_CHECK(file_only.options.max_tracers == 16U);
        NX_CHECK(file_only.diagnostics.empty());
    }
    NX_CHECK(load_tracing_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.options.max_tracers == 32U);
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
        tracing::TracerProviderConfig config{};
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

void suite_tracing_required_thread_failure() {
    run_suite("tracing_required_thread_failure", test_tracing_required_thread_failure);
}

void suite_tracing_worker_thread_settings() {
    run_suite("tracing_worker_thread_settings", test_tracing_worker_thread_settings);
}
