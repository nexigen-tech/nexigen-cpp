// nexigen::exec — resource admission control (change resource-admission-control;
// spec exec/admission-control).
//
// COLD PATH ONLY. Admission runs once at manifest validation, before any
// process starts, and never allocates or blocks on a producer or worker hot
// path.
#pragma once

#include <nexigen/core/result.hpp>
#include <nexigen/exec/resource/host_capacity.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>

namespace nexigen::exec {

/// @brief Reject a suite whose declared budgets exceed host capacity.
///
/// The manifest's resource-group budgets are admitted against `capacity`:
///
/// - **CPU**: for every CPU index, the sum of `cpu_quota_us / cpu_period_us`
///   over budgeted groups whose CPU set is empty or contains that index must
///   not exceed `1.0`. A group with an empty CPU set is charged to every CPU;
///   a pinned group is charged to each CPU it names.
/// - **Memory**: the sum of `memory_max_mb` over budgeted groups, in bytes,
///   must not exceed `capacity.memory_bytes`.
///
/// Syntax validation stays in `validate_suite_manifest`; admission is an
/// additive gate over the already-validated resource groups.
///
/// @param manifest Suite manifest with syntactically valid resource groups.
/// @param capacity Effective host capacity (host or manifest override).
/// @return Success when every budget fits, otherwise `InvalidArgument`.
/// @note Cold path only; no allocation on a hot path and no I/O.
/// @note Spec `exec/admission-control`, requirement "CPU budgets are admitted
///       per CPU".
/// @note Spec `exec/admission-control`, requirement "Memory budgets are
///       admitted against host memory".
[[nodiscard]] core::Status validate_admission(const SuiteManifest& manifest,
                                              const HostCapacity& capacity) noexcept;

} // namespace nexigen::exec
