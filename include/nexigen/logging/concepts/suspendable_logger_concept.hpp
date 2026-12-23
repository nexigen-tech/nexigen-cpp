// nexigen::logging — suspend/resume lifecycle contract for fork-safe loggers
// (spec logging/composite-logger, requirement "Composite logger suspend and
// resume for fork safety").
#pragma once

#include <concepts>

#include <nexigen/core/result.hpp>

namespace nexigen::logging::concepts {

/// @brief Structural contract for a logger that can suspend and resume.
///
/// A conforming logger offers non-terminal `suspend() noexcept` and
/// `resume() noexcept` methods returning `core::Status`. Suspension drains
/// accepted records, joins the worker and releases transport handles; resume
/// recreates/restarts workers with the original configuration.
template <class T>
concept SuspendableLogger = requires(T& logger) {
    { logger.suspend() } noexcept -> std::same_as<core::Status>;
    { logger.resume() } noexcept -> std::same_as<core::Status>;
};

} // namespace nexigen::logging::concepts
