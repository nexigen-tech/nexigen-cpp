// nexigen::recorder — compiled JSON pair for the recorder state vocabulary.
#include <nexigen/recorder/recorder_state.hpp>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

namespace nexigen::recorder {

void to_json(nlohmann::json& j, const RecorderState value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, RecorderState& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::recorder
