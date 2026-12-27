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

#include <nexigen/contracts/sm_group_status.hpp>
#include <nexigen/core/settings_io.hpp>

#include "generated/json_schema_validation.hpp"

#include <cstdint>
#include <limits>
#include <string>
#include <utility>

namespace nexigen::app {

namespace {
std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}
} // namespace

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

std::string ValidatedSupervisionSettings::to_string() const {
    return "SupervisionSettings(checkpoint_service=\"" + checkpoint_service_ +
           "\", health_service=\"" + health_service_ + "\", claim=" + claim_.to_string() +
           ", function_group=\"" + function_group_ + "\", trigger_service=\"" + trigger_service_ +
           "\", loaded=" + std::string(loaded_ ? "true" : "false") + ", diagnostics=[])";
}

void to_json(nlohmann::json& j, const ValidatedSupervisionSettings& settings) {
    nlohmann::json claim_json;
    to_json(claim_json, settings.claim());
    j = nlohmann::json{{"checkpoint_service", settings.checkpoint_service()},
                       {"health_service", settings.health_service()},
                       {"claim", std::move(claim_json)},
                       {"function_group", settings.function_group()},
                       {"trigger_service", settings.trigger_service()},
                       {"loaded", settings.loaded()},
                       {"diagnostics", nlohmann::json::array()}};
}

core::Result<ValidatedSupervisionSettings>
make_validated_supervision_settings(const SupervisionSettings& settings,
                                    std::string_view* failure_field) noexcept {
    const auto reject = [failure_field](std::string_view field) noexcept {
        if (failure_field != nullptr) {
            *failure_field = field;
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    };
    if (!settings.diagnostics.empty()) {
        const std::string& field = settings.diagnostics.front().field;
        return reject(field.empty() ? std::string_view{"supervision"} : std::string_view{field});
    }
    if (settings.claim.interval < std::chrono::milliseconds{0}) {
        return reject("claim.interval");
    }
    if (settings.function_group.size() > nexigen::contracts::kSmStatusNameBytes) {
        return reject("function_group");
    }
    ValidatedSupervisionSettings out;
    out.checkpoint_service_ = settings.checkpoint_service;
    out.health_service_ = settings.health_service;
    out.claim_ = settings.claim;
    out.function_group_ = settings.function_group;
    out.trigger_service_ = settings.trigger_service;
    out.loaded_ = settings.loaded;
    return out;
}

core::Status load_validated_supervision_settings(const core::SettingsPath& path,
                                                 ValidatedSupervisionSettings& out) noexcept {
    SupervisionSettings raw{};
    const core::Status loaded = load_supervision_settings(path, raw);
    if (!loaded) {
        return loaded;
    }
    std::string_view failure_field{};
    auto validated = make_validated_supervision_settings(raw, &failure_field);
    if (!validated) {
        return std::unexpected(validated.error());
    }
    out = std::move(*validated);
    return {};
}

namespace detail {

/// @brief Read an optional string field into a staged target.
///
/// @param j JSON object to probe.
/// @param key Field name.
/// @param target Destination, untouched for an absent key.
/// @return `true` when absent or a string was stored; `false` for a wrong type.
[[nodiscard]] bool read_supervision_string(const nlohmann::json& j, const char* key,
                                           std::string& target) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
    if (text == nullptr) {
        return false;
    }
    target = std::string(*text);
    return true;
}

/// @brief Read an optional `interval_ms` field into a staged target.
///
/// @param j JSON object to probe.
/// @param target Destination, untouched for an absent key.
/// @return `true` when absent or a non-negative integer was stored; `false`
///         for a wrong type or a value outside the `std::int64_t` range.
[[nodiscard]] bool read_claim_interval(const nlohmann::json& j,
                                       std::chrono::milliseconds& target) noexcept {
    const auto it = j.find("interval_ms");
    if (it == j.end()) {
        return true;
    }
    std::int64_t value = 0;
    if (const auto* const signed_value = it->get_ptr<const nlohmann::json::number_integer_t*>();
        signed_value != nullptr) {
        if (*signed_value < 0) {
            return false;
        }
        value = *signed_value;
    } else if (const auto* const unsigned_value =
                   it->get_ptr<const nlohmann::json::number_unsigned_t*>();
               unsigned_value != nullptr) {
        if (*unsigned_value >
            static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return false;
        }
        value = static_cast<std::int64_t>(*unsigned_value);
    } else {
        return false;
    }
    target = std::chrono::milliseconds{value};
    return true;
}

/// @brief Read a claim object into a staged target.
///
/// @param j JSON value to probe.
/// @param claim Destination, untouched unless every present field is valid.
/// @return `true` when absent or valid; `false` for a non-object or a mistyped
///         field.
[[nodiscard]] bool read_claim(const nlohmann::json& j, SupervisionSettings::Claim& claim) noexcept {
    const auto it = j.find("claim");
    if (it == j.end()) {
        return true;
    }
    if (!it->is_object()) {
        return false;
    }
    SupervisionSettings::Claim parsed = claim;
    if (!read_supervision_string(*it, "channel", parsed.channel) ||
        !read_supervision_string(*it, "event", parsed.event) ||
        !read_claim_interval(*it, parsed.interval)) {
        return false;
    }
    claim = std::move(parsed);
    return true;
}

} // namespace detail

ValidatedSupervisionSettings::Builder&
ValidatedSupervisionSettings::Builder::set_checkpoint_service(std::string value) noexcept {
    checkpoint_service_ = std::move(value);
    return *this;
}

ValidatedSupervisionSettings::Builder&
ValidatedSupervisionSettings::Builder::set_health_service(std::string value) noexcept {
    health_service_ = std::move(value);
    return *this;
}

ValidatedSupervisionSettings::Builder&
ValidatedSupervisionSettings::Builder::set_claim(SupervisionSettings::Claim value) noexcept {
    claim_ = std::move(value);
    return *this;
}

ValidatedSupervisionSettings::Builder&
ValidatedSupervisionSettings::Builder::set_function_group(std::string value) noexcept {
    function_group_ = std::move(value);
    return *this;
}

ValidatedSupervisionSettings::Builder&
ValidatedSupervisionSettings::Builder::set_trigger_service(std::string value) noexcept {
    trigger_service_ = std::move(value);
    return *this;
}

ValidatedSupervisionSettings::Builder&
ValidatedSupervisionSettings::Builder::set_loaded(bool value) noexcept {
    loaded_ = value;
    return *this;
}

core::Result<ValidatedSupervisionSettings>
ValidatedSupervisionSettings::Builder::build(std::string_view* failure_field) const noexcept {
    SupervisionSettings raw{};
    raw.checkpoint_service = checkpoint_service_;
    raw.health_service = health_service_;
    raw.claim = claim_;
    raw.function_group = function_group_;
    raw.trigger_service = trigger_service_;
    raw.loaded = loaded_;
    return make_validated_supervision_settings(raw, failure_field);
}

core::Result<ValidatedSupervisionSettings>
ValidatedSupervisionSettings::from_json(const nlohmann::json& j,
                                        std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_supervision_config_partial(j, failure)) {
        if (failure_field != nullptr) {
            static_cast<void>(failure.keyword);
            *failure_field = stable_failure_path(failure.path);
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    SupervisionSettings raw{};
    static_cast<void>(
        detail::read_supervision_string(j, "checkpoint_service", raw.checkpoint_service));
    static_cast<void>(detail::read_supervision_string(j, "health_service", raw.health_service));
    static_cast<void>(detail::read_claim(j, raw.claim));
    static_cast<void>(detail::read_supervision_string(j, "function_group", raw.function_group));
    static_cast<void>(detail::read_supervision_string(j, "trigger_service", raw.trigger_service));
    if (const auto it = j.find("loaded"); it != j.end() && it->is_boolean()) {
        raw.loaded = it->get<bool>();
    }
    return make_validated_supervision_settings(raw, failure_field);
}

void from_json(const nlohmann::json& j, SupervisionSettings& settings) noexcept {
    if (!j.is_object()) {
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_supervision_config_partial(j, failure)) {
        return;
    }
    SupervisionSettings parsed = settings;
    if (!detail::read_supervision_string(j, "checkpoint_service", parsed.checkpoint_service) ||
        !detail::read_supervision_string(j, "health_service", parsed.health_service) ||
        !detail::read_claim(j, parsed.claim) ||
        !detail::read_supervision_string(j, "function_group", parsed.function_group) ||
        !detail::read_supervision_string(j, "trigger_service", parsed.trigger_service)) {
        return;
    }
    settings = std::move(parsed);
}

void from_json(const nlohmann::json& j, SupervisionSettings::Claim& claim) noexcept {
    if (!j.is_object()) {
        return;
    }
    SupervisionSettings::Claim parsed = claim;
    if (!detail::read_supervision_string(j, "channel", parsed.channel) ||
        !detail::read_supervision_string(j, "event", parsed.event) ||
        !detail::read_claim_interval(j, parsed.interval)) {
        return;
    }
    claim = std::move(parsed);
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
    // Validate the raw document against the partial profile before projection;
    // the legacy best-effort merge preserves per-field diagnostics.
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok =
        generated_json_schema::validate_supervision_config_partial(document, failure);
    read_override(document, "checkpoint_service", source, out.diagnostics, out.checkpoint_service);
    read_override(document, "health_service", source, out.diagnostics, out.health_service);
    read_claim(document, source, out);
    read_override(document, "function_group", source, out.diagnostics, out.function_group);
    read_override(document, "trigger_service", source, out.diagnostics, out.trigger_service);
    if (!schema_ok) {
        const std::string field(failure.path);
        const std::string message = std::string("schema: ") + failure.keyword;
        bool duplicate = false;
        for (const core::SettingsDiagnostic& diag : out.diagnostics) {
            if (diag.source == source && diag.field == field) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            core::settings_io::add_diagnostic(out.diagnostics, source, field, message);
        }
    }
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
