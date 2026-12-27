// nexigen::core — the full asynchronous-logger contract (change
// unify-core-concepts; spec core/concepts "Logger concept").
//
// The format wrapper is a template parameter supplied by the logger module, so
// the concept checks the real `log(LogLevel, Format<Args...>, Args&&...)` and
// convenience signatures instead of only literal call shapes, while core names
// no logging type.
#pragma once

#include <concepts>
#include <cstdint>
#include <expected>
#include <string_view>
#include <type_traits>
#include <utility>

namespace nexigen::core {

enum class ErrorCode : std::uint8_t;
enum class LogLevel : std::uint8_t;
struct DiagnosticEvent;

} // namespace nexigen::core

namespace nexigen::core::concepts {

/// @brief Structural contract for an asynchronous logger.
///
/// Requires runtime threshold control, the explicit-level variadic entry, the
/// six severity conveniences, and the control-plane flush barrier. Record
/// members are `noexcept` and return `void`; only `flush()` returns
/// `core::Status`.
///
/// @tparam T Candidate logger type.
/// @tparam Format Format-wrapper template the logger accepts, for example
///         `nexigen::logging::FormatWithLocation`.
/// @note Spec `core/concepts`, requirement "Logger concept".
/// @note Spec `logging/logger-concept`, requirement "Logger concept core
///       surface" and requirement "Logger concept convenience methods".
template <class T, template <class...> class Format>
concept Logger = requires(T t, const T ct, LogLevel level) {
    { t.set_level(level) } noexcept -> std::same_as<void>;
    { ct.level() } noexcept -> std::same_as<LogLevel>;

    { t.log(level, std::declval<Format<>>()) } noexcept -> std::same_as<void>;
    { t.log(level, std::declval<Format<int>>(), 1) } noexcept -> std::same_as<void>;

    { t.verbose(std::declval<Format<>>()) } noexcept -> std::same_as<void>;
    { t.debug(std::declval<Format<>>()) } noexcept -> std::same_as<void>;
    { t.info(std::declval<Format<>>()) } noexcept -> std::same_as<void>;
    { t.warning(std::declval<Format<>>()) } noexcept -> std::same_as<void>;
    { t.error(std::declval<Format<>>()) } noexcept -> std::same_as<void>;
    { t.fatal(std::declval<Format<>>()) } noexcept -> std::same_as<void>;
    { t.info(std::declval<Format<int>>(), 1) } noexcept -> std::same_as<void>;

    { t.flush() } noexcept -> std::same_as<std::expected<void, ErrorCode>>;
};

} // namespace nexigen::core::concepts

// nexigen::core — diagnostics consumer concept (change
// add-telemetry-diagnostics; spec core/diagnostics).
//
// Deliberately narrow: a diagnostics logger is not the application Logger and
// carries no format wrapper, so chrono (L1) and the telemetry providers can
// accept it without depending on the logging module.

namespace nexigen::core::concepts {

/// @brief A type that accepts one diagnostic event without throwing.
///
/// @tparam T Candidate consumer type.
/// @note Spec `core/diagnostics`, requirement "Diagnostic binding and logger
///       concept".
template <class T>
concept DiagnosticLogger = requires(T& logger, const DiagnosticEvent& event) {
    { logger.diagnostic(event) } noexcept;
};

} // namespace nexigen::core::concepts

// nexigen::core — the minimal level-aware logger contract (change
// unify-core-concepts; spec core/concepts "Level logger concept").
//
// Deliberately narrower than nexigen::logging::concepts::Logger: one noexcept
// call that takes a level and a rendered message. Workers and services that
// only emit diagnostics can accept this shape without depending on the logging
// module or on another service module.

namespace nexigen::core::concepts {

/// @brief A level/message logger accepting one noexcept call.
///
/// The worker-side contract: no virtual dispatch, no formatting machinery, no
/// allocation required by the concept. A richer logger may satisfy it in
/// addition to its own module contract.
///
/// @tparam T Candidate logger type.
/// @note Spec `core/concepts`, requirement "Level logger concept".
template <class T>
concept LevelLogger = requires(T& logger, LogLevel level, std::string_view message) {
    { logger.log(level, message) } noexcept -> std::same_as<void>;
};

} // namespace nexigen::core::concepts

// nexigen::core — the payload contract shared by modules that exchange plain
// bytes (change unify-core-concepts; spec core/concepts "Message concept").
//
// Satisfied exactly when std::is_trivially_copyable_v<T> holds. Pointers,
// virtual tables, and owning members are rejected at compile time; a payload
// must survive a zero-copy shared-memory exchange unchanged.

namespace nexigen::core::concepts {

/// @brief Payload contract for shared-memory value types.
///
/// Satisfied exactly when `std::is_trivially_copyable_v<T>` holds. Naming the
/// concept in `core` lets consumers in different modules state the same
/// constraint without depending on the module that transports the bytes.
///
/// @tparam T Candidate payload type.
/// @note Spec `core/concepts`, requirement "Message concept".
template <class T>
concept Message = std::is_trivially_copyable_v<T>;

} // namespace nexigen::core::concepts

// nexigen::core — one sink delivery contract for every module that pushes
// records to a consumer (change unify-core-concepts; spec core/sink-concepts).
//
// The event type is supplied by the module, so core owns the shape while the
// domain type stays where it belongs. Sinks are cold-path consumers: both
// callbacks are noexcept and return core::Status.

namespace nexigen::core::concepts {

/// @brief Structural contract for a consumer of one record type.
///
/// A model type accepts one event through `on_event()` and finishes pending
/// work through `flush()`. No virtual functions are required; modules may
/// consume a sink through templates or a function-pointer binding.
///
/// @tparam S Sink type under test.
/// @tparam Event Record type the sink consumes.
/// @note Spec `core/sink-concepts`, requirement "Sink delivery contract".
template <class S, class Event>
concept Sink = requires(S& sink, const Event& event) {
    { sink.on_event(event) } noexcept -> std::same_as<std::expected<void, ErrorCode>>;
    { sink.flush() } noexcept -> std::same_as<std::expected<void, ErrorCode>>;
};

/// @brief Sink contract for consumers that own setup and teardown.
///
/// Extends `Sink` with `start()` returning `core::Status` and a plain
/// `stop()`.
///
/// @tparam S Sink type under test.
/// @tparam Event Record type the sink consumes.
/// @note Spec `core/sink-concepts`, requirement "Lifecycle sink contract".
template <class S, class Event>
concept LifecycleSink = Sink<S, Event> && requires(S& sink) {
    { sink.start() } noexcept -> std::same_as<std::expected<void, ErrorCode>>;
    { sink.stop() } noexcept;
};

} // namespace nexigen::core::concepts
