// nexigen::app — supervision channel-name resolution (change
// add-supervised-application-runtime; capability app/supervision).
//
// Supervision is enabled when the loaded snapshot `function_group` or the
// `NEXIGEN_FUNCTION_GROUP` fallback is non-empty; the snapshot group wins.
// Cold path only: resolves the names once inside `Application::create`.
#include <nexigen/app/supervision_channels.hpp>

#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/contracts/sm_group_status.hpp>
#include <nexigen/core/json_field.hpp>

namespace nexigen::app {

namespace {

constexpr std::string_view k_service_prefix = "Nexigen/";
constexpr std::size_t k_service_name_max_bytes = 250U;

[[nodiscard]] bool safe_char(char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
           c == '_' || c == '-';
}

[[nodiscard]] bool safe_segment(std::string_view segment) noexcept {
    if (segment.empty() || segment.size() > 128U) {
        return false;
    }
    if (segment == "." || segment == ".." || segment.find("..") != std::string_view::npos) {
        return false;
    }
    for (const char c : segment) {
        if (!safe_char(c)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool valid_run_id(std::string_view run_id) noexcept {
    constexpr std::size_t reserved_bytes = std::string_view("/RecorderStatusEvent").size();
    return safe_segment(run_id) &&
           k_service_prefix.size() + run_id.size() + reserved_bytes <= k_service_name_max_bytes;
}

[[nodiscard]] bool valid_stream_path(std::string_view path) noexcept {
    if (path.empty() || path.front() == '/' || path.back() == '/') {
        return false;
    }
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t slash = path.find('/', start);
        const std::size_t end = slash == std::string_view::npos ? path.size() : slash;
        const std::string_view segment = path.substr(start, end - start);
        if (!safe_segment(segment) || (start == 0 && segment == "Nexigen")) {
            return false;
        }
        if (slash == std::string_view::npos) {
            return true;
        }
        start = slash + 1;
    }
    return true;
}

[[nodiscard]] core::Result<std::string> derive_channel(std::string_view run_id,
                                                       std::string_view stream_path) {
    if (!valid_run_id(run_id) || !valid_stream_path(stream_path)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    std::string name;
    name.reserve(k_service_prefix.size() + run_id.size() + 1U + stream_path.size());
    name.append(k_service_prefix);
    name.append(run_id);
    name.push_back('/');
    name.append(stream_path);
    if (name.size() > k_service_name_max_bytes) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return name;
}

[[nodiscard]] core::Result<std::string> validate_override(std::string_view run_id,
                                                          std::string_view override_name) {
    if (!valid_run_id(run_id)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (override_name.size() > k_service_name_max_bytes ||
        !override_name.starts_with(k_service_prefix)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const std::size_t run_start = k_service_prefix.size();
    if (override_name.size() <= run_start + run_id.size() + 1U ||
        override_name.substr(run_start, run_id.size()) != run_id ||
        override_name[run_start + run_id.size()] != '/') {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!valid_stream_path(override_name.substr(run_start + run_id.size() + 1U))) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return std::string{override_name};
}

[[nodiscard]] core::Result<std::string> resolve_field(std::string_view run_id,
                                                      std::string_view override_value,
                                                      std::string_view derived_path) {
    if (!override_value.empty()) {
        if (run_id.empty()) {
            return std::string{override_value};
        }
        return validate_override(run_id, override_value);
    }
    if (run_id.empty()) {
        return std::string{"Nexigen/"} + std::string{derived_path};
    }
    return derive_channel(run_id, derived_path);
}

} // namespace

std::string SupervisionChannels::to_string() const {
    return "SupervisionChannels(enabled=" + std::string(enabled ? "true" : "false") +
           ", run_scope=\"" + run_scope + "\", checkpoint_service=\"" + checkpoint_service +
           "\", health_service=\"" + health_service + "\", readiness_service=\"" +
           readiness_service + "\", function_group=\"" + function_group +
           "\", group_state_service=\"" + group_state_service + "\", trigger_service=\"" +
           trigger_service + "\", claim_channel=\"" + claim_channel + "\", claim_event=\"" +
           claim_event + "\", claim_interval_ms=" + std::to_string(claim_interval.count()) +
           ", claim_enabled=" + std::string(claim_enabled ? "true" : "false") + ")";
}

void to_json(nlohmann::json& j, const SupervisionChannels& channels) {
    j = nlohmann::json{{"enabled", channels.enabled},
                       {"run_scope", channels.run_scope},
                       {"checkpoint_service", channels.checkpoint_service},
                       {"health_service", channels.health_service},
                       {"readiness_service", channels.readiness_service},
                       {"function_group", channels.function_group},
                       {"group_state_service", channels.group_state_service},
                       {"trigger_service", channels.trigger_service},
                       {"claim_channel", channels.claim_channel},
                       {"claim_event", channels.claim_event},
                       {"claim_interval_ms", channels.claim_interval.count()},
                       {"claim_enabled", channels.claim_enabled}};
}

namespace {

[[nodiscard]] bool read_channels_flags(const nlohmann::json& j, SupervisionChannels& parsed,
                                       std::int64_t& interval_ms) {
    if (!core::detail::read_bool(j, "enabled", parsed.enabled) ||
        !core::detail::read_bool(j, "claim_enabled", parsed.claim_enabled)) {
        return false;
    }
    const auto interval_it = j.find("claim_interval_ms");
    if (interval_it == j.end() || !interval_it->is_number_integer()) {
        return false;
    }
    interval_ms = interval_it->get<std::int64_t>();
    return interval_ms >= 0;
}

[[nodiscard]] bool read_channels_strings(const nlohmann::json& j, SupervisionChannels& parsed) {
    return core::detail::read_string(j, "run_scope", parsed.run_scope) &&
           core::detail::read_string(j, "checkpoint_service", parsed.checkpoint_service) &&
           core::detail::read_string(j, "health_service", parsed.health_service) &&
           core::detail::read_string(j, "readiness_service", parsed.readiness_service) &&
           core::detail::read_string(j, "function_group", parsed.function_group) &&
           core::detail::read_string(j, "group_state_service", parsed.group_state_service) &&
           core::detail::read_string(j, "trigger_service", parsed.trigger_service) &&
           core::detail::read_string(j, "claim_channel", parsed.claim_channel) &&
           core::detail::read_string(j, "claim_event", parsed.claim_event);
}

} // namespace

void from_json(const nlohmann::json& j, SupervisionChannels& channels) noexcept {
    if (!j.is_object()) {
        return;
    }
    SupervisionChannels parsed{};
    std::int64_t interval_ms = 0;
    if (!read_channels_flags(j, parsed, interval_ms) || !read_channels_strings(j, parsed)) {
        return;
    }
    parsed.claim_interval = std::chrono::milliseconds{interval_ms};
    channels = std::move(parsed);
}

namespace {

[[nodiscard]] core::Status assign_resolved(std::string& target, core::Result<std::string> value) {
    if (!value) {
        return std::unexpected(value.error());
    }
    target = std::move(*value);
    return {};
}

[[nodiscard]] core::Status resolve_claim_overrides(SupervisionChannels& channels,
                                                   std::string_view run_id) {
    if (run_id.empty()) {
        return {};
    }
    if (!channels.claim_channel.empty()) {
        if (const core::Status valid = assign_resolved(
                channels.claim_channel, validate_override(run_id, channels.claim_channel));
            !valid) {
            return valid;
        }
    }
    if (channels.claim_event.empty()) {
        return {};
    }
    return assign_resolved(channels.claim_event, validate_override(run_id, channels.claim_event));
}

[[nodiscard]] core::Result<std::string> resolve_group_state(std::string_view run_id,
                                                            std::string_view function_group) {
    (void)function_group;
    if (run_id.empty()) {
        return std::string{"Nexigen/SM/Status"};
    }
    return derive_channel(run_id, "SM/Status");
}

[[nodiscard]] core::Status resolve_identity_channels(SupervisionChannels& channels,
                                                     const SupervisionSettings& settings,
                                                     std::string_view run_id,
                                                     std::string_view app_id,
                                                     std::string_view app_name) {
    const std::string id_path = "PHM/" + std::string(app_id);
    if (const core::Status valid =
            assign_resolved(channels.checkpoint_service,
                            resolve_field(run_id, settings.checkpoint_service, id_path));
        !valid) {
        return valid;
    }
    if (const core::Status valid =
            assign_resolved(channels.health_service,
                            resolve_field(run_id, settings.health_service, id_path + "/health"));
        !valid) {
        return valid;
    }
    return assign_resolved(channels.readiness_service,
                           resolve_field(run_id, {}, "EM/State/" + std::string(app_name)));
}

} // namespace

core::Result<SupervisionChannels>
resolve_supervision_channels(const SupervisionSettings& settings, std::string_view run_id,
                             std::string_view app_id, std::string_view app_name,
                             std::string_view environment_function_group) {
    SupervisionChannels channels{};
    if (settings.function_group.empty() && environment_function_group.empty()) {
        return channels;
    }
    if (!run_id.empty() && !valid_run_id(run_id)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    channels.enabled = true;
    if (!run_id.empty()) {
        channels.run_scope = "Nexigen/";
        channels.run_scope.append(run_id);
    }
    channels.function_group = settings.function_group.empty()
                                  ? std::string(environment_function_group)
                                  : settings.function_group;
    if (channels.function_group.size() > nexigen::contracts::kSmStatusNameBytes) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }

    if (const core::Status valid =
            resolve_identity_channels(channels, settings, run_id, app_id, app_name);
        !valid) {
        return std::unexpected(valid.error());
    }
    if (const core::Status valid = assign_resolved(
            channels.group_state_service, resolve_group_state(run_id, channels.function_group));
        !valid) {
        return std::unexpected(valid.error());
    }
    if (const core::Status valid =
            assign_resolved(channels.trigger_service,
                            resolve_field(run_id, settings.trigger_service, "SM/TriggerIn"));
        !valid) {
        return std::unexpected(valid.error());
    }
    channels.claim_channel = settings.claim.channel;
    channels.claim_event = settings.claim.event;
    if (const core::Status valid = resolve_claim_overrides(channels, run_id); !valid) {
        return std::unexpected(valid.error());
    }
    channels.claim_interval = settings.claim.interval;
    channels.claim_enabled = !channels.claim_channel.empty() && !channels.claim_event.empty();
    return channels;
}

core::Result<SupervisionChannels>
resolve_supervision_channels(const ValidatedSupervisionSettings& settings, std::string_view run_id,
                             std::string_view app_id, std::string_view app_name,
                             std::string_view environment_function_group) {
    SupervisionSettings mapped{};
    mapped.checkpoint_service = std::string{settings.checkpoint_service()};
    mapped.health_service = std::string{settings.health_service()};
    mapped.claim = settings.claim();
    mapped.function_group = std::string{settings.function_group()};
    mapped.trigger_service = std::string{settings.trigger_service()};
    mapped.loaded = settings.loaded();
    return resolve_supervision_channels(mapped, run_id, app_id, app_name,
                                        environment_function_group);
}

} // namespace nexigen::app
