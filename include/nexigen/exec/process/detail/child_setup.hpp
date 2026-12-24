// nexigen::exec — cold-path child setup primitives (change
// raise-aggregate-coverage, task 3.2).
//
// These functions run in the forked application child immediately before
// `exec`. They are pure cold-path syscall wrappers: no threads, no allocation
// on a hot path. Kept in a detail header so unit tests can exercise the
// success and failure branches in-process instead of relying on libgcov data
// from forked children.
#pragma once

#include <string>
#include <vector>

#include <nexigen/core/result.hpp>
#include <nexigen/exec/control/start_options.hpp>

namespace nexigen::exec::detail {

/// @brief Verify the configured executable digest before anything is created.
/// @param command Executable followed by arguments; must be non-empty.
/// @param options Start options carrying the expected SHA-256, if any.
/// @return Success when no digest is required or it matches; otherwise
///         `SecurityError`.
[[nodiscard]] core::Status verify_executable_trust(const std::vector<std::string>& command,
                                                   const StartOptions& options) noexcept;

/// @brief Create the configured working directory, if one is set.
/// @param options Start options.
/// @return Success, or the directory-creation error.
[[nodiscard]] core::Status prepare_working_directory(const StartOptions& options) noexcept;

/// @brief Child setup status: the cgroup join failed.
inline constexpr int kChildSetupCgroupFailed = 11;
/// @brief Child setup status: accounting-only cgroup join failed (non-fatal).
inline constexpr int kChildSetupCgroupAccountingDegraded = 13;

/// @brief Move the child into its prepared cgroup.
/// @param options Start options carrying `cgroup_path`.
/// @return 0 on success, 11 when the cgroup file cannot be opened or written.
[[nodiscard]] int apply_child_cgroup(const StartOptions& options) noexcept;

/// @brief Join the cgroup, drop capabilities and credentials.
/// @param options Start options.
/// @return 0 on success, 13 for an accounting-only degraded join that still
///         continued, otherwise the first failing setup step's code.
[[nodiscard]] int apply_child_privileged_setup(const StartOptions& options) noexcept;

/// @brief Drop `CAP_SYS_NICE` from the bounding set unless RT priority is opted in.
/// @param options Start options.
/// @return 0 on success, 12 when the capability drop fails.
[[nodiscard]] int apply_child_capabilities(const StartOptions& options) noexcept;

/// @brief Drop to the configured user and group.
/// @param options Start options carrying `uid`/`gid`.
/// @return 0 on success, otherwise 7–10 for the failing drop step.
[[nodiscard]] int apply_child_credentials(const StartOptions& options) noexcept;

/// @brief Apply the child-only resource limits (working directory, address space).
/// @param options Start options.
/// @return 0 on success, 5 on `chdir`, 6 on `setrlimit`.
[[nodiscard]] int apply_child_resources(const StartOptions& options) noexcept;

} // namespace nexigen::exec::detail
