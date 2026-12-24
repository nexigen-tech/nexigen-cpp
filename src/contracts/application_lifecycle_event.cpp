// nexigen::contracts — compiled diagnostics and JSON for ApplicationLifecycleEvent.
#include <nexigen/contracts/application_lifecycle_event.hpp>

#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/json_field.hpp>

namespace nexigen::contracts {

namespace {

[[nodiscard]] bool read_bounded_string(const nlohmann::json& j, const char* key,
                                       std::size_t capacity, std::string& out) noexcept {
    std::string text;
    if (!core::detail::read_optional_string(j, key, text)) {
        return false;
    }
    if (text.size() > capacity) {
        return false;
    }
    out = std::move(text);
    return true;
}

} // namespace

std::string ApplicationLifecycleEvent::to_string() const {
    return std::format(
        "ApplicationLifecycleEvent(app={}, app_id={}, pid={}, phase={}, sequence={}, mono_ns={}, "
        "detail={})",
        app_text(), app_id.to_string(), pid, nexigen::contracts::to_string(phase), sequence,
        mono_ns, detail_text());
}

void to_json(nlohmann::json& j, const ApplicationLifecycleEvent& event) {
    j = nlohmann::json{{"app", std::string(event.app_text())},
                       {"app_id", event.app_id},
                       {"pid", event.pid},
                       {"phase", event.phase},
                       {"sequence", event.sequence},
                       {"mono_ns", event.mono_ns},
                       {"detail", std::string(event.detail_text())}};
}

void from_json(const nlohmann::json& j, ApplicationLifecycleEvent& event) noexcept {
    if (!j.is_object()) {
        return;
    }
    ApplicationLifecycleEvent parsed = event;
    std::string app{parsed.app_text()};
    std::string detail{parsed.detail_text()};
    if (!read_bounded_string(j, "app", sizeof(parsed.app), app) ||
        !read_bounded_string(j, "detail", sizeof(parsed.detail), detail) ||
        !core::detail::read_optional_unsigned(j, "pid", parsed.pid) ||
        !core::detail::read_optional_unsigned(j, "sequence", parsed.sequence) ||
        !core::detail::read_optional_unsigned(j, "mono_ns", parsed.mono_ns)) {
        return;
    }
    if (const auto it = j.find("app_id"); it != j.end()) {
        if (!it->is_string()) {
            return;
        }
        const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
        if (text == nullptr) {
            return;
        }
        auto id = core::AppId::create(std::string_view(*text));
        if (!id) {
            return;
        }
        parsed.app_id = *id;
    }
    if (const auto it = j.find("phase"); it != j.end()) {
        if (!it->is_string()) {
            return;
        }
        const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
        if (text == nullptr) {
            return;
        }
        ApplicationPhase phase = parsed.phase;
        if (!from_string(std::string_view(*text), phase)) {
            return;
        }
        parsed.phase = phase;
    }
    parsed.set_app(app);
    parsed.set_detail(detail);
    event = parsed;
}

} // namespace nexigen::contracts
