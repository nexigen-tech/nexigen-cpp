// nexigen::com — compiled video-stream service naming (change com-compiled-units,
// design D4). Only the com-only helpers are compiled; `run_id_from_env` and
// `run_scoped_service` stay inline because the COM-optional telemetry daemon
// configs call them in header default member initializers.
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>

#include <optional>
#include <string>
#include <utility>

namespace nexigen::com {

core::Result<RunScope> run_scope_from_env() noexcept {
    if (!run_id_env_present()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return RunScope::create(run_id_from_env());
}

core::Result<std::optional<RunScope>> run_scope_from_env_if_present() noexcept {
    if (!run_id_env_present()) {
        return std::optional<RunScope>{};
    }
    auto scope = RunScope::create(run_id_from_env());
    if (!scope.has_value()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return std::optional<RunScope>{std::move(*scope)};
}

Result<std::string> video_stream_service(std::string_view run_id, std::string_view stream_name) {
    if (!is_safe_id(run_id) || !is_safe_stream_name(stream_name)) {
        return std::unexpected(Error::InvalidArgument);
    }
    std::string name = "Nexigen/";
    name += run_id;
    name += "/Video/";
    name += stream_name;
    return name;
}

Result<std::string> video_stream_service_for_env(std::string_view stream_name) {
    return video_stream_service(run_id_from_env(), stream_name);
}

} // namespace nexigen::com
