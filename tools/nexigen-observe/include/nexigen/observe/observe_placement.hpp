// nexigen::observe — startup plan, lowering-only limits, read-only cgroup audit.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <nexigen/core/result.hpp>
#include <nexigen/observe/observe_config.hpp>

namespace nexigen::observe {

/// @brief Plan of bounded startup memory in bytes (live model + buffers + headroom).
[[nodiscard]] std::uint64_t startup_memory_plan_bytes(const ObserveConfig& config) noexcept;
/// @brief Plan of startup file descriptors.
[[nodiscard]] std::uint32_t startup_fd_plan(const ObserveConfig& config) noexcept;

/// @brief Validate inherited cgroup v2 attributes read-only (expected path/limits).
[[nodiscard]] core::Status audit_inherited_cgroup(const ObserveConfig& config,
                                                  const std::string& proc_root,
                                                  const std::string& cgroup_root,
                                                  std::string& error) noexcept;

/// @brief Reject RT role specs when inherited `cpu.max` has a finite quota.
[[nodiscard]] core::Status validate_rt_cgroup(const ObserveConfig& config,
                                              const std::string& proc_root,
                                              const std::string& cgroup_root,
                                              std::string& error) noexcept;

/// @brief Validate plan/hard limits and lower `RLIMIT_AS`/`RLIMIT_NOFILE` only.
[[nodiscard]] core::Status apply_resource_limits(const ObserveConfig& config,
                                                 std::string& error) noexcept;

/// @brief Apply `threads.main` to the calling thread (BestEffort warns, Required aborts).
[[nodiscard]] core::Status apply_main_thread_spec(const ObserveConfig& config, std::string& warning,
                                                  std::string& error);

/// @brief Describe a startup report as a bounded warning string.
[[nodiscard]] std::string thread_report_warning(std::string_view role,
                                                const runtime::ThreadApplyReport& report);

/// @brief Read an inherited cgroup v2 `cpu.max` (0 = unbounded; false on read failure).
[[nodiscard]] bool read_cpu_max(const std::string& proc_root, const std::string& cgroup_root,
                                std::uint64_t& quota_us, std::uint64_t& period_us,
                                std::string& error) noexcept;

} // namespace nexigen::observe
