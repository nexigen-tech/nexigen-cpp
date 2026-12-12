// nexigen::core — compiled ErrorCode JSON definitions (change
// json-out-of-line-core, spec core/json-declarations).
//
// `result.hpp` declares this pair with <nlohmann/json_fwd.hpp>; the bodies live
// here so a consumer of the umbrella header does not parse the JSON parser.
// `enum_traits.hpp` supplies the mandate glue and the parser.
#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/result.hpp>

namespace nexigen::core {

void to_json(nlohmann::json& j, const ErrorCode code) {
    mandate::enum_to_json(j, code);
}

void from_json(const nlohmann::json& j, ErrorCode& out) noexcept {
    mandate::enum_from_json(j, out);
}

} // namespace nexigen::core
