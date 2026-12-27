// nexigen::com — canonical run-scoped channel namespace (change
// run-scoped-platform-channels; capability com/run-scoped-channels).
#pragma once

#include <cstddef>
#include <cstdlib>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/core/result.hpp>

namespace nexigen::com {

/// @brief Maximum byte length of a run-scoped base service name.
///
/// The transport accepts 255-byte names; companion wake services append the
/// 5-byte `"Event"` suffix, so base service names are budgeted at 250 bytes.
inline constexpr std::size_t kServiceNameMaxBytes = 250U;

/// @brief Allocation-free grammar helpers shared with cold-path config
///        validators that cannot depend on compiled `com` units.
namespace run_scope_detail {

/// @brief Whether one byte is allowed in a safe identifier segment.
/// @param c Candidate byte.
/// @return `true` for ASCII alphanumeric, `.`, `_`, or `-`.
[[nodiscard]] inline bool safe_id_char(char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
           c == '_' || c == '-';
}

/// @brief Validate one path segment without allocating.
/// @param segment Candidate segment.
/// @return `true` when the segment is a non-empty `safe_id`.
[[nodiscard]] inline bool safe_segment(std::string_view segment) noexcept {
    if (segment.empty() || segment.size() > kSafeIdMaxBytes) {
        return false;
    }
    if (segment == "." || segment == ".." || segment.find("..") != std::string_view::npos) {
        return false;
    }
    for (const char c : segment) {
        if (!safe_id_char(c)) {
            return false;
        }
    }
    return true;
}

/// @brief Validate a safe run id without allocating.
/// @param run_id Candidate run id.
/// @return `true` when the id satisfies the safe-id grammar and fits the
///         250-byte budget with the reserved nested/companion room.
[[nodiscard]] inline bool valid_run_id(std::string_view run_id) noexcept {
    constexpr std::size_t prefix_bytes = std::string_view("Nexigen/").size();
    constexpr std::size_t reserved_bytes = std::string_view("/RecorderStatusEvent").size();
    if (!safe_segment(run_id)) {
        return false;
    }
    return prefix_bytes + run_id.size() + reserved_bytes <= kServiceNameMaxBytes;
}

/// @brief Validate a relative slash-separated stream path without allocating.
/// @param path Candidate stream path.
/// @return `true` when every segment is a safe id and no duplicated
///         `Nexigen` root segment appears.
[[nodiscard]] inline bool valid_stream_path(std::string_view path) noexcept {
    if (path.empty() || path.front() == '/' || path.back() == '/') {
        return false;
    }
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t slash = path.find('/', start);
        const std::size_t end = slash == std::string_view::npos ? path.size() : slash;
        const std::string_view segment = path.substr(start, end - start);
        if (!safe_segment(segment)) {
            return false;
        }
        if (start == 0 && segment == "Nexigen") {
            return false;
        }
        if (slash == std::string_view::npos) {
            return true;
        }
        start = slash + 1;
    }
    return true;
}

/// @brief Allocation-free containment check for one explicit service name.
/// @param run_id Validated run id.
/// @param service_name Candidate absolute service name.
/// @return `true` when `service_name` is exactly `Nexigen/<run_id>/...` with a
///         valid non-empty nested path and fits the base budget.
[[nodiscard]] inline bool contains_service(std::string_view run_id,
                                           std::string_view service_name) noexcept {
    if (!valid_run_id(run_id) || service_name.size() > kServiceNameMaxBytes) {
        return false;
    }
    const std::size_t prefix_size = std::string_view("Nexigen/").size() + run_id.size();
    if (service_name.size() <= prefix_size + 1U || !service_name.starts_with("Nexigen/") ||
        service_name.substr(std::string_view("Nexigen/").size(), run_id.size()) != run_id ||
        service_name[prefix_size] != '/') {
        return false;
    }
    return valid_stream_path(service_name.substr(prefix_size + 1U));
}

/// @brief Whether the environment permits a configured service name.
///
/// Absent `NEXIGEN_RUN_ID` accepts any standalone name. A present variable
/// selects strict suite mode: the service must lie inside that run scope, and a
/// present-but-empty or malformed run id rejects every name.
///
/// @param service_name Configured absolute service name.
/// @return `true` in standalone mode or for an in-scope suite service name.
[[nodiscard]] inline bool env_scope_accepts_service(std::string_view service_name) noexcept {
    const char* const env = std::getenv("NEXIGEN_RUN_ID");
    if (env == nullptr) {
        return true;
    }
    const std::string_view run_id{env};
    if (run_id.empty() || !valid_run_id(run_id)) {
        return false;
    }
    return contains_service(run_id, service_name);
}

} // namespace run_scope_detail

/// @brief Whether `NEXIGEN_RUN_ID` is present in the environment (even empty).
///
/// Suite components distinguish an absent variable (standalone mode) from a
/// present variable (strict suite mode).
///
/// @return `true` when `NEXIGEN_RUN_ID` exists in the process environment.
/// @note Cold path; defined in `src/com/pubsub/run_scope.cpp`.
[[nodiscard]] bool run_id_env_present() noexcept;

/// @brief Run scope value type: validated run id and its exact service prefix.
///
/// A cold-path immutable value aggregate created once during startup. It owns
/// the validated safe run id and the exact `Nexigen/<run_id>` prefix; every
/// suite channel name derives from it.
///
/// @note Spec `com/run-scoped-channels`, requirements "RunScope validates a
///       non-empty safe run id" and "RunScope derives nested and companion
///       channel names".
struct RunScope {
    std::string run_id{}; ///< Validated safe id, at most `kSafeIdMaxBytes` bytes.
    std::string prefix{}; ///< Exactly `"Nexigen/" + run_id`.

    /// @brief Construct a scope from a run id after validation.
    ///
    /// @param run_id Candidate run id matching the `safe_id` grammar and
    ///        leaving room for nested services under the 250-byte base budget.
    /// @return The validated scope, or `core::ErrorCode::InvalidArgument`.
    /// @note Cold path; allocates the owned strings.
    [[nodiscard]] static core::Result<RunScope> create(std::string_view run_id) noexcept;

    /// @brief Derive `Nexigen/<run_id>/<stream_path>` for a nested stream path.
    ///
    /// @param stream_path Non-empty slash-separated safe-id segments, e.g.
    ///        `EM/Status`, `EM/State/camera`, or `PHM/camera/health`. Leading
    ///        or trailing slashes, empty segments, `.`/`..`, a leading
    ///        duplicated `Nexigen` segment, and overlong results are rejected.
    /// @return The derived service name, or `core::ErrorCode::InvalidArgument`.
    /// @note Cold path; allocates the returned string.
    [[nodiscard]] core::Result<std::string> channel(std::string_view stream_path) const;

    /// @brief Validate an absolute explicit service name inside this scope.
    ///
    /// @param service_name Absolute `Nexigen/<run_id>/...` service name with
    ///        at least one non-empty safe nested segment.
    /// @return The validated name unchanged, or
    ///         `core::ErrorCode::InvalidArgument` for unscoped, sibling-run,
    ///         or malformed names. Never falls back to `channel`.
    /// @note Cold path; allocates the returned string.
    [[nodiscard]] core::Result<std::string> resolve_explicit(std::string_view service_name) const;

    /// @brief Exact prefix-boundary containment check.
    ///
    /// @param service_name Candidate absolute service name.
    /// @return `true` when `service_name` begins with `<prefix>/` followed by
    ///         at least one non-empty safe-id path segment and fits the base
    ///         service-name budget.
    /// @note Allocation-free; cold path.
    [[nodiscard]] bool contains(std::string_view service_name) const noexcept;

    /// @brief View of the validated run id.
    ///
    /// @return Non-owning view valid while this scope is alive.
    [[nodiscard]] std::string_view run_id_view() const noexcept { return run_id; }

    /// @brief Render the cold-path diagnostic representation.
    ///
    /// @return Text naming the run id and the exact prefix.
    /// @note Project mandate 9; allocates, cold path only.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Require a present, valid `NEXIGEN_RUN_ID` and return its scope.
///
/// An absent variable, a present-but-empty variable, or a malformed/oversized
/// run id fails with `core::ErrorCode::InvalidArgument`.
///
/// @return The validated run scope, or `InvalidArgument`.
/// @note Cold path; defined in `src/com/pubsub/service_naming.cpp`.
[[nodiscard]] core::Result<RunScope> run_scope_from_env() noexcept;

/// @brief Obtain the suite scope selected by the environment, if any.
///
/// Absence of `NEXIGEN_RUN_ID` returns `std::nullopt` (standalone mode). A
/// present variable selects strict suite mode: an empty or invalid value fails
/// with `core::ErrorCode::InvalidArgument` and never falls back to standalone.
///
/// @return `std::nullopt` when absent, the validated scope when present and
///         valid, or `InvalidArgument` when present-invalid.
/// @note Cold path; defined in `src/com/pubsub/service_naming.cpp`.
[[nodiscard]] core::Result<std::optional<RunScope>> run_scope_from_env_if_present() noexcept;

/// @brief Free diagnostic helper mirroring `RunScope::to_string()`.
///
/// @param scope Scope to render.
/// @return The same text the member returns.
/// @note Project mandate 9; cold path only.
[[nodiscard]] inline std::string to_string(const RunScope& scope) {
    return scope.to_string();
}

/// @brief ADL JSON writer for a run scope.
///
/// Writes the `run_id` and exact `prefix` string fields.
///
/// @param j Output JSON value, replaced by the scope object.
/// @param scope Scope to serialize.
/// @note Project mandate 10; cold path only.
void to_json(nlohmann::json& j, const RunScope& scope);

/// @brief ADL JSON reader, strictly non-throwing under `JSON_NOEXCEPTION=1`.
///
/// Validates `run_id` through `RunScope::create`; a missing, empty, unsafe, or
/// wrong-typed field, or a prefix that disagrees with the run id, leaves
/// `scope` unchanged.
///
/// @param j Input JSON value.
/// @param scope Target scope, untouched on hostile input.
/// @note Project mandate 10; cold path only.
void from_json(const nlohmann::json& j, RunScope& scope) noexcept;

} // namespace nexigen::com

/// @brief Formats a `RunScope` as its diagnostic string.
///
/// @note Project mandate 11; cold path only.
template <> struct std::formatter<nexigen::com::RunScope> : std::formatter<std::string_view> {
    /// @brief Write the scope text into the format context.
    ///
    /// @tparam Ctx Format context type.
    /// @param scope Scope to render.
    /// @param ctx Output context supplied by `std::format`.
    /// @return Iterator one past the last written character.
    template <class Ctx> auto format(const nexigen::com::RunScope& scope, Ctx& ctx) const {
        const std::string text = scope.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
