// nexigen::canopen — compiled JSON definitions for the vocabulary headers.
//
// Declared in the public headers with <nlohmann/json_fwd.hpp> (ADR 0032);
// the definitions live here so a consumer that does not serialise never
// compiles the parser. The enum helpers come from core/enum_traits.hpp;
// the headers themselves stay on core/enum_engine.hpp.
#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <nexigen/canopen/co_service.hpp>
#include <nexigen/canopen/decode/co_decoded.hpp>
#include <nexigen/canopen/eds_access.hpp>
#include <nexigen/canopen/eds_data_kind.hpp>
#include <nexigen/canopen/eds_object_type.hpp>
#include <nexigen/canopen/nmt_command.hpp>
#include <nexigen/canopen/nmt_state.hpp>
#include <nexigen/canopen/observability/can_open_error_domain.hpp>
#include <nexigen/canopen/observability/can_open_runtime_state.hpp>
#include <nexigen/canopen/pdo_decode_result.hpp>
#include <nexigen/canopen/sdo_event_kind.hpp>

namespace nexigen::canopen {

void to_json(nlohmann::json& j, const CoService value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, CoService& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::canopen

namespace nexigen::canopen::decode {

void to_json(nlohmann::json& j, const CoDecodeStatus value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, CoDecodeStatus& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, const NodeColourMode value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, NodeColourMode& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::canopen::decode

namespace nexigen::canopen {

void to_json(nlohmann::json& j, const EdsAccess value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, EdsAccess& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::canopen

namespace nexigen::canopen {

void to_json(nlohmann::json& j, const EdsDataKind value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, EdsDataKind& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::canopen

namespace nexigen::canopen {

void to_json(nlohmann::json& j, const EdsObjectType value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, EdsObjectType& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::canopen

namespace nexigen::canopen {

void to_json(nlohmann::json& j, const NmtCommand value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, NmtCommand& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::canopen

namespace nexigen::canopen {

void to_json(nlohmann::json& j, const NmtState value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, NmtState& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::canopen

namespace nexigen::canopen::observability {

void to_json(nlohmann::json& j, const CanOpenErrorDomain value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, CanOpenErrorDomain& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::canopen::observability

namespace nexigen::canopen::observability {

void to_json(nlohmann::json& j, const CanOpenRuntimeState value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, CanOpenRuntimeState& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::canopen::observability

namespace nexigen::canopen {

void to_json(nlohmann::json& j, const PdoDecodeStatus value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, PdoDecodeStatus& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::canopen

namespace nexigen::canopen {

void to_json(nlohmann::json& j, const SdoEventKind value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, SdoEventKind& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::canopen
