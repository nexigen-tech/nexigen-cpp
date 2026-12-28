// Tests nexigen::core — threading, tests/contracts and mutation-wave1 group.
#include "core_test_support.hpp"

namespace {

// --- CpuSet value semantics (add-rt-thread-management).

static_assert(sizeof(nexigen::runtime::CpuSet) == 128);
static_assert(alignof(nexigen::runtime::CpuSet) == 64);
static_assert(nexigen::runtime::CpuSet::from_core_mask(1ULL << 63U).contains(63U));
static_assert(nexigen::runtime::CpuSet{}.empty());
static_assert(sizeof(nexigen::runtime::ThreadSpec) == 192);
static_assert(alignof(nexigen::runtime::ThreadSpec) == 64);
static_assert(sizeof(nexigen::runtime::ThreadApplyReport) == 64);
static_assert(alignof(nexigen::runtime::ThreadApplyReport) == 64);
static_assert(nexigen::runtime::to_string(nexigen::runtime::SchedulingPolicy::FIFO) == "fifo");
static_assert(nexigen::runtime::to_string(nexigen::runtime::ThreadApplyMode::Required) ==
              "required");

void test_cpu_set() {
    CpuSet empty{};
    NX_CHECK(empty.empty());
    NX_CHECK(empty.count() == 0U);
    NX_CHECK(empty.to_string() == "[]");
    NX_CHECK(to_string(empty) == empty.to_string());

    // Legacy masks convert exactly, including the top representable bit.
    // @scenario core/thread-management#Legacy mask conversion is exact
    const CpuSet legacy = CpuSet::from_core_mask((1ULL << 0U) | (1ULL << 3U) | (1ULL << 63U));
    NX_CHECK(legacy.count() == 3U);
    NX_CHECK(legacy.contains(0U) && legacy.contains(3U) && legacy.contains(63U));
    NX_CHECK(!legacy.contains(1U) && !legacy.contains(64U));

    // IDs above 63 are first-class; the highest structural ID is valid even on
    // a host that has no such online CPU (availability is an apply-time issue).
    // @scenario core/thread-management#CPUs above 63 survive conversion
    const std::uint32_t ids[] = {2U, 64U, 130U, 1023U};
    const Result<CpuSet> converted = CpuSet::from_cpus(ids);
    NX_CHECK(converted.has_value());
    if (converted) {
        NX_CHECK(converted->count() == 4U);
        NX_CHECK(converted->contains(2U) && converted->contains(64U));
        NX_CHECK(converted->contains(130U) && converted->contains(1023U));
    }
    NX_CHECK(!CpuSet{}.contains(1024U));

    CpuSet ranges{};
    for (const std::int64_t id : {0, 2, 3, 4, 70}) {
        NX_CHECK(ranges.add(id).has_value());
    }
    NX_CHECK(ranges.count() == 5U);
    NX_CHECK(ranges.to_string() == "0,2-4,70");

    // Invalid input is rejected instead of truncated or silently deduplicated.
    // @scenario core/thread-management#Duplicate and out-of-range IDs are rejected
    NX_CHECK(!ranges.add(-1).has_value());
    NX_CHECK(ranges.add(-1).error() == ErrorCode::InvalidArgument);
    NX_CHECK(!ranges.add(1024).has_value());
    NX_CHECK(ranges.add(1024).error() == ErrorCode::InvalidArgument);
    NX_CHECK(!ranges.add(2).has_value());
    NX_CHECK(ranges.add(2).error() == ErrorCode::InvalidArgument);
    NX_CHECK(ranges.count() == 5U); // failed insertion leaves the set intact

    const std::uint32_t duplicate[] = {8U, 8U};
    const Result<CpuSet> rejected_duplicate = CpuSet::from_cpus(duplicate);
    NX_CHECK(!rejected_duplicate.has_value());
    NX_CHECK(rejected_duplicate.error() == ErrorCode::InvalidArgument);
    const std::uint32_t too_large[] = {1024U};
    const Result<CpuSet> rejected_large = CpuSet::from_cpus(too_large);
    NX_CHECK(!rejected_large.has_value());
    NX_CHECK(rejected_large.error() == ErrorCode::InvalidArgument);
}

void test_thread_spec() {
    ThreadSpec spec{};
    NX_CHECK(spec.cpus().empty());
    NX_CHECK(spec.name().empty());
    NX_CHECK(spec.policy() == SchedulingPolicy::Other);
    NX_CHECK(spec.priority() == 0);
    NX_CHECK(spec.apply_mode() == ThreadApplyMode::BestEffort);
    NX_CHECK(!spec.scheduler_configured());
    NX_CHECK(spec.validate().has_value()); // default preserves inherited attributes
    // @scenario core/thread-management#Explicit Other can reset an inherited scheduler
    // Explicit Other,0 is distinct from an unconfigured default scheduler.
    NX_CHECK(spec.set_scheduler(SchedulingPolicy::Other, 0).has_value());
    NX_CHECK(spec.scheduler_configured());
    NX_CHECK(spec.policy() == SchedulingPolicy::Other && spec.priority() == 0);
    NX_CHECK(spec.validate().has_value());
    spec.clear_scheduler();
    NX_CHECK(!spec.scheduler_configured());

    // @scenario core/thread-management#FIFO and RR accept valid priorities
    NX_CHECK(spec.set_scheduler(SchedulingPolicy::FIFO, 1).has_value());
    NX_CHECK(spec.validate().has_value());
    NX_CHECK(spec.set_scheduler(SchedulingPolicy::RR, 99).has_value());
    NX_CHECK(spec.validate().has_value());
    // @scenario core/thread-management#Invalid priority is rejected before application
    NX_CHECK(!spec.set_scheduler(SchedulingPolicy::FIFO, 0).has_value());
    NX_CHECK(!spec.set_scheduler(SchedulingPolicy::RR, 100).has_value());
    NX_CHECK(!spec.set_scheduler(SchedulingPolicy::Other, 1).has_value());
    NX_CHECK(!spec.set_scheduler(std::bit_cast<SchedulingPolicy>(
                                     static_cast<std::underlying_type_t<SchedulingPolicy>>(77)),
                                 1)
                  .has_value());
    NX_CHECK(spec.policy() == SchedulingPolicy::RR && spec.priority() == 99);
    NX_CHECK(spec.scheduler_configured()); // rejected setters leave state intact

    spec.set_apply_mode(ThreadApplyMode::Required);
    NX_CHECK(spec.apply_mode() == ThreadApplyMode::Required);
    NX_CHECK(spec.validate().has_value());
    spec.set_apply_mode(
        std::bit_cast<ThreadApplyMode>(static_cast<std::underlying_type_t<ThreadApplyMode>>(88)));
    NX_CHECK(!spec.validate().has_value());
    NX_CHECK(spec.validate().error() == ErrorCode::InvalidArgument);
    spec.set_apply_mode(ThreadApplyMode::BestEffort);

    // @scenario core/thread-management#Long and empty names have deterministic behavior
    NX_CHECK(spec.set_name("").has_value());
    NX_CHECK(spec.name().empty());
    NX_CHECK(spec.set_name("123456789012345").has_value());
    NX_CHECK(spec.name() == "123456789012345");
    NX_CHECK(spec.name().size() == 15U);
    NX_CHECK(!spec.set_name("1234567890123456").has_value());
    NX_CHECK(spec.set_name("1234567890123456").error() == ErrorCode::InvalidArgument);
    NX_CHECK(spec.name() == "123456789012345"); // no truncation on failure
    const std::string_view embedded_nul("ab\0cd", 5);
    NX_CHECK(!spec.set_name(embedded_nul).has_value());
    NX_CHECK(spec.name() == "123456789012345");

    const CpuSet cpus = CpuSet::from_core_mask(1ULL << 2U);
    spec.set_cpus(cpus);
    NX_CHECK(spec.cpus() == cpus);
    for (const auto policy :
         {SchedulingPolicy::Other, SchedulingPolicy::FIFO, SchedulingPolicy::RR}) {
        SchedulingPolicy recovered = SchedulingPolicy::Other;
        NX_CHECK(from_string(to_string(policy), recovered));
        NX_CHECK(recovered == policy);
    }
    SchedulingPolicy unknown_policy = SchedulingPolicy::RR;
    NX_CHECK(!from_string("deadline", unknown_policy));
    NX_CHECK(unknown_policy == SchedulingPolicy::RR);
    for (const auto mode : {ThreadApplyMode::BestEffort, ThreadApplyMode::Required}) {
        ThreadApplyMode recovered = ThreadApplyMode::BestEffort;
        NX_CHECK(from_string(to_string(mode), recovered));
        NX_CHECK(recovered == mode);
    }
    ThreadApplyMode unknown_mode = ThreadApplyMode::Required;
    NX_CHECK(!from_string("optional", unknown_mode));
    NX_CHECK(unknown_mode == ThreadApplyMode::Required);
}

void test_thread_serialization() {
    const std::uint32_t ids[] = {0U, 2U, 3U, 4U, 70U};
    const Result<CpuSet> made = CpuSet::from_cpus(ids);
    NX_CHECK(made.has_value());
    const CpuSet cpus = *made;
    // @scenario core/thread-management#CpuSet string and formatter agree
    NX_CHECK(std::format("{}", cpus) == cpus.to_string());
    const nlohmann::json cpu_json = cpus;
    NX_CHECK(cpu_json.is_array() && cpu_json.size() == 5U);
    NX_CHECK(cpu_json[4].get<std::uint32_t>() == 70U);
    CpuSet cpu_back{};
    from_json(cpu_json, cpu_back);
    // @scenario core/thread-management#CpuSet JSON round-trips without exceptions
    NX_CHECK(cpu_back == cpus);
    // @scenario core/thread-management#Invalid CpuSet JSON leaves the destination unchanged
    for (const nlohmann::json& bad :
         {nlohmann::json{-1}, nlohmann::json{2, 2}, nlohmann::json{1024}, nlohmann::json{"70"},
          nlohmann::json{1, nullptr}, nlohmann::json::object(), nlohmann::json(4)}) {
        CpuSet unchanged = cpus;
        from_json(bad, unchanged);
        NX_CHECK(unchanged == cpus);
    }

    // @scenario core/thread-management#Enum vocabulary round-trips
    for (const auto policy :
         {SchedulingPolicy::Other, SchedulingPolicy::FIFO, SchedulingPolicy::RR}) {
        NX_CHECK(std::format("{}", policy) == to_string(policy));
        const nlohmann::json j = policy;
        SchedulingPolicy back = SchedulingPolicy::Other;
        from_json(j, back);
        NX_CHECK(back == policy);
    }
    SchedulingPolicy bad_policy = SchedulingPolicy::RR;
    from_json(nlohmann::json("deadline"), bad_policy);
    NX_CHECK(bad_policy == SchedulingPolicy::RR);
    from_json(nlohmann::json(3), bad_policy);
    NX_CHECK(bad_policy == SchedulingPolicy::RR);
    for (const auto mode : {ThreadApplyMode::BestEffort, ThreadApplyMode::Required}) {
        NX_CHECK(std::format("{}", mode) == to_string(mode));
        const nlohmann::json j = mode;
        ThreadApplyMode back = ThreadApplyMode::BestEffort;
        from_json(j, back);
        NX_CHECK(back == mode);
    }
    ThreadApplyMode bad_mode = ThreadApplyMode::Required;
    from_json(nlohmann::json("optional"), bad_mode);
    NX_CHECK(bad_mode == ThreadApplyMode::Required);

    // @scenario core/thread-management#ThreadSpec round-trips all attributes
    ThreadSpec spec{};
    NX_CHECK(spec.set_name("worker").has_value());
    spec.set_cpus(cpus);
    NX_CHECK(spec.set_scheduler(SchedulingPolicy::RR, 40).has_value());
    spec.set_apply_mode(ThreadApplyMode::Required);
    const std::string rendered = spec.to_string();
    NX_CHECK(rendered.find("name=worker") != std::string::npos);
    NX_CHECK(rendered.find("0,2-4,70") != std::string::npos);
    NX_CHECK(rendered.find("policy=rr") != std::string::npos);
    NX_CHECK(rendered.find("mode=required") != std::string::npos);
    NX_CHECK(to_string(spec) == rendered);
    NX_CHECK(std::format("{}", spec) == rendered);

    const nlohmann::json spec_json = spec;
    NX_CHECK(spec_json["policy"] == "rr");
    NX_CHECK(spec_json["priority"] == 40);
    NX_CHECK(spec_json["mode"] == "required");
    ThreadSpec spec_back{};
    from_json(spec_json, spec_back);
    NX_CHECK(spec_back == spec);
    NX_CHECK(spec_back.scheduler_configured());
    ThreadSpec default_spec{};
    const nlohmann::json default_json = default_spec;
    NX_CHECK(default_json.find("policy") == default_json.end());
    NX_CHECK(default_json.find("priority") == default_json.end());
    ThreadSpec default_back{};
    from_json(default_json, default_back);
    NX_CHECK(!default_back.scheduler_configured());
    NX_CHECK(default_back == default_spec);

    ThreadSpec explicit_other{};
    NX_CHECK(explicit_other.set_scheduler(SchedulingPolicy::Other, 0).has_value());
    ThreadSpec other_back{};
    from_json(nlohmann::json(explicit_other), other_back);
    NX_CHECK(other_back.scheduler_configured());
    NX_CHECK(other_back == explicit_other);

    // @scenario core/thread-management#Invalid spec JSON is non-throwing
    // @scenario core/thread-management#Oversized name leaves the destination unchanged
    // @scenario core/thread-management#Invalid scheduler pair leaves the destination unchanged
    for (const nlohmann::json& bad :
         {nlohmann::json{{"policy", "deadline"}}, nlohmann::json{{"policy", 7}},
          nlohmann::json{{"policy", "fifo"}, {"priority", 0}},
          nlohmann::json{{"policy", "rr"}, {"priority", 100}}, nlohmann::json{{"priority", -1}},
          nlohmann::json{{"name", "1234567890123456"}}, nlohmann::json{{"mode", "optional"}},
          nlohmann::json{{"cpus", nlohmann::json{64, 64}}}, nlohmann::json(7)}) {
        ThreadSpec unchanged = spec;
        from_json(bad, unchanged);
        NX_CHECK(unchanged == spec);
    }
}

void test_thread_boundaries() {
    // The 1024-bit set accepts the last representable id and rejects the next.
    CpuSet high{};
    NX_CHECK(high.add(1023).has_value());
    NX_CHECK(high.contains(1023));
    NX_CHECK(!high.contains(1024));
    NX_CHECK(high.count() == 1U);
    NX_CHECK(high.to_string() == "1023");
    NX_CHECK(!high.add(1023).has_value()); // duplicate
    NX_CHECK(!high.add(1024).has_value());
    NX_CHECK(!high.add(-1).has_value());

    // The legacy 64-bit conversion keeps CPU 63 and never spills into CPU 64,
    // even when bit 0 is also set (the shift-64 boundary).
    const CpuSet top = CpuSet::from_core_mask((1ULL << 0U) | (1ULL << 63U));
    NX_CHECK(top.contains(0U));
    NX_CHECK(top.contains(63U));
    NX_CHECK(!top.contains(64U));
    NX_CHECK(top.count() == 2U);
    NX_CHECK(top.to_string() == "0,63");
    // Canonical JSON keeps the highest id and rejects the next one.
    const nlohmann::json high_json = high;
    NX_CHECK(high_json.is_array() && high_json.size() == 1U);
    NX_CHECK(high_json[0].get<std::uint32_t>() == 1023U);
    CpuSet high_back{};
    from_json(high_json, high_back);
    NX_CHECK(high_back == high);
    CpuSet unchanged = top;
    from_json(nlohmann::json{1024}, unchanged);
    NX_CHECK(unchanged == top);

    // The native conversion covers the last CPU_SETSIZE slot.
    cpu_set_t native{};
    nexigen::runtime::thread_management_detail::fill_native_cpu_set(high, native);
    NX_CHECK(CPU_ISSET(1023, &native));
    NX_CHECK(!CPU_ISSET(1022, &native));

    // Priority bounds include 99 and reject 100/-1, including the unsigned
    // JSON representation that bypasses the signed branch.
    ThreadSpec spec{};
    NX_CHECK(spec.set_scheduler(SchedulingPolicy::FIFO, 99).has_value());
    NX_CHECK(!spec.set_scheduler(SchedulingPolicy::FIFO, 100).has_value());
    ThreadSpec parsed = spec;
    from_json(nlohmann::json{{"policy", "fifo"}, {"priority", 100U}}, parsed);
    NX_CHECK(parsed == spec); // unsigned 100 rejected, destination untouched
    from_json(nlohmann::json{{"policy", "rr"}, {"priority", 99U}}, parsed);
    NX_CHECK(parsed.policy() == SchedulingPolicy::RR);
    NX_CHECK(parsed.priority() == 99);

    // Report masks accept the full 32-bit range and reject the next value.
    ThreadApplyReport report{};
    from_json(nlohmann::json{{"requested", 0xffffffffU}}, report);
    NX_CHECK(report.requested() == 0xffffffffU);
    ThreadApplyReport untouched{};
    from_json(nlohmann::json{{"requested", 0x100000000ULL}}, untouched);
    NX_CHECK(untouched.requested() == 0U);

    // An empty primary spec inherits the fallback; one requested field wins.
    ThreadSpec fallback{};
    NX_CHECK(fallback.set_name("fallback").has_value());
    fallback.set_cpus(CpuSet::from_core_mask(1ULL << 1U));
    const ThreadSpec empty{};
    NX_CHECK(effective_thread_spec(empty, fallback) == fallback);
    ThreadSpec primary{};
    NX_CHECK(primary.set_name("primary").has_value());
    NX_CHECK(effective_thread_spec(primary, fallback) == primary);
#if defined(__linux__)
    // Rolling back a successfully applied scheduler restores the captured
    // snapshot without recording a rollback failure.
    nexigen::runtime::thread_management_detail::ThreadStateSnapshot snapshot{};
    NX_CHECK(nexigen::runtime::thread_management_detail::snapshot_current(snapshot));
    ThreadApplyReport rollback{};
    nexigen::runtime::thread_management_detail::rollback_applied_attributes(
        snapshot, ThreadApplyReport::scheduler_mask, rollback);
    NX_CHECK(rollback.rollback_failed() == 0U);
#endif
}

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
nexigen::core::fault_injection::FaultPoint g_thread_calls[32]{};
std::size_t g_thread_call_count = 0;
std::uint32_t g_thread_fault_mask = 0;

bool record_thread_fault(nexigen::core::fault_injection::FaultPoint point) noexcept {
    if (g_thread_call_count < 32U) {
        g_thread_calls[g_thread_call_count++] = point;
    }
    const auto bit = 1U << static_cast<std::uint32_t>(point);
    return (g_thread_fault_mask & bit) != 0U;
}

void reset_thread_faults() {
    g_thread_call_count = 0;
    g_thread_fault_mask = 0;
    nexigen::core::fault_injection::set_fault_hook(record_thread_fault);
}

[[nodiscard]] bool saw_thread_call(nexigen::core::fault_injection::FaultPoint point) {
    for (std::size_t i = 0; i < g_thread_call_count; ++i) {
        if (g_thread_calls[i] == point) {
            return true;
        }
    }
    return false;
}
#endif
void test_thread_apply_failure_modes() {
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    using nexigen::core::fault_injection::FaultPoint;
    std::uint64_t original = 0;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(original).has_value());
    const std::uint64_t core = first_core_of(original);
    NX_CHECK(core < 64U);

    auto make_spec = [&] {
        ThreadSpec spec{};
        spec.set_cpus(CpuSet::from_core_mask(1ULL << core));
        NX_CHECK(spec.set_name("rt-fault-test").has_value());
        NX_CHECK(spec.set_scheduler(SchedulingPolicy::FIFO, 1).has_value());
        return spec;
    };

    // @scenario core/thread-management#EPERM for required FIFO aborts startup
    // Required: affinity succeeds, FIFO returns EPERM, and the earlier changes
    // are restored in reverse order before the error is returned.
    {
        ThreadSpec spec = make_spec();
        spec.set_apply_mode(ThreadApplyMode::Required);
        reset_thread_faults();
        g_thread_fault_mask = 1U << static_cast<std::uint32_t>(FaultPoint::Thread_set_scheduler);
        ThreadApplyReport report{};
        bool ok = true;
        std::uint64_t before_mask = 0;
        std::uint64_t after_mask = 0;
        char before_name[16]{};
        char after_name[16]{};
        std::jthread worker([&] {
            static_cast<void>(nexigen::runtime::affinity::self_affinity(before_mask));
            static_cast<void>(
                ::pthread_getname_np(::pthread_self(), before_name, sizeof(before_name)));
            ok = apply_thread_spec_self(spec, report).has_value();
            static_cast<void>(nexigen::runtime::affinity::self_affinity(after_mask));
            static_cast<void>(
                ::pthread_getname_np(::pthread_self(), after_name, sizeof(after_name)));
        });
        worker.join();
        NX_CHECK(!ok);
        NX_CHECK(report.first_error() == ErrorCode::SystemError);
        // @scenario core/thread-management#Required FIFO failure rolls back earlier changes
        NX_CHECK(report.applied() ==
                 (ThreadApplyReport::name_mask | ThreadApplyReport::affinity_mask));
        NX_CHECK(report.failed() == ThreadApplyReport::scheduler_mask);
        NX_CHECK(report.rollback_failed() == 0U);
        // @scenario core/thread-management#Required failure restores earlier changes
        NX_CHECK(before_mask == after_mask);
        NX_CHECK(std::string_view(before_name) == std::string_view(after_name));
        NX_CHECK(g_thread_call_count == 6U);
        if (g_thread_call_count == 6U) {
            NX_CHECK(g_thread_calls[0] == FaultPoint::Thread_snapshot);
            NX_CHECK(g_thread_calls[1] == FaultPoint::Thread_set_name);
            NX_CHECK(g_thread_calls[2] == FaultPoint::Thread_set_affinity);
            NX_CHECK(g_thread_calls[3] == FaultPoint::Thread_set_scheduler);
            NX_CHECK(g_thread_calls[4] == FaultPoint::Thread_restore_affinity);
            NX_CHECK(g_thread_calls[5] == FaultPoint::Thread_restore_name);
        }
    }

    // @scenario core/thread-management#EPERM for best-effort FIFO leaves a visible partial state
    // Best effort: the same EPERM is visible but leaves the successful
    // name/affinity changes in place and does not invoke rollback.
    {
        ThreadSpec spec = make_spec();
        reset_thread_faults();
        g_thread_fault_mask = 1U << static_cast<std::uint32_t>(FaultPoint::Thread_set_scheduler);
        ThreadApplyReport report{};
        bool ok = false;
        std::uint64_t after_mask = 0;
        char after_name[16]{};
        std::jthread worker([&] {
            ok = apply_thread_spec_self(spec, report).has_value();
            static_cast<void>(nexigen::runtime::affinity::self_affinity(after_mask));
            static_cast<void>(
                ::pthread_getname_np(::pthread_self(), after_name, sizeof(after_name)));
        });
        worker.join();
        NX_CHECK(ok);
        NX_CHECK(after_mask == (1ULL << core));
        NX_CHECK(std::string_view(after_name) == "rt-fault-test");
        NX_CHECK(report.failed() == ThreadApplyReport::scheduler_mask);
        NX_CHECK(report.applied() ==
                 (ThreadApplyReport::name_mask | ThreadApplyReport::affinity_mask));
        NX_CHECK(report.rollback_failed() == 0U);
        NX_CHECK(!saw_thread_call(FaultPoint::Thread_restore_affinity));
        NX_CHECK(!saw_thread_call(FaultPoint::Thread_restore_name));
    }

    // @scenario core/thread-management#Independent failures are all attempted
    // Independent best-effort failures do not prevent later operations.
    {
        ThreadSpec spec = make_spec();
        reset_thread_faults();
        g_thread_fault_mask = (1U << static_cast<std::uint32_t>(FaultPoint::Thread_set_name)) |
                              (1U << static_cast<std::uint32_t>(FaultPoint::Thread_set_affinity)) |
                              (1U << static_cast<std::uint32_t>(FaultPoint::Thread_set_scheduler));
        ThreadApplyReport report{};
        NX_CHECK(apply_thread_spec_self(spec, report).has_value());
        NX_CHECK(report.failed() == report.requested());
        NX_CHECK(report.applied() == 0U);
        NX_CHECK(saw_thread_call(FaultPoint::Thread_set_name));
        NX_CHECK(saw_thread_call(FaultPoint::Thread_set_affinity));
        NX_CHECK(saw_thread_call(FaultPoint::Thread_set_scheduler));
    }
    // A rollback failure is explicit rather than being reported as a clean
    // restoration. The worker exits immediately so no affinity cleanup is needed.
    {
        ThreadSpec spec = make_spec();
        spec.set_apply_mode(ThreadApplyMode::Required);
        reset_thread_faults();
        g_thread_fault_mask =
            (1U << static_cast<std::uint32_t>(FaultPoint::Thread_set_scheduler)) |
            (1U << static_cast<std::uint32_t>(FaultPoint::Thread_restore_affinity));
        ThreadApplyReport report{};
        bool ok = true;
        std::jthread worker([&] { ok = apply_thread_spec_self(spec, report).has_value(); });
        worker.join();
        NX_CHECK(!ok);
        NX_CHECK(report.rollback_failed() == ThreadApplyReport::affinity_mask);
        NX_CHECK(report.first_error() == ErrorCode::SystemError);
    }

    // Snapshot and default-spec paths: a snapshot error changes nothing, while
    // a default spec performs no attribute operation at all.
    {
        ThreadSpec spec = make_spec();
        spec.set_apply_mode(ThreadApplyMode::Required);
        reset_thread_faults();
        g_thread_fault_mask = 1U << static_cast<std::uint32_t>(FaultPoint::Thread_snapshot);
        ThreadApplyReport report{};
        NX_CHECK(!apply_thread_spec_self(spec, report).has_value());
        NX_CHECK(report.first_error() == ErrorCode::SystemError);
        NX_CHECK(!saw_thread_call(FaultPoint::Thread_set_name));

        reset_thread_faults();
        ThreadSpec defaults{};
        NX_CHECK(apply_thread_spec_self(defaults, report).has_value());
        NX_CHECK(g_thread_call_count == 0U);
    }
    nexigen::core::fault_injection::set_fault_hook(nullptr);
#else
    std::printf("thread_apply_failure_modes: fault injection disabled; skipped\n");
#endif
}

void test_thread_apply() {
    ThreadApplyReport report{};
    ThreadSpec defaults{};
    NX_CHECK(apply_thread_spec_self(defaults, report).has_value());
    NX_CHECK(report.requested() == 0U && report.applied() == 0U);
    NX_CHECK(report.complete() && report.first_error() == ErrorCode::Ok);

    ThreadSpec invalid{};
    invalid.set_apply_mode(
        std::bit_cast<ThreadApplyMode>(static_cast<std::underlying_type_t<ThreadApplyMode>>(99)));
    // @scenario core/thread-management#Invalid input causes no partial application
    NX_CHECK(!apply_thread_spec_self(invalid, report).has_value());
    NX_CHECK(report.first_error() == ErrorCode::InvalidArgument);
    NX_CHECK(report.applied() == 0U && report.failed() == 0U);
    std::uint64_t original = 0;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(original).has_value());
    const std::uint64_t core = first_core_of(original);
    NX_CHECK(core < 64U);

    ThreadSpec spec{};
    spec.set_cpus(CpuSet::from_core_mask(1ULL << core));
    NX_CHECK(spec.set_name("rt-apply-test").has_value());
    NX_CHECK(spec.set_scheduler(SchedulingPolicy::Other, 0).has_value());
    spec.set_apply_mode(ThreadApplyMode::Required);

    bool applied = false;
    bool first_work_saw_attributes = false;
    std::uint64_t observed_mask = 0;
    int observed_policy = -1;
    char observed_name[16]{};
    std::jthread worker([&] {
        applied = apply_thread_spec_self(spec, report).has_value();
        // First "work" after application: every requested attribute is already
        // visible on this same thread, with no parent-side pinning window.
        first_work_saw_attributes =
            ::pthread_getname_np(::pthread_self(), observed_name, sizeof(observed_name)) == 0 &&
            nexigen::runtime::affinity::self_affinity(observed_mask).has_value();
        observed_policy = ::sched_getscheduler(0);
    });
    worker.join();
    NX_CHECK(applied);
    // @scenario core/thread-management#First work observes the requested attributes
    NX_CHECK(first_work_saw_attributes);
    // @scenario core/thread-management#Affinity application is isolated
    NX_CHECK(observed_mask == (1ULL << core));
    // @scenario core/thread-management#Name application is isolated
    NX_CHECK(std::string_view(observed_name) == "rt-apply-test");
    // @scenario core/thread-management#Scheduler application is isolated
    NX_CHECK(observed_policy == SCHED_OTHER);
    NX_CHECK(report.requested() ==
             (ThreadApplyReport::name_mask | ThreadApplyReport::affinity_mask |
              ThreadApplyReport::scheduler_mask));
    NX_CHECK(report.applied() == report.requested());
    NX_CHECK(report.failed() == 0U && report.rollback_failed() == 0U);
    NX_CHECK(report.complete());
}

void test_thread_report_and_publication() {
    ThreadApplyReport partial{};
    const nlohmann::json input{{"requested", 7U},
                               {"applied", 3U},
                               {"failed", 4U},
                               {"rollback_failed", 0U},
                               {"first_error", "SystemError"}};
    from_json(input, partial);
    NX_CHECK(partial.requested() == 7U && partial.applied() == 3U);
    NX_CHECK(partial.failed() == 4U && partial.rollback_failed() == 0U);
    NX_CHECK(partial.first_error() == ErrorCode::SystemError);
    NX_CHECK(!partial.complete());
    const std::string rendered = partial.to_string();
    // @scenario core/thread-management#Partial report renders and round-trips
    NX_CHECK(rendered.find("applied=3") != std::string::npos);
    NX_CHECK(rendered.find("failed=4") != std::string::npos);
    NX_CHECK(rendered.find("first_error=SystemError") != std::string::npos);
    NX_CHECK(to_string(partial) == rendered);
    NX_CHECK(std::format("{}", partial) == rendered);
    const nlohmann::json output = partial;
    ThreadApplyReport recovered{};
    from_json(output, recovered);
    NX_CHECK(recovered == partial);
    for (const nlohmann::json& bad :
         {nlohmann::json{{"applied", -1}}, nlohmann::json{{"failed", "4"}},
          nlohmann::json{{"first_error", "Missing"}}, nlohmann::json{{"first_error", 4}},
          nlohmann::json(9)}) {
        ThreadApplyReport unchanged = partial;
        from_json(bad, unchanged);
        NX_CHECK(unchanged == partial);
    }

    // Startup publication pattern used by every worker integration: the report
    // is written once, then readiness is released. An acquiring reader sees the
    // complete immutable snapshot; there is no per-record atomic traffic.
    struct StartCell {
        ThreadApplyReport report{};
        std::atomic<bool> ready{false};
    } start{};
    std::uint64_t original = 0;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(original).has_value());
    ThreadSpec spec{};
    spec.set_cpus(CpuSet::from_core_mask(1ULL << first_core_of(original)));
    std::jthread producer([&] {
        static_cast<void>(apply_thread_spec_self(spec, start.report));
        start.ready.store(true, std::memory_order_release);
    });
    while (!start.ready.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    producer.join();
    NX_CHECK(start.report.complete());
    NX_CHECK(start.report.applied() == ThreadApplyReport::affinity_mask);
    NX_CHECK(start.report.first_error() == ErrorCode::Ok);
}
void test_rt_integration_opt_in() {
    if (std::getenv("NEXIGEN_RT_INTEGRATION_TESTS") == nullptr) {
        std::printf("rt_integration: skipped (set NEXIGEN_RT_INTEGRATION_TESTS=1 "
                    "on a CAP_SYS_NICE RT host to enable)\n");
        return;
    }
    std::uint64_t original = 0;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(original).has_value());
    const std::uint64_t core = first_core_of(original);
    NX_CHECK(core < 64U);
    for (const auto policy : {SchedulingPolicy::FIFO, SchedulingPolicy::RR}) {
        ThreadSpec spec{};
        spec.set_cpus(CpuSet::from_core_mask(1ULL << core));
        NX_CHECK(spec.set_name("rt-live").has_value());
        NX_CHECK(spec.set_scheduler(policy, 1).has_value());
        spec.set_apply_mode(ThreadApplyMode::Required);

        ThreadApplyReport report{};
        bool applied = false;
        std::uint64_t observed_mask = 0;
        int observed_policy = -1;
        sched_param observed_param{};
        char observed_name[16]{};
        std::jthread worker([&] {
            applied = apply_thread_spec_self(spec, report).has_value();
            static_cast<void>(nexigen::runtime::affinity::self_affinity(observed_mask));
            observed_policy = ::sched_getscheduler(0);
            static_cast<void>(::sched_getparam(0, &observed_param));
            static_cast<void>(
                ::pthread_getname_np(::pthread_self(), observed_name, sizeof(observed_name)));
        });
        worker.join();
        NX_CHECK(applied); // requires CAP_SYS_NICE only when explicitly enabled
        NX_CHECK(report.complete());
        NX_CHECK(observed_mask == (1ULL << core));
        NX_CHECK(std::string_view(observed_name) == "rt-live");
        NX_CHECK(observed_policy == (policy == SchedulingPolicy::FIFO ? SCHED_FIFO : SCHED_RR));
        NX_CHECK(observed_param.sched_priority == 1);
    }
}

} // namespace

// --- enum_traits (change refactor-enum-traits-helper): the table engine must serve
// any enum that specializes EnumTraits, with byte-exact vocabulary, the
// "Unknown" fallback for values outside the table, and the non-throwing JSON
// glue under JSON_NOEXCEPTION. Probe enum deliberately omits Green to test
// out-of-range rendering.
namespace probe {

enum class Color : std::uint8_t { Red, Green, Blue };
} // namespace probe

namespace nexigen::core {

template <> struct EnumTraits<probe::Color> {
    struct Entry {
        probe::Color value;
        std::string_view name;
    };
    static constexpr std::array<Entry, 2> entries{{
        {probe::Color::Red, "red"},
        {probe::Color::Blue, "blue"},
    }};
};

} // namespace nexigen::core

namespace probe {
[[nodiscard]] constexpr std::string_view to_string(Color value) noexcept {
    return nexigen::core::enum_name(value);
}

[[nodiscard]] constexpr bool from_string(std::string_view name, Color& out) noexcept {
    return nexigen::core::enum_value(name, out);
}

inline void to_json(nlohmann::json& j, const Color value) {
    nexigen::core::mandate::enum_to_json(j, value);
}

inline void from_json(const nlohmann::json& j, Color& out) noexcept {
    nexigen::core::mandate::enum_from_json(j, out);
}

} // namespace probe
static_assert(nexigen::core::enum_name(probe::Color::Red) == "red");
static_assert(nexigen::core::enum_name(probe::Color::Green) == "Unknown");
static_assert(probe::to_string(probe::Color::Blue) == "blue");

void test_enum_traits() {
    probe::Color out = probe::Color::Green;
    NX_CHECK(probe::from_string("red", out));
    NX_CHECK(out == probe::Color::Red);
    NX_CHECK(nexigen::core::enum_name(out) == "red");

    // Round trip through JSON (ADL finds the probe glue).
    const nlohmann::json j = probe::Color::Blue;
    NX_CHECK(j == nlohmann::json("blue"));
    probe::Color parsed = probe::Color::Green;
    j.get_to(parsed);
    NX_CHECK(parsed == probe::Color::Blue);

    // Out-of-table value renders "Unknown" (legacy default: arm).
    NX_CHECK(nexigen::core::enum_name(probe::Color::Green) == "Unknown");
    const nlohmann::json unknown = probe::Color::Green;
    NX_CHECK(unknown == nlohmann::json("Unknown"));

    // Unknown name: false, target untouched.
    probe::Color untouched = probe::Color::Red;
    NX_CHECK(!probe::from_string("cyan", untouched));
    NX_CHECK(untouched == probe::Color::Red);
    nlohmann::json bad = "cyan";
    bad.get_to(untouched);
    NX_CHECK(untouched == probe::Color::Red);
    // Non-string JSON: leaves the value unchanged, never throws.
    nlohmann::json number = 42;
    probe::Color after_non_string = probe::Color::Blue;
    number.get_to(after_non_string);
    NX_CHECK(after_non_string == probe::Color::Blue);

    // read_enum by key: missing/wrong-typed keys leave the target untouched.
    const nlohmann::json doc = nlohmann::json{{"color", "blue"}};
    probe::Color field = probe::Color::Green;
    nexigen::core::mandate::read_enum(doc, "color", field);
    NX_CHECK(field == probe::Color::Blue);
    nexigen::core::mandate::read_enum(doc, "missing", field);
    NX_CHECK(field == probe::Color::Blue);
}

// --- settings_fields (change refactor-settings-table-parsing): the shared
// read/write drivers must produce byte-identical diagnostics (wording, field
// name and table order) and leave absent keys untouched.
namespace box_probe {

struct Boxed {
    std::vector<nexigen::core::SettingsDiagnostic> diagnostics;
    std::uint64_t counter = 0;
    std::string path;
};

inline void read_counter(const char* key, const nlohmann::json& document,
                         nexigen::core::SettingsSource source,
                         std::vector<nexigen::core::SettingsDiagnostic>& diagnostics, Boxed& out) {
    nexigen::core::settings_io::read_uint(document, key, 100ULL, out.counter, diagnostics, source);
}
inline void read_path(const char* key, const nlohmann::json& sink,
                      nexigen::core::SettingsSource source,
                      std::vector<nexigen::core::SettingsDiagnostic>& diagnostics, Boxed& out) {
    nexigen::core::settings_io::read_sink_string(sink, key, out.path, diagnostics, source);
}

inline void write_counter(nlohmann::json& object, const char* key, const Boxed& out) {
    object[key] = out.counter;
}

constexpr nexigen::core::settings_io::ReadField<Boxed> fields[]{{"counter", &read_counter}};
constexpr nexigen::core::settings_io::SinkReadField<Boxed> sink_fields[]{{"path", &read_path}};
constexpr nexigen::core::settings_io::WriteField<Boxed> write_fields[]{{"counter", &write_counter}};

} // namespace box_probe

void test_settings_fields() {
    namespace io = nexigen::core::settings_io;
    using box_probe::Boxed;
    using Src = nexigen::core::SettingsSource;
    // Present and in range: value moves in, no diagnostic.
    Boxed ok;
    io::read_fields(nlohmann::json::parse(R"({"counter": 50})", nullptr, false), Src::Local,
                    box_probe::fields, ok);
    io::read_sink_fields(nlohmann::json::parse(R"({"sink": {"path": "/tmp/x"}})", nullptr, false),
                         Src::Local, box_probe::sink_fields, ok);
    NX_CHECK(ok.counter == 50ULL);
    NX_CHECK(ok.path == "/tmp/x");
    NX_CHECK(ok.diagnostics.empty());

    // Missing key: untouched, silent.
    Boxed absent;
    io::read_fields(nlohmann::json::object(), Src::Local, box_probe::fields, absent);
    NX_CHECK(absent.counter == 0ULL);
    NX_CHECK(absent.diagnostics.empty());

    // Out of range and wrong type share the read_uint wording.
    Boxed high;
    io::read_fields(nlohmann::json::parse(R"({"counter": 200})", nullptr, false), Src::Local,
                    box_probe::fields, high);
    NX_CHECK(high.counter == 0ULL);
    NX_CHECK(high.diagnostics.size() == 1);
    NX_CHECK(high.diagnostics[0].field == "counter");
    NX_CHECK(high.diagnostics[0].message == "expected an integer in range");
    Boxed wrong_type;
    io::read_fields(nlohmann::json::parse(R"({"counter": "x"})", nullptr, false), Src::Local,
                    box_probe::fields, wrong_type);
    NX_CHECK(wrong_type.diagnostics.size() == 1);
    NX_CHECK(wrong_type.diagnostics[0].message == "expected an integer in range");

    // The inclusive upper bound itself is accepted.
    Boxed boundary;
    io::read_fields(nlohmann::json::parse(R"({"counter": 100})", nullptr, false), Src::Local,
                    box_probe::fields, boundary);
    NX_CHECK(boundary.counter == 100ULL);
    NX_CHECK(boundary.diagnostics.empty());

    // File reads: empty and missing paths are Absent, a real file is read
    // whole, and descriptor 0 is a valid open result rather than an error.
    std::string text = "sentinel";
    NX_CHECK(io::read_text_file("", text) == io::FileRead::Absent);
    NX_CHECK(io::read_text_file("/tmp/opencode/core_settings_io_missing.txt", text) ==
             io::FileRead::Absent);
    const std::string file_path =
        "/tmp/opencode/core_settings_io_" + std::to_string(static_cast<long>(::getpid())) + ".txt";
    {
        const int fd = ::open(file_path.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0600);
        NX_CHECK(fd >= 0);
        const std::string payload = "settings";
        NX_CHECK(::write(fd, payload.data(), payload.size()) ==
                 static_cast<ssize_t>(payload.size()));
        static_cast<void>(::close(fd));
    }
    NX_CHECK(io::read_text_file(file_path, text) == io::FileRead::Ok);
    NX_CHECK(text == "settings");
    const int saved_stdin = ::dup(STDIN_FILENO);
    NX_CHECK(saved_stdin >= 0);
    NX_CHECK(::close(STDIN_FILENO) == 0);
    std::string low_fd_text;
    const io::FileRead low_fd_read = io::read_text_file(file_path, low_fd_text);
    int restored_stdin = -1;
    if (saved_stdin >= 0) {
        restored_stdin = ::dup2(saved_stdin, STDIN_FILENO);
    }
    static_cast<void>(::close(saved_stdin));
    NX_CHECK(restored_stdin == STDIN_FILENO);
    NX_CHECK(low_fd_read == io::FileRead::Ok);
    NX_CHECK(low_fd_text == "settings");
    {
        const int fd = ::open(file_path.c_str(), O_TRUNC | O_WRONLY);
        NX_CHECK(fd >= 0);
        static_cast<void>(::close(fd));
    }
    std::string empty_text = "sentinel";
    NX_CHECK(io::read_text_file(file_path, empty_text) == io::FileRead::Ok);
    NX_CHECK(empty_text.empty());
    static_cast<void>(::unlink(file_path.c_str()));
    // Sink that is not an object: the one shared diagnostic, sink fields skipped.
    Boxed bad_sink;
    io::read_sink_fields(nlohmann::json::parse(R"({"sink": 7})", nullptr, false), Src::Local,
                         box_probe::sink_fields, bad_sink);
    NX_CHECK(bad_sink.diagnostics.size() == 1);
    NX_CHECK(bad_sink.diagnostics[0].field == "sink");
    NX_CHECK(bad_sink.diagnostics[0].message == "expected a JSON object");
    NX_CHECK(bad_sink.path.empty());

    // Table order = diagnostic order (document fields first, then sink).
    Boxed order;
    const nlohmann::json dirty =
        nlohmann::json::parse(R"({"counter": 999, "sink": 3})", nullptr, false);
    io::read_fields(dirty, Src::Local, box_probe::fields, order);
    io::read_sink_fields(dirty, Src::Local, box_probe::sink_fields, order);
    NX_CHECK(order.diagnostics.size() == 2);
    NX_CHECK(order.diagnostics[0].field == "counter");
    NX_CHECK(order.diagnostics[1].field == "sink");

    // Write table + shared diagnostics array mirror the read side.
    nlohmann::json out_json;
    io::write_fields(out_json, box_probe::write_fields, high);
    io::write_diagnostics(out_json, high.diagnostics);
    NX_CHECK(out_json["counter"] == 0ULL);
    NX_CHECK(out_json["diagnostics"].is_array());
    NX_CHECK(out_json["diagnostics"].size() == 1);
    NX_CHECK(out_json["diagnostics"][0]["field"] == "counter");
}

void test_integrity() {
    namespace integrity = nexigen::core::integrity;

    // Published check values and the empty input.
    // @scenario core/integrity#Standard vectors match
    NX_CHECK(integrity::crc32c(std::string_view("123456789")) == 0xE3069283U);
    NX_CHECK(integrity::crc64(std::string_view("123456789")) == 0x995DC9BBDF1939FAULL);
    // @scenario core/integrity#Empty input has a defined result
    NX_CHECK(integrity::crc32c(std::string_view{}) == 0U);
    NX_CHECK(integrity::crc64(std::string_view{}) == 0U);
    // Streaming equals one-shot.
    const std::string_view text = "streaming-crc-check-0123456789";
    integrity::Crc32c crc32;
    crc32.update(text.substr(0, 7));
    crc32.update(text.substr(7));
    // @scenario core/integrity#Streaming equals one-shot
    NX_CHECK(crc32.finish() == integrity::crc32c(text));
    integrity::Crc64 crc64;
    crc64.update(text.substr(0, 3));
    crc64.update(text.substr(3));
    NX_CHECK(crc64.finish() == integrity::crc64(text));

    // FIPS 180-4 vectors and incremental equality.
    // @scenario core/integrity#Known digest matches
    NX_CHECK(integrity::sha256_hex(std::string_view{}) ==
             "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    // @scenario core/integrity#Existing call sites keep compiling
    NX_CHECK(integrity::Sha256{}.finish() == integrity::Sha256{}.finish());
    NX_CHECK(integrity::sha256_hex(std::string_view("abc")) ==
             "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    integrity::Sha256 incremental;
    incremental.update(std::string_view("a"));
    incremental.update(std::string_view("bc"));
    const auto incremental_digest = incremental.finish();
    integrity::Sha256 whole;
    whole.update(std::string_view("abc"));
    NX_CHECK(incremental_digest == whole.finish());

    // Constant-time comparison: equal, case-folded, first/last mismatch, length.
    NX_CHECK(integrity::digests_equal("abcdef", "abcdef"));
    NX_CHECK(integrity::digests_equal("ABCDEF", "abcdef"));
    // @scenario core/integrity#Mismatch in the first character takes as long as the last
    NX_CHECK(!integrity::digests_equal("abcdef", "bbcdef"));
    NX_CHECK(!integrity::digests_equal("abcdef", "abcdee"));
    // @scenario core/integrity#Length mismatch is rejected
    NX_CHECK(!integrity::digests_equal("abc", "abcd"));

    // Verified load: matching content, wrong digest, missing file.
    const std::string path =
        "/tmp/opencode/core_integrity_" + std::to_string(static_cast<long>(::getpid())) + ".json";
    const std::string first = "{\"value\":42}\n";
    {
        const int fd = ::open(path.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0600);
        NX_CHECK(fd >= 0);
        NX_CHECK(::write(fd, first.data(), first.size()) == static_cast<ssize_t>(first.size()));
        static_cast<void>(::close(fd));
    }
    const std::string first_digest = integrity::sha256_hex(std::string_view(first));
    const auto loaded = integrity::read_verified(path, first_digest);
    // @scenario core/integrity#Matching content is returned
    NX_CHECK(loaded.has_value() && *loaded == first);
    const auto refused = integrity::read_verified(path, std::string(64, '0'));
    NX_CHECK(!refused.has_value() && refused.error() == nexigen::core::ErrorCode::SecurityError);
    const auto absent = integrity::read_verified(path + ".missing", first_digest);
    NX_CHECK(!absent.has_value() && absent.error() == nexigen::core::ErrorCode::InvalidArgument);

    // A file replaced between two loads cannot pass with the old digest.
    const std::string second = "{\"value\":43}\n";
    {
        const int fd = ::open(path.c_str(), O_TRUNC | O_WRONLY);
        NX_CHECK(fd >= 0);
        NX_CHECK(::write(fd, second.data(), second.size()) == static_cast<ssize_t>(second.size()));
        static_cast<void>(::close(fd));
    }
    const auto stale = integrity::read_verified(path, first_digest);
    // @scenario core/integrity#Changed content is refused
    NX_CHECK(!stale.has_value() && stale.error() == nexigen::core::ErrorCode::SecurityError);
    const auto fresh =
        integrity::read_verified(path, integrity::sha256_hex(std::string_view(second)));
    NX_CHECK(fresh.has_value() && *fresh == second);
    static_cast<void>(std::remove(path.c_str()));
    // The hashing path itself allocates nothing.
    std::array<std::uint8_t, 128> buffer{};
    const std::size_t before = g_alloc_used;
    integrity::Crc32c plain_crc32;
    plain_crc32.update(buffer);
    static_cast<void>(plain_crc32.finish());
    integrity::Crc64 plain_crc64;
    plain_crc64.update(buffer);
    static_cast<void>(plain_crc64.finish());
    integrity::Sha256 plain_sha;
    plain_sha.update(buffer);
    const auto digest = plain_sha.finish();
    static_cast<void>(digest);
    // @scenario core/integrity#Buffer hashing allocates nothing
    NX_CHECK(g_alloc_used == before);
}

void test_null_meter() {
    static_assert(nexigen::core::concepts::MeterLike<nexigen::core::NullMeter>);
    static_assert(nexigen::core::concepts::CounterLike<nexigen::core::NullMeter::Counter>);

    const auto counter = nexigen::core::NullMeter::create_counter<>("noop", "1");
    NX_CHECK(counter.has_value());
    (*counter)->add(3U);
    (*counter)->inc();
    NX_CHECK(counter.has_value());
}

void test_core_concepts() {
    using namespace nexigen::core;

    struct Pod {
        int x;
    };
    struct NonPod {
        std::string text;
    };
    static_assert(concepts::Message<Pod>);
    static_assert(!concepts::Message<NonPod>);
    struct MinimalLogger {
        void log(LogLevel, std::string_view) noexcept {}
    };
    struct ThrowingLogger {
        void log(LogLevel, std::string_view) {}
    };
    static_assert(concepts::LevelLogger<MinimalLogger>);
    static_assert(!concepts::LevelLogger<ThrowingLogger>);

    struct GoodSink {
        Status on_event(const Pod&) noexcept { return {}; }
        Status flush() noexcept { return {}; }
    };
    struct OldNameSink {
        Status on_snapshot(const Pod&) noexcept { return {}; }
        Status flush() noexcept { return {}; }
    };
    struct ThrowingSink {
        Status on_event(const Pod&) { return {}; }
        Status flush() noexcept { return {}; }
    };
    struct NoStopSink : GoodSink {};
    static_assert(concepts::Sink<GoodSink, Pod>);
    static_assert(!concepts::Sink<OldNameSink, Pod>);
    static_assert(!concepts::Sink<ThrowingSink, Pod>);
    static_assert(!concepts::LifecycleSink<NoStopSink, Pod>);

    struct GoodGauge {
        void set(int) noexcept {}
        void add(int) noexcept {}
        void sub(int) noexcept {}
    };
    struct NoSubGauge {
        void set(int) noexcept {}
        void add(int) noexcept {}
    };
    static_assert(concepts::GaugeLike<GoodGauge, int>);
    static_assert(!concepts::GaugeLike<NoSubGauge, int>);

    struct GoodState {
        bool set(std::string_view) noexcept { return true; }
    };
    struct VoidState {
        void set(std::string_view) noexcept {}
    };
    static_assert(concepts::StateGaugeLike<GoodState>);
    static_assert(!concepts::StateGaugeLike<VoidState>);

    struct Plain {
        int value{};
    };
    struct Rendering {
        [[nodiscard]] std::string to_string() const { return "x"; }
    };
    struct GoodStats {
        void record(double) noexcept {}
        Rendering read() const { return {}; }
        Rendering snapshot() const { return {}; }
    };
    struct BadStats {
        void record(double) noexcept {}
        Plain read() const { return {}; }
        Plain snapshot() const { return {}; }
    };
    static_assert(concepts::Diagnosable<Rendering>);
    static_assert(!concepts::Diagnosable<Plain>);
    static_assert(concepts::DescriptiveStatisticsLike<GoodStats>);
    static_assert(!concepts::DescriptiveStatisticsLike<BadStats>);
    struct GoodHistogram {
        void record(double) noexcept {}
        Rendering read() const { return {}; }
        Rendering snapshot() const { return {}; }
    };
    struct NoRecordHistogram {
        Rendering read() const { return {}; }
        Rendering snapshot() const { return {}; }
    };
    static_assert(concepts::HistogramLike<GoodHistogram>);
    static_assert(!concepts::HistogramLike<NoRecordHistogram>);

    static_assert(concepts::MeterLike<NullMeter>);
    static_assert(std::is_empty_v<NullMeter>);
    static_assert(std::is_empty_v<NullMeter::Counter>);
    static_assert(!concepts::InstrumentMeterLike<NullMeter>);

    const std::size_t before = g_alloc_used;
    const SinkBinding<Pod> binding{};
    NX_CHECK(binding.on_event == nullptr);
    NX_CHECK(binding.flush == nullptr);
    NX_CHECK(g_alloc_used == before);

    const auto first = NullMeter::create_counter("noop");
    const auto second = NullMeter::create_counter<>("noop");
    NX_CHECK(first.has_value());
    NX_CHECK(second.has_value());
    NX_CHECK(*first == *second);
}

void test_app_id() {
    using nexigen::core::AppId;
    static_assert(sizeof(AppId) == 16);
    static_assert(std::is_trivially_copyable_v<AppId>);
    static_assert(AppId::literal_is_valid("WAIT"));
    static_assert(!AppId::literal_is_valid("WAIT!"));
    static_assert(!AppId::literal_is_valid("ABCDEFGHIJKLMNOPQ"));

    AppId unset;
    NX_CHECK(unset.empty());
    NX_CHECK(unset.size() == 0);
    NX_CHECK(unset.text().empty());
    NX_CHECK(unset.to_string().empty());

    auto id = AppId::create("CN_LOOP_1");
    NX_CHECK(id.has_value());
    NX_CHECK(id->size() == 9);
    NX_CHECK(id->text() == "CN_LOOP_1");
    NX_CHECK(id->to_string() == "CN_LOOP_1");
    NX_CHECK(std::format("{}", *id) == "CN_LOOP_1");
    for (std::size_t i = id->size(); i < AppId::capacity; ++i) {
        NX_CHECK(id->data()[i] == '\0');
    }

    auto full = AppId::create("ABCDEFGHIJKLMNOP");
    NX_CHECK(full.has_value());
    NX_CHECK(full->size() == 16);
    NX_CHECK(full->text().size() == 16);

    // Alphabet boundaries are permitted on both ends of every range.
    for (const std::string_view edge : {"A", "Z", "a", "z", "0", "9"}) {
        NX_CHECK(AppId::create(edge).has_value());
    }
    NX_CHECK(!AppId::create("").has_value());
    NX_CHECK(!AppId::create("ABCDEFGHIJKLMNOPQ").has_value());
    NX_CHECK(!AppId::create("CN LOOP").has_value());
    NX_CHECK(!AppId::create("CN.LOOP").has_value());
    NX_CHECK(!AppId::create("CN/LOOP").has_value());
    NX_CHECK(!AppId::create("CN\"LOOP").has_value());
    NX_CHECK(!AppId::create("CN\\LOOP").has_value());
    const char with_nul[] = {'C', 'N', '\0', 'L'};
    NX_CHECK(!AppId::create(std::string_view(with_nul, 4)).has_value());

    auto same = AppId::create("CN_LOOP_1");
    NX_CHECK(*id == *same);
    auto other = AppId::create("CN_LOOP_2");
    NX_CHECK(!(*id == *other));

    const auto literal = AppId::from_literal("WAIT");
    NX_CHECK(literal.text() == "WAIT");

    nlohmann::json j = *id;
    NX_CHECK(j.is_string() && j.get<std::string>() == "CN_LOOP_1");
    AppId parsed;
    nexigen::core::from_json(j, parsed);
    NX_CHECK(parsed == *id);

    AppId unchanged = AppId::from_literal("KEEP");
    nexigen::core::from_json(nlohmann::json(42), unchanged);
    NX_CHECK(unchanged.text() == "KEEP");
    nexigen::core::from_json(nlohmann::json("BAD ID"), unchanged);
    NX_CHECK(unchanged.text() == "KEEP");
    nexigen::core::from_json(nlohmann::json("ABCDEFGHIJKLMNOPQ"), unchanged);
    NX_CHECK(unchanged.text() == "KEEP");
}
// --- mutation-wave1 helpers (change mutation-wave1, ADR 0070).

std::atomic<bool> g_sink_signal_seen{false};

void sink_wave1_signal_handler(int) {
    const int saved_errno = errno;
    g_sink_signal_seen.store(true, std::memory_order_release);
    errno = saved_errno;
}

bool sink_thread_blocked(pid_t tid) {
    char path[64];
    std::snprintf(path, sizeof(path), "/proc/self/task/%d/stat", static_cast<int>(tid));
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    char buf[256];
    const ssize_t n = ::read(fd, buf, sizeof(buf) - 1U);
    ::close(fd);
    if (n <= 0) {
        return false;
    }
    buf[n] = '\0';
    const char* state = nullptr;
    for (ssize_t i = 0; i < n; ++i) {
        if (buf[i] == ')') {
            state = buf + i + 1;
        }
    }
    if (state == nullptr || state + 1 >= buf + n) {
        return false;
    }
    return state[1] == 'S' || state[1] == 'D';
}

void run_sink_eintr_wave1() {
    int fds[2] = {-1, -1};
    NX_CHECK(::pipe2(fds, O_CLOEXEC) == 0);
    if (fds[0] < 0 || fds[1] < 0) {
        return;
    }
    static char filler[4096] = {};
    const int old_flags = ::fcntl(fds[1], F_GETFL);
    NX_CHECK(old_flags >= 0);
    NX_CHECK(::fcntl(fds[1], F_SETFL, old_flags | O_NONBLOCK) == 0);
    bool full = false;
    for (int i = 0; i < 1024 && !full; ++i) {
        const ssize_t w = ::write(fds[1], filler, sizeof(filler));
        if (w < 0 && errno == EAGAIN) {
            full = true;
        } else if (w <= 0) {
            break;
        }
    }
    NX_CHECK(full);
    NX_CHECK(::fcntl(fds[1], F_SETFL, old_flags) == 0);
    struct sigaction previous{};
    struct sigaction action{};
    action.sa_handler = &sink_wave1_signal_handler;
    g_sink_signal_seen.store(false, std::memory_order_release);
    NX_CHECK(::sigaction(SIGUSR1, &action, &previous) == 0);
    const pid_t main_tid = static_cast<pid_t>(::syscall(SYS_gettid));
    const pthread_t main_thread = ::pthread_self();
    std::atomic<bool> main_done{false};
    std::jthread helper([&]() {
        bool blocked = false;
        for (int i = 0; i < 50'000'000 && !blocked && !main_done.load(std::memory_order_acquire);
             ++i) {
            blocked = sink_thread_blocked(main_tid);
            if (!blocked) {
                std::this_thread::yield();
            }
        }
        if (!blocked) {
            return;
        }
        static_cast<void>(::pthread_kill(main_thread, SIGUSR1));
        while (!g_sink_signal_seen.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        char drain[4096];
        const ssize_t drained_bytes = ::read(fds[0], drain, sizeof(drain));
        static_cast<void>(drained_bytes);
    });
    const nexigen::core::Status retried = nexigen::core::sink_io::write_all(fds[1], "x", 1);
    main_done.store(true, std::memory_order_release);
    helper.join();
    NX_CHECK(retried.has_value());
    NX_CHECK(::sigaction(SIGUSR1, &previous, nullptr) == 0);
    ::close(fds[0]);
    ::close(fds[1]);
}

void run_sink_partial_wave1() {
    int fds[2] = {-1, -1};
    NX_CHECK(::pipe2(fds, O_CLOEXEC) == 0);
    if (fds[0] < 0 || fds[1] < 0) {
        return;
    }
    const int capacity = ::fcntl(fds[1], F_GETPIPE_SZ);
    NX_CHECK(capacity > 4096);
    if (capacity <= 4096) {
        ::close(fds[0]);
        ::close(fds[1]);
        return;
    }
    const std::size_t prefill = static_cast<std::size_t>(capacity) - 4096U;
    static char fill_buf[4096] = {};
    std::size_t filled = 0;
    while (filled < prefill) {
        const std::size_t chunk = std::min(prefill - filled, sizeof(fill_buf));
        const ssize_t w = ::write(fds[1], fill_buf, chunk);
        if (w <= 0) {
            break;
        }
        filled += static_cast<std::size_t>(w);
    }
    NX_CHECK(filled == prefill);

    static char wave_blob[16384] = {};
    for (std::size_t i = 0; i < 8192U; ++i) {
        wave_blob[i] = static_cast<char>((i * 13U + 1U) & 0xFFU);
    }
    struct sigaction previous{};
    struct sigaction action{};
    action.sa_handler = &sink_wave1_signal_handler;
    g_sink_signal_seen.store(false, std::memory_order_release);
    NX_CHECK(::sigaction(SIGUSR1, &action, &previous) == 0);
    const pid_t main_tid = static_cast<pid_t>(::syscall(SYS_gettid));
    const pthread_t main_thread = ::pthread_self();
    std::atomic<bool> main_done{false};
    std::atomic<std::size_t> drained{0};
    std::jthread helper([&]() {
        bool blocked = false;
        for (int i = 0; i < 50'000'000 && !blocked && !main_done.load(std::memory_order_acquire);
             ++i) {
            blocked = sink_thread_blocked(main_tid);
            if (!blocked) {
                std::this_thread::yield();
            }
        }
        if (!blocked) {
            return;
        }
        static_cast<void>(::pthread_kill(main_thread, SIGUSR1));
        while (!g_sink_signal_seen.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        char buf[4096];
        std::size_t total = 0;
        ssize_t n = 0;
        while ((n = ::read(fds[0], buf, sizeof(buf))) > 0) {
            total += static_cast<std::size_t>(n);
        }
        drained.store(total, std::memory_order_release);
    });
    const nexigen::core::Status full = nexigen::core::sink_io::write_all(fds[1], wave_blob, 8192U);
    main_done.store(true, std::memory_order_release);
    ::close(fds[1]);
    helper.join();
    NX_CHECK(full.has_value());
    NX_CHECK(drained.load(std::memory_order_acquire) == prefill + 8192U);
    NX_CHECK(::sigaction(SIGUSR1, &previous, nullptr) == 0);
    ::close(fds[0]);
}

void test_integrity_wave1() {
    struct ShaVector {
        std::size_t size;
        const char* hex;
    };
    constexpr ShaVector vectors[] = {
        {32U, "ab5f8b5cb9435354c7b58603592d5faf081e17ceb05f7a7c67f4b666f12ca457"},
        {55U, "e7313d333c272e639f790978283f9eb392e843d0f29b7016828bb1daa4aac70b"},
        {56U, "4324d65f3c103567f5589c710bc08f8523f929a9272e3af36fc968e52abc6c27"},
        {57U, "35df609437dcfea3279283ab79fd554e2bf78f8f7ae2de532d8ee300b09e8f73"},
        {63U, "81c80242132f230c3bd41b3e63bbcff16107339549214a99614ff26664625055"},
        {64U, "39e3d7b6b5d075d37d053ad89b24b41bef4f3c29760c84447cab3f3be1882241"},
        {65U, "aacca6ff74fdbb296d165a45cecfa04e5127bc008770fbbdd48006f2d2fae95e"},
        {100U, "5a2cda2351d1cdd9dd7957e57c0b3c8522451f25b6494569b7e94388c46f0980"},
        {128U, "d2742f1f4ac6bb7ca2b239ee18402ba8b3f9f8e652d2a72973c2b9ba11c08cf6"},
    };
    std::array<std::uint8_t, 128> data{};
    for (std::size_t i = 0; i < data.size(); ++i) {
        data[i] = static_cast<std::uint8_t>((i * 7U + 3U) & 0xFFU);
    }
    for (const auto& vector : vectors) {
        const std::string digest =
            integrity::sha256_hex(std::span<const std::uint8_t>(data.data(), vector.size));
        NX_CHECK(digest == vector.hex);
    }

    std::array<std::uint8_t, 65> split_data{};
    split_data.fill(static_cast<std::uint8_t>('a'));
    split_data[63] = static_cast<std::uint8_t>('b');
    split_data[64] = 0U;
    const std::string one_shot =
        integrity::sha256_hex(std::span<const std::uint8_t>(split_data.data(), split_data.size()));
    integrity::Sha256 split;
    split.update(std::span<const std::uint8_t>(split_data.data(), 63U));
    split.update(std::span<const std::uint8_t>(split_data.data() + 63U, 2U));
    const std::array<std::uint8_t, 32> split_digest = split.finish();
    integrity::Sha256 reference;
    reference.update(std::span<const std::uint8_t>(split_data.data(), split_data.size()));
    NX_CHECK(split_digest == reference.finish());
    NX_CHECK(integrity::sha256_detail::to_hex(split_digest) == one_shot);
}

void test_settings_vocabulary_wave1() {
    SettingsDiagnostic diag{SettingsSource::Local, "field", "message"};
    from_json(nlohmann::json{{"source", 7}, {"field", false}, {"message", 9}}, diag);
    NX_CHECK(diag.source == SettingsSource::Local);
    NX_CHECK(diag.field == "field");
    NX_CHECK(diag.message == "message");
    NX_CHECK(diag.to_string().find("source=local") != std::string::npos);
}

void test_settings_io_wave4_edges() {
    namespace io = nexigen::core::settings_io;
    std::uint64_t parsed = 99ULL;
    NX_CHECK(!io::parse_u64("", parsed));
    NX_CHECK(parsed == 99ULL);
    std::vector<SettingsDiagnostic> diagnostics;
    std::string target = "unchanged";
    io::read_sink_string(nlohmann::json{{"path", 7}}, "path", target, diagnostics,
                         SettingsSource::Computed);
    NX_CHECK(target == "unchanged");
    NX_CHECK(diagnostics.size() == 1U);
    NX_CHECK(diagnostics.back().field == "sink.path");
    NX_CHECK(diagnostics.back().message == "expected a string");
    NX_CHECK(io::find_sink(nlohmann::json::object(), diagnostics, SettingsSource::Local) ==
             nullptr);
    NX_CHECK(io::sink_field("log_root_directory") == "sink.log_root_directory");
}

void test_sink_io_wave1() {
    const int saved_stdin = ::dup(STDIN_FILENO);
    char path[] = "/tmp/opencode/nexigen-sink-io-wave1-XXXXXX";
    const int temp_fd = ::mkstemp(path);
    NX_CHECK(saved_stdin >= 0 && temp_fd >= 0);
    if (saved_stdin >= 0 && temp_fd >= 0) {
        NX_CHECK(::dup2(temp_fd, STDIN_FILENO) == STDIN_FILENO);
        NX_CHECK(nexigen::core::sink_io::fsync_fd(STDIN_FILENO).has_value());
        NX_CHECK(::dup2(saved_stdin, STDIN_FILENO) == STDIN_FILENO);
    }
    if (saved_stdin >= 0) {
        ::close(saved_stdin);
    }
    if (temp_fd >= 0) {
        ::close(temp_fd);
    }
    ::unlink(path);
    run_sink_eintr_wave1();
    run_sink_partial_wave1();
}

void suite_app_id() {
    run_suite("app_id", test_app_id);
}

void suite_integrity() {
    run_suite("integrity", test_integrity);
}

void suite_enum_traits() {
    run_suite("enum_traits", test_enum_traits);
}

void suite_settings_fields() {
    run_suite("settings_fields", test_settings_fields);
}

void suite_cpu_set() {
    run_suite("cpu_set", test_cpu_set);
}

void suite_thread_spec() {
    run_suite("thread_spec", test_thread_spec);
}

void suite_thread_serialization() {
    run_suite("thread_serialization", test_thread_serialization);
}

void suite_thread_boundaries() {
    run_suite("thread_boundaries", test_thread_boundaries);
}

void suite_thread_apply() {
    run_suite("thread_apply", test_thread_apply);
}

void suite_thread_apply_failure_modes() {
    run_suite("thread_apply_failure_modes", test_thread_apply_failure_modes);
}

void suite_thread_report_and_publication() {
    run_suite("thread_report_and_publication", test_thread_report_and_publication);
}

void suite_rt_integration_opt_in() {
    run_suite("rt_integration_opt_in", test_rt_integration_opt_in);
}

void suite_null_meter() {
    run_suite("null_meter", test_null_meter);
}

void suite_core_concepts() {
    run_suite("core_concepts", test_core_concepts);
}

void suite_integrity_wave1() {
    run_suite("integrity_wave1", test_integrity_wave1);
}

void suite_settings_vocabulary_wave1() {
    run_suite("settings_vocabulary_wave1", test_settings_vocabulary_wave1);
}

void suite_settings_io_wave4_edges() {
    run_suite("settings_io_wave4_edges", test_settings_io_wave4_edges);
}

void suite_sink_io_wave1() {
    run_suite("sink_io_wave1", test_sink_io_wave1);
}
