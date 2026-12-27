// nexigen::com — canonical run-scoped channel namespace (change
// run-scoped-platform-channels; capability com/run-scoped-channels).
#include <nexigen/com/pubsub/run_scope.hpp>

#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/com/pubsub/service_naming.hpp>

namespace nexigen::com {

namespace {

using run_scope_detail::valid_run_id;
using run_scope_detail::valid_stream_path;

} // namespace

bool run_id_env_present() noexcept {
    return std::getenv("NEXIGEN_RUN_ID") != nullptr;
}

core::Result<RunScope> RunScope::create(std::string_view run_id) noexcept {
    if (!valid_run_id(run_id)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const std::size_t prefix_size = std::string_view("Nexigen/").size() + run_id.size();
    RunScope scope;
    scope.run_id = std::string{run_id};
    scope.prefix.reserve(prefix_size);
    scope.prefix = "Nexigen/";
    scope.prefix += run_id;
    return scope;
}

core::Result<std::string> RunScope::channel(std::string_view stream_path) const {
    if (prefix.empty() || !valid_stream_path(stream_path)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (prefix.size() + 1U + stream_path.size() > kServiceNameMaxBytes) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    std::string name;
    name.reserve(prefix.size() + 1U + stream_path.size());
    name = prefix;
    name += '/';
    name += stream_path;
    return name;
}

core::Result<std::string> RunScope::resolve_explicit(std::string_view service_name) const {
    if (!contains(service_name)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return std::string{service_name};
}

bool RunScope::contains(std::string_view service_name) const noexcept {
    if (prefix.empty()) {
        return false;
    }
    return run_scope_detail::contains_service(run_id, service_name);
}

std::string RunScope::to_string() const {
    return std::format("RunScope(run_id={}, prefix={})", run_id, prefix);
}

void to_json(nlohmann::json& j, const RunScope& scope) {
    j = nlohmann::json{{"run_id", scope.run_id}, {"prefix", scope.prefix}};
}

void from_json(const nlohmann::json& j, RunScope& scope) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto run_id_it = j.find("run_id");
    if (run_id_it == j.end()) {
        return;
    }
    const auto* const run_id = run_id_it->get_ptr<const nlohmann::json::string_t*>();
    if (run_id == nullptr) {
        return;
    }
    auto created = RunScope::create(*run_id);
    if (!created.has_value()) {
        return;
    }
    const auto prefix_it = j.find("prefix");
    if (prefix_it != j.end()) {
        const auto* const prefix = prefix_it->get_ptr<const nlohmann::json::string_t*>();
        if (prefix == nullptr || *prefix != created->prefix) {
            return;
        }
    }
    scope = std::move(*created);
}

} // namespace nexigen::com
