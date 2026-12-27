// nexigen::runtime — compiled JSON pairs for thread management (change
// split-core-runtime, design D3). Cold path only; the header declares the ADL
// surface so consumers no longer parse the bodies.
#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <nexigen/runtime/thread_management_json.hpp>

#include <nexigen/core/result.hpp>

#include <cstdint>
#include <string>
#include <string_view>

namespace nexigen::runtime {

bool parse_cpu_set_json(const nlohmann::json& j, CpuSet& out) noexcept {
    if (!j.is_array()) {
        return false;
    }
    CpuSet parsed{};
    for (const auto& item : j) {
        if (!item.is_number_unsigned()) {
            if (!item.is_number_integer()) {
                return false;
            }
            if (item.get<std::int64_t>() < 0) {
                return false;
            }
        }
        const std::uint64_t cpu = item.get<std::uint64_t>();
        if (cpu > CpuSet::max_cpu_id) {
            return false;
        }
        if (!parsed.add(static_cast<std::int64_t>(cpu))) {
            return false;
        }
    }
    out = parsed;
    return true;
}

void to_json(nlohmann::json& j, const CpuSet& cpus) {
    j = nlohmann::json::array();
    for (std::uint32_t cpu = 0; cpu <= CpuSet::max_cpu_id; ++cpu) {
        if (cpus.contains(cpu)) {
            j.push_back(cpu);
        }
    }
}

void from_json(const nlohmann::json& j, CpuSet& out) noexcept {
    static_cast<void>(parse_cpu_set_json(j, out));
}

void to_json(nlohmann::json& j, SchedulingPolicy policy) {
    core::mandate::enum_to_json(j, policy);
}

void from_json(const nlohmann::json& j, SchedulingPolicy& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, ThreadApplyMode mode) {
    core::mandate::enum_to_json(j, mode);
}

void from_json(const nlohmann::json& j, ThreadApplyMode& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const ThreadSpec& spec) {
    j = nlohmann::json{
        {"name", std::string(spec.name())},
        {"cpus", spec.cpus()},
        {"mode", spec.apply_mode()},
    };
    // Scheduler presence is represented by the presence of these fields: an
    // omitted pair preserves inheritance, while an explicit Other,0 pair is a
    // real reset request and therefore round-trips as configured.
    if (spec.scheduler_configured()) {
        j["policy"] = spec.policy();
        j["priority"] = spec.priority();
    }
}

namespace {

/// @brief Parse the optional `name` field into a staging spec.
///
/// @param j JSON object holding the field.
/// @param parsed Staging spec updated only when the field is valid.
/// @return `true` when the field is absent or a valid name; `false` for a
///         non-string, overlong, or NUL-containing name.
[[nodiscard]] bool parse_name(const nlohmann::json& j, ThreadSpec& parsed) noexcept {
    const auto name = j.find("name");
    if (name == j.end()) {
        return true;
    }
    const auto* const value = name->get_ptr<const nlohmann::json::string_t*>();
    if (value == nullptr) {
        return false;
    }
    return parsed.set_name(std::string_view(*value)).has_value();
}

/// @brief Parse the optional `cpus` field into a staging spec.
///
/// @param j JSON object holding the field.
/// @param parsed Staging spec updated only when the array is fully valid.
/// @return `true` when the field is absent or a valid CPU array; `false` when
///         the set parser rejects it (duplicate, out-of-range, non-numeric).
[[nodiscard]] bool parse_cpus(const nlohmann::json& j, ThreadSpec& parsed) noexcept {
    const auto cpus = j.find("cpus");
    if (cpus == j.end()) {
        return true;
    }
    CpuSet converted = parsed.cpus();
    if (!parse_cpu_set_json(*cpus, converted)) {
        return false;
    }
    parsed.set_cpus(converted);
    return true;
}

/// @brief Parse the optional `mode` field into a staging spec.
///
/// @param j JSON object holding the field.
/// @param parsed Staging spec updated only when the mode parses.
/// @return `true` when the field is absent or a canonical mode name; `false`
///         for a non-string or unknown name.
[[nodiscard]] bool parse_mode(const nlohmann::json& j, ThreadSpec& parsed) noexcept {
    const auto mode = j.find("mode");
    if (mode == j.end()) {
        return true;
    }
    const auto* const value = mode->get_ptr<const nlohmann::json::string_t*>();
    ThreadApplyMode converted = parsed.apply_mode();
    if (value == nullptr || !from_string(std::string_view(*value), converted)) {
        return false;
    }
    parsed.set_apply_mode(converted);
    return true;
}

/// @brief Parse the optional `policy`/`priority` pair into a staging spec.
///
/// Both fields participate: a present pair is validated against the
/// `Other=0`, `FIFO`/`RR=1..99` rule and recorded as explicitly configured.
///
/// @param j JSON object holding the fields.
/// @param parsed Staging spec updated only when the pair is valid.
/// @return `true` when both fields are absent or the pair is valid; `false`
///         for an unknown policy or an out-of-range priority.
[[nodiscard]] bool parse_scheduler(const nlohmann::json& j, ThreadSpec& parsed) noexcept {
    const auto policy = j.find("policy");
    const auto priority = j.find("priority");
    if (policy == j.end() && priority == j.end()) {
        return true;
    }
    SchedulingPolicy converted_policy = parsed.policy();
    std::int64_t converted_priority = parsed.priority();
    if (policy != j.end()) {
        const auto* const value = policy->get_ptr<const nlohmann::json::string_t*>();
        if (value == nullptr || !from_string(std::string_view(*value), converted_policy)) {
            return false;
        }
    }
    if (priority != j.end()) {
        if (!priority->is_number_integer() && !priority->is_number_unsigned()) {
            return false;
        }
        if (priority->is_number_unsigned() && priority->get<std::uint64_t>() > 99ULL) {
            return false;
        }
        converted_priority = priority->get<std::int64_t>();
        if (converted_priority < 0 || converted_priority > 99) {
            return false;
        }
    }
    return parsed.set_scheduler(converted_policy, static_cast<std::int32_t>(converted_priority))
        .has_value();
}

} // namespace

bool parse_thread_spec_json(const nlohmann::json& j, ThreadSpec& out) noexcept {
    if (!j.is_object()) {
        return false;
    }
    ThreadSpec parsed = out;
    if (!parse_name(j, parsed) || !parse_cpus(j, parsed) || !parse_mode(j, parsed) ||
        !parse_scheduler(j, parsed)) {
        return false;
    }
    out = parsed;
    return true;
}

void from_json(const nlohmann::json& j, ThreadSpec& out) noexcept {
    static_cast<void>(parse_thread_spec_json(j, out));
}

void to_json(nlohmann::json& j, const ThreadApplyReport& report) {
    j = nlohmann::json{
        {"requested", report.requested()},     {"applied", report.applied()},
        {"failed", report.failed()},           {"rollback_failed", report.rollback_failed()},
        {"first_error", report.first_error()},
    };
}

struct ThreadApplyReportJsonAccess {
    static void from_json(const nlohmann::json& j, ThreadApplyReport& out) noexcept {
        if (!j.is_object()) {
            return;
        }
        ThreadApplyReport parsed = out;
        auto read_mask = [&](const char* key, std::uint32_t& destination) {
            const auto it = j.find(key);
            if (it == j.end()) {
                return true;
            }
            if (!it->is_number_unsigned() || it->get<std::uint64_t>() > 0xffffffffULL) {
                return false;
            }
            destination = static_cast<std::uint32_t>(it->get<std::uint64_t>());
            return true;
        };
        if (!read_mask("requested", parsed.requested_) || !read_mask("applied", parsed.applied_) ||
            !read_mask("failed", parsed.failed_) ||
            !read_mask("rollback_failed", parsed.rollback_failed_)) {
            return;
        }
        const auto error = j.find("first_error");
        if (error != j.end()) {
            const auto* const name = error->get_ptr<const nlohmann::json::string_t*>();
            if (name == nullptr ||
                !core::from_string(std::string_view(*name), parsed.first_error_)) {
                return;
            }
        }
        out = parsed;
    }
};

void from_json(const nlohmann::json& j, ThreadApplyReport& out) noexcept {
    ThreadApplyReportJsonAccess::from_json(j, out);
}

} // namespace nexigen::runtime
