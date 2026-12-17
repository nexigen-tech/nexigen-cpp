/// @file
/// @brief Umbrella for the COM-free infrastructure policies.
///
/// The policy headers are declaration surfaces: they name the concrete logging,
/// metrics and tracing component types through the shared forward declarations
/// in `nexigen/app/telemetry_identity.hpp` and declare the static hooks, while
/// the hook bodies and JSON definitions live in the installed definitions-support
/// headers (`app/detail/policies_impl.hpp` and
/// `app/detail/iceoryx2_policy_impl.hpp`). Including a policy header therefore
/// does not pull the concrete sinks, settings trees or JSON parser into a
/// consumer's translation unit.
///
/// @note The iceoryx2 policy is intentionally not included here because it
///       requires `NEXIGEN_ENABLE_COM=ON` and the `*_com` link targets.
#pragma once

#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/app/policies/file_policy.hpp>
#include <nexigen/app/policies/null_policy.hpp>
