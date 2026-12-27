// nexigen::app — supervision settings serialization, builders and loader
// (change add-supervised-application-runtime; spec app/settings; ADR 0121).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <nexigen/app/supervision_settings.hpp>

#include <nexigen/contracts/sm_group_status.hpp>
#include <nexigen/core/settings_io.hpp>

#include "generated/json_schema_validation.hpp"

#include <chrono>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace nexigen::app {

namespace {
std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}
} // namespace

SupervisionSettings::Claim::Builder::Builder(const Claim& seed) noexcept
    : channel_(seed.channel_), event_(seed.event_), interval_(seed.interval_) {}

SupervisionSettings::Claim::Builder&
SupervisionSettings::Claim::Builder::set_channel(std::string value) noexcept {
    channel_ = std::move(value);
    return *this;
}
SupervisionSettings::Claim::Builder&
SupervisionSettings::Claim::Builder::set_event(std::string value) noexcept {
    event_ = std::move(value);
    return *this;
}
SupervisionSettings::Claim::Builder&
SupervisionSettings::Claim::Builder::set_interval(std::chrono::milliseconds value) noexcept {
    interval_ = value;
    return *this;
}
core::Result<SupervisionSettings::Claim>
SupervisionSettings::Claim::Builder::build(std::string_view* failure_field) const noexcept {
    static_cast<void>(failure_field);
    Claim out;
    out.channel_ = channel_;
    out.event_ = event_;
    out.interval_ = interval_;
    return out;
}

namespace detail {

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

} // namespace detail

core::Result<SupervisionSettings::Claim>
SupervisionSettings::Claim::from_json(const nlohmann::json& j,
                                      std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    std::string channel;
    if (!detail::read_supervision_string(j, "channel", channel)) {
        if (failure_field != nullptr) {
            *failure_field = "channel";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    builder.set_channel(std::move(channel));
    std::string event;
    if (!detail::read_supervision_string(j, "event", event)) {
        if (failure_field != nullptr) {
            *failure_field = "event";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    builder.set_event(std::move(event));
    std::chrono::milliseconds interval{1000};
    if (!detail::read_claim_interval(j, interval)) {
        if (failure_field != nullptr) {
            *failure_field = "interval_ms";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    builder.set_interval(interval);
    return builder.build(failure_field);
}

std::string SupervisionSettings::Claim::to_string() const {
    return "Claim(channel=\"" + channel_ + "\", event=\"" + event_ +
           "\", interval_ms=" + std::to_string(interval_.count()) + ")";
}

SupervisionSettings::Builder::Builder(const SupervisionSettings& seed) noexcept
    : checkpoint_service_(seed.checkpoint_service_), health_service_(seed.health_service_),
      claim_(seed.claim_), function_group_(seed.function_group_),
      trigger_service_(seed.trigger_service_), loaded_(seed.loaded_),
      diagnostics_(seed.diagnostics_) {}

SupervisionSettings::Builder&
SupervisionSettings::Builder::set_checkpoint_service(std::string value) noexcept {
    checkpoint_service_ = std::move(value);
    return *this;
}
SupervisionSettings::Builder&
SupervisionSettings::Builder::set_health_service(std::string value) noexcept {
    health_service_ = std::move(value);
    return *this;
}
SupervisionSettings::Builder& SupervisionSettings::Builder::set_claim(Claim value) noexcept {
    claim_ = std::move(value);
    return *this;
}
SupervisionSettings::Builder&
SupervisionSettings::Builder::set_function_group(std::string value) noexcept {
    function_group_ = std::move(value);
    return *this;
}
SupervisionSettings::Builder&
SupervisionSettings::Builder::set_trigger_service(std::string value) noexcept {
    trigger_service_ = std::move(value);
    return *this;
}
SupervisionSettings::Builder& SupervisionSettings::Builder::set_loaded(bool value) noexcept {
    loaded_ = value;
    return *this;
}
SupervisionSettings::Builder& SupervisionSettings::Builder::set_diagnostics(
    std::vector<core::SettingsDiagnostic> value) noexcept {
    diagnostics_ = std::move(value);
    return *this;
}
core::Result<SupervisionSettings>
SupervisionSettings::Builder::build(std::string_view* failure_field) const noexcept {
    static_cast<void>(failure_field);
    SupervisionSettings out;
    out.checkpoint_service_ = checkpoint_service_;
    out.health_service_ = health_service_;
    out.claim_ = claim_;
    out.function_group_ = function_group_;
    out.trigger_service_ = trigger_service_;
    out.loaded_ = loaded_;
    out.diagnostics_ = diagnostics_;
    return out;
}

core::Result<SupervisionSettings>
SupervisionSettings::from_json(const nlohmann::json& j, std::string_view* failure_field) noexcept {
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
    Builder builder;
    std::string checkpoint_service;
    std::string health_service;
    std::string function_group;
    std::string trigger_service;
    if (!detail::read_supervision_string(j, "checkpoint_service", checkpoint_service) ||
        !detail::read_supervision_string(j, "health_service", health_service) ||
        !detail::read_supervision_string(j, "function_group", function_group) ||
        !detail::read_supervision_string(j, "trigger_service", trigger_service)) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    builder.set_checkpoint_service(std::move(checkpoint_service))
        .set_health_service(std::move(health_service))
        .set_function_group(std::move(function_group))
        .set_trigger_service(std::move(trigger_service));
    Claim claim;
    if (const auto claim_it = j.find("claim"); claim_it != j.end()) {
        auto parsed_claim = Claim::from_json(*claim_it, failure_field);
        if (!parsed_claim) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        claim = std::move(*parsed_claim);
    }
    builder.set_claim(std::move(claim));
    bool loaded = false;
    if (const auto it = j.find("loaded"); it != j.end()) {
        if (!it->is_boolean()) {
            if (failure_field != nullptr) {
                *failure_field = "loaded";
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        loaded = it->get<bool>();
    }
    builder.set_loaded(loaded);
    return builder.build(failure_field);
}

std::string SupervisionSettings::to_string() const {
    std::string out = "SupervisionSettings(checkpoint_service=\"" + checkpoint_service_ +
                      "\", health_service=\"" + health_service_ +
                      "\", claim=" + claim_.to_string() + ", function_group=\"" + function_group_ +
                      "\", trigger_service=\"" + trigger_service_ +
                      "\", loaded=" + std::string(loaded_ ? "true" : "false") + ", diagnostics=[";
    for (std::size_t i = 0; i < diagnostics_.size(); ++i) {
        if (i != 0) {
            out += "; ";
        }
        out += diagnostics_[i].to_string();
    }
    out += "])";
    return out;
}

void to_json(nlohmann::json& j, const SupervisionSettings::Claim& claim) {
    j = nlohmann::json{{"channel", claim.channel()},
                       {"event", claim.event()},
                       {"interval_ms", claim.interval().count()}};
}

void to_json(nlohmann::json& j, const SupervisionSettings& settings) {
    nlohmann::json claim_json;
    to_json(claim_json, settings.claim());
    nlohmann::json diagnostics = nlohmann::json::array();
    for (const core::SettingsDiagnostic& diagnostic : settings.diagnostics()) {
        nlohmann::json entry;
        to_json(entry, diagnostic);
        diagnostics.push_back(std::move(entry));
    }
    j = nlohmann::json{{"checkpoint_service", settings.checkpoint_service()},
                       {"health_service", settings.health_service()},
                       {"claim", std::move(claim_json)},
                       {"function_group", settings.function_group()},
                       {"trigger_service", settings.trigger_service()},
                       {"loaded", settings.loaded()},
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
    if (!settings.diagnostics().empty()) {
        const std::string& field = settings.diagnostics().front().field;
        return reject(field.empty() ? std::string_view{"supervision"} : std::string_view{field});
    }
    if (settings.claim().interval() < std::chrono::milliseconds{0}) {
        return reject("claim.interval");
    }
    if (settings.function_group().size() > nexigen::contracts::kSmStatusNameBytes) {
        return reject("function_group");
    }
    ValidatedSupervisionSettings out;
    out.checkpoint_service_ = settings.checkpoint_service();
    out.health_service_ = settings.health_service();
    out.claim_ = settings.claim();
    out.function_group_ = settings.function_group();
    out.trigger_service_ = settings.trigger_service();
    out.loaded_ = settings.loaded();
    return out;
}

core::Status load_validated_supervision_settings(const core::SettingsPath& path,
                                                 ValidatedSupervisionSettings& out) noexcept {
    SupervisionSettings raw;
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
    auto built = SupervisionSettings::Builder{}
                     .set_checkpoint_service(checkpoint_service_)
                     .set_health_service(health_service_)
                     .set_claim(claim_)
                     .set_function_group(function_group_)
                     .set_trigger_service(trigger_service_)
                     .set_loaded(loaded_)
                     .build();
    if (!built) {
        return std::unexpected(built.error());
    }
    return make_validated_supervision_settings(*built, failure_field);
}

core::Result<ValidatedSupervisionSettings>
ValidatedSupervisionSettings::from_json(const nlohmann::json& j,
                                        std::string_view* failure_field) noexcept {
    auto parsed = SupervisionSettings::from_json(j, failure_field);
    if (!parsed) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return make_validated_supervision_settings(*parsed, failure_field);
}

namespace {

struct SupervisionStaging {
    std::string checkpoint_service{};
    std::string health_service{};
    std::string channel{};
    std::string event{};
    std::chrono::milliseconds interval{1000};
    std::string function_group{};
    std::string trigger_service{};
    bool loaded{false};
    std::vector<core::SettingsDiagnostic> diagnostics{};

    [[nodiscard]] SupervisionSettings commit() const {
        SupervisionSettings::Claim::Builder claim_builder;
        claim_builder.set_channel(channel).set_event(event).set_interval(interval);
        auto claim = claim_builder.build();
        SupervisionSettings::Builder builder;
        builder.set_checkpoint_service(checkpoint_service)
            .set_health_service(health_service)
            .set_claim(claim ? *claim : SupervisionSettings::Claim{})
            .set_function_group(function_group)
            .set_trigger_service(trigger_service)
            .set_loaded(loaded)
            .set_diagnostics(diagnostics);
        auto built = builder.build();
        return built ? *built : SupervisionSettings{};
    }
};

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

void read_claim(const nlohmann::json& document, core::SettingsSource source,
                SupervisionStaging& out) {
    const auto it = document.find("claim");
    if (it == document.end()) {
        return;
    }
    if (!it->is_object()) {
        core::settings_io::add_diagnostic(out.diagnostics, source, "claim",
                                          "expected a JSON object");
        return;
    }
    read_override(*it, "channel", source, out.diagnostics, out.channel);
    read_override(*it, "event", source, out.diagnostics, out.event);
    std::uint64_t interval = static_cast<std::uint64_t>(out.interval.count());
    const std::size_t before = out.diagnostics.size();
    core::settings_io::read_uint(
        *it, "interval_ms", static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()),
        interval, out.diagnostics, source);
    if (out.diagnostics.size() == before) {
        out.interval = std::chrono::milliseconds{static_cast<std::int64_t>(interval)};
    }
}

void merge_document(const nlohmann::json& document, core::SettingsSource source,
                    SupervisionStaging& out) {
    if (!document.is_object()) {
        core::settings_io::add_diagnostic(out.diagnostics, source, "",
                                          "document is not a JSON object");
        return;
    }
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

void apply_environment(SupervisionStaging& out) noexcept {
    static_cast<void>(out);
}

} // namespace

core::Status load_supervision_settings(const core::SettingsPath& path,
                                       SupervisionSettings& out) noexcept {
    SupervisionStaging staging;
    const core::Status status = core::settings_io::load_settings_document(
        path, staging, &merge_document, &apply_environment);
    out = staging.commit();
    return status;
}

} // namespace nexigen::app
