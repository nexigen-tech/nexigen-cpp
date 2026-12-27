// nexigen::logging — shared cold-path helpers for the async loggers' settings
// mapping, validation and diagnostics (change dedupe-logging-cold-path, design
// D1-D3).
//
// ConsoleLogger, FileLogger and Iceoryx2Logger each carried the same
// settings→config prefix, the same background-pool rule, the same
// throttle validation and the same capacity-check-plus-apply sequence. This
// header holds those helpers once so a cross-cutting fix lands in one place.
//
// Everything here is internal (`detail`) and cold path only: initialization,
// validation and `to_string()`. Nothing here touches a producer hot path or the
// worker drain loop. Placement is resolved by callers into the canonical
// `worker_thread` `ThreadSpec`; no background-pool fallback lives here.
#pragma once

#include <cstddef>
#include <string_view>
#include <utility>

#include <nexigen/core/result.hpp>
#include <nexigen/logging/settings.hpp>

namespace nexigen::logging::detail {

/// @brief Run the shared settings→validated-config sequence.
///
/// Folds the compile-time capacity check and the validated settings factory
/// so every logger's `initialize(const Settings&)` overload keeps one
/// mapping path. The factory produces the immutable config directly.
///
/// @tparam ShardCapacity Compile-time shard ring capacity of the target logger.
/// @tparam MaxThreads Compile-time producer slot count of the target logger.
/// @tparam MessageCapacity Compile-time inline message capacity of the target logger.
/// @tparam ValidatedConfig Immutable validated config type to populate.
/// @tparam Factory Callable `(const Settings&, std::string_view*) ->
/// core::Result<ValidatedConfig>`.
/// @param settings Merged settings produced by `load_logging_settings`.
/// @param out Destination validated config, assigned only on success.
/// @param factory Factory mapping settings to the validated config.
/// @param reason Optional failure field token output.
/// @return Capacity or mapping error, otherwise an empty status.
/// @note Cold path only.
template <std::size_t ShardCapacity, std::size_t MaxThreads, std::size_t MessageCapacity,
          class Config, class Factory>
[[nodiscard]] core::Status map_validated_settings(const Settings& settings,
                                                  core::Result<Config>& out, Factory&& factory,
                                                  std::string_view* reason = nullptr) noexcept {
    const core::Status capacity =
        check_capacity<ShardCapacity, MaxThreads, MessageCapacity>(settings);
    if (!capacity) {
        return capacity;
    }
    auto mapped = factory(settings, reason);
    if (!mapped) {
        return std::unexpected(mapped.error());
    }
    out = std::move(*mapped);
    return {};
}

} // namespace nexigen::logging::detail
