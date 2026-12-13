// nexigen::core — compiled JSON definitions for the core vocabulary and
// settings types (change json-out-of-line-wave-4; ADR 0035).
//
// The public headers declare their ADL pairs with <nlohmann/json_fwd.hpp> and
// reach the JSON-free enum engine; the definitions live here so a consumer
// that does not serialise never compiles the parser. The enum helpers come
// from core/enum_traits.hpp; the headers themselves stay on
// core/enum_engine.hpp.
#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <string>
#include <string_view>

#include <nexigen/core/app_id.hpp>
#include <nexigen/core/concurrency_policy.hpp>
#include <nexigen/core/diagnostic_event.hpp>
#include <nexigen/core/diagnostic_kind.hpp>
#include <nexigen/core/diagnostic_source.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/core/settings_source.hpp>

namespace nexigen::core {

void to_json(nlohmann::json& j, const AppId& id) {
    j = id.to_string();
}

void from_json(const nlohmann::json& j, AppId& id) noexcept {
    if (!j.is_string()) {
        return;
    }
    const std::string text = j.get<std::string>();
    if (auto parsed = AppId::create(text); parsed) {
        id = *parsed;
    }
}

void from_json(const nlohmann::json& j, ConcurrencyPolicy& out) noexcept {
    mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const ConcurrencyPolicy policy) {
    mandate::enum_to_json(j, policy);
}

void to_json(nlohmann::json& j, const DiagnosticEvent& event) {
    j = nlohmann::json{
        {"source", std::string(to_string(event.source))},
        {"kind", std::string(to_string(event.kind))},
        {"error", std::string(to_string(event.error))},
    };
}

void from_json(const nlohmann::json& j, DiagnosticEvent& event) noexcept {
    if (!j.is_object()) {
        return;
    }
    if (const auto source_it = j.find("source"); source_it != j.end() && source_it->is_string()) {
        if (const auto* name = source_it->get_ptr<const nlohmann::json::string_t*>()) {
            DiagnosticSource parsed = event.source;
            if (from_string(*name, parsed)) {
                event.source = parsed;
            }
        }
    }
    if (const auto kind_it = j.find("kind"); kind_it != j.end() && kind_it->is_string()) {
        if (const auto* name = kind_it->get_ptr<const nlohmann::json::string_t*>()) {
            DiagnosticKind parsed = event.kind;
            if (from_string(*name, parsed)) {
                event.kind = parsed;
            }
        }
    }
    if (const auto error_it = j.find("error"); error_it != j.end() && error_it->is_string()) {
        if (const auto* name = error_it->get_ptr<const nlohmann::json::string_t*>()) {
            ErrorCode parsed = event.error;
            if (from_string(*name, parsed)) {
                event.error = parsed;
            }
        }
    }
}

void to_json(nlohmann::json& j, const DiagnosticKind kind) {
    mandate::enum_to_json(j, kind);
}

void from_json(const nlohmann::json& j, DiagnosticKind& out) noexcept {
    mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const DiagnosticSource source) {
    mandate::enum_to_json(j, source);
}

void from_json(const nlohmann::json& j, DiagnosticSource& out) noexcept {
    mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const SettingsDiagnostic& diag) {
    j = nlohmann::json{{"source", std::string(to_string(diag.source))},
                       {"field", diag.field},
                       {"message", diag.message}};
}

void from_json(const nlohmann::json& j, SettingsDiagnostic& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto src_it = j.find("source");
    if (src_it != j.end()) {
        const auto* const src = src_it->get_ptr<const nlohmann::json::string_t*>();
        if (src != nullptr) {
            static_cast<void>(from_string(std::string_view(*src), out.source));
        }
    }
    const auto field_it = j.find("field");
    if (field_it != j.end()) {
        const auto* const field = field_it->get_ptr<const nlohmann::json::string_t*>();
        if (field != nullptr) {
            out.field = *field;
        }
    }
    const auto msg_it = j.find("message");
    if (msg_it != j.end()) {
        const auto* const message = msg_it->get_ptr<const nlohmann::json::string_t*>();
        if (message != nullptr) {
            out.message = *message;
        }
    }
}

void to_json(nlohmann::json& j, const SettingsPath& path) {
    j = nlohmann::json{{"file", path.file}};
}

void from_json(const nlohmann::json& j, SettingsPath& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto it = j.find("file");
    if (it == j.end()) {
        return;
    }
    const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
    if (text != nullptr) {
        out.file = *text;
    }
}

void to_json(nlohmann::json& j, const SettingsSource src) {
    mandate::enum_to_json(j, src);
}

void from_json(const nlohmann::json& j, SettingsSource& out) noexcept {
    mandate::enum_from_json(j, out);
}

} // namespace nexigen::core
