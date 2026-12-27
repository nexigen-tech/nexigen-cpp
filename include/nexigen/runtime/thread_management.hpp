// nexigen::runtime — cold-path CPU placement and background-thread attributes
// (change add-rt-thread-management; spec core/thread-management; moved by
// change split-core-runtime).
//
// CpuSet is a fixed 1024-bit value: it removes the legacy uint64 mask limit
// without introducing heap storage or a dynamic kernel-bitset dependency.
// Conversion, parsing, formatting, and application are initialization-time
// operations; no producer or worker hot path reads this type.
//
// The constexpr value surface stays inline here; the cold, non-template
// definitions are compiled in `src/runtime/thread_management.cpp` (design D3),
// so a consumer TU parses declarations instead of syscall plumbing.
#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>

#if defined(__linux__)
#if !defined(_GNU_SOURCE)
#error "nexigen::runtime::thread_management requires _GNU_SOURCE on Linux"
#endif
#include <pthread.h>
#include <sched.h>
#endif

#include <nexigen/core/enum_engine.hpp>
#include <nexigen/core/error_code.hpp>

namespace nexigen::runtime {

/// @brief Fixed-capacity set of CPU ids 0..1023.
///
/// A 1024-bit value with no heap storage and no dynamic kernel-bitset
/// dependency: conversion, parsing, formatting, and application are
/// initialization-time operations, and no producer or worker hot path reads
/// this type. An empty set means "preserve inherited affinity" when used by a
/// `ThreadSpec`; duplicate and out-of-range ids are configuration errors, never
/// silently deduplicated or truncated.
///
/// @note Spec `core/thread-management`, requirement "CpuSet represents CPUs
///       without the 64-bit mask limit".
class alignas(64) CpuSet {
public:
    /// @brief Number of 64-bit words in the fixed 1024-bit bitmask.
    static constexpr std::size_t word_count = 16;
    /// @brief Highest CPU id representable by this set (1023).
    static constexpr std::uint32_t max_cpu_id = 1023;

    /// @brief Construct the empty set (inherited placement).
    constexpr CpuSet() noexcept = default;

    /// @brief Add one CPU.
    ///
    /// @param cpu CPU id to add.
    /// @return `Status{}` when added; `InvalidArgument` for a negative id, an id
    ///         above 1023, or a duplicate.
    /// @note Spec `core/thread-management`, scenario "Duplicate and out-of-range IDs are rejected".
    [[nodiscard]] constexpr core::Status add(std::int64_t cpu) noexcept {
        if (cpu < 0 || cpu > static_cast<std::int64_t>(max_cpu_id)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        const auto id = static_cast<std::uint32_t>(cpu);
        const std::size_t word = id / 64U;
        const std::uint64_t bit = 1ULL << (id % 64U);
        if ((words_[word] & bit) != 0ULL) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        words_[word] |= bit;
        return {};
    }

    /// @brief Whether `cpu` is a member; ids above 1023 are always absent.
    ///
    /// @param cpu CPU id to test.
    /// @return `true` when the bit for `cpu` is set.
    [[nodiscard]] constexpr bool contains(std::uint32_t cpu) const noexcept {
        return cpu <= max_cpu_id && (words_[cpu / 64U] & (1ULL << (cpu % 64U))) != 0ULL;
    }

    /// @brief Whether no CPU is selected.
    ///
    /// @return `true` for the empty set, which means inherited placement in a
    ///         `ThreadSpec`.
    [[nodiscard]] constexpr bool empty() const noexcept {
        for (const std::uint64_t word : words_) {
            if (word != 0ULL) {
                return false;
            }
        }
        return true;
    }

    /// @brief Number of selected CPUs (population count over all words).
    ///
    /// @return Count of set bits across the 1024-bit value.
    [[nodiscard]] constexpr std::size_t count() const noexcept {
        std::size_t total = 0;
        for (const std::uint64_t word : words_) {
            total += static_cast<std::size_t>(std::popcount(word));
        }
        return total;
    }

    /// @brief Exact conversion of the legacy 64-bit mask representation.
    ///
    /// @param mask Legacy core mask; bits 0..63 map to CPUs 0..63.
    /// @return Set with exactly the selected CPUs; a zero mask yields the valid
    ///         empty set (the legacy `pin_self(0)` error is a separate API).
    /// @note Spec `core/thread-management`, scenario "Legacy mask conversion is exact".
    [[nodiscard]] static constexpr CpuSet from_core_mask(std::uint64_t mask) noexcept {
        CpuSet out{};
        for (std::uint32_t cpu = 0; cpu < 64U; ++cpu) {
            if ((mask & (1ULL << cpu)) != 0ULL) {
                const std::size_t word = cpu / 64U;
                out.words_[word] |= 1ULL << (cpu % 64U);
            }
        }
        return out;
    }

    /// @brief Allocation-free conversion from a span of CPU ids.
    ///
    /// @param cpus CPU ids to add, in order.
    /// @return The built set on success; `InvalidArgument` when any id is
    ///         negative, above 1023, or duplicated — nothing partial is
    ///         returned.
    /// @note Spec `core/thread-management`, scenario "Duplicate and out-of-range IDs are rejected".
    [[nodiscard]] static constexpr core::Result<CpuSet>
    from_cpus(std::span<const std::uint32_t> cpus) noexcept {
        CpuSet out{};
        for (const std::uint32_t cpu : cpus) {
            const core::Status added = out.add(static_cast<std::int64_t>(cpu));
            if (!added) {
                return std::unexpected(added.error());
            }
        }
        return out;
    }

    /// @brief Cold-path compact form: ascending ids and inclusive ranges.
    ///
    /// @return Text such as `0,2-4,70`, or `[]` for the empty set.
    /// @note Spec `core/thread-management`, requirement "CpuSet has canonical
    ///       diagnostics and JSON".
    /// @note Defined in `src/runtime/thread_management.cpp`.
    [[nodiscard]] std::string to_string() const;

    /// @brief Bit-exact equality over the full 1024-bit value.
    ///
    /// @return `true` when every word matches.
    friend constexpr bool operator==(const CpuSet&, const CpuSet&) noexcept = default;

private:
    /// @brief Raw 1024-bit storage, word 0 holding CPUs 0..63.
    std::array<std::uint64_t, word_count> words_{};
};

static_assert(sizeof(CpuSet) == 128, "CpuSet must remain a fixed 1024-bit value");
static_assert(alignof(CpuSet) == 64, "CpuSet layout is cache-line aligned");

/// @brief Free diagnostic mirror of the member `to_string` (mandate 9).
///
/// @param cpus Set to render.
/// @return The same text as `cpus.to_string()`.
/// @note Spec `core/thread-management`, requirement "CpuSet has canonical
///       diagnostics and JSON".
[[nodiscard]] std::string to_string(const CpuSet& cpus);

/// @brief Linux scheduling policies supported by the background-thread contract.
///
/// `Other` is the normal time-sharing policy, `FIFO` fixed-priority real-time,
/// and `RR` round-robin real-time.
///
/// @note Spec `core/thread-management`, requirement "Thread enums and specs
///       follow the serialization mandates".
enum class SchedulingPolicy : std::uint8_t {
    Other, ///< Normal time-sharing scheduling (`SCHED_OTHER`).
    FIFO,  ///< Fixed-priority real-time scheduling (`SCHED_FIFO`).
    RR     ///< Round-robin real-time scheduling (`SCHED_RR`).
};

/// @brief Whether an OS rejection aborts startup or is reported as partial.
///
/// `BestEffort` attempts every requested attribute and exposes failures in the
/// report; `Required` rolls back and reports an error status.
///
/// @note Spec `core/thread-management`, requirement "Best-effort application
///       exposes partial success".
enum class ThreadApplyMode : std::uint8_t {
    BestEffort, ///< Attempt every attribute; report failures and keep running.
    Required    ///< Abort startup and roll back on any attribute failure.
};

} // namespace nexigen::runtime

// The `EnumTraits` table specialises the `core::EnumTraits` vocabulary template,
// so it stays in `nexigen::core` while naming the runtime enumerations (design
// D2; ADR 0026). This is the one place where the runtime module declares a core
// name, and the only one the namespace gate permits without an exception.
namespace nexigen::core {

/// @brief Vocabulary table for `nexigen::runtime::SchedulingPolicy`
///        (`core::enum_name`/`enum_value`).
template <> struct EnumTraits<nexigen::runtime::SchedulingPolicy> {
    /// @brief One table row: a policy and its canonical spelling.
    struct Entry {
        nexigen::runtime::SchedulingPolicy value; ///< Policy described by the row.
        std::string_view name;                    ///< Canonical lowercase wire name.
    };
    /// @brief Name table covering every enumerator.
    static constexpr std::array<Entry, 3> entries{{
        {nexigen::runtime::SchedulingPolicy::Other, "other"},
        {nexigen::runtime::SchedulingPolicy::FIFO, "fifo"},
        {nexigen::runtime::SchedulingPolicy::RR, "rr"},
    }};
};

/// @brief Vocabulary table for `nexigen::runtime::ThreadApplyMode`
///        (`core::enum_name`/`enum_value`).
template <> struct EnumTraits<nexigen::runtime::ThreadApplyMode> {
    /// @brief One table row: an apply mode and its canonical spelling.
    struct Entry {
        nexigen::runtime::ThreadApplyMode value; ///< Mode described by the row.
        std::string_view name;                   ///< Canonical lowercase wire name.
    };
    /// @brief Name table covering every enumerator.
    static constexpr std::array<Entry, 2> entries{{
        {nexigen::runtime::ThreadApplyMode::BestEffort, "best_effort"},
        {nexigen::runtime::ThreadApplyMode::Required, "required"},
    }};
};

} // namespace nexigen::core

namespace nexigen::runtime {

/// @brief Compile-time name of a scheduling policy.
///
/// @param policy Policy to render (`other`, `fifo`, `rr`).
/// @return Static-storage canonical lowercase name.
/// @note Spec `core/thread-management`, requirement "Thread enums and specs
///       follow the serialization mandates"; mandate 9.
[[nodiscard]] constexpr std::string_view to_string(SchedulingPolicy policy) noexcept {
    return core::enum_name(policy);
}

/// @brief Parse a canonical scheduling-policy name.
///
/// @param name Candidate spelling (the exact `to_string` output).
/// @param out Destination, untouched on any other spelling.
/// @return `true` with the policy on an exact match; `false` otherwise.
/// @note Spec `core/thread-management`, requirement "Thread enums and specs
///       follow the serialization mandates".
[[nodiscard]] constexpr bool from_string(std::string_view name, SchedulingPolicy& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief Compile-time name of an apply mode.
///
/// @param mode Mode to render (`best_effort`, `required`).
/// @return Static-storage canonical lowercase name.
/// @note Spec `core/thread-management`, requirement "Thread enums and specs
///       follow the serialization mandates"; mandate 9.
[[nodiscard]] constexpr std::string_view to_string(ThreadApplyMode mode) noexcept {
    return core::enum_name(mode);
}

/// @brief Parse a canonical apply-mode name.
///
/// @param name Candidate spelling (the exact `to_string` output).
/// @param out Destination, untouched on any other spelling.
/// @return `true` with the mode on an exact match; `false` otherwise.
/// @note Spec `core/thread-management`, requirement "Thread enums and specs
///       follow the serialization mandates".
[[nodiscard]] constexpr bool from_string(std::string_view name, ThreadApplyMode& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief Fixed cold-path description of background-thread attributes.
///
/// The default requests no syscall: inherited name, affinity, and scheduler are
/// preserved. Empty name and CPU set skip those operations, and the scheduler is
/// unconfigured until `set_scheduler` is called.
///
/// @note Spec `core/thread-management`, requirement "ThreadSpec validates names
///       and scheduling attributes".
class alignas(64) ThreadSpec {
public:
    /// @brief Construct an empty spec that preserves every inherited attribute.
    constexpr ThreadSpec() noexcept = default;

    /// @brief Replace the requested CPU set.
    ///
    /// @param cpus New CPU set; an empty set preserves inherited affinity.
    void set_cpus(const CpuSet& cpus) noexcept;
    /// @brief Requested CPU set; empty means inherited placement.
    ///
    /// @return Reference to the stored set.
    [[nodiscard]] constexpr const CpuSet& cpus() const noexcept { return cpus_; }

    /// @brief Request a thread name.
    ///
    /// @param name Requested name; empty clears it. Linux permits at most 15
    ///        name bytes.
    /// @return `Status{}` when stored; `InvalidArgument` for input longer than
    ///         15 bytes or containing an embedded NUL (never truncated).
    /// @note Spec `core/thread-management`, scenario "Long and empty names
    ///       have deterministic behavior".
    [[nodiscard]] core::Status set_name(std::string_view name) noexcept;

    /// @brief Requested thread name; empty means inherited name.
    ///
    /// @return View over the inline NUL-terminated storage.
    [[nodiscard]] std::string_view name() const noexcept;

    /// @brief NUL-terminated view for the native naming syscall.
    ///
    /// @return Pointer to the inline storage; storage remains owned by the spec.
    [[nodiscard]] const char* name_c_str() const noexcept;

    /// @brief Explicitly configure scheduling policy and priority.
    ///
    /// `Other` requires priority 0; `FIFO`/`RR` use Linux's portable real-time
    /// range 1..99. A separate presence bit allows an explicit `Other,0` reset
    /// while the default preserves inheritance.
    ///
    /// @param policy Requested scheduling policy.
    /// @param priority Requested priority (0 for `Other`, 1..99 for `FIFO`/`RR`).
    /// @return `Status{}` when stored; `InvalidArgument` for an invalid pair.
    /// @note Spec `core/thread-management`, requirement "ThreadSpec validates
    ///       names and scheduling attributes".
    [[nodiscard]] constexpr core::Status set_scheduler(SchedulingPolicy policy,
                                                       std::int32_t priority) noexcept {
        const core::Status valid = validate_scheduler(policy, priority);
        if (!valid) {
            return valid;
        }
        policy_ = policy;
        priority_ = priority;
        scheduler_configured_ = true;
        return {};
    }

    /// @brief Drop an explicit scheduler request, restoring inheritance.
    void clear_scheduler() noexcept;

    /// @brief Choose best-effort (report and continue) or required (abort).
    ///
    /// @param mode Application mode to store.
    void set_apply_mode(ThreadApplyMode mode) noexcept;

    /// @brief Requested scheduling policy; meaningful only when configured.
    ///
    /// @return The stored policy (defaults to `Other`).
    [[nodiscard]] constexpr SchedulingPolicy policy() const noexcept { return policy_; }
    /// @brief Requested real-time priority in 0..99 (0 for `Other`).
    ///
    /// @return The stored priority.
    [[nodiscard]] constexpr std::int32_t priority() const noexcept { return priority_; }
    /// @brief Best-effort or required application mode.
    ///
    /// @return The stored apply mode (defaults to `BestEffort`).
    [[nodiscard]] constexpr ThreadApplyMode apply_mode() const noexcept { return mode_; }
    /// @brief Whether `set_scheduler` requested an explicit policy.
    ///
    /// @return `true` after any successful `set_scheduler`, including an
    ///         explicit `Other,0` reset.
    [[nodiscard]] constexpr bool scheduler_configured() const noexcept {
        return scheduler_configured_;
    }

    /// @brief Whether the spec requests at least one attribute.
    ///
    /// @return `true` for a non-empty name, a non-empty CPU set, or an explicit
    ///         scheduler request; an empty spec preserves everything inherited.
    /// @note Spec `core/thread-management`, requirement "Spec emptiness and
    ///       fallback are explicit".
    [[nodiscard]] constexpr bool has_requests() const noexcept {
        return name_[0] != '\0' || !cpus_.empty() || scheduler_configured_;
    }

    /// @brief Full validation before any operating-system operation.
    ///
    /// @return `Status{}` when the spec is applicable; `InvalidArgument` for an
    ///         unknown apply mode or an invalid policy/priority pair.
    /// @note Spec `core/thread-management`, scenario "Invalid priority is
    ///       rejected before application".
    [[nodiscard]] constexpr core::Status validate() const noexcept {
        if (mode_ != ThreadApplyMode::BestEffort && mode_ != ThreadApplyMode::Required) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (scheduler_configured_) {
            return validate_scheduler(policy_, priority_);
        }
        return {};
    }

    /// @brief Cold-path diagnostic rendering of every attribute.
    ///
    /// Includes whether the scheduler was explicitly configured.
    ///
    /// @return Text such as `ThreadSpec(name=..., cpus=..., policy=...,
    ///         priority=..., mode=..., scheduler_configured=...)`.
    /// @note Spec `core/thread-management`, requirement "Thread enums and specs
    ///       follow the serialization mandates"; mandate 9.
    [[nodiscard]] std::string to_string() const;

    /// @brief Value equality over all requested attributes.
    ///
    /// Compares requested configuration, not application state.
    ///
    /// @return `true` when every stored attribute is equal.
    friend constexpr bool operator==(const ThreadSpec&, const ThreadSpec&) noexcept = default;

private:
    /// @brief Validate one policy/priority pair.
    ///
    /// @param policy Policy to validate.
    /// @param priority Priority to validate against the policy.
    /// @return `Status{}` when the pair is valid; `InvalidArgument` otherwise.
    [[nodiscard]] static constexpr core::Status validate_scheduler(SchedulingPolicy policy,
                                                                   std::int32_t priority) noexcept {
        if (policy == SchedulingPolicy::Other) {
            return priority == 0 ? core::Status{}
                                 : core::Status{std::unexpected(core::ErrorCode::InvalidArgument)};
        }
        if (policy == SchedulingPolicy::FIFO || policy == SchedulingPolicy::RR) {
            return priority >= 1 && priority <= 99
                       ? core::Status{}
                       : core::Status{std::unexpected(core::ErrorCode::InvalidArgument)};
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }

    CpuSet cpus_{};                                     ///< Requested CPUs (offset 0, 128 bytes).
    std::array<char, 16> name_{};                       ///< Name storage, 15 bytes + NUL.
    std::int32_t priority_{0};                          ///< Scheduler priority (offset 144).
    SchedulingPolicy policy_{SchedulingPolicy::Other};  ///< Requested policy.
    ThreadApplyMode mode_{ThreadApplyMode::BestEffort}; ///< Failure semantics.
    bool scheduler_configured_{false};                  ///< Scheduler presence bit.
};

static_assert(sizeof(ThreadSpec) == 192, "ThreadSpec must keep its fixed cold layout");
static_assert(alignof(ThreadSpec) == 64, "ThreadSpec layout is cache-line aligned");

/// @brief Variant-A fallback: primary spec when it requests anything.
///
/// Otherwise the fallback is inherited (for example a daemon's `bg_thread`).
/// Neither argument is modified.
///
/// @param primary Preferred spec.
/// @param fallback Spec returned when `primary.has_requests()` is false.
/// @return `primary` when it requests at least one attribute, else `fallback`.
/// @note Spec `core/thread-management`, requirement "Spec emptiness and
///       fallback are explicit".
[[nodiscard]] constexpr ThreadSpec effective_thread_spec(const ThreadSpec& primary,
                                                         const ThreadSpec& fallback) noexcept {
    return primary.has_requests() ? primary : fallback;
}

/// @brief Free diagnostic mirror of the member `to_string` (mandate 9).
///
/// @param spec Spec to render.
/// @return The same text as `spec.to_string()`.
/// @note Spec `core/thread-management`, requirement "Thread enums and specs
///       follow the serialization mandates".
[[nodiscard]] std::string to_string(const ThreadSpec& spec);

namespace thread_management_detail {

#if defined(__linux__)
/// @brief Convert a `CpuSet` into the native kernel `cpu_set_t`.
///
/// The single value-to-native conversion used by the legacy affinity adapter and
/// the full thread application path; fixed `CPU_SETSIZE` storage, no heap.
///
/// @param cpus Source set to translate.
/// @param native Native set overwritten with the selected CPUs.
void fill_native_cpu_set(const CpuSet& cpus, cpu_set_t& native) noexcept;
#endif

} // namespace thread_management_detail

class ThreadApplyReport;
struct ThreadApplyReportJsonAccess;

namespace thread_management_detail {

#if defined(__linux__)
/// @brief Snapshot of the attributes inherited before an application.
struct ThreadStateSnapshot;

/// @brief Record one failed attribute class in the report.
void record_apply_failure(ThreadApplyReport&, std::uint32_t) noexcept;
/// @brief Apply the requested thread name, recording the outcome.
void apply_name(const ThreadSpec&, ThreadApplyReport&) noexcept;
/// @brief Apply the requested CPU affinity, recording the outcome.
void apply_affinity(const ThreadSpec&, ThreadApplyReport&) noexcept;
/// @brief Apply the requested scheduling policy, recording the outcome.
void apply_scheduler(const ThreadSpec&, ThreadApplyReport&) noexcept;
/// @brief Restore previously applied attributes in reverse order.
void rollback_applied_attributes(const ThreadStateSnapshot&, std::uint32_t,
                                 ThreadApplyReport&) noexcept;
#endif

} // namespace thread_management_detail

/// @brief Immutable startup result of applying a `ThreadSpec`.
///
/// Bit masks describe Name/Affinity/Scheduler operations; `applied` means the
/// operation succeeded during this application, even when a later `Required`
/// failure rolled it back. Published once at startup, so it adds no per-record
/// atomic traffic.
///
/// @note Spec `core/thread-management`, requirement "ThreadApplyReport is a
///       serializable startup snapshot".
class alignas(64) ThreadApplyReport {
public:
    /// @brief Bit set in `requested`/`applied`/`failed` for the thread name.
    static constexpr std::uint32_t name_mask = 1U;
    /// @brief Bit set in `requested`/`applied`/`failed` for CPU affinity.
    static constexpr std::uint32_t affinity_mask = 2U;
    /// @brief Bit set in `requested`/`applied`/`failed` for scheduling.
    static constexpr std::uint32_t scheduler_mask = 4U;

    /// @brief Attributes the spec asked to change.
    ///
    /// @return Union of the mask constants the spec requested.
    [[nodiscard]] constexpr std::uint32_t requested() const noexcept { return requested_; }
    /// @brief Attributes successfully applied (even if later rolled back).
    ///
    /// @return Union of the mask constants that succeeded.
    [[nodiscard]] constexpr std::uint32_t applied() const noexcept { return applied_; }
    /// @brief Attributes the kernel rejected during this attempt.
    ///
    /// @return Union of the mask constants that failed.
    [[nodiscard]] constexpr std::uint32_t failed() const noexcept { return failed_; }
    /// @brief Applied attributes that could not be restored after a failure.
    ///
    /// @return Union of the mask constants whose rollback failed.
    [[nodiscard]] constexpr std::uint32_t rollback_failed() const noexcept {
        return rollback_failed_;
    }
    /// @brief First error observed; `Ok` when every requested attribute applied.
    ///
    /// @return The first failure code, or `ErrorCode::Ok` for a clean start.
    [[nodiscard]] constexpr core::ErrorCode first_error() const noexcept { return first_error_; }
    /// @brief Whether no attribute failed and no rollback failed.
    ///
    /// @return `true` when `failed()` and `rollback_failed()` are both zero.
    [[nodiscard]] constexpr bool complete() const noexcept {
        return failed_ == 0U && rollback_failed_ == 0U;
    }

    /// @brief Cold-path mask/error rendering.
    ///
    /// See `nexigen::exec::describe_thread_apply_report` for the
    /// operator-facing attribute names.
    ///
    /// @return Text naming every mask and the first error.
    /// @note Spec `core/thread-management`, requirement "ThreadApplyReport is a
    ///       serializable startup snapshot"; mandate 9.
    [[nodiscard]] std::string to_string() const;

    /// @brief Value equality over every mask and the first error.
    ///
    /// @return `true` when all fields match.
    friend constexpr bool operator==(const ThreadApplyReport&,
                                     const ThreadApplyReport&) noexcept = default;
    /// @brief All-or-nothing JSON restore; invalid input leaves the target
    ///        untouched (implemented in thread_management_json.hpp).
    friend struct ThreadApplyReportJsonAccess;
    /// @brief Apply a spec to the calling thread and fill this report.
    friend core::Status apply_thread_spec_self(const ThreadSpec&, ThreadApplyReport&) noexcept;
#if defined(__linux__)
    /// @brief Record one failed attribute class (implementation detail).
    friend void thread_management_detail::record_apply_failure(ThreadApplyReport&,
                                                               std::uint32_t) noexcept;
    /// @brief Apply the thread name (implementation detail).
    friend void thread_management_detail::apply_name(const ThreadSpec&,
                                                     ThreadApplyReport&) noexcept;
    /// @brief Apply CPU affinity (implementation detail).
    friend void thread_management_detail::apply_affinity(const ThreadSpec&,
                                                         ThreadApplyReport&) noexcept;
    /// @brief Apply the scheduler (implementation detail).
    friend void thread_management_detail::apply_scheduler(const ThreadSpec&,
                                                          ThreadApplyReport&) noexcept;
    /// @brief Roll back applied attributes (implementation detail).
    friend void thread_management_detail::rollback_applied_attributes(
        const thread_management_detail::ThreadStateSnapshot&, std::uint32_t,
        ThreadApplyReport&) noexcept;
#endif

private:
    std::uint32_t requested_{0};       ///< Mask of requested attributes.
    std::uint32_t applied_{0};         ///< Mask of successfully applied attributes.
    std::uint32_t failed_{0};          ///< Mask of rejected attributes.
    std::uint32_t rollback_failed_{0}; ///< Mask of attributes whose rollback failed.
    core::ErrorCode first_error_{core::ErrorCode::Ok}; ///< First error observed, `Ok` when clean.
};

static_assert(sizeof(ThreadApplyReport) == 64,
              "ThreadApplyReport must remain one cold-start cache line");
static_assert(alignof(ThreadApplyReport) == 64);

/// @brief Free diagnostic mirror of the member `to_string` (mandate 9).
///
/// @param report Report to render.
/// @return The same text as `report.to_string()`.
/// @note Spec `core/thread-management`, requirement "ThreadApplyReport is a
///       serializable startup snapshot".
[[nodiscard]] std::string to_string(const ThreadApplyReport& report);

#if defined(__linux__)
namespace thread_management_detail {

/// @brief Attributes captured before an application, for rollback.
struct ThreadStateSnapshot {
    cpu_set_t affinity{};     ///< Affinity inherited before application.
    char name[16]{};          ///< Thread name before application.
    int policy = SCHED_OTHER; ///< Native scheduling policy before application.
    sched_param scheduler{};  ///< Native scheduling parameters before application.
};

/// @brief Capture the calling thread's name, affinity, and scheduler.
///
/// @param out Snapshot filled on success; untouched on failure.
/// @return `true` when all three attributes were read.
[[nodiscard]] bool snapshot_current(ThreadStateSnapshot& out) noexcept;

/// @brief Record one failed attribute class and the first error.
///
/// @param report Report receiving the failed bit.
/// @param mask Attribute mask that failed.
void record_apply_failure(ThreadApplyReport& report, std::uint32_t mask) noexcept;

/// @brief Apply the requested thread name and record the outcome.
///
/// @param spec Spec carrying the name to apply.
/// @param report Report updated with the applied or failed name bit.
void apply_name(const ThreadSpec& spec, ThreadApplyReport& report) noexcept;

/// @brief Apply the requested CPU affinity and record the outcome.
///
/// @param spec Spec carrying the CPU set to apply.
/// @param report Report updated with the applied or failed affinity bit.
void apply_affinity(const ThreadSpec& spec, ThreadApplyReport& report) noexcept;

/// @brief Apply the requested scheduling policy and record the outcome.
///
/// @param spec Spec carrying the policy/priority to apply.
/// @param report Report updated with the applied or failed scheduler bit.
void apply_scheduler(const ThreadSpec& spec, ThreadApplyReport& report) noexcept;

/// @brief Restore previously applied attributes in reverse mutation order.
///
/// Scheduler is restored first, then affinity, then the name; every failed
/// restoration is recorded in `rollback_failed`.
///
/// @param snapshot Captured pre-application state.
/// @param applied Mask of attributes that had been applied.
/// @param report Report updated with any rollback failures.
/// @note Spec `core/thread-management`, requirement "Required-mode rollback
///       remains centralized".
void rollback_applied_attributes(const ThreadStateSnapshot& snapshot, std::uint32_t applied,
                                 ThreadApplyReport& report) noexcept;

} // namespace thread_management_detail
#endif

/// @brief Apply a specification to the CALLING thread only.
///
/// Validation completes before any change. `Required` failures restore earlier
/// changes and return an error status; `BestEffort` attempts every requested
/// attribute and exposes all failures in `report`.
///
/// @param spec Attributes to apply; the caller must be the target thread.
/// @param report Overwritten with requested/applied/failed/rollback masks and
///        the first error.
/// @return `Status{}` when validation passed and (in `Required` mode) every
///         requested attribute applied; `InvalidArgument` from validation; the
///         attribute failure `ErrorCode` (typically `SystemError`) when a
///         `Required` attribute was rejected or could not be snapshotted.
/// @note Spec `core/thread-management`, requirement "Threads apply their own
///       specs before starting work" and "`apply_thread_spec_self` delegates to
///       single-attribute applicators".
/// @warning Never call this on another thread's behalf: affinity and scheduler
///          apply to the caller.
/// @note Defined in `src/runtime/thread_management.cpp` (design D3).
[[nodiscard]] core::Status apply_thread_spec_self(const ThreadSpec& spec,
                                                  ThreadApplyReport& report) noexcept;

} // namespace nexigen::runtime

// nexigen::runtime — thread affinity for the observability modules
// (change dedup-affinity-core; spec core/affinity; moved by change
// split-core-runtime).
//
// ONE implementation of the uint64-core-mask surface (`pin_self` /
// `self_affinity`) that the chrono/logging/metrics/tracing modules used to
// carry as four byte-identical private copies (`settings_io.hpp` "three
// near-identical copy groups collapse into one" precedent — affinity is the
// remaining group of that wave). The per-module `<module>/detail/affinity.hpp`
// headers are forward-only shims.
//
// DETAIL DISCLAIMER (mirrors settings_io.hpp and fixed_writer.hpp): the
// namespace keeps a dedicated name (`nexigen::runtime::affinity`) so test
// scopes that `using namespace` the module never learn a SECOND bare
// `detail` candidate name.
//
// Calling convention: callers run these ON THE THREAD TO BE PINNED — the
// worker pins itself as the first act inside its body, because
// std::jthread creation is asynchronous and pinning from the spawning
// thread could pin the wrong schedule window.
//
// Cold-path scope: pinning/querying runs only at worker/provider start
// (never inside a producer loop). The definitions are compiled in
// `src/runtime/affinity.cpp` (design D3) so consumer TUs only parse the
// declarations.

namespace nexigen::runtime::affinity {

/// @brief Pin the calling thread to the CPUs selected by `core_mask`.
///
/// Bit `i` selects CPU `i`. The mask is converted through the shared
/// `core/thread-management` machinery and applied with
/// `pthread_setaffinity_np` to the calling thread only; `noexcept`,
/// allocation-free, cold-path only (worker or provider start).
///
/// @param core_mask Bit mask of CPUs to pin to; bit `i` means CPU `i`.
/// @return `Status{}` on success; `InvalidArgument` for a zero mask (no syscall
///         runs and the affinity is untouched); `SystemError` when the pthread
///         call fails, including a mask naming cores the process may not use.
/// @note Spec `core/affinity`, requirement "Pinning the calling thread by core
///       mask".
/// @warning Call it on the thread to be pinned as that thread's first act;
///          never call `.value()` on the returned status (see `result.hpp`).
[[nodiscard]] core::Status pin_self(std::uint64_t core_mask) noexcept;

/// @brief Read the calling thread's current affinity into a uint64 mask.
///
/// Cores above bit 63 are unrepresentable in the uint64 mask and silently
/// dropped; `noexcept`, allocation-free, cold-path only.
///
/// @param core_mask_out Receives the affinity mask; untouched when the call
///        fails.
/// @return `Status{}` on success; `SystemError` when `pthread_getaffinity_np`
///         fails.
/// @note Spec `core/affinity`, requirement "Querying the calling thread's
///       affinity".
/// @warning Call it on the thread whose mask is requested; never call
///          `.value()` on the returned status (see `result.hpp`).
[[nodiscard]] core::Status self_affinity(std::uint64_t& core_mask_out) noexcept;

} // namespace nexigen::runtime::affinity
