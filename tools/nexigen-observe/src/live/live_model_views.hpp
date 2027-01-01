// nexigen::observe — private live-model JSON view definition seam.
#pragma once

#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace nexigen::observe {

nlohmann::json app_log_event_section(std::string_view app, std::string_view section,
                                     const std::string& base, const nlohmann::json& durable);

} // namespace nexigen::observe
