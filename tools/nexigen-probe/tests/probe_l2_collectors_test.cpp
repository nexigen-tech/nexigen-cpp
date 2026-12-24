// L2 collector tests: enums, identity, PMU, resctrl, eBPF, NVMe, GPU, gaps.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <format>
#include <linux/bpf.h>
#include <linux/nvme_ioctl.h>
#include <linux/perf_event.h>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "probe_test_support.hpp"
#include "nexigen/tools/probe/ebpf_metric.hpp"
#include "nexigen/tools/probe/gpu_metric.hpp"
#include "nexigen/tools/probe/nvme_metric.hpp"
#include "nexigen/tools/probe/pmu_metric.hpp"
#include "nexigen/tools/probe/pmu_scope.hpp"
#include "nexigen/tools/probe/probe_ebpf.hpp"
#include "nexigen/tools/probe/probe_gpu.hpp"
#include "nexigen/tools/probe/probe_identity.hpp"
#include "nexigen/tools/probe/probe_l2_source.hpp"
#include "nexigen/tools/probe/probe_nvme.hpp"
#include "nexigen/tools/probe/probe_pmu.hpp"
#include "nexigen/tools/probe/probe_resctrl.hpp"
#include "nexigen/tools/probe/resctrl_metric.hpp"

namespace probe_test {
namespace {

namespace probe = nexigen::tools::probe;
namespace proto = nexigen::tools::probe::protocol;
using nlohmann::json;

struct FixedEmitter {
    probe::ProbeSampleEvent events[256]{};
    std::size_t count = 0;
};
void fixed_emit(void* context, const probe::ProbeSampleEvent& event) noexcept {
    auto* emitter = static_cast<FixedEmitter*>(context);
    if (emitter->count < 256U) emitter->events[emitter->count++] = event;
}

template <class E, std::size_t N> void check_enum_values(const std::array<E, N>& values) {
    for (const E value : values) {
        const std::string text = std::string(probe::to_string(value));
        E parsed{};
        NX_CHECK(probe::from_string(text, parsed));
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == text);
        json encoded = value;
        E decoded{};
        from_json(encoded, decoded);
        NX_CHECK(decoded == value);
        const E fallback = value;
        for (const json& hostile :
             {json::array(), json(5), json(nullptr), json("NotAnEnumerator")}) {
            E candidate = fallback;
            from_json(hostile, candidate);
            NX_CHECK(candidate == fallback);
        }
        NX_CHECK(!probe::metric_name(value).empty());
    }
}

void test_l2_enums() {
    // @scenario observe/probe-l2#L2 enums round-trip through strings, JSON, and formatter
    check_enum_values(std::array<probe::PmuMetric, 8>{
        probe::PmuMetric::L1dReferences, probe::PmuMetric::L1dMisses,
        probe::PmuMetric::LlcReferences, probe::PmuMetric::LlcMisses,
        probe::PmuMetric::BranchInstructions, probe::PmuMetric::BranchMisses,
        probe::PmuMetric::Cycles, probe::PmuMetric::Instructions});
    check_enum_values(std::array<probe::PmuScope, 3>{probe::PmuScope::Cpu, probe::PmuScope::Cgroup,
                                                     probe::PmuScope::Process});
    check_enum_values(std::array<probe::ResctrlMetric, 3>{probe::ResctrlMetric::LlcOccupancyBytes,
                                                          probe::ResctrlMetric::MbmTotalBytes,
                                                          probe::ResctrlMetric::MbmLocalBytes});
    check_enum_values(std::array<probe::EbpfMetric, 5>{
        probe::EbpfMetric::NetworkRxBytes, probe::EbpfMetric::NetworkTxBytes,
        probe::EbpfMetric::BlockReadBytes, probe::EbpfMetric::BlockWriteBytes,
        probe::EbpfMetric::OffCpuNs});
    check_enum_values(std::array<probe::NvmeMetric, 8>{
        probe::NvmeMetric::DataUnitsRead, probe::NvmeMetric::DataUnitsWritten,
        probe::NvmeMetric::HostReadCommands, probe::NvmeMetric::HostWriteCommands,
        probe::NvmeMetric::TemperatureCelsius, probe::NvmeMetric::PercentageUsed,
        probe::NvmeMetric::MediaErrors, probe::NvmeMetric::CriticalWarning});
    check_enum_values(std::array<probe::GpuMetric, 5>{
        probe::GpuMetric::UtilizationPercent, probe::GpuMetric::MemoryUsedBytes,
        probe::GpuMetric::MemoryTotalBytes, probe::GpuMetric::TemperatureCelsius,
        probe::GpuMetric::PowerWatts});
    // @scenario observe/probe-l2#L2 enum JSON rejects wrong types without throwing
    probe::PmuMetric pmu_fallback = probe::PmuMetric::Cycles;
    from_json(json(true), pmu_fallback);
    NX_CHECK(pmu_fallback == probe::PmuMetric::Cycles);
    probe::GpuMetric gpu_fallback = probe::GpuMetric::PowerWatts;
    from_json(json("bogus"), gpu_fallback);
    NX_CHECK(gpu_fallback == probe::GpuMetric::PowerWatts);
}

std::string proc_stat_content(std::uint64_t start_ticks) {
    std::string text = "42 (worker) S";
    for (int i = 0; i < 18; ++i)
        text += " 0";
    text += " " + std::to_string(start_ticks);
    return text;
}

void test_identity() {
    FakeProbePlatform platform;
    platform.add_dir("/sys/fs/cgroup/suite/app");
    platform.add_stat("/sys/fs/cgroup/suite/app", [] {
        probe::ProbeFileInfo info{};
        info.is_directory = true;
        info.mode = 0755;
        info.uid = 1000;
        info.inode = 900;
        return info;
    }());
    platform.add_file("/proc/42/stat", proc_stat_content(777));
    probe::ProbeConfig config{};
    config.selectors.allowed_cgroups = {"cgroup:/suite/app"};
    config.selectors.allowed_processes = {"pid:42"};
    std::string unresolved;

    // @scenario observe/probe-l2#Allowed cgroup maps to suite labels read-only
    auto resolved = probe::resolve_probe_selectors(platform, config, unresolved);
    NX_CHECK(resolved.has_value());
    if (resolved) {
        NX_CHECK(resolved->cgroups.size() == 1U);
        if (!resolved->cgroups.empty()) {
            NX_CHECK(resolved->cgroups[0].path == "/suite/app");
            NX_CHECK(resolved->cgroups[0].cgroup_id == 900U);
            NX_CHECK(probe::probe_cgroup_entity_label(resolved->cgroups[0]) == "unknown");
        }
        NX_CHECK(resolved->processes.size() == 1U);
        if (!resolved->processes.empty()) {
            const auto& proc = resolved->processes[0];
            NX_CHECK(proc.pid == 42U);
            NX_CHECK(proc.start_ticks == 777U);
            NX_CHECK(proc.comm == "worker");
            NX_CHECK(probe::probe_process_entity_label(proc) == "pid=42;start_ticks=777");
            // @scenario observe/probe-l2#Process identity resists PID reuse
            NX_CHECK(probe::probe_process_identity_alive(platform, proc));
            platform.files["/proc/42/stat"] = proc_stat_content(888);
            NX_CHECK(!probe::probe_process_identity_alive(platform, proc));
        }
    }
    NX_CHECK(std::find(platform.opened_paths.begin(), platform.opened_paths.end(),
                       "/sys/fs/cgroup/suite/app") != platform.opened_paths.end());
    NX_CHECK(platform.read_paths.size() >= 1U);

    // @scenario observe/probe-l2#Unlisted or unmapped selector is not collected
    FakeProbePlatform missing_platform;
    unresolved.clear();
    config.selectors = {};
    config.selectors.allowed_cgroups = {"cgroup:/missing"};
    config.selectors.allowed_processes = {"pid:999"};
    config.selectors.allowed_devices = {"nvme:nvme9"};
    resolved = probe::resolve_probe_selectors(missing_platform, config, unresolved);
    NX_CHECK(resolved.has_value());
    if (resolved) {
        NX_CHECK(resolved->cgroups.empty());
        NX_CHECK(resolved->processes.empty());
        NX_CHECK(resolved->devices.empty());
    }
    NX_CHECK(unresolved.find("cgroup:/missing") != std::string::npos);
    NX_CHECK(unresolved.find("pid:999") != std::string::npos);
    NX_CHECK(unresolved.find("nvme:nvme9") != std::string::npos);
}

struct PmuFixture {
    FakeProbePlatform platform;
    probe::ProbeConfig config{};
    probe::ProbeResolvedSelectors selectors{};
    probe::ProbePmuCollector collector{};
};

void setup_pmu_with_reads(FakeProbePlatform& platform, std::size_t scopes,
                          std::vector<std::uint64_t> values, std::uint64_t enabled,
                          std::uint64_t running) {
    std::size_t leader_index = 0;
    for (const auto& call : platform.perf_opens) {
        if (call.group_fd == -1 && call.fd >= 0) {
            if (leader_index < scopes) {
                platform.fd_reads[call.fd].push_back(
                    make_perf_group_read(values, enabled, running));
            }
            ++leader_index;
        }
    }
}

void test_pmu_scopes() {

    // @scenario observe/probe-l2#All PMU metrics and scopes are labeled
    FakeProbePlatform platform;
    platform.add_file("/sys/devices/system/cpu/online", "0\n");
    platform.add_dir("/sys/fs/cgroup/suite/app");
    platform.add_stat("/sys/fs/cgroup/suite/app", [] {
        probe::ProbeFileInfo info{};
        info.is_directory = true;
        info.inode = 900;
        return info;
    }());
    platform.add_file("/proc/42/stat", proc_stat_content(777));
    probe::ProbeConfig config{};
    config.sources[0].enabled = true;
    config.selectors.allowed_cgroups = {"cgroup:/suite/app"};
    config.selectors.allowed_processes = {"pid:42"};
    probe::ProbeResolvedSelectors selectors{};
    std::string unresolved;
    auto resolved = probe::resolve_probe_selectors(platform, config, unresolved);
    NX_CHECK(resolved.has_value());
    if (resolved) selectors = *resolved;
    platform.perf_opens.clear();
    platform.opened_paths.clear();
    probe::ProbePmuCollector collector{};
    NX_CHECK(probe::pmu_collector_initialize(collector, platform, config, selectors).has_value());
    NX_CHECK(collector.scope_count == 3U);
    NX_CHECK(collector.state == proto::ProbeSourceState::Available);
    NX_CHECK(platform.perf_opens.size() == 24U);
    setup_pmu_with_reads(platform, 3, {10, 11, 12, 13, 14, 15, 16, 17}, 1000, 500);
    FixedEmitter emitter;
    std::uint64_t sequence = 1;
    NX_CHECK(probe::pmu_collector_sample(collector, platform, 1000, 2000, true, sequence,
                                         &fixed_emit, &emitter)
                 .has_value());
    NX_CHECK(emitter.count == 24U);
    bool saw_cpu = false;
    bool saw_cgroup = false;
    bool saw_process = false;
    for (std::size_t i = 0; i < emitter.count; ++i) {
        const auto& event = emitter.events[i];
        NX_CHECK(event.labels.source == proto::ProbeSourceKind::Pmu);
        NX_CHECK(event.labels.metric[0] != '\0');
        NX_CHECK(std::string(event.labels.unit) == "count");
        NX_CHECK((event.flags & probe::probe_sample_flag_scaled) != 0);
        if (std::string(event.labels.entity) == "cpu=0") {
            saw_cpu = true;
            NX_CHECK(std::string(event.labels.device) == "cpu0");
        }
        if (std::string(event.labels.cgroup) == "/suite/app") {
            saw_cgroup = true;
        }
        if (std::string(event.labels.entity).find("pid=42;start_ticks=777") != std::string::npos) {
            saw_process = true;
        }
    }
    NX_CHECK(saw_cpu && saw_cgroup && saw_process);
    bool cgroup_perf = false;
    for (const auto& call : platform.perf_opens) {
        if (call.flags == PERF_FLAG_PID_CGROUP) {
            cgroup_perf = true;
            NX_CHECK(call.cpu == 0);
        }
    }
    NX_CHECK(cgroup_perf);
    // @scenario observe/probe-l2#Unlisted cgroup or process is never traced
    for (const auto& call : platform.perf_opens) {
        NX_CHECK(call.pid == -1 || call.pid == 42 || call.flags == PERF_FLAG_PID_CGROUP);
    }
    NX_CHECK(platform.opened_paths.size() == 1U);
    if (!platform.opened_paths.empty()) {
        NX_CHECK(platform.opened_paths[0] == "/sys/fs/cgroup/suite/app");
    }
    probe::pmu_collector_shutdown(collector, platform);
}

void test_pmu_scaling() {
    // @scenario observe/probe-l2#Multiplexed counters are scaled
    FakeProbePlatform scaled_platform;
    scaled_platform.add_file("/sys/devices/system/cpu/online", "0\n");
    probe::ProbeConfig cpu_only{};
    cpu_only.sources[0].enabled = true;
    probe::ProbeResolvedSelectors empty_selectors{};
    probe::ProbePmuCollector scaled{};
    NX_CHECK(probe::pmu_collector_initialize(scaled, scaled_platform, cpu_only, empty_selectors)
                 .has_value());
    NX_CHECK(scaled.scope_count == 1U);
    setup_pmu_with_reads(scaled_platform, 1, {100, 100, 100, 100, 100, 100, 100, 100}, 1000, 500);
    FixedEmitter scaled_events;
    std::uint64_t seq = 1;
    NX_CHECK(probe::pmu_collector_sample(scaled, scaled_platform, 1000, 2000, true, seq,
                                         &fixed_emit, &scaled_events)
                 .has_value());
    NX_CHECK(scaled_events.count == 8U);
    if (scaled_events.count == 8U) {
        NX_CHECK(scaled_events.events[0].value == 200.0);
        NX_CHECK((scaled_events.events[0].flags & probe::probe_sample_flag_scaled) != 0);
    }
    probe::pmu_collector_shutdown(scaled, scaled_platform);
}

void test_pmu_degradation() {
    // @scenario observe/probe-l2#Zero running time or unsupported event degrades
    probe::ProbeConfig cpu_only{};
    cpu_only.sources[0].enabled = true;
    probe::ProbeResolvedSelectors empty_selectors{};
    std::uint64_t seq = 1;
    FakeProbePlatform zero_platform;
    zero_platform.add_file("/sys/devices/system/cpu/online", "0\n");
    probe::ProbePmuCollector zero{};
    NX_CHECK(probe::pmu_collector_initialize(zero, zero_platform, cpu_only, empty_selectors)
                 .has_value());
    setup_pmu_with_reads(zero_platform, 1, {100, 100, 100, 100, 100, 100, 100, 100}, 1000, 0);
    FixedEmitter zero_events;
    seq = 1;
    NX_CHECK(probe::pmu_collector_sample(zero, zero_platform, 1000, 2000, true, seq, &fixed_emit,
                                         &zero_events)
                 .has_value());
    NX_CHECK(zero_events.count == 8U);
    for (std::size_t i = 0; i < zero_events.count; ++i) {
        NX_CHECK((zero_events.events[i].flags & probe::probe_sample_flag_gap) != 0);
    }
    NX_CHECK(zero.state == proto::ProbeSourceState::Degraded);
    NX_CHECK(zero.reason == proto::ProbeDegradationReason::ResourceExhausted);
    probe::pmu_collector_shutdown(zero, zero_platform);

    FakeProbePlatform unsupported_platform;
    unsupported_platform.add_file("/sys/devices/system/cpu/online", "0\n");
    unsupported_platform.perf_open_errors[PERF_COUNT_HW_INSTRUCTIONS] =
        nexigen::core::ErrorCode::SecurityError;
    probe::ProbePmuCollector partial{};
    NX_CHECK(
        probe::pmu_collector_initialize(partial, unsupported_platform, cpu_only, empty_selectors)
            .has_value());
    NX_CHECK(partial.state == proto::ProbeSourceState::Degraded);
    NX_CHECK(partial.reason == proto::ProbeDegradationReason::PermissionDenied);
    NX_CHECK(partial.scope_count == 1U);
    if (partial.scope_count == 1U) {
        NX_CHECK((partial.scopes[0].failed_metric_mask &
                  (1U << static_cast<unsigned>(probe::PmuMetric::Instructions))) != 0U);
    }
    setup_pmu_with_reads(unsupported_platform, 1, {100, 100, 100, 100, 100, 100, 100}, 1000, 1000);
    FixedEmitter partial_events;
    seq = 1;
    NX_CHECK(probe::pmu_collector_sample(partial, unsupported_platform, 1000, 2000, true, seq,
                                         &fixed_emit, &partial_events)
                 .has_value());
    NX_CHECK(partial_events.count > 0U);
    for (std::size_t i = 0; i < partial_events.count; ++i) {
        NX_CHECK(std::string(partial_events.events[i].labels.metric) != "pmu.instructions");
    }
    probe::pmu_collector_shutdown(partial, unsupported_platform);
}

void test_pmu() {
    test_pmu_scopes();
    test_pmu_scaling();
    test_pmu_degradation();
}

void add_resctrl_files(FakeProbePlatform& platform, const std::string& features) {
    platform.add_file("/sys/fs/resctrl/info/L3_MON/mon_features", features);
    platform.add_dir("/sys/fs/resctrl/mon_data", {"mon_L3_00"});
    platform.add_file("/sys/fs/resctrl/mon_data/mon_L3_00/llc_occupancy", "100\n");
    platform.add_file("/sys/fs/resctrl/mon_data/mon_L3_00/mbm_total_bytes", "200\n");
    platform.add_file("/sys/fs/resctrl/mon_data/mon_L3_00/mbm_local_bytes", "300\n");
}

void test_resctrl() {
    // @scenario observe/probe-l2#resctrl values are read without mutation
    FakeProbePlatform platform;
    add_resctrl_files(platform, "llc_occupancy\nmbm_total\nmbm_local\n");
    probe::ProbeConfig config{};
    config.sources[1].enabled = true;
    probe::ProbeResctrlCollector collector{};
    NX_CHECK(probe::resctrl_collector_initialize(collector, platform, config).has_value());
    NX_CHECK(collector.state == proto::ProbeSourceState::Available);
    NX_CHECK(collector.domain_count == 1U);
    FixedEmitter emitter;
    std::uint64_t seq = 1;
    NX_CHECK(probe::resctrl_collector_sample(collector, platform, 5000, 6000, true, seq,
                                             &fixed_emit, &emitter)
                 .has_value());
    NX_CHECK(emitter.count == 3U);
    double occ = 0.0;
    for (std::size_t i = 0; i < emitter.count; ++i) {
        NX_CHECK(emitter.events[i].labels.source == proto::ProbeSourceKind::Resctrl);
        NX_CHECK(std::string(emitter.events[i].labels.entity) == "mon_L3_00");
        if (std::string(emitter.events[i].labels.metric) == "resctrl.llc_occupancy_bytes") {
            occ = emitter.events[i].value;
        }
    }
    NX_CHECK(occ == 100.0);
    for (const auto& path : platform.read_paths) {
        NX_CHECK(path.starts_with("/sys/fs/resctrl/"));
    }
    NX_CHECK(platform.ioctl_requests.empty());

    platform.files["/sys/fs/resctrl/mon_data/mon_L3_00/mbm_total_bytes"] = "50\n";
    FixedEmitter reset_events;
    seq = 1;
    NX_CHECK(probe::resctrl_collector_sample(collector, platform, 5100, 6100, true, seq,
                                             &fixed_emit, &reset_events)
                 .has_value());
    bool saw_resctrl_reset = false;
    for (std::size_t i = 0; i < reset_events.count; ++i) {
        if (std::string(reset_events.events[i].labels.metric) == "resctrl.mbm_total_bytes") {
            saw_resctrl_reset =
                (reset_events.events[i].flags &
                 (probe::probe_sample_flag_gap | probe::probe_sample_flag_counter_reset)) ==
                (probe::probe_sample_flag_gap | probe::probe_sample_flag_counter_reset);
        }
    }
    NX_CHECK(saw_resctrl_reset);

    platform.files.erase("/sys/fs/resctrl/mon_data/mon_L3_00/llc_occupancy");
    FixedEmitter full_gap_events;
    seq = 1;
    NX_CHECK(probe::resctrl_collector_sample(collector, platform, 5200, 6200, true, seq,
                                             &fixed_emit, &full_gap_events)
                 .has_value());
    NX_CHECK(collector.state == proto::ProbeSourceState::Degraded);
    platform.add_file("/sys/fs/resctrl/mon_data/mon_L3_00/llc_occupancy", "111\n");
    FixedEmitter full_resumed_events;
    seq = 1;
    NX_CHECK(probe::resctrl_collector_sample(collector, platform, 5300, 6300, true, seq,
                                             &fixed_emit, &full_resumed_events)
                 .has_value());
    NX_CHECK(collector.state == proto::ProbeSourceState::Available);
    NX_CHECK(collector.reason == proto::ProbeDegradationReason::None);

    // @scenario observe/probe-l2#Missing mount or permission degrades explicitly
    FakeProbePlatform missing;
    probe::ProbeResctrlCollector missing_collector{};
    NX_CHECK(probe::resctrl_collector_initialize(missing_collector, missing, config).has_value());
    NX_CHECK(missing_collector.state == proto::ProbeSourceState::Unavailable);
    NX_CHECK(missing_collector.reason == proto::ProbeDegradationReason::HardwareMissing);
    NX_CHECK(!missing_collector.diagnostic.empty());
    FakeProbePlatform denied;
    denied.read_errors["/sys/fs/resctrl/info/L3_MON/mon_features"] =
        nexigen::core::ErrorCode::SecurityError;
    probe::ProbeResctrlCollector denied_collector{};
    NX_CHECK(probe::resctrl_collector_initialize(denied_collector, denied, config).has_value());
    NX_CHECK(denied_collector.state == proto::ProbeSourceState::Unavailable);
    NX_CHECK(denied_collector.reason == proto::ProbeDegradationReason::PermissionDenied);

    // @scenario observe/probe-l2#Partial monitor features emit only available metrics
    FakeProbePlatform partial;
    add_resctrl_files(partial, "llc_occupancy\n");
    probe::ProbeResctrlCollector partial_collector{};
    NX_CHECK(probe::resctrl_collector_initialize(partial_collector, partial, config).has_value());
    NX_CHECK(partial_collector.state == proto::ProbeSourceState::Degraded);
    NX_CHECK(partial_collector.reason == proto::ProbeDegradationReason::KernelUnsupported);
    FixedEmitter partial_events;
    seq = 1;
    NX_CHECK(probe::resctrl_collector_sample(partial_collector, partial, 1000, 2000, true, seq,
                                             &fixed_emit, &partial_events)
                 .has_value());
    NX_CHECK(partial_events.count == 1U);
    if (partial_events.count == 1U) {
        NX_CHECK(std::string(partial_events.events[0].labels.metric) ==
                 "resctrl.llc_occupancy_bytes");
    }
    // @scenario tools/nexigen-probe#Mid-run source loss and recovery produce gaps
    // @scenario observe/probe-l2#Recovery resumes with a gap
    partial.files.erase("/sys/fs/resctrl/mon_data/mon_L3_00/llc_occupancy");
    FixedEmitter gap_events;
    seq = 1;
    NX_CHECK(probe::resctrl_collector_sample(partial_collector, partial, 2000, 3000, true, seq,
                                             &fixed_emit, &gap_events)
                 .has_value());
    NX_CHECK(gap_events.count == 1U);
    if (gap_events.count == 1U) {
        NX_CHECK((gap_events.events[0].flags & probe::probe_sample_flag_gap) != 0);
        NX_CHECK(std::string(gap_events.events[0].labels.metric) == "resctrl.llc_occupancy_bytes");
    }
    partial.add_file("/sys/fs/resctrl/mon_data/mon_L3_00/llc_occupancy", "222\n");
    FixedEmitter resumed_events;
    seq = 1;
    NX_CHECK(probe::resctrl_collector_sample(partial_collector, partial, 3000, 4000, true, seq,
                                             &fixed_emit, &resumed_events)
                 .has_value());
    NX_CHECK(resumed_events.count == 1U);
    if (resumed_events.count == 1U) {
        NX_CHECK(resumed_events.events[0].value == 222.0);
        NX_CHECK(resumed_events.events[0].t_mono_ns == 3000);
        NX_CHECK(std::string(resumed_events.events[0].labels.metric) ==
                 "resctrl.llc_occupancy_bytes");
    }
}

struct EbpfFixture {
    FakeProbePlatform platform;
    probe::ProbeConfig config{};
    probe::ProbeResolvedSelectors selectors{};
    probe::ProbeEbpfCollector collector{};
    std::array<std::uint64_t, 7> counters{11, 22, 33, 44, 55, 0, 0};
    std::vector<std::uint32_t> map_max_entries;
    std::vector<int> lookup_calls;
    std::vector<std::uint32_t> prog_types;
    std::vector<std::vector<struct bpf_insn>> loaded_code;
};

void setup_ebpf_fixture(EbpfFixture& f, bool with_caps = true) {
    f.platform.add_file("/sys/fs/cgroup/cgroup.controllers", "cpu io memory\n");
    f.platform.add_file("/sys/devices/system/cpu/possible", "0-1\n");
    f.platform.add_file("/sys/devices/system/cpu/online", "0\n");
    f.platform.add_file("/sys/kernel/tracing/events/net/net_dev_xmit/id", "11\n");
    f.platform.add_file("/sys/kernel/tracing/events/net/netif_receive_skb/id", "12\n");
    f.platform.add_file("/sys/kernel/tracing/events/block/block_rq_issue/id", "13\n");
    f.platform.add_file("/sys/kernel/tracing/events/sched/sched_switch/id", "14\n");
    f.platform.add_dir("/sys/fs/cgroup/suite/app");
    f.platform.add_stat("/sys/fs/cgroup/suite/app", [] {
        probe::ProbeFileInfo info{};
        info.is_directory = true;
        info.inode = 555;
        return info;
    }());
    if (with_caps) {
        f.platform.caps[0] = FakeProbePlatform::cap_bit(probe::probe_cap_bpf) |
                             FakeProbePlatform::cap_bit(probe::probe_cap_perfmon);
        f.platform.caps[1] = f.platform.caps[0];
    }
    f.config.sources[2].enabled = true;
    f.config.selectors.allowed_cgroups = {"cgroup:/suite/app"};
    std::string unresolved;
    auto resolved = probe::resolve_probe_selectors(f.platform, f.config, unresolved);
    NX_CHECK(resolved.has_value());
    if (resolved) f.selectors = *resolved;
    f.platform.bpf_handler = [&f](int cmd, const void* attr, unsigned /*size*/) {
        using ResultInt = FakeProbePlatform::ResultInt;
        const auto* a = static_cast<const union bpf_attr*>(attr);
        if (cmd == BPF_MAP_CREATE) {
            f.map_max_entries.push_back(a->max_entries);
            return ResultInt{f.platform.alloc_fd()};
        }
        if (cmd == BPF_PROG_LOAD) {
            f.prog_types.push_back(a->prog_type);
            const auto* insns = reinterpret_cast<const struct bpf_insn*>(a->insns);
            f.loaded_code.emplace_back(insns, insns + a->insn_cnt);
            return ResultInt{f.platform.alloc_fd()};
        }
        if (cmd == BPF_RAW_TRACEPOINT_OPEN) {
            return ResultInt{f.platform.alloc_fd()};
        }
        if (cmd == BPF_MAP_UPDATE_ELEM) return ResultInt{0};
        if (cmd == BPF_MAP_LOOKUP_ELEM) {
            f.lookup_calls.push_back(1);
            auto* value = reinterpret_cast<std::uint64_t*>(a->value);
            for (std::size_t i = 0; i < f.counters.size(); ++i)
                value[i] = f.counters[i];
            return ResultInt{0};
        }
        return ResultInt{0};
    };
}

void test_ebpf_gates() {

    // @scenario tools/nexigen-probe#eBPF is opt-in and limited to own objects
    // @scenario observe/probe-l2#Disabled or unprivileged eBPF never loads
    EbpfFixture disabled;
    disabled.config.sources[2].enabled = false;
    NX_CHECK(probe::ebpf_collector_initialize(disabled.collector, disabled.platform,
                                              disabled.config, disabled.selectors)
                 .has_value());
    NX_CHECK(disabled.collector.state == proto::ProbeSourceState::Disabled);
    NX_CHECK(disabled.platform.bpf_calls.empty());

    EbpfFixture unprivileged;
    setup_ebpf_fixture(unprivileged, false);
    unprivileged.platform.bpf_handler = nullptr;
    NX_CHECK(probe::ebpf_collector_initialize(unprivileged.collector, unprivileged.platform,
                                              unprivileged.config, unprivileged.selectors)
                 .has_value());
    NX_CHECK(unprivileged.collector.state == proto::ProbeSourceState::Degraded);
    NX_CHECK(unprivileged.collector.reason == proto::ProbeDegradationReason::CapabilityMissing);
    NX_CHECK(unprivileged.platform.bpf_calls.empty());

    EbpfFixture no_cgroup_v2;
    setup_ebpf_fixture(no_cgroup_v2, true);
    no_cgroup_v2.platform.files.erase("/sys/fs/cgroup/cgroup.controllers");
    no_cgroup_v2.platform.bpf_handler = nullptr;
    NX_CHECK(probe::ebpf_collector_initialize(no_cgroup_v2.collector, no_cgroup_v2.platform,
                                              no_cgroup_v2.config, no_cgroup_v2.selectors)
                 .has_value());
    NX_CHECK(no_cgroup_v2.collector.state == proto::ProbeSourceState::Degraded);
    NX_CHECK(no_cgroup_v2.collector.reason == proto::ProbeDegradationReason::KernelUnsupported);
    NX_CHECK(no_cgroup_v2.platform.bpf_calls.empty());

    EbpfFixture too_many_cpus;
    setup_ebpf_fixture(too_many_cpus, true);
    too_many_cpus.platform.files["/sys/devices/system/cpu/possible"] = "0-64\n";
    NX_CHECK(probe::ebpf_collector_initialize(too_many_cpus.collector, too_many_cpus.platform,
                                              too_many_cpus.config, too_many_cpus.selectors)
                 .has_value());
    NX_CHECK(too_many_cpus.collector.state == proto::ProbeSourceState::Degraded);
    NX_CHECK(too_many_cpus.collector.reason == proto::ProbeDegradationReason::ResourceExhausted);
    NX_CHECK(too_many_cpus.platform.bpf_calls.empty());
}

void check_ebpf_loaded_programs(const EbpfFixture& fixture) {
    NX_CHECK(fixture.prog_types.size() == probe::probe_ebpf_program_count);
    NX_CHECK(fixture.loaded_code.size() == probe::probe_ebpf_program_count);
    for (const auto type : fixture.prog_types) {
        NX_CHECK(type == BPF_PROG_TYPE_TRACEPOINT);
    }
    for (std::size_t p = 0; p < fixture.loaded_code.size(); ++p) {
        const auto& code = fixture.loaded_code[p];
        NX_CHECK(code.size() >= 9U && code.size() <= 128U);
        std::size_t map_fd_insns = 0;
        std::size_t cgroup_helper = 0;
        std::size_t lookup_helper = 0;
        std::size_t ktime_helper = 0;
        for (const auto& insn : code) {
            if (insn.code == static_cast<std::uint8_t>(BPF_LD | BPF_DW | BPF_IMM) &&
                insn.src_reg == BPF_PSEUDO_MAP_FD)
                ++map_fd_insns;
            if (insn.code == static_cast<std::uint8_t>(BPF_JMP | BPF_CALL)) {
                if (insn.imm == BPF_FUNC_get_current_cgroup_id) ++cgroup_helper;
                if (insn.imm == BPF_FUNC_map_lookup_elem) ++lookup_helper;
                if (insn.imm == BPF_FUNC_ktime_get_ns) ++ktime_helper;
            }
        }
        NX_CHECK(map_fd_insns > 0U);
        NX_CHECK(cgroup_helper > 0U);
        NX_CHECK(lookup_helper > 0U);
        if (p == 3U) NX_CHECK(ktime_helper > 0U);
    }
    NX_CHECK(fixture.platform.perf_opens.size() == probe::probe_ebpf_program_count);
    NX_CHECK(fixture.platform.ioctl_requests.size() == probe::probe_ebpf_program_count);
    for (const auto request : fixture.platform.ioctl_requests) {
        NX_CHECK(request == PERF_EVENT_IOC_SET_BPF);
    }
}

void test_ebpf_series() {
    // @scenario observe/probe-l2#Per-cgroup network, block, and off-CPU series
    EbpfFixture fixture;
    setup_ebpf_fixture(fixture);
    NX_CHECK(probe::ebpf_collector_initialize(fixture.collector, fixture.platform, fixture.config,
                                              fixture.selectors)
                 .has_value());
    NX_CHECK(fixture.collector.state == proto::ProbeSourceState::Available);
    NX_CHECK(fixture.collector.nr_cpus == 2U);
    NX_CHECK(fixture.collector.online_cpu_count == 1U);
    NX_CHECK(fixture.collector.loaded_programs == probe::probe_ebpf_program_count);
    NX_CHECK(fixture.collector.attached_links == probe::probe_ebpf_program_count);
    NX_CHECK(fixture.collector.map_fd >= 0);
    NX_CHECK(fixture.collector.scratch_fd >= 0);
    NX_CHECK(!fixture.map_max_entries.empty() && fixture.map_max_entries[0] == 1U);
    check_ebpf_loaded_programs(fixture);
    FixedEmitter events;
    std::uint64_t seq = 1;
    NX_CHECK(probe::ebpf_collector_sample(fixture.collector, fixture.platform, 1000, 2000, true,
                                          seq, &fixed_emit, &events)
                 .has_value());
    NX_CHECK(events.count == 5U);
    bool saw_rx = false;
    for (std::size_t i = 0; i < events.count; ++i) {
        NX_CHECK(events.events[i].labels.source == proto::ProbeSourceKind::Ebpf);
        NX_CHECK(std::string(events.events[i].labels.cgroup) == "/suite/app");
        if (std::string(events.events[i].labels.metric) == "ebpf.network_rx_bytes") {
            saw_rx = true;
            NX_CHECK(events.events[i].value == 11.0);
        }
    }
    NX_CHECK(saw_rx);
    fixture.counters[0] = 5;
    FixedEmitter reset_events;
    seq = 1;
    NX_CHECK(probe::ebpf_collector_sample(fixture.collector, fixture.platform, 2000, 3000, true,
                                          seq, &fixed_emit, &reset_events)
                 .has_value());
    bool saw_reset = false;
    for (std::size_t i = 0; i < reset_events.count; ++i) {
        if (std::string(reset_events.events[i].labels.metric) == "ebpf.network_rx_bytes") {
            saw_reset = true;
            NX_CHECK((reset_events.events[i].flags &
                      (probe::probe_sample_flag_gap | probe::probe_sample_flag_counter_reset)) ==
                     (probe::probe_sample_flag_gap | probe::probe_sample_flag_counter_reset));
        }
    }
    NX_CHECK(saw_reset);

    // @scenario observe/probe-l2#Bounded maps and hooks stay scoped and cleaned up
    probe::ebpf_collector_shutdown(fixture.collector, fixture.platform);
    NX_CHECK(fixture.collector.loaded_programs == 0U);
    NX_CHECK(fixture.collector.attached_links == 0U);
    NX_CHECK(fixture.collector.map_fd == -1);
    NX_CHECK(fixture.collector.scratch_fd == -1);
    NX_CHECK(fixture.platform.closed_fd_log.size() >= 10U);
    for (const int cmd : fixture.platform.bpf_calls) {
        NX_CHECK(cmd == BPF_MAP_CREATE || cmd == BPF_PROG_LOAD || cmd == BPF_RAW_TRACEPOINT_OPEN ||
                 cmd == BPF_MAP_UPDATE_ELEM || cmd == BPF_MAP_LOOKUP_ELEM);
    }
}

void test_ebpf_partial() {
    EbpfFixture partial_fail;
    setup_ebpf_fixture(partial_fail);
    int loads = 0;
    partial_fail.platform.bpf_handler = [&partial_fail,
                                         &loads](int cmd, const void* attr,
                                                 unsigned) -> FakeProbePlatform::ResultInt {
        using ResultInt = FakeProbePlatform::ResultInt;
        const auto* a = static_cast<const union bpf_attr*>(attr);
        if (cmd == BPF_MAP_CREATE) {
            partial_fail.map_max_entries.push_back(a->max_entries);
            return ResultInt{partial_fail.platform.alloc_fd()};
        }
        if (cmd == BPF_MAP_UPDATE_ELEM) return ResultInt{0};
        if (cmd == BPF_PROG_LOAD) {
            ++loads;
            if (loads == 2) {
                return std::unexpected(nexigen::core::ErrorCode::UnsupportedFormat);
            }
            return ResultInt{partial_fail.platform.alloc_fd()};
        }
        if (cmd == BPF_RAW_TRACEPOINT_OPEN) return ResultInt{partial_fail.platform.alloc_fd()};
        return ResultInt{0};
    };
    NX_CHECK(probe::ebpf_collector_initialize(partial_fail.collector, partial_fail.platform,
                                              partial_fail.config, partial_fail.selectors)
                 .has_value());
    NX_CHECK(partial_fail.collector.state == proto::ProbeSourceState::Degraded);
    NX_CHECK(partial_fail.collector.map_fd == -1);
    NX_CHECK(partial_fail.collector.scratch_fd == -1);
    NX_CHECK(partial_fail.collector.loaded_programs == 0U);
    NX_CHECK(partial_fail.collector.attached_links == 0U);
    NX_CHECK(partial_fail.platform.closed_fd_log.size() >= 3U);
}

void test_ebpf() {
    test_ebpf_gates();
    test_ebpf_series();
    test_ebpf_partial();
}

void fill_smart_log(void* buffer) {
    auto* log = static_cast<std::uint8_t*>(buffer);
    std::memset(log, 0, probe::probe_nvme_io_buffer_size);
    log[0] = 1;
    log[1] = static_cast<std::uint8_t>(300U & 0xFFU);
    log[2] = static_cast<std::uint8_t>((300U >> 8U) & 0xFFU);
    log[5] = 5;
    auto put64 = [&](std::size_t offset, std::uint64_t value) {
        for (std::size_t i = 0; i < 8; ++i) {
            log[offset + i] = static_cast<std::uint8_t>((value >> (8U * i)) & 0xFFU);
        }
    };
    put64(32, 100);
    put64(48, 200);
    put64(64, 300);
    put64(80, 400);
    put64(160, 2);
}

void test_nvme_smart() {

    // @scenario observe/probe-l2#NVMe SMART metrics come from read-only sources
    FakeProbePlatform platform;
    probe::ProbeConfig config{};
    config.sources[3].enabled = true;
    probe::ProbeResolvedSelectors selectors{};
    selectors.devices.push_back({"nvme:nvme0", "nvme0", ""});
    std::vector<std::uint8_t> opcodes;
    platform.ioctl_handler = [&](int /*fd*/, unsigned long request, void* arg) {
        NX_CHECK(request == NVME_IOCTL_ADMIN_CMD);
        auto* cmd = static_cast<struct nvme_passthru_cmd*>(arg);
        opcodes.push_back(cmd->opcode);
        if (cmd->opcode == 0x02) fill_smart_log(reinterpret_cast<void*>(cmd->addr));
        return FakeProbePlatform::ResultInt{0};
    };
    probe::ProbeNvmeCollector collector{};
    NX_CHECK(probe::nvme_collector_initialize(collector, platform, config, selectors).has_value());
    NX_CHECK(collector.state == proto::ProbeSourceState::Available);
    NX_CHECK(opcodes.size() == 1U && opcodes[0] == 0x06);
    FixedEmitter events;
    std::uint64_t seq = 1;
    NX_CHECK(probe::nvme_collector_sample(collector, platform, 1000, 2000, true, seq, &fixed_emit,
                                          &events)
                 .has_value());
    NX_CHECK(events.count == 8U);
    bool saw_temp = false;
    bool saw_read = false;
    for (std::size_t i = 0; i < events.count; ++i) {
        NX_CHECK(events.events[i].labels.source == proto::ProbeSourceKind::Nvme);
        NX_CHECK(std::string(events.events[i].labels.device) == "nvme0");
        if (std::string(events.events[i].labels.metric) == "nvme.temperature_celsius") {
            saw_temp = true;
            NX_CHECK(events.events[i].value == 27.0);
        }
        if (std::string(events.events[i].labels.metric) == "nvme.data_units_read") {
            saw_read = true;
            NX_CHECK(events.events[i].value == 100.0);
        }
    }
    NX_CHECK(saw_temp && saw_read);
    for (const auto opcode : opcodes) {
        NX_CHECK(opcode == 0x06 || opcode == 0x02);
    }
    NX_CHECK(platform.ioctl_requests.size() >= 2U);
    for (const auto request : platform.ioctl_requests) {
        NX_CHECK(request == NVME_IOCTL_ADMIN_CMD);
    }
    probe::nvme_collector_shutdown(collector, platform);
}

void test_nvme_permission() {
    // @scenario observe/probe-l2#Admin permission failure degrades or falls back
    probe::ProbeConfig config{};
    config.sources[3].enabled = true;
    probe::ProbeResolvedSelectors selectors{};
    selectors.devices.push_back({"nvme:nvme0", "nvme0", ""});
    std::uint64_t seq = 1;
    FakeProbePlatform denied;
    denied.add_file("/sys/class/nvme/nvme0/temperature", "42\n");
    denied.add_stat("/sys/class/nvme/nvme0/temperature", [] {
        probe::ProbeFileInfo info{};
        info.is_regular = true;
        info.mode = 0444;
        return info;
    }());
    denied.ioctl_handler = [](int, unsigned long, void*) {
        return FakeProbePlatform::ResultInt{
            std::unexpected(nexigen::core::ErrorCode::SecurityError)};
    };
    probe::ProbeNvmeCollector denied_collector{};
    NX_CHECK(
        probe::nvme_collector_initialize(denied_collector, denied, config, selectors).has_value());
    NX_CHECK(denied_collector.state == proto::ProbeSourceState::Degraded);
    NX_CHECK(denied_collector.reason == proto::ProbeDegradationReason::PermissionDenied);
    FixedEmitter denied_events;
    seq = 1;
    NX_CHECK(probe::nvme_collector_sample(denied_collector, denied, 1000, 2000, true, seq,
                                          &fixed_emit, &denied_events)
                 .has_value());
    NX_CHECK(denied_events.count == 8U);
    bool saw_sysfs_temp = false;
    std::size_t gaps = 0;
    for (std::size_t i = 0; i < denied_events.count; ++i) {
        if (std::string(denied_events.events[i].labels.metric) == "nvme.temperature_celsius") {
            saw_sysfs_temp = true;
            NX_CHECK(denied_events.events[i].value == 42.0);
            NX_CHECK((denied_events.events[i].flags & probe::probe_sample_flag_gap) == 0);
        } else if ((denied_events.events[i].flags & probe::probe_sample_flag_gap) != 0) {
            ++gaps;
        }
    }
    NX_CHECK(saw_sysfs_temp);
    NX_CHECK(gaps == 7U);
    probe::nvme_collector_shutdown(denied_collector, denied);
}

void test_nvme_removal() {
    // @scenario observe/probe-l2#Device removal produces a gap
    probe::ProbeConfig config{};
    config.sources[3].enabled = true;
    std::uint64_t seq = 1;
    FakeProbePlatform removal;
    probe::ProbeResolvedSelectors two_devices{};
    two_devices.devices.push_back({"nvme:nvme0", "nvme0", ""});
    two_devices.devices.push_back({"nvme:nvme1", "nvme1", ""});
    int fail_fd = -1;
    removal.ioctl_handler = [&](int fd, unsigned long, void* arg) {
        if (fd == fail_fd) {
            return FakeProbePlatform::ResultInt{
                std::unexpected(nexigen::core::ErrorCode::NotFound)};
        }
        auto* cmd = static_cast<struct nvme_passthru_cmd*>(arg);
        if (cmd->opcode == 0x02) fill_smart_log(reinterpret_cast<void*>(cmd->addr));
        return FakeProbePlatform::ResultInt{0};
    };
    probe::ProbeNvmeCollector removal_collector{};
    NX_CHECK(probe::nvme_collector_initialize(removal_collector, removal, config, two_devices)
                 .has_value());
    NX_CHECK(removal_collector.device_count == 2U);
    if (removal_collector.device_count == 2U) {
        fail_fd = removal_collector.devices[0].fd;
    }
    FixedEmitter removal_events;
    seq = 1;
    NX_CHECK(probe::nvme_collector_sample(removal_collector, removal, 1000, 2000, true, seq,
                                          &fixed_emit, &removal_events)
                 .has_value());
    NX_CHECK(removal_events.count == 16U);
    NX_CHECK(removal_collector.state == proto::ProbeSourceState::Degraded);
    std::size_t nvme0_gaps = 0;
    std::size_t nvme1_gaps = 0;
    for (std::size_t i = 0; i < removal_events.count; ++i) {
        const bool is_gap = (removal_events.events[i].flags & probe::probe_sample_flag_gap) != 0;
        if (std::string(removal_events.events[i].labels.device) == "nvme0" && is_gap) {
            ++nvme0_gaps;
        }
        if (std::string(removal_events.events[i].labels.device) == "nvme1" && is_gap) {
            ++nvme1_gaps;
        }
    }
    NX_CHECK(nvme0_gaps == 8U);
    NX_CHECK(nvme1_gaps == 0U);
    FixedEmitter recovered_events;
    seq = 1;
    NX_CHECK(probe::nvme_collector_sample(removal_collector, removal, 2000, 3000, true, seq,
                                          &fixed_emit, &recovered_events)
                 .has_value());
    NX_CHECK(removal_collector.state == proto::ProbeSourceState::Available);
    NX_CHECK(removal_collector.reason == proto::ProbeDegradationReason::None);
    std::size_t recovered_gaps = 0;
    for (std::size_t i = 0; i < recovered_events.count; ++i) {
        if ((recovered_events.events[i].flags & probe::probe_sample_flag_gap) != 0) {
            ++recovered_gaps;
        }
    }
    NX_CHECK(recovered_gaps == 0U);
    probe::nvme_collector_shutdown(removal_collector, removal);
}

void test_nvme() {
    test_nvme_smart();
    test_nvme_permission();
    test_nvme_removal();
}

void add_gpu_files(FakeProbePlatform& platform, const std::string& card) {
    const std::string base = "/sys/class/drm/" + card + "/device";
    platform.add_stat(base + "/gpu_busy_percent", probe::ProbeFileInfo{});
    platform.add_file(base + "/gpu_busy_percent", "55\n");
    platform.add_file(base + "/mem_info_vram_used", "1000\n");
    platform.add_file(base + "/mem_info_vram_total", "2000\n");
    platform.add_dir(base + "/hwmon", {"hwmon0"});
    platform.add_file(base + "/hwmon/hwmon0/temp1_input", "45000\n");
    platform.add_file(base + "/hwmon/hwmon0/power1_average", "1000000\n");
    for (const char* path : {"/mem_info_vram_used", "/mem_info_vram_total",
                             "/hwmon/hwmon0/temp1_input", "/hwmon/hwmon0/power1_average"}) {
        platform.add_stat(base + path, probe::ProbeFileInfo{});
    }
}

void test_gpu() {
    // @scenario observe/probe-l2#Supported GPU attributes produce labelled series
    FakeProbePlatform platform;
    add_gpu_files(platform, "card0");
    probe::ProbeConfig config{};
    config.sources[4].enabled = true;
    probe::ProbeResolvedSelectors selectors{};
    selectors.devices.push_back({"drm:card0", "card0", ""});
    probe::ProbeGpuCollector collector{};
    NX_CHECK(probe::gpu_collector_initialize(collector, platform, config, selectors).has_value());
    NX_CHECK(collector.state == proto::ProbeSourceState::Available);
    FixedEmitter events;
    std::uint64_t seq = 1;
    NX_CHECK(probe::gpu_collector_sample(collector, platform, 1000, 2000, true, seq, &fixed_emit,
                                         &events)
                 .has_value());
    NX_CHECK(events.count == 5U);
    bool saw_util = false;
    bool saw_temp = false;
    bool saw_power = false;
    for (std::size_t i = 0; i < events.count; ++i) {
        NX_CHECK(events.events[i].labels.source == proto::ProbeSourceKind::Gpu);
        NX_CHECK(std::string(events.events[i].labels.device) == "card0");
        if (std::string(events.events[i].labels.metric) == "gpu.utilization_percent") {
            saw_util = true;
            NX_CHECK(events.events[i].value == 55.0);
        }
        if (std::string(events.events[i].labels.metric) == "gpu.temperature_celsius") {
            saw_temp = true;
            NX_CHECK(events.events[i].value == 45.0);
        }
        if (std::string(events.events[i].labels.metric) == "gpu.power_watts") {
            saw_power = true;
            NX_CHECK(events.events[i].value == 1.0);
        }
    }
    NX_CHECK(saw_util && saw_temp && saw_power);
    NX_CHECK(platform.ioctl_requests.empty());
    NX_CHECK(platform.opened_paths.empty());

    // @scenario observe/probe-l2#Unsupported GPU interface degrades server and metrics
    FakeProbePlatform unsupported;
    probe::ProbeGpuCollector unsupported_collector{};
    NX_CHECK(probe::gpu_collector_initialize(unsupported_collector, unsupported, config, selectors)
                 .has_value());
    NX_CHECK(unsupported_collector.state == proto::ProbeSourceState::Unavailable);
    NX_CHECK(unsupported_collector.reason == proto::ProbeDegradationReason::HardwareMissing);
    NX_CHECK(unsupported_collector.diagnostic.find("sysfs") != std::string::npos);
    NX_CHECK(unsupported.opened_paths.empty());

    // Partial loss: one attribute disappears mid-run only gaps that metric.
    platform.files.erase("/sys/class/drm/card0/device/hwmon/hwmon0/temp1_input");
    FixedEmitter partial_events;
    seq = 1;
    NX_CHECK(probe::gpu_collector_sample(collector, platform, 2000, 3000, true, seq, &fixed_emit,
                                         &partial_events)
                 .has_value());
    NX_CHECK(partial_events.count == 5U);
    std::size_t temp_gaps = 0;
    std::size_t valid_others = 0;
    for (std::size_t i = 0; i < partial_events.count; ++i) {
        const bool is_gap = (partial_events.events[i].flags & probe::probe_sample_flag_gap) != 0;
        if (std::string(partial_events.events[i].labels.metric) == "gpu.temperature_celsius" &&
            is_gap) {
            ++temp_gaps;
        } else if (!is_gap) {
            ++valid_others;
        }
    }
    NX_CHECK(temp_gaps == 1U);
    NX_CHECK(valid_others == 4U);
    platform.add_file("/sys/class/drm/card0/device/hwmon/hwmon0/temp1_input", "45000\n");
    FixedEmitter recovered_events;
    seq = 1;
    NX_CHECK(probe::gpu_collector_sample(collector, platform, 3000, 4000, true, seq, &fixed_emit,
                                         &recovered_events)
                 .has_value());
    NX_CHECK(collector.state == proto::ProbeSourceState::Available);
    NX_CHECK(collector.reason == proto::ProbeDegradationReason::None);
}

void test_partial_isolation() {
    // @scenario observe/probe-l2#Partial hardware/permission failure isolates metrics
    FakeProbePlatform pmu_platform;
    pmu_platform.add_file("/sys/devices/system/cpu/online", "0\n");
    pmu_platform.perf_open_errors[PERF_COUNT_HW_INSTRUCTIONS] =
        nexigen::core::ErrorCode::SecurityError;
    probe::ProbeConfig pmu_config{};
    pmu_config.sources[0].enabled = true;
    probe::ProbeResolvedSelectors empty{};
    probe::ProbePmuCollector pmu{};
    NX_CHECK(probe::pmu_collector_initialize(pmu, pmu_platform, pmu_config, empty).has_value());
    NX_CHECK(pmu.state == proto::ProbeSourceState::Degraded);
    NX_CHECK(pmu.reason == proto::ProbeDegradationReason::PermissionDenied);
    setup_pmu_with_reads(pmu_platform, 1, {1, 2, 3, 4, 5, 6, 7}, 100, 100);
    FixedEmitter pmu_events;
    std::uint64_t seq = 1;
    NX_CHECK(probe::pmu_collector_sample(pmu, pmu_platform, 1000, 2000, true, seq, &fixed_emit,
                                         &pmu_events)
                 .has_value());
    NX_CHECK(pmu_events.count == 7U);

    FakeProbePlatform resctrl_platform;
    add_resctrl_files(resctrl_platform, "llc_occupancy\nmbm_total\nmbm_local\n");
    probe::ProbeConfig resctrl_config{};
    resctrl_config.sources[1].enabled = true;
    probe::ProbeResctrlCollector resctrl{};
    NX_CHECK(
        probe::resctrl_collector_initialize(resctrl, resctrl_platform, resctrl_config).has_value());
    NX_CHECK(resctrl.state == proto::ProbeSourceState::Available);
    FixedEmitter resctrl_events;
    seq = 1;
    NX_CHECK(probe::resctrl_collector_sample(resctrl, resctrl_platform, 1000, 2000, true, seq,
                                             &fixed_emit, &resctrl_events)
                 .has_value());
    NX_CHECK(resctrl_events.count == 3U);
    for (std::size_t i = 0; i < resctrl_events.count; ++i) {
        NX_CHECK(resctrl_events.events[i].labels.source == proto::ProbeSourceKind::Resctrl);
    }

    // @scenario tools/nexigen-probe#No mutating host access on read paths
    for (const auto& path : pmu_platform.opened_paths) {
        NX_CHECK(path.starts_with("/sys/") || path.starts_with("/proc/") ||
                 path.starts_with("/dev/"));
        NX_CHECK(!path.starts_with("/proc/irq"));
    }
    for (const auto& path : pmu_platform.read_paths) {
        NX_CHECK(path.starts_with("/sys/") || path.starts_with("/proc/"));
        NX_CHECK(!path.starts_with("/proc/irq"));
    }
    NX_CHECK(pmu_platform.ioctl_requests.empty());

    // @scenario observe/probe-l2#Counter reset is observable not negative
    std::uint64_t previous = 0;
    bool has_previous = false;
    std::uint64_t delta = 0;
    NX_CHECK(probe::probe_update_counter(previous, has_previous, 100, delta) ==
             probe::ProbeCounterDeltaKind::First);
    NX_CHECK(probe::probe_update_counter(previous, has_previous, 150, delta) ==
             probe::ProbeCounterDeltaKind::Value);
    NX_CHECK(delta == 50U);
    NX_CHECK(probe::probe_update_counter(previous, has_previous, 20, delta) ==
             probe::ProbeCounterDeltaKind::Reset);
    NX_CHECK(delta == 20U);
    NX_CHECK(previous == 20U);
    const proto::ProbeGapMarker reset_gap =
        probe::probe_make_gap(10, 20, 1, proto::ProbeGapReason::CounterReset);
    NX_CHECK(reset_gap.reason == proto::ProbeGapReason::CounterReset);
    NX_CHECK(reset_gap.lost_count == 1U);
}

} // namespace

void run_l2_collector_tests() {
    test_l2_enums();
    test_identity();
    test_pmu();
    test_resctrl();
    test_ebpf();
    test_nvme();
    test_gpu();
    test_partial_isolation();
}

} // namespace probe_test
