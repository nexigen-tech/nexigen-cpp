// nexigen::runtime — compiled thread-management definitions (change
// split-core-runtime, design D3). The constexpr value surface and the two
// EnumTraits tables stay in the header; the cold syscall plumbing, the
// diagnostic renderings and the report bookkeeping are compiled once here.
#include <nexigen/runtime/thread_management.hpp>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#endif

#include <nexigen/core/fault_injection.hpp>

namespace nexigen::runtime {

// --- CpuSet ---------------------------------------------------------------

std::string CpuSet::to_string() const {
    if (empty()) {
        return "[]";
    }
    std::string out{};
    std::uint32_t cpu = 0;
    bool first = true;
    while (cpu <= max_cpu_id) {
        while (cpu <= max_cpu_id && !contains(cpu)) {
            ++cpu;
        }
        if (cpu > max_cpu_id) {
            break;
        }
        const std::uint32_t begin = cpu;
        while (cpu < max_cpu_id && contains(cpu + 1U)) {
            ++cpu;
        }
        const std::uint32_t end = cpu;
        if (!first) {
            out += ',';
        }
        first = false;
        out += std::to_string(begin);
        if (end != begin) {
            out += '-';
            out += std::to_string(end);
        }
        ++cpu;
    }
    return out;
}

std::string to_string(const CpuSet& cpus) {
    return cpus.to_string();
}

// --- ThreadSpec -----------------------------------------------------------

void ThreadSpec::set_cpus(const CpuSet& cpus) noexcept {
    cpus_ = cpus;
}

core::Status ThreadSpec::set_name(std::string_view name) noexcept {
    if (name.size() > 15U || name.find('\0') != std::string_view::npos) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    name_.fill('\0');
    for (std::size_t i = 0; i < name.size(); ++i) {
        name_[i] = name[i];
    }
    return {};
}

std::string_view ThreadSpec::name() const noexcept {
    return std::string_view(name_.data());
}

const char* ThreadSpec::name_c_str() const noexcept {
    return name_.data();
}

void ThreadSpec::clear_scheduler() noexcept {
    policy_ = SchedulingPolicy::Other;
    priority_ = 0;
    scheduler_configured_ = false;
}

void ThreadSpec::set_apply_mode(ThreadApplyMode mode) noexcept {
    mode_ = mode;
}

std::string ThreadSpec::to_string() const {
    return "ThreadSpec(name=" + std::string(name()) + ", cpus=" + cpus_.to_string() +
           ", policy=" + std::string(nexigen::runtime::to_string(policy_)) +
           ", priority=" + std::to_string(priority_) +
           ", mode=" + std::string(nexigen::runtime::to_string(mode_)) + ", scheduler_configured=" +
           (scheduler_configured_ ? std::string("true") : std::string("false")) + ")";
}

std::string to_string(const ThreadSpec& spec) {
    return spec.to_string();
}

// --- ThreadApplyReport ----------------------------------------------------

std::string ThreadApplyReport::to_string() const {
    return "ThreadApplyReport(requested=" + std::to_string(requested_) +
           ", applied=" + std::to_string(applied_) + ", failed=" + std::to_string(failed_) +
           ", rollback_failed=" + std::to_string(rollback_failed_) +
           ", first_error=" + std::string(core::to_string(first_error_)) + ")";
}

std::string to_string(const ThreadApplyReport& report) {
    return report.to_string();
}

#if defined(__linux__)
namespace thread_management_detail {

void fill_native_cpu_set(const CpuSet& cpus, cpu_set_t& native) noexcept {
    CPU_ZERO(&native);
    for (std::uint32_t cpu = 0; cpu <= CpuSet::max_cpu_id; ++cpu) {
        if (cpus.contains(cpu)) {
            CPU_SET(cpu, &native);
        }
    }
}

namespace {

/// @brief Set the calling thread's name, honoring the fault hook.
///
/// @param name NUL-terminated name to apply.
/// @return 0 on success, or the pthread/native error number.
[[nodiscard]] int set_name(const char* name) noexcept {
    if (core::fault_injection::fault(core::fault_injection::FaultPoint::Thread_set_name)) {
        return EPERM;
    }
    return ::pthread_setname_np(::pthread_self(), name);
}

/// @brief Set the calling thread's affinity, honoring the fault hook.
///
/// @param cpus Native set to apply.
/// @return 0 on success, or the pthread/native error number.
[[nodiscard]] int set_affinity(const cpu_set_t& cpus) noexcept {
    if (core::fault_injection::fault(core::fault_injection::FaultPoint::Thread_set_affinity)) {
        return EINVAL;
    }
    return ::pthread_setaffinity_np(::pthread_self(), sizeof(cpus), &cpus);
}

/// @brief Apply a scheduling policy to the calling thread, honoring the hook.
///
/// @param policy Native policy constant (for example `SCHED_FIFO`).
/// @param scheduler Native scheduling parameters.
/// @return 0 on success, or the native error number.
[[nodiscard]] int set_scheduler(int policy, const sched_param& scheduler) noexcept {
    if (core::fault_injection::fault(core::fault_injection::FaultPoint::Thread_set_scheduler)) {
        return EPERM;
    }
    return ::sched_setscheduler(0, policy, &scheduler);
}

/// @brief Restore a thread name, honoring the fault hook.
///
/// @param name NUL-terminated name to restore.
/// @return `true` when the name was restored.
[[nodiscard]] bool restore_name(const char* name) noexcept {
    if (core::fault_injection::fault(core::fault_injection::FaultPoint::Thread_restore_name)) {
        return false;
    }
    return ::pthread_setname_np(::pthread_self(), name) == 0;
}

/// @brief Restore a CPU affinity, honoring the fault hook.
///
/// @param cpus Native set to restore.
/// @return `true` when the affinity was restored.
[[nodiscard]] bool restore_affinity(const cpu_set_t& cpus) noexcept {
    if (core::fault_injection::fault(core::fault_injection::FaultPoint::Thread_restore_affinity)) {
        return false;
    }
    return ::pthread_setaffinity_np(::pthread_self(), sizeof(cpus), &cpus) == 0;
}

/// @brief Restore a scheduling policy, honoring the fault hook.
///
/// @param policy Native policy constant to restore.
/// @param scheduler Native scheduling parameters to restore.
/// @return `true` when the scheduler was restored.
[[nodiscard]] bool restore_scheduler(int policy, const sched_param& scheduler) noexcept {
    if (core::fault_injection::fault(core::fault_injection::FaultPoint::Thread_restore_scheduler)) {
        return false;
    }
    return ::sched_setscheduler(0, policy, &scheduler) == 0;
}

/// @brief Restore the scheduler from a snapshot.
///
/// @param snapshot Captured state to restore from.
/// @return `true` when the scheduler was restored.
[[nodiscard]] bool restore_scheduler(const ThreadStateSnapshot& snapshot) noexcept {
    return restore_scheduler(snapshot.policy, snapshot.scheduler);
}

/// @brief Restore the affinity from a snapshot.
///
/// @param snapshot Captured state to restore from.
/// @return `true` when the affinity was restored.
[[nodiscard]] bool restore_affinity(const ThreadStateSnapshot& snapshot) noexcept {
    return restore_affinity(snapshot.affinity);
}

/// @brief Restore the thread name from a snapshot.
///
/// @param snapshot Captured state to restore from.
/// @return `true` when the name was restored.
[[nodiscard]] bool restore_name(const ThreadStateSnapshot& snapshot) noexcept {
    return restore_name(snapshot.name);
}

/// @brief Map a `SchedulingPolicy` onto its native constant.
///
/// @param policy Policy to translate.
/// @return `SCHED_OTHER`, `SCHED_FIFO`, or `SCHED_RR`.
[[nodiscard]] int native_policy(SchedulingPolicy policy) noexcept {
    switch (policy) {
        case SchedulingPolicy::Other: return SCHED_OTHER;
        case SchedulingPolicy::FIFO:  return SCHED_FIFO;
        case SchedulingPolicy::RR:    return SCHED_RR;
        default:                      return SCHED_OTHER;
    }
}

/// @brief Compute the requested-attribute mask for a spec.
///
/// @param spec Spec whose requests are translated into report bits.
/// @return Union of `name_mask`, `affinity_mask`, and `scheduler_mask`.
[[nodiscard]] std::uint32_t compute_requested_mask(const ThreadSpec& spec) noexcept {
    std::uint32_t requested = 0U;
    if (!spec.name().empty()) {
        requested |= ThreadApplyReport::name_mask;
    }
    if (!spec.cpus().empty()) {
        requested |= ThreadApplyReport::affinity_mask;
    }
    if (spec.scheduler_configured()) {
        requested |= ThreadApplyReport::scheduler_mask;
    }
    return requested;
}

} // namespace

bool snapshot_current(ThreadStateSnapshot& out) noexcept {
    if (core::fault_injection::fault(core::fault_injection::FaultPoint::Thread_snapshot)) {
        return false;
    }
    const pthread_t self = ::pthread_self();
    if (::pthread_getname_np(self, out.name, sizeof(out.name)) != 0 ||
        ::pthread_getaffinity_np(self, sizeof(out.affinity), &out.affinity) != 0) {
        return false;
    }
    const int policy = ::sched_getscheduler(0);
    if (policy < 0) {
        return false;
    }
    out.policy = policy;
    out.scheduler.sched_priority = 0;
    return ::sched_getparam(0, &out.scheduler) == 0;
}

void record_apply_failure(ThreadApplyReport& report, std::uint32_t mask) noexcept {
    report.failed_ |= mask;
    if (report.first_error_ == core::ErrorCode::Ok) {
        report.first_error_ = core::ErrorCode::SystemError;
    }
}

void apply_name(const ThreadSpec& spec, ThreadApplyReport& report) noexcept {
    if (set_name(spec.name_c_str()) == 0) {
        report.applied_ |= ThreadApplyReport::name_mask;
    } else {
        record_apply_failure(report, ThreadApplyReport::name_mask);
    }
}

void apply_affinity(const ThreadSpec& spec, ThreadApplyReport& report) noexcept {
    cpu_set_t native{};
    fill_native_cpu_set(spec.cpus(), native);
    if (set_affinity(native) == 0) {
        report.applied_ |= ThreadApplyReport::affinity_mask;
    } else {
        record_apply_failure(report, ThreadApplyReport::affinity_mask);
    }
}

void apply_scheduler(const ThreadSpec& spec, ThreadApplyReport& report) noexcept {
    sched_param scheduler{};
    scheduler.sched_priority = spec.priority();
    if (set_scheduler(native_policy(spec.policy()), scheduler) == 0) {
        report.applied_ |= ThreadApplyReport::scheduler_mask;
    } else {
        record_apply_failure(report, ThreadApplyReport::scheduler_mask);
    }
}

void rollback_applied_attributes(const ThreadStateSnapshot& snapshot, std::uint32_t applied,
                                 ThreadApplyReport& report) noexcept {
    if ((applied & ThreadApplyReport::scheduler_mask) != 0U) {
        if (!restore_scheduler(snapshot)) {
            report.rollback_failed_ |= ThreadApplyReport::scheduler_mask;
        }
    }
    if ((applied & ThreadApplyReport::affinity_mask) != 0U) {
        if (!restore_affinity(snapshot)) {
            report.rollback_failed_ |= ThreadApplyReport::affinity_mask;
        }
    }
    if ((applied & ThreadApplyReport::name_mask) != 0U) {
        if (!restore_name(snapshot)) {
            report.rollback_failed_ |= ThreadApplyReport::name_mask;
        }
    }
}

} // namespace thread_management_detail
#endif

core::Status apply_thread_spec_self(const ThreadSpec& spec, ThreadApplyReport& report) noexcept {
    report = ThreadApplyReport{};
    const core::Status valid = spec.validate();
    if (!valid) {
        report.first_error_ = valid.error();
        return valid;
    }

    report.requested_ = thread_management_detail::compute_requested_mask(spec);
    if (report.requested_ == 0U) {
        return {};
    }

#if !defined(__linux__)
    report.failed_ = report.requested_;
    report.first_error_ = core::ErrorCode::SystemError;
    return spec.apply_mode() == ThreadApplyMode::Required
               ? std::unexpected(core::ErrorCode::SystemError)
               : core::Status{};
#else
    thread_management_detail::ThreadStateSnapshot snapshot{};
    if (!thread_management_detail::snapshot_current(snapshot)) {
        report.first_error_ = core::ErrorCode::SystemError;
        return std::unexpected(core::ErrorCode::SystemError);
    }

    const bool required = spec.apply_mode() == ThreadApplyMode::Required;
    if ((report.requested_ & ThreadApplyReport::name_mask) != 0U) {
        thread_management_detail::apply_name(spec, report);
    }
    if ((!required || report.failed_ == 0U) &&
        (report.requested_ & ThreadApplyReport::affinity_mask) != 0U) {
        thread_management_detail::apply_affinity(spec, report);
    }
    if ((!required || report.failed_ == 0U) &&
        (report.requested_ & ThreadApplyReport::scheduler_mask) != 0U) {
        thread_management_detail::apply_scheduler(spec, report);
    }

    if (required && report.failed_ != 0U) {
        thread_management_detail::rollback_applied_attributes(snapshot, report.applied_, report);
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
#endif
}

} // namespace nexigen::runtime
