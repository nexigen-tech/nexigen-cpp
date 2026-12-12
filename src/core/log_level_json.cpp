// nexigen::core — compiled LogLevel JSON definitions (change
// json-out-of-line-core, spec core/json-declarations).
//
// `log_level.hpp` declares this pair with <nlohmann/json_fwd.hpp>; the bodies
// live here so a consumer of the level vocabulary does not parse the JSON
// parser. `enum_traits.hpp` supplies the mandate glue and the parser.
#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/log_level.hpp>

namespace nexigen::core {

void to_json(nlohmann::json& j, const LogLevel level) {
    mandate::enum_to_json(j, level);
}

void from_json(const nlohmann::json& j, LogLevel& out) noexcept {
    mandate::enum_from_json(j, out);
}

} // namespace nexigen::core
