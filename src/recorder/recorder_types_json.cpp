// nexigen::recorder — compiled JSON definitions for the recorder vocabulary.
//
// Declared in `recorder_types.hpp` with <nlohmann/json_fwd.hpp> (ADR 0034); the
// enum helpers come from core/enum_traits.hpp, while the header stays on
// core/enum_engine.hpp so a consumer that does not serialise never compiles the
// parser.
#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <nexigen/recorder/recorder_types.hpp>

namespace nexigen::recorder {

void to_json(nlohmann::json& j, RecorderFormat value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, RecorderFormat& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, TimeDomain value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, TimeDomain& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, RecordType value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, RecordType& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, GapReason value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, GapReason& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, VideoCodec value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, VideoCodec& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, BitstreamFormat value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, BitstreamFormat& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, VideoCrcMode value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, VideoCrcMode& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, DatasetKind value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, DatasetKind& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, RetentionPolicy value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, RetentionPolicy& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, ExportFormat value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, ExportFormat& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, VideoExportFormat value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, VideoExportFormat& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::recorder
