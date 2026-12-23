// nexigen::logging — variadic, virtual-free fan-out logger (design D16;
// format/multi-producer rework: change add-serialization-and-wait-free-
// logging, design D3/D10; spec logging/composite-logger).
//
// CompositeLogger<Loggers...> stores its members in the shared
// core::sink_pack::Fanout<Loggers...> pack and forwards every operation
// through C++23 fold expressions: no virtual table and no runtime dispatch —
// each member call is statically resolved and inlined. The composite
// itself satisfies concepts::Logger (static_assert pinned at the bottom of
// this file), so composites nest freely. Variadic packs forward VERBATIM:
// the wrapper and argument pack are passed to every member, each member
// packs into its own shards (spec: "Every sink receives every accepted
// record").
//
// (logging-composite-fanout) Member storage, index/type access and ordered
// iteration come from the same shared pack behind the metrics/tracing/chrono
// composites; this module keeps only the stateful level tree, the delivery
// surface and the diagnostic formats.
//
// Level policy (spec "Level control propagation"):
//   - set_level() stores the composite's own threshold AND folds it through
//     every member (one call re-thresholds the whole tree).
//   - log()/conveniences short-circuit on the composite's OWN level (a
//     sub-threshold call never reaches any member), then fan out to every
//     member — each member re-applies its own filter, preserving per-sink
//     policies configured through get<I>()/get<T>().
//   - level() reports the composite's stored threshold.
//
// Member access: get<Index>() / get<Type>() return references for runtime
// reconfiguration. Type form requires the type to appear exactly once;
// out-of-range indices and absent/duplicated types fail at compile time via
// static_assert (spec "Invalid access rejected at compile time").
//
// Empty pack (CompositeLogger<>) is a valid silent logger: every record call
// returns normally and emits nothing (spec "Empty composite is valid").
//
// MULTI-PRODUCER CONTRACT (spec logging/multi-producer): any number of
// threads (bounded by each member's MaxThreads) may call log()/conveniences
// on the composite — fan-out preserves each async member's per-thread shard
// contract (and member rings are non-movable, so the composite is too).
// level() and every get<>()-accessor read relaxed SNAPSHOTS (diagnostics and
// configuration, not synchronization); flush() is the control-plane barrier
// across all members, outside the never-block guarantee of record methods.
//
// DROP SEMANTICS (record methods return void): each member counts its own
// drops in its own dropped() snapshot. The composite additionally folds every
// member's cumulative snapshot and pending count into aggregate dropped() and
// pending() diagnostics when every member provides them; get<>() remains the
// way to inspect an individual member's pending cells. The record methods add
// no per-call reporting surface of their own — the old last-failure fold
// disappears together with the Status return type.
#pragma once

#include <cstddef>
#include <concepts>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <nexigen/core/result.hpp>
#include <nexigen/core/sink_pack.hpp>
#include <nexigen/logging/concepts/logger_concept.hpp>
#include <nexigen/logging/concepts/suspendable_logger_concept.hpp>
#include <nexigen/logging/format_param.hpp>
#include <nexigen/logging/level_control.hpp>
#include <nexigen/logging/logger_convenience.hpp>
#include <nexigen/logging/dropped_stats.hpp>
#include <nexigen/core/log_level.hpp>

namespace nexigen::logging {

/// @brief Variadic, virtual-free fan-out over heterogeneous conforming loggers.
///
/// Stores its members in `core::sink_pack::Fanout<Loggers...>` and forwards
/// every operation through C++23 fold expressions in pack order — no virtual
/// table and no runtime dispatch, so each member call is statically resolved
/// and inlinable. The composite itself satisfies `concepts::Logger`, so
/// composites nest freely and fan-out reaches every leaf. Variadic packs are
/// forwarded verbatim: the wrapper and the argument pack reach every member,
/// which then packs into its own shards.
///
/// `set_level()` stores the composite's own threshold and folds it through every
/// member (one call re-thresholds the whole tree); record calls short-circuit on
/// the composite's own level and then fan out, each member re-applying its own
/// filter. `flush()` drains all members and surfaces the first failure.
///
/// Any number of threads (bounded by each member's `MaxThreads`) may call the
/// record methods; `level()` reads the composite's relaxed cell and the
/// `get<>()` accessors hand out references for reconfiguration.
/// Non-copyable and non-movable because member rings are address-pinned.
///
/// @tparam Loggers Sinks satisfying `concepts::Logger`; the pack may be empty,
///         in which case every record call returns normally and emits nothing.
/// @note Spec `logging/composite-logger`, requirement "Virtual-free fan-out
///       composition".
/// @note Spec `logging/composite-logger`, requirement "Level control propagation".
/// @note Spec `logging/multi-producer`, requirement "Pre-allocated per-thread
///       shard array".
template <concepts::Logger... Loggers>
class CompositeLogger final : public core::sink_pack::Fanout<Loggers...>,
                              public detail::LoggerConvenience<CompositeLogger<Loggers...>> {
    static_assert((std::is_default_constructible_v<Loggers> && ...),
                  "composite members must be default-constructible (tuple-built)");

    /// @brief The composite's own relaxed threshold cell.
    detail::LevelControl level_{};

public:
    /// @brief Construct every member default-constructed; `initialize()` them
    ///        individually through `get<>()` before logging.
    CompositeLogger() noexcept = default;
    /// @brief Copy construction is deleted; member rings are address-pinned.
    CompositeLogger(const CompositeLogger&) = delete;
    /// @brief Copy assignment is deleted; member rings are address-pinned.
    CompositeLogger& operator=(const CompositeLogger&) = delete;
    /// @brief Move construction is deleted; member rings are address-pinned.
    CompositeLogger(CompositeLogger&&) = delete;
    /// @brief Move assignment is deleted; member rings are address-pinned.
    CompositeLogger& operator=(CompositeLogger&&) = delete;

    /// @brief Store the composite threshold and propagate it to every member.
    ///
    /// One call re-thresholds the whole tree: the composite's own cell is written
    /// first, then every member is visited in pack order. Per-member filters still
    /// apply per sink afterwards, so a member raised through `get<>()` keeps its
    /// stricter policy.
    ///
    /// @param new_level Threshold installed on the composite and on every member.
    /// @note Spec `logging/composite-logger`, requirement "Level control
    ///       propagation", scenario "One call moves the whole tree".
    void set_level(core::LogLevel new_level) noexcept {
        level_.set_level(new_level);
        this->for_each([new_level](auto& lg) noexcept { lg.set_level(new_level); });
    }
    /// @brief Read the composite's own stored threshold.
    ///
    /// @return The level installed by the last `set_level()` on this composite;
    ///         members may hold different thresholds.
    [[nodiscard]] core::LogLevel level() const noexcept { return level_.level(); }

    /// @brief Bind one meter to every member.
    ///
    /// Cold control-plane call, made once after the metric provider starts: the
    /// borrowed meter is forwarded to every member in pack order and each member
    /// publishes its own immutable counter table. A member without counters
    /// (`NullLogger`, or a `core::NullMeter` instantiation) accepts the call as a
    /// no-op. With an empty pack the result is OK.
    ///
    /// @tparam Meter Meter type supplied by the caller.
    /// @param meter Borrowed meter, or `nullptr` to leave counters unpublished.
    /// @return OK when every member accepted the binding, otherwise the status of
    ///         the first rejecting member. Never inspect it via `.value()`.
    /// @note Spec `logging/composite-logger`, requirement "Meter binding fans out
    ///       to every member" and requirement "Meter binding keeps the first
    ///       member failure".
    template <class Meter> [[nodiscard]] core::Status bind_meter(Meter* meter) noexcept {
        core::Status result{};
        this->for_each([&result, meter](auto& lg) noexcept {
            result = core::sink_pack::combine(result, lg.bind_meter(meter));
        });
        return result;
    }

    /// @brief Short-circuit on the composite level, then fan out statically.
    ///
    /// A call at or below `Off`, or below the composite's active level, returns
    /// without touching any member (bounded, no ring traffic). Otherwise every
    /// member is invoked exactly once, in pack order, with the same wrapper and
    /// the same forwarded argument pack.
    ///
    /// @tparam Args Argument types deduced from the trailing values; the same pack
    ///         reaches each member.
    /// @param record_level Severity carried by the record.
    /// @param fmt Checked format literal plus the caller's source location.
    /// @param args Values forwarded unchanged to each member in declaration order.
    /// @note Spec `logging/composite-logger`, requirement "Virtual-free fan-out
    ///       composition": every sink receives every accepted record.
    /// @note Spec `logging/logger-concept`, requirement "Drop reporting moves to
    ///       snapshots": record methods return `void`.
    template <class... Args>
    void log(core::LogLevel record_level, detail::format_param_t<Args...> fmt,
             Args&&... args) noexcept {
        const core::LogLevel active = level_.level();
        if (active == core::LogLevel::Off || record_level < active) {
            return; // bounded short-circuit: folds never run (spec)
        }
        this->for_each(
            [&](auto& lg) noexcept { lg.log(record_level, fmt, std::forward<Args>(args)...); });
    }

    /// @brief Control-plane barrier across every member.
    ///
    /// Every member is flushed (no short-circuiting) and the FIRST failure wins:
    /// an OK from a later member never masks an earlier rejection. With an empty
    /// pack the result is OK.
    ///
    /// @return OK when every member drained cleanly, otherwise the status of the
    ///         first failing member. Never inspect it via `.value()`.
    /// @warning Not a hot-path call: it may block in each member's barrier.
    /// @note Spec `logging/composite-logger`, requirement "Virtual-free fan-out
    ///       composition".
    [[nodiscard]] core::Status flush() noexcept {
        // Shared first-failure combination (parity with the metrics/tracing/
        // chrono composites): every member is still flushed.
        core::Status result{};
        this->for_each([&result](auto& lg) noexcept {
            result = core::sink_pack::combine(result, lg.flush());
        });
        return result;
    }

    /// @brief Fold every member's cumulative drop snapshot into one total.
    ///
    /// Each member is visited in pack order and its `dropped()` accumulated with
    /// `DroppedStats::operator+=`, so every field (and `total()`) is the sum of
    /// the members' same field. The empty pack returns an all-zero snapshot and
    /// `NullLogger` contributes zeros.
    ///
    /// The method is constrained: it exists only when every member provides
    /// `dropped()` with the `(const) noexcept -> DroppedStats` shape. A member
    /// without that snapshot keeps the rest of the logger surface but makes this
    /// aggregate unavailable at compile time (a `requires`-expression check is a
    /// compile-time error, not a runtime zero).
    ///
    /// @return Aggregated cumulative drop snapshot across all members.
    /// @note Cold path only; values are relaxed snapshots and may belong to
    ///       slightly different instants.
    /// @note Spec `logging/composite-logger`, requirement "Composite exposes
    ///       aggregated diagnostics".
    [[nodiscard]] DroppedStats dropped() const noexcept
        requires(requires(const Loggers& lg) {
            { lg.dropped() } noexcept -> std::same_as<DroppedStats>;
        } && ...)
    {
        DroppedStats total{};
        this->for_each([&total](const auto& lg) noexcept { total += lg.dropped(); });
        return total;
    }

    /// @brief Fold every member's pending-record count into one total.
    ///
    /// Each member is visited in pack order and its `pending()` added, so the
    /// result is the number of records still queued across the whole tree. The
    /// empty pack returns zero and `NullLogger` contributes zero. Use `get<>()`
    /// when an individual member's pending cells must be inspected.
    ///
    /// The method is constrained exactly like `dropped()`: it exists only when
    /// every member provides `pending()` with the `(const) noexcept ->
    /// std::size_t` shape; otherwise the aggregate call is a compile-time error.
    ///
    /// @return Sum of every member's pending-record count.
    /// @note Cold path only; relaxed snapshots.
    /// @note Spec `logging/composite-logger`, requirement "Composite exposes
    ///       aggregated diagnostics".
    [[nodiscard]] std::size_t pending() const noexcept
        requires(requires(const Loggers& lg) {
            { lg.pending() } noexcept -> std::same_as<std::size_t>;
        } && ...)
    {
        std::size_t total = 0U;
        this->for_each([&total](const auto& lg) noexcept { total += lg.pending(); });
        return total;
    }

    /// @brief Fold every member's cumulative skipped-record count into one total.
    ///
    /// Each member is visited in pack order and its `skipped_records()` added.
    /// The empty pack returns zero and `NullLogger` contributes zero. The
    /// method exists only when every member provides the `(const) noexcept ->
    /// std::size_t` snapshot; a member without it makes this aggregate
    /// unavailable at compile time.
    ///
    /// @return Sum of every member's skipped/truncated record count.
    /// @note Cold path only; cumulative snapshots.
    /// @note Spec `logging/composite-logger`, requirement "Composite aggregates
    ///       diagnostic snapshots".
    [[nodiscard]] std::size_t skipped_records() const noexcept
        requires(requires(const Loggers& lg) {
            { lg.skipped_records() } noexcept -> std::same_as<std::size_t>;
        } && ...)
    {
        std::size_t total = 0U;
        this->for_each([&total](const auto& lg) noexcept { total += lg.skipped_records(); });
        return total;
    }

    /// @brief Return the first non-empty member flush diagnostic in pack order.
    ///
    /// The empty pack and a pack of empty diagnostics return an empty view.
    /// The returned view is borrowed from the member and remains valid while the
    /// composite owns that member. The method exists only when every member
    /// provides the `(const) noexcept -> std::string_view` snapshot.
    ///
    /// @return First non-empty member flush diagnostic, or an empty view.
    /// @note Cold path only.
    /// @note Spec `logging/composite-logger`, requirement "Composite aggregates
    ///       diagnostic snapshots".
    [[nodiscard]] std::string_view flush_diagnostic() const noexcept
        requires(requires(const Loggers& lg) {
            { lg.flush_diagnostic() } noexcept -> std::same_as<std::string_view>;
        } && ...)
    {
        std::string_view result{};
        this->for_each([&result](const auto& lg) noexcept {
            if (result.empty()) {
                result = lg.flush_diagnostic();
            }
        });
        return result;
    }

    /// @brief Return the first non-empty member startup diagnostic in pack order.
    ///
    /// The empty pack and a pack of empty diagnostics return an empty view. The
    /// view is borrowed from the member and remains valid while the composite
    /// owns it. The method exists only when every member provides the `(const)
    /// noexcept -> std::string_view` snapshot.
    ///
    /// @return First non-empty member startup diagnostic, or an empty view.
    /// @note Cold path only.
    /// @note Spec `logging/composite-logger`, requirement "Composite aggregates
    ///       diagnostic snapshots".
    [[nodiscard]] std::string_view startup_diagnostic() const noexcept
        requires(requires(const Loggers& lg) {
            { lg.startup_diagnostic() } noexcept -> std::same_as<std::string_view>;
        } && ...)
    {
        std::string_view result{};
        this->for_each([&result](const auto& lg) noexcept {
            if (result.empty()) {
                result = lg.startup_diagnostic();
            }
        });
        return result;
    }

    /// @brief Quiesce every member, keeping the composite object alive.
    ///
    /// Every member is quiesced exactly once in pack order; a failing member does
    /// not starve the others and the first failure is returned. With an empty pack
    /// the result is OK. The composite's own level and stored members stay alive.
    ///
    /// @return OK when every member quiesced cleanly, otherwise the status of the
    ///         first failing member.
    /// @warning Cold path only; each member may block on its final drain.
    /// @note Spec `logging/logger-quiescence`, requirement "Quiescable logger
    ///       contract", scenario "Composite quiesces every member".
    [[nodiscard]] core::Status quiesce() noexcept {
        core::Status result{};
        this->for_each([&result](auto& lg) noexcept {
            result = core::sink_pack::combine(result, lg.quiesce());
        });
        return result;
    }

    /// @brief Suspend every member without terminating the composite.
    ///
    /// Exists only when every member models `concepts::SuspendableLogger`.
    /// Each member drains accepted records, stops/joins its worker and releases
    /// transport handles; the first failure is returned after visiting all.
    /// @return OK when every member suspended cleanly, otherwise the first failure.
    [[nodiscard]] core::Status suspend() noexcept
        requires(concepts::SuspendableLogger<Loggers> && ...)
    {
        core::Status result{};
        this->for_each([&result](auto& lg) noexcept {
            result = core::sink_pack::combine(result, lg.suspend());
        });
        return result;
    }

    /// @brief Resume every member after suspension with its original config.
    ///
    /// Exists only when every member models `concepts::SuspendableLogger`.
    /// @return OK when every member resumed cleanly, otherwise the first failure.
    [[nodiscard]] core::Status resume() noexcept
        requires(concepts::SuspendableLogger<Loggers> && ...)
    {
        core::Status result{};
        this->for_each([&result](auto& lg) noexcept {
            result = core::sink_pack::combine(result, lg.resume());
        });
        return result;
    }

    /// @brief Render the whole tree for cold-path diagnostics.
    ///
    /// @return The composite's own level and member count, followed by each
    ///         member's `to_string()` in pack order (nested composites recurse).
    /// @note Mandate 9 (`to_string`), and spec `logging/composite-logger`,
    ///       requirement "Composite logger diagnostic string"; only snapshot
    ///       queries are touched, never hot-path state.
    [[nodiscard]] std::string to_string() const {
        std::string out = "CompositeLogger(level=" + std::string(core::to_string(level_.level())) +
                          ", members=" + std::to_string(sizeof...(Loggers));
        this->for_each([&out](const auto& lg) { out += ", [" + lg.to_string() + "]"; });
        out += ")";
        return out;
    }
};

/// @brief Free helper mirroring `CompositeLogger::to_string`.
///
/// @tparam Loggers Member pack of the composite being dumped.
/// @param logger Instance to render; only snapshot queries are issued.
/// @return The same text as `logger.to_string()`.
/// @note Mandate 9 (`to_string`).
template <class... Loggers>
[[nodiscard]] std::string to_string(const CompositeLogger<Loggers...>& logger) {
    return logger.to_string();
}

static_assert(concepts::Logger<CompositeLogger<>>,
              "empty composite must satisfy the Logger contract (spec scenario)");

} // namespace nexigen::logging
