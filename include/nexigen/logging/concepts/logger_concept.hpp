// nexigen::logging — the Logger contract (design D3; unified onto
// core::concepts::Logger by change unify-core-concepts).
//
// The shape lives in core; logging supplies its format wrapper so the concept
// checks the real variadic signatures.
#pragma once
#include <concepts>
#include <nexigen/core/error_code.hpp>
#include <nexigen/core/result.hpp>

#include <nexigen/core/concepts/logger_concept.hpp>
#include <nexigen/logging/format_with_location.hpp>

namespace nexigen::logging::concepts {

/// @brief Structural C++23 contract every `nexigen::logging` sink satisfies.
///
/// An alias of `core::concepts::Logger<T, FormatWithLocation>`: runtime
/// threshold control, the explicit-level variadic entry, the six severity
/// conveniences, and the control-plane `flush()` barrier.
///
/// @tparam T Type under test.
/// @note Spec `logging/logger-concept`, requirement "Logger concept core
///       surface".
template <class T>
concept Logger = core::concepts::Logger<T, FormatWithLocation>;

} // namespace nexigen::logging::concepts

// nexigen::logging — the quiescence contract for loggers (change
// keep-telemetry-handles-valid-until-infrastructure-destruction;
// spec logging/logger-quiescence).
//
// Quiescence is deliberately NOT part of `concepts::Logger`: the record surface
// is shared by every logger, while "stop the consumer for good" is a lifecycle
// concern the infrastructure needs only from the loggers it owns. Keeping it
// separate avoids forcing test doubles and non-app loggers to grow a stop
// operation they never use.

namespace nexigen::logging::concepts {

/// @brief Structural contract for a logger that can be stopped for good.
///
/// A conforming logger offers `quiesce() noexcept` returning `core::Status`.
/// The call flushes accepted records, stops and joins the consumer, closes the
/// sink, and keeps the logger object alive; a repeated call is harmless.
///
/// @tparam T Candidate logger type.
/// @note Spec `logging/logger-quiescence`, requirement "Quiescable logger
///       contract".
template <class T>
concept QuiescableLogger = requires(T& logger) {
    { logger.quiesce() } noexcept -> std::same_as<core::Status>;
};

} // namespace nexigen::logging::concepts

// nexigen::logging — suspend/resume lifecycle contract for fork-safe loggers
// (spec logging/composite-logger, requirement "Composite logger suspend and
// resume for fork safety").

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
