// nexigen::app — supervision settings serialization and loader (change
// add-supervised-application-runtime; spec app/settings).
//
// Cold path only: this unit runs once before workers start, so std::string and
// nlohmann::json are allowed here and never reach a tick, producer, or worker.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <nexigen/app/supervision_settings.hpp>

#include <nexigen/core/settings_io.hpp>

#include <cstdint>
#include <limits>
#include <string>
#include <utility>

namespace nexigen::app {

std::string SupervisionSettings::Claim::to_string() const {
    return "Claim(channel=\"" + channel + "\", event=\"" + event +
           "\", interval_ms=" + std::to_string(interval.count()) + ")";
}

std::string SupervisionSettings::to_string() const {
    std::string out = "SupervisionSettings(checkpoint_service=\"" + checkpoint_service +
                      "\", health_service=\"" + health_service + "\", claim=" + claim.to_string() +
                      ", function_group=\"" + function_group + "\", trigger_service=\"" +
                      trigger_service + "\", loaded=" + std::string(loaded ? "true" : "false") +
                      ", diagnostics=[";
    for (std::size_t i = 0; i < diagnostics.size(); ++i) {
        if (i != 0) {
            out += "; ";
        }
        out += diagnostics[i].to_string();
    }
    out += "])";
    return out;
}

void to_json(nlohmann::json& j, const SupervisionSettings::Claim& claim) {
    j = nlohmann::json{{"channel", claim.channel},
                       {"event", claim.event},
                       {"interval_ms", claim.interval.count()}};
}

void to_json(nlohmann::json& j, const SupervisionSettings& settings) {
    nlohmann::json claim_json;
    to_json(claim_json, settings.claim);
    nlohmann::json diagnostics = nlohmann::json::array();
    for (const core::SettingsDiagnostic& diagnostic : settings.diagnostics) {
        nlohmann::json entry;
        to_json(entry, diagnostic);
        diagnostics.push_back(std::move(entry));
    }
    j = nlohmann::json{{"checkpoint_service", settings.checkpoint_service},
                       {"health_service", settings.health_service},
                       {"claim", std::move(claim_json)},
                       {"function_group", settings.function_group},
                       {"trigger_service", settings.trigger_service},
                       {"loaded", settings.loaded},
                       {"diagnostics", std::move(diagnostics)}};
}

namespace {

/// @brief Read one optional string field, recording a finding on a wrong type.
///
/// @param document JSON object to probe.
/// @param key Field name.
/// @param source Merge layer attributed to a finding.
/// @param diagnostics Vector receiving a finding on rejection.
/// @param target Destination, untouched for an absent key or a wrong type.
void read_override(const nlohmann::json& document, const char* key, core::SettingsSource source,
                   std::vector<core::SettingsDiagnostic>& diagnostics, std::string& target) {
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
    if (text == nullptr) {
        core::settings_io::add_diagnostic(diagnostics, source, key, "expected a string");
        return;
    }
    target = std::string(*text);
}

/// @brief Read the optional claim object best-effort.
///
/// @param document JSON object to probe.
/// @param source Merge layer attributed to a finding.
/// @param out Destination carrying the claim and diagnostics.
void read_claim(const nlohmann::json& document, core::SettingsSource source,
                SupervisionSettings& out) {
    const auto it = document.find("claim");
    if (it == document.end()) {
        return;
    }
    if (!it->is_object()) {
        core::settings_io::add_diagnostic(out.diagnostics, source, "claim",
                                          "expected a JSON object");
        return;
    }
    read_override(*it, "channel", source, out.diagnostics, out.claim.channel);
    read_override(*it, "event", source, out.diagnostics, out.claim.event);
    std::uint64_t interval = static_cast<std::uint64_t>(out.claim.interval.count());
    const std::size_t before = out.diagnostics.size();
    core::settings_io::read_uint(
        *it, "interval_ms", static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()),
        interval, out.diagnostics, source);
    if (out.diagnostics.size() == before) {
        out.claim.interval = std::chrono::milliseconds{static_cast<std::int64_t>(interval)};
    }
}

/// @brief Merge one parsed settings document into the aggregate.
///
/// @param document Parsed JSON document.
/// @param source Merge layer attributed to every finding.
/// @param out Destination carrying the merged fields and diagnostics.
void merge_document(const nlohmann::json& document, core::SettingsSource source,
                    SupervisionSettings& out) {
    if (!document.is_object()) {
        core::settings_io::add_diagnostic(out.diagnostics, source, "",
                                          "document is not a JSON object");
        return;
    }
    read_override(document, "checkpoint_service", source, out.diagnostics, out.checkpoint_service);
    read_override(document, "health_service", source, out.diagnostics, out.health_service);
    read_claim(document, source, out);
    read_override(document, "function_group", source, out.diagnostics, out.function_group);
    read_override(document, "trigger_service", source, out.diagnostics, out.trigger_service);
}

/// @brief Supervision has no environment overlay; keep the shared loader shape.
///
/// @param out Settings, deliberately untouched.
void apply_environment(SupervisionSettings& out) noexcept {
    static_cast<void>(out);
}

} // namespace

core::Status load_supervision_settings(const core::SettingsPath& path,
                                       SupervisionSettings& out) noexcept {
    return core::settings_io::load_settings_document(path, out, &merge_document,
                                                     &apply_environment);
}

} // namespace nexigen::app
