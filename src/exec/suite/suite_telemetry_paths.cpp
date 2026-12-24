// nexigen::exec — suite telemetry profile path helpers (manifest layer).
#include <nexigen/exec/detail/suite_telemetry_profile.hpp>

#include <string>
#include <string_view>

#include <nexigen/exec/suite/suite_manifest.hpp>

namespace nexigen::exec::detail {

std::string suite_telemetry_profile_dir(const SuiteManifest& manifest) {
    return manifest.artifacts_path + "/" + manifest.suite_id + "/telemetry";
}

std::string suite_recorder_session_root(const SuiteManifest& manifest) {
    if (!manifest.recorder.session_root.empty()) {
        return manifest.recorder.session_root;
    }
    return manifest.artifacts_path + "/" + manifest.suite_id + "/sessions";
}

std::string_view suite_recorder_time_base_segment(const SuiteManifest& manifest) {
    if (!manifest.recorder.time_base_segment.empty()) {
        return manifest.recorder.time_base_segment;
    }
    if (!manifest.time_base_process.empty()) {
        return manifest.time_base_segment;
    }
    return {};
}

} // namespace nexigen::exec::detail
