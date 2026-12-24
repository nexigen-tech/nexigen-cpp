// nexigen::tools::probe — PMU collection via perf_event_open.
#include "nexigen/tools/probe/probe_pmu.hpp"

#include <linux/perf_event.h>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstring>

#include <nexigen/tools/probe/protocol/probe_series_labels.hpp>

namespace nexigen::tools::probe {

namespace {

using protocol::ProbeDegradationReason;

std::uint8_t reason_from_error(core::ErrorCode code) noexcept {
    return probe_reason_from_error(code);
}

struct PerfSpec {
    std::uint32_t type;
    std::uint64_t config;
};

PerfSpec perf_spec(PmuMetric metric) noexcept {
    switch (metric) {
        case PmuMetric::Cycles:       return {PERF_TYPE_HARDWARE, PERF_COUNT_HW_CPU_CYCLES};
        case PmuMetric::Instructions: return {PERF_TYPE_HARDWARE, PERF_COUNT_HW_INSTRUCTIONS};
        case PmuMetric::BranchInstructions:
            return {PERF_TYPE_HARDWARE, PERF_COUNT_HW_BRANCH_INSTRUCTIONS};
        case PmuMetric::BranchMisses: return {PERF_TYPE_HARDWARE, PERF_COUNT_HW_BRANCH_MISSES};
        case PmuMetric::L1dReferences:
            return {PERF_TYPE_HW_CACHE, PERF_COUNT_HW_CACHE_L1D |
                                            (PERF_COUNT_HW_CACHE_OP_READ << 8U) |
                                            (PERF_COUNT_HW_CACHE_RESULT_ACCESS << 16U)};
        case PmuMetric::L1dMisses:
            return {PERF_TYPE_HW_CACHE, PERF_COUNT_HW_CACHE_L1D |
                                            (PERF_COUNT_HW_CACHE_OP_READ << 8U) |
                                            (PERF_COUNT_HW_CACHE_RESULT_MISS << 16U)};
        case PmuMetric::LlcReferences:
            return {PERF_TYPE_HW_CACHE, PERF_COUNT_HW_CACHE_LL |
                                            (PERF_COUNT_HW_CACHE_OP_READ << 8U) |
                                            (PERF_COUNT_HW_CACHE_RESULT_ACCESS << 16U)};
        case PmuMetric::LlcMisses:
            return {PERF_TYPE_HW_CACHE, PERF_COUNT_HW_CACHE_LL |
                                            (PERF_COUNT_HW_CACHE_OP_READ << 8U) |
                                            (PERF_COUNT_HW_CACHE_RESULT_MISS << 16U)};
    }
    return {PERF_TYPE_HARDWARE, PERF_COUNT_HW_CPU_CYCLES};
}

perf_event_attr make_attr(PmuMetric metric) noexcept {
    perf_event_attr attr{};
    const PerfSpec spec = perf_spec(metric);
    attr.type = spec.type;
    attr.size = sizeof(perf_event_attr);
    attr.config = spec.config;
    attr.sample_type = PERF_SAMPLE_IDENTIFIER;
    attr.read_format =
        PERF_FORMAT_GROUP | PERF_FORMAT_TOTAL_TIME_ENABLED | PERF_FORMAT_TOTAL_TIME_RUNNING;
    attr.disabled = 0;
    attr.inherit = 0;
    attr.exclude_hv = 1;
    return attr;
}

bool parse_cpu_part(std::string_view part, std::uint32_t& first, std::uint32_t& last) {
    const std::size_t dash = part.find('-');
    if (dash == std::string_view::npos) {
        const auto parsed = std::from_chars(part.data(), part.data() + part.size(), first);
        if (parsed.ec != std::errc{} || parsed.ptr != part.data() + part.size()) return false;
        last = first;
        return true;
    }
    const std::string_view left = part.substr(0, dash);
    const std::string_view right = part.substr(dash + 1);
    const auto p1 = std::from_chars(left.data(), left.data() + left.size(), first);
    const auto p2 = std::from_chars(right.data(), right.data() + right.size(), last);
    return p1.ec == std::errc{} && p2.ec == std::errc{} && p1.ptr == left.data() + left.size() &&
           p2.ptr == right.data() + right.size() && last >= first;
}

void append_cpu(std::uint32_t cpu, std::array<std::uint16_t, 256>& cpus, std::size_t& count,
                bool& truncated) {
    if (count >= cpus.size()) {
        truncated = true;
        return;
    }
    cpus[count++] = static_cast<std::uint16_t>(cpu);
}

bool parse_cpu_range(std::string_view text, std::array<std::uint16_t, 256>& cpus,
                     std::size_t& count, bool& truncated) {
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t comma = text.find(',', start);
        const std::string_view part = text.substr(
            start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
        std::uint32_t first = 0;
        std::uint32_t last = 0;
        if (!parse_cpu_part(part, first, last) || last > 1023U) return false;
        for (std::uint32_t cpu = first; cpu <= last; ++cpu) {
            append_cpu(cpu, cpus, count, truncated);
            if (truncated || cpu == last) break;
        }
        if (comma == std::string_view::npos) break;
        start = comma + 1;
    }
    return count > 0;
}

void collect_online_cpus(ProbePmuCollector& collector, ProbePlatform& platform) {
    const auto text = platform.read_file("/sys/devices/system/cpu/online", 1024);
    if (text) {
        if (parse_cpu_range(*text, collector.online_cpus, collector.online_cpu_count,
                            collector.cpus_truncated)) {
            return;
        }
    }
    const auto entries = platform.list_dir("/sys/devices/system/cpu", 512);
    if (entries) {
        for (const auto& name : *entries) {
            if (!name.starts_with("cpu") || name.size() <= 3) continue;
            std::uint32_t cpu = 0;
            const auto parsed = std::from_chars(name.data() + 3, name.data() + name.size(), cpu);
            if (parsed.ec != std::errc{} || parsed.ptr != name.data() + name.size()) continue;
            if (collector.online_cpu_count >= collector.online_cpus.size()) {
                collector.cpus_truncated = true;
                break;
            }
            collector.online_cpus[collector.online_cpu_count++] = static_cast<std::uint16_t>(cpu);
        }
    }
    if (collector.online_cpu_count == 0) {
        collector.online_cpus[collector.online_cpu_count++] = 0;
    }
}

void set_label(protocol::ProbeSeriesLabels& labels, PmuMetric metric) noexcept {
    labels.source = protocol::ProbeSourceKind::Pmu;
    probe_set_label(labels.metric, metric_name(metric));
    probe_set_label(labels.unit, metric_unit(metric));
}

bool open_group(ProbePlatform& platform, ProbePmuScopeState& scope, std::uint16_t kind, int pid,
                int cpu, unsigned long flags, core::ErrorCode& failure_code) {
    (void)kind;
    const auto leader =
        platform.perf_event_open(make_attr(PmuMetric::L1dReferences), pid, cpu, -1, flags);
    if (!leader) {
        scope.alive = false;
        failure_code = leader.error();
        return false;
    }
    scope.fds[0] = *leader;
    scope.opened_metrics[0] = 0;
    scope.opened_count = 1;
    for (std::size_t i = 1; i < probe_pmu_max_events; ++i) {
        const auto metric = static_cast<PmuMetric>(i);
        const auto event =
            platform.perf_event_open(make_attr(metric), pid, cpu, scope.fds[0], flags);
        if (event) {
            scope.fds[scope.opened_count] = *event;
            scope.opened_metrics[scope.opened_count] = static_cast<std::uint8_t>(i);
            ++scope.opened_count;
        } else {
            scope.failed_metric_mask |= static_cast<std::uint8_t>(1U << i);
            if (failure_code == core::ErrorCode::Ok) failure_code = event.error();
        }
    }
    scope.alive = true;
    return true;
}

void update_state_for_failure(ProbePmuCollector& collector, core::ErrorCode code) {
    if (collector.reason == ProbeDegradationReason::None) {
        collector.reason = static_cast<ProbeDegradationReason>(reason_from_error(code));
    }
}

void initialize_cpu_scopes(ProbePmuCollector& collector, ProbePlatform& platform) {
    for (std::size_t i = 0; i < collector.online_cpu_count; ++i) {
        if (collector.scope_count >= probe_pmu_max_scopes) {
            collector.cpus_truncated = true;
            collector.reason = ProbeDegradationReason::ResourceExhausted;
            break;
        }
        auto& scope = collector.scopes[collector.scope_count];
        scope = ProbePmuScopeState{};
        scope.scope = PmuScope::Cpu;
        scope.cpu = collector.online_cpus[i];
        char entity_text[32]{};
        char device_text[32]{};
        static_cast<void>(std::snprintf(entity_text, sizeof(entity_text), "cpu=%u",
                                        static_cast<unsigned>(scope.cpu)));
        static_cast<void>(std::snprintf(device_text, sizeof(device_text), "cpu%u",
                                        static_cast<unsigned>(scope.cpu)));
        probe_set_label(scope.entity, entity_text);
        probe_set_label(scope.device_label, device_text);
        core::ErrorCode failure = core::ErrorCode::Ok;
        if (!open_group(platform, scope, 0, -1, static_cast<int>(scope.cpu), 0, failure)) {
            update_state_for_failure(collector, failure);
        } else if (failure != core::ErrorCode::Ok) {
            update_state_for_failure(collector, failure);
        }
        ++collector.scope_count;
    }
}

void initialize_cgroup_scopes(ProbePmuCollector& collector, ProbePlatform& platform,
                              const ProbeResolvedSelectors& selectors) {
    for (const auto& cgroup : selectors.cgroups) {
        const std::string path = "/sys/fs/cgroup" + (cgroup.path == "/" ? "" : cgroup.path);
        for (std::size_t c = 0; c < collector.online_cpu_count; ++c) {
            if (collector.scope_count >= probe_pmu_max_scopes) {
                collector.reason = ProbeDegradationReason::ResourceExhausted;
                return;
            }
            auto& scope = collector.scopes[collector.scope_count];
            scope = ProbePmuScopeState{};
            scope.scope = PmuScope::Cgroup;
            scope.cpu = collector.online_cpus[c];
            probe_set_label(scope.cgroup_path, cgroup.path);
            probe_set_label(scope.entity, probe_cgroup_entity_label(cgroup));
            const auto fd = platform.open_readonly(path, true);
            if (!fd) {
                update_state_for_failure(collector, fd.error());
                continue;
            }
            scope.cgroup_fd = *fd;
            core::ErrorCode failure = core::ErrorCode::Ok;
            if (!open_group(platform, scope, 0, *fd, static_cast<int>(scope.cpu),
                            PERF_FLAG_PID_CGROUP, failure)) {
                update_state_for_failure(collector, failure);
            } else if (failure != core::ErrorCode::Ok) {
                update_state_for_failure(collector, failure);
            }
            ++collector.scope_count;
        }
    }
}

void initialize_process_scopes(ProbePmuCollector& collector, ProbePlatform& platform,
                               const ProbeResolvedSelectors& selectors) {
    for (const auto& process : selectors.processes) {
        if (collector.scope_count >= probe_pmu_max_scopes) {
            collector.reason = ProbeDegradationReason::ResourceExhausted;
            return;
        }
        auto& scope = collector.scopes[collector.scope_count];
        scope = ProbePmuScopeState{};
        scope.scope = PmuScope::Process;
        scope.pid = process.pid;
        scope.start_ticks = process.start_ticks;
        probe_set_label(scope.entity, probe_process_entity_label(process));
        core::ErrorCode failure = core::ErrorCode::Ok;
        if (!open_group(platform, scope, 0, static_cast<int>(process.pid), -1, 0, failure)) {
            update_state_for_failure(collector, failure);
        } else if (failure != core::ErrorCode::Ok) {
            update_state_for_failure(collector, failure);
        }
        ++collector.scope_count;
    }
}

struct GroupRead {
    std::uint64_t nr = 0;
    std::uint64_t time_enabled = 0;
    std::uint64_t time_running = 0;
    std::uint64_t values[probe_pmu_max_events]{};
};

bool parse_group_read(std::span<const std::uint8_t> bytes, GroupRead& out) noexcept {
    if (bytes.size() < 24U) return false;
    const auto read_u64 = [](std::span<const std::uint8_t> data, std::size_t offset) {
        std::uint64_t value = 0;
        for (std::size_t i = 0; i < 8; ++i) {
            value |= static_cast<std::uint64_t>(data[offset + i])
                     << (8U * static_cast<unsigned>(i));
        }
        return value;
    };
    out.nr = read_u64(bytes, 0);
    out.time_enabled = read_u64(bytes, 8);
    out.time_running = read_u64(bytes, 16);
    if (out.nr > probe_pmu_max_events) return false;
    if (bytes.size() < 24U + out.nr * 8U) return false;
    for (std::size_t i = 0; i < out.nr; ++i) {
        out.values[i] = read_u64(bytes, 24U + i * 8U);
    }
    return true;
}

void set_scope_metric_labels(protocol::ProbeSeriesLabels& labels, const ProbePmuScopeState& scope,
                             PmuMetric metric) noexcept {
    set_label(labels, metric);
    if (scope.scope == PmuScope::Cgroup) {
        probe_set_label(labels.cgroup, scope.cgroup_path);
        probe_set_label(labels.entity, scope.entity);
    } else if (scope.scope == PmuScope::Process) {
        probe_set_label(labels.entity, scope.entity);
    } else {
        probe_set_label(labels.entity, scope.entity);
        probe_set_label(labels.device, scope.device_label);
    }
}

void emit_scope_gaps(const ProbePmuScopeState& scope, std::int64_t t_mono_ns,
                     std::uint64_t t_utc_ns, bool utc_valid, std::uint64_t& sequence,
                     ProbeSampleEmitter emit, void* emit_context) {
    for (std::size_t i = 0; i < probe_pmu_max_events; ++i) {
        const auto metric = static_cast<PmuMetric>(i);
        protocol::ProbeSeriesLabels labels{};
        set_scope_metric_labels(labels, scope, metric);
        ProbeSampleEvent event =
            probe_make_sample(labels, t_mono_ns, t_utc_ns, utc_valid, 0.0, probe_sample_flag_gap,
                              static_cast<std::uint8_t>(metric));
        event.sequence = sequence++;
        emit(emit_context, event);
    }
}

void emit_metric_event(ProbePmuCollector& collector, ProbePmuScopeState& scope,
                       const GroupRead& read, std::size_t index, PmuMetric metric,
                       std::int64_t t_mono_ns, std::uint64_t t_utc_ns, bool utc_valid,
                       std::uint64_t& sequence, ProbeSampleEmitter emit, void* emit_context) {
    protocol::ProbeSeriesLabels labels{};
    set_scope_metric_labels(labels, scope, metric);
    std::uint64_t raw = read.values[index];
    const std::uint8_t bit = static_cast<std::uint8_t>(1U << static_cast<std::size_t>(metric));
    std::uint8_t flags = 0;
    if ((scope.has_previous_mask & bit) != 0 &&
        raw < scope.previous_raw[static_cast<std::size_t>(metric)]) {
        flags |= probe_sample_flag_gap | probe_sample_flag_counter_reset;
    }
    scope.previous_raw[static_cast<std::size_t>(metric)] = raw;
    scope.has_previous_mask |= bit;
    double value = static_cast<double>(raw);
    if (read.time_running == 0) {
        if (collector.reason == ProbeDegradationReason::None) {
            collector.reason = ProbeDegradationReason::ResourceExhausted;
        }
        collector.state = protocol::ProbeSourceState::Degraded;
        ProbeSampleEvent event =
            probe_make_sample(labels, t_mono_ns, t_utc_ns, utc_valid, 0.0,
                              flags | probe_sample_flag_gap, static_cast<std::uint8_t>(metric));
        event.sequence = sequence++;
        emit(emit_context, event);
        return;
    }
    if (read.time_running < read.time_enabled) {
        value =
            value * static_cast<double>(read.time_enabled) / static_cast<double>(read.time_running);
        flags |= probe_sample_flag_scaled;
    }
    ProbeSampleEvent event = probe_make_sample(labels, t_mono_ns, t_utc_ns, utc_valid, value, flags,
                                               static_cast<std::uint8_t>(metric));
    event.sequence = sequence++;
    emit(emit_context, event);
}

} // namespace

core::Status pmu_collector_initialize(ProbePmuCollector& collector, ProbePlatform& platform,
                                      const ProbeConfig& config,
                                      const ProbeResolvedSelectors& selectors) {
    collector = ProbePmuCollector{};
    if (!config.sources[0].enabled) {
        collector.state = protocol::ProbeSourceState::Disabled;
        collector.reason = ProbeDegradationReason::DisabledByConfig;
        return {};
    }
    collector.reason = ProbeDegradationReason::None;
    collect_online_cpus(collector, platform);
    if (collector.cpus_truncated && collector.reason == ProbeDegradationReason::None) {
        collector.reason = ProbeDegradationReason::ResourceExhausted;
        collector.diagnostic = "cpus_truncated_at_256";
    }
    initialize_cpu_scopes(collector, platform);
    initialize_cgroup_scopes(collector, platform, selectors);
    initialize_process_scopes(collector, platform, selectors);
    std::size_t alive = 0;
    bool partial = false;
    for (std::size_t i = 0; i < collector.scope_count; ++i) {
        if (collector.scopes[i].alive) {
            ++alive;
            if (collector.scopes[i].failed_metric_mask != 0) partial = true;
        } else {
            partial = true;
        }
    }
    if (collector.scope_count == 0) {
        collector.state = protocol::ProbeSourceState::Unavailable;
        if (collector.reason == ProbeDegradationReason::None) {
            collector.reason = ProbeDegradationReason::HardwareMissing;
        }
    } else if (alive == 0) {
        collector.state = protocol::ProbeSourceState::Unavailable;
        if (collector.reason == ProbeDegradationReason::None) {
            collector.reason = ProbeDegradationReason::PermissionDenied;
        }
    } else if (partial || collector.cpus_truncated) {
        collector.state = protocol::ProbeSourceState::Degraded;
    } else {
        collector.state = protocol::ProbeSourceState::Available;
        collector.reason = ProbeDegradationReason::None;
    }
    return {};
}

core::Status pmu_collector_sample(ProbePmuCollector& collector, ProbePlatform& platform,
                                  std::int64_t t_mono_ns, std::uint64_t t_utc_ns, bool utc_valid,
                                  std::uint64_t& sequence, ProbeSampleEmitter emit,
                                  void* emit_context) noexcept {
    if (collector.state == protocol::ProbeSourceState::Disabled) {
        return {};
    }
    std::array<std::uint8_t, 128> buffer{};
    for (std::size_t s = 0; s < collector.scope_count; ++s) {
        auto& scope = collector.scopes[s];
        if (!scope.alive) {
            emit_scope_gaps(scope, t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
            continue;
        }
        if (scope.scope == PmuScope::Process &&
            !probe_process_identity_alive(platform,
                                          ProbeProcessIdentity{scope.pid, scope.start_ticks, {}})) {
            emit_scope_gaps(scope, t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
            if (collector.reason == ProbeDegradationReason::None) {
                collector.reason = ProbeDegradationReason::HardwareMissing;
            }
            collector.state = protocol::ProbeSourceState::Degraded;
            continue;
        }
        const auto read = platform.read_fd(scope.fds[0], buffer);
        if (!read) {
            scope.alive = false;
            if (collector.reason == ProbeDegradationReason::None) {
                collector.reason =
                    static_cast<ProbeDegradationReason>(reason_from_error(read.error()));
            }
            collector.state = protocol::ProbeSourceState::Degraded;
            emit_scope_gaps(scope, t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
            continue;
        }
        GroupRead parsed{};
        if (!parse_group_read(std::span<const std::uint8_t>(buffer).first(*read), parsed)) {
            scope.alive = false;
            if (collector.reason == ProbeDegradationReason::None) {
                collector.reason = ProbeDegradationReason::InternalError;
            }
            collector.state = protocol::ProbeSourceState::Degraded;
            emit_scope_gaps(scope, t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
            continue;
        }
        for (std::size_t i = 0; i < parsed.nr && i < scope.opened_count; ++i) {
            const auto metric = static_cast<PmuMetric>(scope.opened_metrics[i]);
            emit_metric_event(collector, scope, parsed, i, metric, t_mono_ns, t_utc_ns, utc_valid,
                              sequence, emit, emit_context);
        }
    }
    return {};
}

void pmu_collector_shutdown(ProbePmuCollector& collector, ProbePlatform& platform) noexcept {
    for (std::size_t s = 0; s < collector.scope_count; ++s) {
        auto& scope = collector.scopes[s];
        for (std::size_t i = 0; i < probe_pmu_max_events; ++i) {
            if (scope.fds[i] >= 0) {
                platform.close_fd(scope.fds[i]);
                scope.fds[i] = -1;
            }
        }
        if (scope.cgroup_fd >= 0) {
            platform.close_fd(scope.cgroup_fd);
            scope.cgroup_fd = -1;
        }
        scope.alive = false;
    }
}

} // namespace nexigen::tools::probe
