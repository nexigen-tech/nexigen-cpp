// nexigen::com — compiled E2E configuration diagnostics and JSON pair (change
// com-compiled-units, task 3.3). Cold path only; the header declares the
// surface.
#include <nexigen/com/e2e/e2e_config.hpp>

#include <format>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/core/json_field.hpp>

namespace nexigen::com {

std::string E2eConfig::to_string() const {
    return std::format("E2eConfig(profile={}, data_id={}, max_delta_counter={})",
                       nexigen::com::to_string(profile), data_id, max_delta_counter);
}

std::string to_string(const E2eConfig& config) {
    return config.to_string();
}

void to_json(nlohmann::json& j, const E2eConfig& config) {
    j = nlohmann::json{{"profile", nexigen::com::to_string(config.profile)},
                       {"data_id", config.data_id},
                       {"max_delta_counter", config.max_delta_counter}};
}

void from_json(const nlohmann::json& j, E2eConfig& config) noexcept {
    if (!j.is_object()) {
        return;
    }
    std::string name;
    if (core::json_field::read_string(j, "profile", name)) {
        static_cast<void>(nexigen::com::from_string(name, config.profile));
    }
    core::json_field::read_unsigned(j, "data_id", config.data_id);
    core::json_field::read_unsigned(j, "max_delta_counter", config.max_delta_counter);
}

bool valid_e2e_config(const E2eConfig& config) noexcept {
    if (config.max_delta_counter == 0U) {
        return false;
    }
    return config.profile == E2eProfile::None || config.data_id != 0U;
}

} // namespace nexigen::com
