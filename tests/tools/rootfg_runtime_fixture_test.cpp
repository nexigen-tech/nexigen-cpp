// Reference RootFG runtime fixture contract (change
// rootfg-daemon-runtime-placement; spec tools/rootfg-daemon-runtime).
#include <array>
#include "../support/chrono_config_drafts.hpp"
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/chrono/time_base_daemon_config.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/phm/phm_manifest.hpp>
#include <nexigen/recorder/recorder_daemon_config.hpp>
#include <nexigen/sm/sm_manifest.hpp>

namespace chrono = nexigen::chrono;
namespace core = nexigen::core;
namespace exec = nexigen::exec;
namespace phm = nexigen::phm;
namespace recorder = nexigen::recorder;
namespace sm = nexigen::sm;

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

std::string fixture_path(std::string_view name) {
    return std::string(NEXIGEN_SOURCE_DIR) + "/examples/rootfg-runtime/" + std::string(name);
}

nlohmann::json read_json(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(input)),
                           std::istreambuf_iterator<char>());
    const nlohmann::json parsed = nlohmann::json::parse(text, nullptr, false);
    return parsed.is_discarded() ? nlohmann::json{} : parsed;
}

[[nodiscard]] bool contains_all(const nexigen::runtime::CpuSet& superset,
                                const nexigen::runtime::CpuSet& subset) noexcept {
    for (std::uint32_t cpu = 0U; cpu <= nexigen::runtime::CpuSet::max_cpu_id; ++cpu) {
        if (subset.contains(cpu) && !superset.contains(cpu)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool disjoint(const nexigen::runtime::CpuSet& left,
                            const nexigen::runtime::CpuSet& right) noexcept {
    for (std::uint32_t cpu = 0U; cpu <= nexigen::runtime::CpuSet::max_cpu_id; ++cpu) {
        if (left.contains(cpu) && right.contains(cpu)) {
            return false;
        }
    }
    return true;
}

void test_reference_fixture() {
    // @scenario tools/rootfg-daemon-runtime#Reference suite configures all four daemons
    exec::SuiteManifest manifest{};
    const core::Status loaded = exec::load_suite_manifest(fixture_path("suite.json"), manifest);
    NX_CHECK(loaded.has_value());
    if (!loaded.has_value()) {
        return;
    }
    NX_CHECK(manifest.suite_id == "rootfg-runtime");
    NX_CHECK(!manifest.background_cpu_affinity.empty());
    NX_CHECK(manifest.recorder.process == "recd");
    NX_CHECK(manifest.time_base_process == "chronod");
    NX_CHECK(manifest.resource_groups.size() == 1U);
    if (!manifest.resource_groups.empty()) {
        const auto& group = manifest.resource_groups.front();
        NX_CHECK(group.name == "rootfg-rt");
        NX_CHECK(group.memory_limit_mb > 0U);
        NX_CHECK(group.cpu_quota_us > 0U);
        NX_CHECK(group.cpu_period_us >= 1000U);
        NX_CHECK(group.memory_max_mb > 0U);
        NX_CHECK(!group.working_dir.empty());
        NX_CHECK(group.working_dir.front() == '/');
    }

    std::array<exec::AppSpec, 4> apps{};
    for (const exec::AppSpec& app : manifest.apps) {
        if (app.app == "chronod") {
            apps[0] = app;
        } else if (app.app == "recd") {
            apps[1] = app;
        } else if (app.app == "sm") {
            apps[2] = app;
        } else if (app.app == "phmd") {
            apps[3] = app;
        }
    }
    for (const exec::AppSpec& app : apps) {
        NX_CHECK(!app.app.empty());
        NX_CHECK(app.function_group == "RootFG");
        NX_CHECK(!app.cpus.empty());
        NX_CHECK(!app.background_cpu_affinity.empty());
        NX_CHECK(app.resource_group == "rootfg-rt");
        NX_CHECK(app.allow_rt_priority);
        NX_CHECK(!app.uid.has_value());
        NX_CHECK(!app.gid.has_value());
        NX_CHECK(!app.startup_configs.empty());
    }
    NX_CHECK(contains_all(apps[0].cpus, apps[0].background_cpu_affinity));

    nlohmann::json chronod_json = read_json(fixture_path("chronod.json"));
    NX_CHECK(chronod_json.contains("main_thread"));
    NX_CHECK(chronod_json.contains("bg_thread"));
    NX_CHECK(chronod_json.value("lock_memory", false));
    chrono::ChronoDaemonDraft chronod_config{};
    NX_CHECK(chrono::load_time_base_daemon_config(fixture_path("chronod.json"), chronod_config)
                 .has_value());
    NX_CHECK(chronod_config.main_thread.apply_mode() ==
             nexigen::runtime::ThreadApplyMode::Required);
    NX_CHECK(chronod_config.bg_thread.apply_mode() == nexigen::runtime::ThreadApplyMode::Required);
    NX_CHECK(chronod_config.lock_memory);
    NX_CHECK(disjoint(chronod_config.main_thread.cpus(), chronod_config.bg_thread.cpus()));
    NX_CHECK(contains_all(apps[0].cpus, chronod_config.main_thread.cpus()));
    NX_CHECK(contains_all(apps[0].cpus, chronod_config.bg_thread.cpus()));

    recorder::RecorderDaemonConfig recd_config{};
    NX_CHECK(
        recorder::load_recorder_daemon_config(fixture_path("recd.json"), recd_config).has_value());
    NX_CHECK(recd_config.main_thread.apply_mode() == nexigen::runtime::ThreadApplyMode::Required);
    NX_CHECK(recd_config.bg_thread.apply_mode() == nexigen::runtime::ThreadApplyMode::Required);
    NX_CHECK(!recd_config.lock_memory);
    NX_CHECK(disjoint(recd_config.main_thread.cpus(), recd_config.bg_thread.cpus()));
    NX_CHECK(contains_all(apps[1].cpus, recd_config.main_thread.cpus()));
    NX_CHECK(contains_all(apps[1].cpus, recd_config.bg_thread.cpus()));

    nlohmann::json sm_json = read_json(fixture_path("sm.json"));
    NX_CHECK(sm_json.contains("main_thread"));
    NX_CHECK(sm_json.contains("bg_thread"));
    NX_CHECK(sm_json.contains("lock_memory"));
    sm::SmManifest sm_manifest{};
    sm::from_json(sm_json, sm_manifest);
    NX_CHECK(sm::validate(sm_manifest).has_value());
    NX_CHECK(sm_manifest.main_thread.policy() == nexigen::runtime::SchedulingPolicy::FIFO);
    NX_CHECK(sm_manifest.main_thread.priority() == 85);
    NX_CHECK(sm_manifest.lock_memory);
    NX_CHECK(sm_manifest.main_thread.apply_mode() == nexigen::runtime::ThreadApplyMode::Required);
    NX_CHECK(sm_manifest.bg_thread.apply_mode() == nexigen::runtime::ThreadApplyMode::Required);
    NX_CHECK(sm_manifest.audit_thread.apply_mode() == nexigen::runtime::ThreadApplyMode::Required);
    NX_CHECK(disjoint(sm_manifest.main_thread.cpus(), sm_manifest.bg_thread.cpus()));
    NX_CHECK(contains_all(apps[2].cpus, sm_manifest.main_thread.cpus()));
    NX_CHECK(contains_all(apps[2].cpus, sm_manifest.bg_thread.cpus()));

    nlohmann::json phm_json = read_json(fixture_path("phm.json"));
    NX_CHECK(phm_json.contains("main_thread"));
    NX_CHECK(phm_json.contains("bg_thread"));
    NX_CHECK(phm_json.contains("lock_memory"));
    phm::PhmManifest phm_manifest{};
    phm::from_json(phm_json, phm_manifest);
    std::string error;
    NX_CHECK(phm::validate_phm_manifest(phm_manifest, error).has_value());
    NX_CHECK(phm_manifest.main_thread.policy() == nexigen::runtime::SchedulingPolicy::FIFO);
    NX_CHECK(phm_manifest.main_thread.priority() == 80);
    NX_CHECK(!phm_manifest.lock_memory);
    NX_CHECK(phm_manifest.main_thread.apply_mode() == nexigen::runtime::ThreadApplyMode::Required);
    NX_CHECK(phm_manifest.bg_thread.apply_mode() == nexigen::runtime::ThreadApplyMode::Required);
    NX_CHECK(phm_manifest.fault_storage_thread.apply_mode() ==
             nexigen::runtime::ThreadApplyMode::Required);
    NX_CHECK(disjoint(phm_manifest.main_thread.cpus(), phm_manifest.bg_thread.cpus()));
    NX_CHECK(contains_all(apps[3].cpus, phm_manifest.main_thread.cpus()));
    NX_CHECK(contains_all(apps[3].cpus, phm_manifest.bg_thread.cpus()));
}

} // namespace

int main() {
    test_reference_fixture();
    std::printf("rootfg runtime fixture test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
