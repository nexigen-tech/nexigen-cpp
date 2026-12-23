// nexigen::sm — cold-path JSON support for ApplicationStateReporter.
#include <nexigen/sm/application_state_reporter.hpp>

#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace nexigen::sm {

void to_json(nlohmann::json& j, const ApplicationStateReporter& reporter) {
    j = nlohmann::json{{"app_name", reporter.app_name_},
                       {"last_state", std::string(contracts::to_string(reporter.last_state_))}};
}

void from_json(const nlohmann::json& j, ApplicationStateReporter& reporter) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto name_it = j.find("app_name");
    const auto state_it = j.find("last_state");
    if (name_it == j.end() || state_it == j.end()) {
        return;
    }
    const auto* const name = name_it->get_ptr<const nlohmann::json::string_t*>();
    const auto* const state_text = state_it->get_ptr<const nlohmann::json::string_t*>();
    if (name == nullptr || state_text == nullptr) {
        return;
    }
    contracts::AppState states{};
    if (!contracts::from_string(std::string_view(*state_text), states)) {
        return;
    }
    reporter.app_name_ = std::string(*name);
    reporter.last_state_ = states;
}

} // namespace nexigen::sm
