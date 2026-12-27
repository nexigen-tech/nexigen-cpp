// nexigen::exec — compiled JSON definitions for the vocabulary headers.
//
// Declared in the public headers with <nlohmann/json_fwd.hpp> (ADR 0032);
// the definitions live here so a consumer that does not serialise never
// compiles the parser. The enum helpers come from core/enum_traits.hpp;
// the headers themselves stay on core/enum_engine.hpp.
#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <nexigen/exec/instance/manifest_accessor.hpp>
#include <nexigen/exec/instance/instance_settings.hpp>
#include <nexigen/exec/process/process_lifecycle.hpp>
#include <nexigen/exec/process/process_state.hpp>
#include <nexigen/exec/process/process_type.hpp>
#include <nexigen/exec/process/terminated_by.hpp>
#include <nexigen/exec/suite/impact_on_app_suite_operability.hpp>
#include <nexigen/exec/suite/suite_state.hpp>

namespace nexigen::exec {

void to_json(nlohmann::json& j, const ManifestFormat value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, ManifestFormat& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::exec

namespace nexigen::exec {

void to_json(nlohmann::json& j, const SettingsDigest& digest) {
    j = nlohmann::json{{"path", digest.path}, {"sha256", digest.sha256}};
}

void from_json(const nlohmann::json& j, SettingsDigest& digest) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto path = j.find("path");
    if (path != j.end() && path->is_string()) {
        digest.path = path->get<std::string>();
    }
    const auto sha = j.find("sha256");
    if (sha != j.end() && sha->is_string()) {
        digest.sha256 = sha->get<std::string>();
    }
}

} // namespace nexigen::exec

namespace nexigen::exec {

void to_json(nlohmann::json& j, const ProcessLifecycleState value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, ProcessLifecycleState& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::exec

namespace nexigen::exec {

void to_json(nlohmann::json& j, ProcessState value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, ProcessState& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::exec

namespace nexigen::exec {

void to_json(nlohmann::json& j, ProcessType value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, ProcessType& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::exec

namespace nexigen::exec {

void to_json(nlohmann::json& j, TerminatedBy value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, TerminatedBy& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::exec

namespace nexigen::exec {

void to_json(nlohmann::json& j, ImpactOnAppSuiteOperability value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, ImpactOnAppSuiteOperability& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::exec

namespace nexigen::exec {

void to_json(nlohmann::json& j, SuiteState value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, SuiteState& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::exec
