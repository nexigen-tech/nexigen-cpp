// nexigen::runtime — compiled settings-io helpers for a `ThreadSpec` (change
// split-core-runtime). The header declares the three operations; the JSON and
// settings-io bodies are parsed once here instead of by the `chrono` settings
// unit.
#include <nexigen/runtime/thread_spec_settings_json.hpp>

#include <cstdint>
#include <limits>
#include <vector>

#include <nexigen/core/settings_io.hpp>
#include <nexigen/core/settings_source.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

namespace nexigen::runtime::settings_io {

void read_core_mask_into(const nlohmann::json& document, const char* key,
                         core::SettingsSource source,
                         std::vector<core::SettingsDiagnostic>& diagnostics, ThreadSpec& spec) {
    std::uint64_t core_mask = 0;
    core::settings_io::read_uint(document, key, std::numeric_limits<std::uint64_t>::max(),
                                 core_mask, diagnostics, source);
    if (document.contains(key)) {
        spec.set_cpus(CpuSet::from_core_mask(core_mask));
    }
}

void read_worker_spec(const nlohmann::json& document, const char* key, core::SettingsSource source,
                      std::vector<core::SettingsDiagnostic>& diagnostics, ThreadSpec& spec) {
    const auto worker = document.find(key);
    if (worker == document.end()) {
        return;
    }
    ThreadSpec parsed = spec;
    if (parse_thread_spec_json(*worker, parsed)) {
        spec = parsed;
    } else {
        core::settings_io::add_diagnostic(diagnostics, source, key,
                                          "expected valid name/cpus/policy/priority/mode fields");
    }
}

void read_env_core_mask(const char* env_name, const char* field,
                        std::vector<core::SettingsDiagnostic>& diagnostics, ThreadSpec& spec) {
    std::uint64_t parsed = 0;
    if (core::settings_io::parse_u64(core::settings_io::env_value(env_name), parsed)) {
        spec.set_cpus(CpuSet::from_core_mask(parsed));
    } else {
        core::settings_io::add_diagnostic(diagnostics, core::SettingsSource::Environment, field,
                                          "expected a non-negative integer mask");
    }
}

} // namespace nexigen::runtime::settings_io
