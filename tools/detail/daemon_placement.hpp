// nexigen tools — shared cold-path RootFG daemon placement helpers.
//
// Used only by the daemon executables (chronod/recd/sm/phmd) at startup.
// No public library type is introduced here; this header belongs to the
// tool-only detail layer.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#endif

#include <nexigen/core/error_code.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

namespace nexigen::tools::daemon_placement {

/// @brief Parse `NEXIGEN_BACKGROUND_CPUS` as a canonical CpuSet JSON array.
///
/// @param out Receives the parsed pool (empty when the variable is unset or
///        empty); untouched on a malformed value.
/// @return `true` when unset/empty or valid; `false` for malformed JSON, a
///         non-array, duplicate ids, or ids above 1023.
[[nodiscard]] inline bool parse_background_cpus_env(runtime::CpuSet& out) noexcept {
    out = runtime::CpuSet{};
    const char* const raw = std::getenv("NEXIGEN_BACKGROUND_CPUS");
    if (raw == nullptr || raw[0] == '\0') {
        return true;
    }
    const nlohmann::json parsed = nlohmann::json::parse(raw, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_array()) {
        return false;
    }
    runtime::CpuSet cpus{};
    if (!runtime::parse_cpu_set_json(parsed, cpus)) {
        return false;
    }
    out = cpus;
    return true;
}

/// @brief Read the calling thread's full affinity set.
///
/// On Linux this reads the native `cpu_set_t` (CPUs up to `CPU_SETSIZE` /
/// `CpuSet::max_cpu_id`), avoiding the 64-CPU truncation of the legacy uint64
/// affinity helper. Other platforms fall back to the runtime helper.
///
/// @param out Receives the affinity set; untouched on failure.
/// @return `true` when the affinity was read and stored.
[[nodiscard]] inline bool read_self_affinity(runtime::CpuSet& out) noexcept {
#if defined(__linux__)
    cpu_set_t set{};
    if (::pthread_getaffinity_np(::pthread_self(), sizeof(set), &set) != 0) {
        return false;
    }
    runtime::CpuSet result{};
    for (int cpu = 0; cpu < CPU_SETSIZE && cpu <= static_cast<int>(runtime::CpuSet::max_cpu_id);
         ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &set)) {
            static_cast<void>(result.add(static_cast<std::int64_t>(cpu)));
        }
    }
    out = result;
    return true;
#else
    std::uint64_t mask = 0U;
    if (!runtime::affinity::self_affinity(mask).has_value()) {
        return false;
    }
    out = runtime::CpuSet::from_core_mask(mask);
    return true;
#endif
}

/// @brief Resolve the background worker CPU fallback for one daemon.
///
/// Precedence: `bg_thread.cpus` > `NEXIGEN_BACKGROUND_CPUS` > inherited process
/// baseline (minus `main_thread.cpus` when that is non-empty).
///
/// @param bg_thread Configured background fallback.
/// @param main_thread Configured main-thread placement.
/// @param resolved_cpus Receives the resolved CPU pool (empty = no explicit
///        pinning request).
/// @param env_invalid Set to `true` when `NEXIGEN_BACKGROUND_CPUS` was present
///        but malformed; the malformed pool is treated as absent.
/// @return A copy of `bg_thread` with `resolved_cpus` folded in when
///         `bg_thread.cpus` was empty; every other configured field is kept.
[[nodiscard]] inline runtime::ThreadSpec
resolve_background_spec(const runtime::ThreadSpec& bg_thread,
                        const runtime::ThreadSpec& main_thread, runtime::CpuSet& resolved_cpus,
                        bool& env_invalid) noexcept {
    env_invalid = false;
    runtime::CpuSet cpus = bg_thread.cpus();
    if (cpus.empty()) {
        runtime::CpuSet env_cpus{};
        if (!parse_background_cpus_env(env_cpus)) {
            env_invalid = true;
        } else if (!env_cpus.empty()) {
            cpus = env_cpus;
        }
    }
    if (cpus.empty()) {
        runtime::CpuSet baseline{};
        if (read_self_affinity(baseline)) {
            if (!main_thread.cpus().empty()) {
                runtime::CpuSet without_main{};
                for (std::uint32_t cpu = 0U; cpu <= runtime::CpuSet::max_cpu_id; ++cpu) {
                    if (baseline.contains(cpu) && !main_thread.cpus().contains(cpu)) {
                        static_cast<void>(without_main.add(static_cast<std::int64_t>(cpu)));
                    }
                }
                cpus = without_main;
            } else {
                cpus = baseline;
            }
        }
    }
    resolved_cpus = cpus;
    runtime::ThreadSpec resolved = bg_thread;
    if (resolved.cpus().empty() && !cpus.empty()) {
        resolved.set_cpus(cpus);
    }
    return resolved;
}

/// @brief Whether a requested scheduler applied cleanly.
[[nodiscard]] inline bool rt_sched_applied(const runtime::ThreadApplyReport& report) noexcept {
    const std::uint32_t mask = runtime::ThreadApplyReport::scheduler_mask;
    return (report.requested() & mask) != 0U && (report.failed() & mask) == 0U;
}

/// @brief Whether a requested scheduler failed.
[[nodiscard]] inline bool rt_sched_failed(const runtime::ThreadApplyReport& report) noexcept {
    const std::uint32_t mask = runtime::ThreadApplyReport::scheduler_mask;
    return (report.requested() & mask) != 0U && (report.failed() & mask) != 0U;
}

/// @brief Structured best-effort partial-failure warning line.
[[nodiscard]] inline std::string thread_spec_warning_line(const runtime::ThreadApplyReport& report,
                                                          std::string_view thread = "main") {
    return std::format("event=thread_spec_warning thread={} requested={} applied={} failed={} "
                       "rollback_failed={} first_error={} rt_sched_applied={} rt_sched_failed={}",
                       thread, report.requested(), report.applied(), report.failed(),
                       report.rollback_failed(), core::to_string(report.first_error()),
                       rt_sched_applied(report), rt_sched_failed(report));
}

/// @brief Structured required-failure error line.
[[nodiscard]] inline std::string thread_spec_failed_line(const runtime::ThreadApplyReport& report,
                                                         std::string_view thread = "main") {
    return std::format("event=thread_spec_failed thread={} requested={} applied={} failed={} "
                       "rollback_failed={} first_error={} rt_sched_applied={} rt_sched_failed={}",
                       thread, report.requested(), report.applied(), report.failed(),
                       report.rollback_failed(), core::to_string(report.first_error()),
                       rt_sched_applied(report), rt_sched_failed(report));
}

/// @brief Structured runtime placement summary line.
[[nodiscard]] inline std::string runtime_placement_line(const runtime::ThreadApplyReport& report,
                                                        bool mlock_applied) {
    return std::format("event=runtime_placement thread=main rt_sched_applied={} "
                       "rt_sched_failed={} mlock_applied={}",
                       rt_sched_applied(report), rt_sched_failed(report), mlock_applied);
}

/// @brief Best-effort `mlockall(MCL_CURRENT | MCL_FUTURE)` attempt.
///
/// @return `true` only on Linux when the call succeeds.
[[nodiscard]] inline bool try_mlock_memory() noexcept {
#if defined(__linux__)
    return ::mlockall(MCL_CURRENT | MCL_FUTURE) == 0;
#else
    return false;
#endif
}

/// @brief Validate one raw thread-spec field strictly before tolerant parsing.
///
/// @param document Parsed configuration object.
/// @param key Field name (`main_thread`, `bg_thread`, ...).
/// @param base Staging spec seeded with the field's current/default value.
/// @return `true` when the field is absent or parses completely; `false` for a
///         non-object or any invalid field (for example priority 200).
[[nodiscard]] inline bool strict_thread_field(const nlohmann::json& document, const char* key,
                                              const runtime::ThreadSpec& base) noexcept {
    const auto it = document.find(key);
    if (it == document.end()) {
        return true;
    }
    runtime::ThreadSpec staging = base;
    return runtime::parse_thread_spec_json(*it, staging);
}

/// @brief Validate an optional raw boolean field strictly.
[[nodiscard]] inline bool strict_bool_field(const nlohmann::json& document,
                                            const char* key) noexcept {
    const auto it = document.find(key);
    return it == document.end() || it->is_boolean();
}

} // namespace nexigen::tools::daemon_placement
