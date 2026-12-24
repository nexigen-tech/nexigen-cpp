// nexigen::tools::probe — read-only GPU sysfs/procfs/hwmon collector.
#include "nexigen/tools/probe/probe_gpu.hpp"

#include <array>
#include <charconv>
#include <cstdio>

#include "nexigen/tools/probe/gpu_metric.hpp"

namespace nexigen::tools::probe {

namespace {

using protocol::ProbeDegradationReason;

bool parse_double(std::string_view text, double& out) noexcept {
    if (text.empty()) return false;
    const char* begin = text.data();
    const char* end = text.data() + text.size();
    while (begin != end && (*begin == ' ' || *begin == '\n' || *begin == '\r'))
        ++begin;
    const auto parsed = std::from_chars(begin, end, out);
    return parsed.ec == std::errc{} && parsed.ptr != begin;
}

void set_labels(protocol::ProbeSeriesLabels& labels, GpuMetric metric,
                const ProbeGpuDevice& device) noexcept {
    labels.source = protocol::ProbeSourceKind::Gpu;
    probe_set_label(labels.entity, device.card);
    probe_set_label(labels.device, device.card);
    probe_set_label(labels.metric, metric_name(metric));
    probe_set_label(labels.unit, metric_unit(metric));
}

void emit_value(const ProbeGpuDevice& device, GpuMetric metric, double value,
                std::int64_t t_mono_ns, std::uint64_t t_utc_ns, bool utc_valid,
                std::uint64_t& sequence, ProbeSampleEmitter emit, void* emit_context) {
    protocol::ProbeSeriesLabels labels{};
    set_labels(labels, metric, device);
    ProbeSampleEvent event = probe_make_sample(labels, t_mono_ns, t_utc_ns, utc_valid, value, 0,
                                               static_cast<std::uint8_t>(metric));
    event.sequence = sequence++;
    emit(emit_context, event);
}

void emit_gap(const ProbeGpuDevice& device, GpuMetric metric, std::int64_t t_mono_ns,
              std::uint64_t t_utc_ns, bool utc_valid, std::uint64_t& sequence,
              ProbeSampleEmitter emit, void* emit_context) {
    protocol::ProbeSeriesLabels labels{};
    set_labels(labels, metric, device);
    ProbeSampleEvent event =
        probe_make_sample(labels, t_mono_ns, t_utc_ns, utc_valid, 0.0, probe_sample_flag_gap,
                          static_cast<std::uint8_t>(metric));
    event.sequence = sequence++;
    emit(emit_context, event);
}

void discover_hwmon(ProbePlatform& platform, const std::string& base, ProbeGpuDevice& device) {
    const auto hwmons = platform.list_dir(base + "/device/hwmon", 8);
    if (!hwmons) return;
    for (const auto& hwmon : *hwmons) {
        if (!device.has_temp) {
            const std::string path = base + "/device/hwmon/" + hwmon + "/temp1_input";
            if (platform.lstat_path(path)) {
                device.has_temp = true;
                probe_set_label(device.temp_path, path);
            }
        }
        if (!device.has_power) {
            const std::string average = base + "/device/hwmon/" + hwmon + "/power1_average";
            const std::string input = base + "/device/hwmon/" + hwmon + "/power1_input";
            if (platform.lstat_path(average)) {
                device.has_power = true;
                probe_set_label(device.power_path, average);
            } else if (platform.lstat_path(input)) {
                device.has_power = true;
                probe_set_label(device.power_path, input);
            }
        }
    }
}

std::string resolve_pci_to_card(ProbePlatform& platform, const std::string& address) {
    const auto entries = platform.list_dir("/sys/class/drm", 64);
    if (!entries) return {};
    for (const auto& entry : *entries) {
        if (!entry.starts_with("card") || entry.find('-') != std::string::npos) continue;
        const auto link = platform.read_link("/sys/class/drm/" + entry + "/device");
        if (link && link->ends_with(address)) return entry;
    }
    return {};
}

void discover_card_attributes(ProbePlatform& platform, ProbeGpuDevice& device) {
    const std::string base = std::string("/sys/class/drm/") + device.card;
    const std::string util = base + "/device/gpu_busy_percent";
    if (platform.lstat_path(util)) {
        device.has_util = true;
        probe_set_label(device.util_path, util);
    }
    const std::string mem_used = base + "/device/mem_info_vram_used";
    if (platform.lstat_path(mem_used)) {
        device.has_mem_used = true;
        probe_set_label(device.mem_used_path, mem_used);
    }
    const std::string mem_total = base + "/device/mem_info_vram_total";
    if (platform.lstat_path(mem_total)) {
        device.has_mem_total = true;
        probe_set_label(device.mem_total_path, mem_total);
    }
    discover_hwmon(platform, base, device);
    device.supported = device.has_util || device.has_mem_used || device.has_mem_total ||
                       device.has_temp || device.has_power;
}

bool emit_metric(ProbeGpuCollector& collector, ProbePlatform& platform,
                 const ProbeGpuDevice& device, GpuMetric metric, const char* path, bool present,
                 double scale, std::int64_t t_mono_ns, std::uint64_t t_utc_ns, bool utc_valid,
                 std::uint64_t& sequence, ProbeSampleEmitter emit, void* emit_context) {
    if (!present) {
        emit_gap(device, metric, t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
        if (collector.reason == ProbeDegradationReason::None) {
            collector.reason = ProbeDegradationReason::HardwareMissing;
        }
        collector.state = protocol::ProbeSourceState::Degraded;
        return false;
    }
    std::array<char, 64> buffer{};
    const auto read = platform.read_small_file(path, buffer);
    double value = 0.0;
    if (!read || *read == 0 || !parse_double(std::string_view(buffer.data(), *read), value)) {
        if (collector.reason == ProbeDegradationReason::None) {
            collector.reason =
                read ? ProbeDegradationReason::InternalError
                     : static_cast<ProbeDegradationReason>(probe_reason_from_error(read.error()));
        }
        collector.state = protocol::ProbeSourceState::Degraded;
        emit_gap(device, metric, t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
        return false;
    }
    emit_value(device, metric, value * scale, t_mono_ns, t_utc_ns, utc_valid, sequence, emit,
               emit_context);
    return true;
}

} // namespace

core::Status gpu_collector_initialize(ProbeGpuCollector& collector, ProbePlatform& platform,
                                      const ProbeConfig& config,
                                      const ProbeResolvedSelectors& selectors) {
    collector = ProbeGpuCollector{};
    if (!config.sources[4].enabled) {
        collector.state = protocol::ProbeSourceState::Disabled;
        collector.reason = ProbeDegradationReason::DisabledByConfig;
        return {};
    }
    collector.reason = ProbeDegradationReason::None;
    bool any_unsupported = false;
    for (const auto& selector : selectors.devices) {
        if (collector.device_count >= probe_gpu_max_devices) break;
        if (!selector.selector.starts_with("drm:") && !selector.selector.starts_with("pci:")) {
            continue;
        }
        const std::string card = selector.selector.starts_with("drm:")
                                     ? selector.sysname
                                     : resolve_pci_to_card(platform, selector.pci_address);
        if (card.empty()) continue;
        auto& device = collector.devices[collector.device_count];
        probe_set_label(device.card, card);
        discover_card_attributes(platform, device);
        if (!device.supported) any_unsupported = true;
        ++collector.device_count;
    }
    std::size_t supported = 0;
    for (std::size_t i = 0; i < collector.device_count; ++i) {
        if (collector.devices[i].supported) ++supported;
    }
    if (supported == 0) {
        collector.state = protocol::ProbeSourceState::Unavailable;
        collector.reason = ProbeDegradationReason::HardwareMissing;
        collector.diagnostic = "gpu_no_readable_sysfs_attributes";
    } else if (any_unsupported) {
        collector.state = protocol::ProbeSourceState::Degraded;
        collector.reason = ProbeDegradationReason::HardwareMissing;
    } else {
        collector.state = protocol::ProbeSourceState::Available;
        collector.reason = ProbeDegradationReason::None;
    }
    return {};
}

core::Status gpu_collector_sample(ProbeGpuCollector& collector, ProbePlatform& platform,
                                  std::int64_t t_mono_ns, std::uint64_t t_utc_ns, bool utc_valid,
                                  std::uint64_t& sequence, ProbeSampleEmitter emit,
                                  void* emit_context) noexcept {
    if (collector.state == protocol::ProbeSourceState::Disabled ||
        collector.state == protocol::ProbeSourceState::Unavailable) {
        return {};
    }
    bool all_ok = true;
    for (std::size_t i = 0; i < collector.device_count; ++i) {
        const auto& device = collector.devices[i];
        if (!device.supported) {
            all_ok = false;
            for (std::size_t m = 0; m < 5U; ++m) {
                emit_gap(device, static_cast<GpuMetric>(m), t_mono_ns, t_utc_ns, utc_valid,
                         sequence, emit, emit_context);
            }
            continue;
        }
        all_ok &= emit_metric(collector, platform, device, GpuMetric::UtilizationPercent,
                              device.util_path, device.has_util, 1.0, t_mono_ns, t_utc_ns,
                              utc_valid, sequence, emit, emit_context);
        all_ok &= emit_metric(collector, platform, device, GpuMetric::MemoryUsedBytes,
                              device.mem_used_path, device.has_mem_used, 1.0, t_mono_ns, t_utc_ns,
                              utc_valid, sequence, emit, emit_context);
        all_ok &= emit_metric(collector, platform, device, GpuMetric::MemoryTotalBytes,
                              device.mem_total_path, device.has_mem_total, 1.0, t_mono_ns, t_utc_ns,
                              utc_valid, sequence, emit, emit_context);
        all_ok &= emit_metric(collector, platform, device, GpuMetric::TemperatureCelsius,
                              device.temp_path, device.has_temp, 0.001, t_mono_ns, t_utc_ns,
                              utc_valid, sequence, emit, emit_context);
        all_ok &= emit_metric(collector, platform, device, GpuMetric::PowerWatts, device.power_path,
                              device.has_power, 0.000001, t_mono_ns, t_utc_ns, utc_valid, sequence,
                              emit, emit_context);
    }
    if (all_ok) {
        collector.state = protocol::ProbeSourceState::Available;
        collector.reason = ProbeDegradationReason::None;
        collector.diagnostic.clear();
    }
    return {};
}

} // namespace nexigen::tools::probe
