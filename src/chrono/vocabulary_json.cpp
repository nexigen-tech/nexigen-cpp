// nexigen::chrono — compiled JSON definitions for the vocabulary headers.
//
// Declared in the public headers with <nlohmann/json_fwd.hpp> (ADR 0032);
// the definitions live here so a consumer that does not serialise never
// compiles the parser. The enum helpers come from core/enum_traits.hpp;
// the headers themselves stay on core/enum_engine.hpp.
#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <nexigen/chrono/device_access_mode.hpp>
#include <nexigen/chrono/json_file_sink.hpp>
#include <nexigen/chrono/lock_state.hpp>
#include <nexigen/chrono/provider_kind.hpp>
#include <nexigen/chrono/service_flags.hpp>
#include <nexigen/chrono/sync_mode.hpp>
#include <nexigen/chrono/time_base_client.hpp>
#include <nexigen/chrono/time_base_history_writer.hpp>
#include <nexigen/chrono/time_base_status.hpp>
#include <nexigen/chrono/time_domain.hpp>
#include <nexigen/chrono/time_domain_class.hpp>
#include <nexigen/chrono/time_sync_status.hpp>
#include <nexigen/chrono/null_sink.hpp>

namespace nexigen::chrono {

void to_json(nlohmann::json& j, const DeviceAccessMode value) {
    j = to_string(value);
}

void from_json(const nlohmann::json& j, DeviceAccessMode& out) noexcept {
    if (!j.is_string()) {
        return;
    }
    static_cast<void>(from_string(j.get_ref<const std::string&>(), out));
}

} // namespace nexigen::chrono

namespace nexigen::chrono {

void to_json(nlohmann::json& j, const JsonFileSink& sink) {
    j = nlohmann::json{{"type", "JsonFileSink"}, {"open", sink.is_open()}};
}

} // namespace nexigen::chrono

namespace nexigen::chrono {

void to_json(nlohmann::json& j, const LockState value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, LockState& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::chrono

namespace nexigen::chrono {

void to_json(nlohmann::json& j, const ProviderKind kind) {
    core::mandate::enum_to_json(j, kind);
}

void from_json(const nlohmann::json& j, ProviderKind& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::chrono

namespace nexigen::chrono {

void to_json(nlohmann::json& j, const ServiceFlag value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, ServiceFlag& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::chrono

namespace nexigen::chrono {

void to_json(nlohmann::json& j, const SyncMode value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, SyncMode& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::chrono

namespace nexigen::chrono {

void to_json(nlohmann::json& j, const ClientState value) {
    j = std::string(to_string(value));
}

void from_json(const nlohmann::json& j, ClientState& out) noexcept {
    const auto* const name = j.get_ptr<const nlohmann::json::string_t*>();
    if (name != nullptr) {
        static_cast<void>(from_string(std::string_view(*name), out));
    }
}

} // namespace nexigen::chrono

namespace nexigen::chrono {

void to_json(nlohmann::json& j, const TimeBaseHistoryWriter& writer) {
    j = nlohmann::json{{"type", "TimeBaseHistoryWriter"}, {"open", writer.is_open()}};
}

} // namespace nexigen::chrono

namespace nexigen::chrono {

void to_json(nlohmann::json& j, const TimeBaseStatus value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, TimeBaseStatus& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::chrono

namespace nexigen::chrono {

void to_json(nlohmann::json& j, const TimeDomain domain) {
    core::mandate::enum_to_json(j, domain);
}

void from_json(const nlohmann::json& j, TimeDomain& domain) noexcept {
    core::mandate::enum_from_json(j, domain);
}

} // namespace nexigen::chrono

namespace nexigen::chrono {

void to_json(nlohmann::json& j, const TimeDomainClass value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, TimeDomainClass& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::chrono

namespace nexigen::chrono {

void to_json(nlohmann::json& j, const TimeSyncStatus value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, TimeSyncStatus& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

} // namespace nexigen::chrono

namespace nexigen::chrono {

void to_json(nlohmann::json& j, const NullSink&) {
    j = nlohmann::json{{"type", "NullSink"}};
}

void from_json(const nlohmann::json&, NullSink&) noexcept {}

} // namespace nexigen::chrono
