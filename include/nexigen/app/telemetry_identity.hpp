// nexigen::app — identity handed to an infrastructure policy (change
// widen-app-id-to-16-bytes; spec app/policies).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/app_id.hpp>

namespace nexigen::app {

/// @brief Application identity passed to the policy hooks.
///
/// `app_name` is the long, human-readable name used by file sinks;
/// `app_id` is the short canonical code carried by the transport frames. The
/// two travel together so a policy never has to guess which one to use. A
/// default-constructed identity carries no name and an unset id, which lets
/// `Iceoryx2Policy` fall back to its compile-time tag.
///
/// The struct is a borrowed cold-path value: `app_name` points at the
/// `Settings` string, and `app_id` is an inline 16-byte value. It is consumed
/// once during `TelemetryCore::initialize` and never stored.
///
/// @note Spec `app/policies`, requirement "Iceoryx2 policy publishes all
///       telemetry as fixed frames".
/// @note Cold path only: constructed once during initialization.
struct TelemetryIdentity {
    std::string_view app_name{}; ///< Long application name (empty = unset).
    core::AppId app_id{};        ///< Canonical 16-byte code (empty = fallback).

    /// @brief Render the identity as a cold-path diagnostic string.
    ///
    /// @return Text naming the application name and identifier.
    /// @note Project mandate 9; allocates, so cold path only.
    [[nodiscard]] std::string to_string() const {
        return "TelemetryIdentity(app_name=\"" + std::string(app_name) + "\", app_id=\"" +
               app_id.to_string() + "\")";
    }
};

/// @brief Free helper mirroring `TelemetryIdentity::to_string()`.
///
/// @param identity Identity to render.
/// @return The same text the member returns.
/// @note Project mandate 9.
[[nodiscard]] inline std::string to_string(const TelemetryIdentity& identity) {
    return identity.to_string();
}

/// @brief Serialize the identity for cold-path diagnostics.
///
/// @param j Destination value.
/// @param identity Identity to serialize.
/// @note Project mandate 10.
void to_json(nlohmann::json& j, const TelemetryIdentity& identity);

} // namespace nexigen::app

/// @brief Shared forward declarations for the infrastructure policy headers.
///
/// The policy declaration headers name these logging, metrics and tracing
/// component types without including their concrete headers or settings trees;
/// the type aliases stay declaration-only until a consumer includes the
/// matching installed definitions-support header.
namespace nexigen::logging {

struct Settings; // NOLINT(bugprone-forward-declaration-namespace)
template <std::size_t ShardCapacity, std::size_t MessageCapacity, std::size_t MaxThreads, class M>
class ConsoleLogger;
template <std::size_t ShardCapacity, std::size_t MessageCapacity, std::size_t MaxThreads, class M>
class FileLogger;
template <std::size_t ShardCapacity, std::size_t MessageCapacity, std::size_t MaxThreads, class M>
class Iceoryx2Logger;
class NullLogger;

} // namespace nexigen::logging

namespace nexigen::metrics {

struct Settings; // NOLINT(bugprone-forward-declaration-namespace)
enum class AccessPolicy : std::uint8_t;
enum class ResetPolicy : std::uint8_t;
using core::ConcurrencyPolicy;
class Meter;
class ConsoleMetricSink;
class JsonFileMetricSink;
class NullMetricSink;
class Iceoryx2MetricSink;
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset> class Counter;
template <typename ValueType, ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
class Gauge;
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
class ExplicitBucketHistogram;

} // namespace nexigen::metrics

namespace nexigen::tracing {

struct Settings; // NOLINT(bugprone-forward-declaration-namespace)
class ConsoleTraceSink;
class JsonFileTraceSink;
class NullTraceSink;
class Iceoryx2TraceSink;
template <std::size_t ShardCapacity, std::size_t MaxThreads> class Tracer;

} // namespace nexigen::tracing
