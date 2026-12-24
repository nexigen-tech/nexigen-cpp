// nexigen::tools::probe — read-only NVMe SMART/admin collector.
#include "nexigen/tools/probe/probe_nvme.hpp"

#include <array>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <linux/nvme_ioctl.h>

#include "nexigen/tools/probe/nvme_metric.hpp"

namespace nexigen::tools::probe {

namespace {

using protocol::ProbeDegradationReason;

constexpr std::uint8_t kNvmeOpcIdentify = 0x06;
constexpr std::uint8_t kNvmeOpcGetLogPage = 0x02;
constexpr std::uint8_t kNvmeLidSmart = 0x02;

bool allowed_admin_opcode(std::uint8_t opcode) noexcept {
    return opcode == kNvmeOpcIdentify || opcode == kNvmeOpcGetLogPage;
}

void build_identify_cmd(struct nvme_passthru_cmd& cmd, void* buffer) noexcept {
    std::memset(&cmd, 0, sizeof(cmd));
    cmd.opcode = kNvmeOpcIdentify;
    cmd.nsid = 0xFFFFFFFFU;
    cmd.addr = reinterpret_cast<__u64>(buffer);
    cmd.data_len = static_cast<__u32>(probe_nvme_io_buffer_size);
    cmd.timeout_ms = 100;
    cmd.cdw10 = 0x01U;
}

void build_smart_cmd(struct nvme_passthru_cmd& cmd, void* buffer) noexcept {
    std::memset(&cmd, 0, sizeof(cmd));
    cmd.opcode = kNvmeOpcGetLogPage;
    cmd.nsid = 0xFFFFFFFFU;
    cmd.addr = reinterpret_cast<__u64>(buffer);
    cmd.data_len = 512U;
    cmd.timeout_ms = 100;
    cmd.cdw10 = static_cast<std::uint32_t>(kNvmeLidSmart) | (127U << 16U);
}

std::uint16_t read_le16(const std::uint8_t* data) noexcept {
    return static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8U);
}

std::uint64_t read_le64(const std::uint8_t* data) noexcept {
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        value |= static_cast<std::uint64_t>(data[i]) << (8U * static_cast<unsigned>(i));
    }
    return value;
}

void set_labels(protocol::ProbeSeriesLabels& labels, NvmeMetric metric,
                const ProbeNvmeDevice& device) noexcept {
    labels.source = protocol::ProbeSourceKind::Nvme;
    probe_set_label(labels.entity, device.sysname);
    probe_set_label(labels.device, device.sysname);
    probe_set_label(labels.metric, metric_name(metric));
    probe_set_label(labels.unit, metric_unit(metric));
}

void emit_value(ProbeNvmeDevice& device, NvmeMetric metric, double value, std::int64_t t_mono_ns,
                std::uint64_t t_utc_ns, bool utc_valid, std::uint64_t& sequence,
                ProbeSampleEmitter emit, void* emit_context) {
    const std::size_t index = static_cast<std::size_t>(metric);
    std::uint8_t flags = 0;
    const bool cumulative =
        metric == NvmeMetric::DataUnitsRead || metric == NvmeMetric::DataUnitsWritten ||
        metric == NvmeMetric::HostReadCommands || metric == NvmeMetric::HostWriteCommands ||
        metric == NvmeMetric::MediaErrors;
    if (cumulative && value >= 0.0) {
        const std::uint8_t bit = static_cast<std::uint8_t>(1U << index);
        const auto raw = static_cast<std::uint64_t>(value);
        if ((device.has_previous_mask & bit) != 0 && raw < device.previous[index]) {
            flags |= probe_sample_flag_gap | probe_sample_flag_counter_reset;
        }
        device.previous[index] = raw;
        device.has_previous_mask |= bit;
    }
    protocol::ProbeSeriesLabels labels{};
    set_labels(labels, metric, device);
    ProbeSampleEvent event = probe_make_sample(labels, t_mono_ns, t_utc_ns, utc_valid, value, flags,
                                               static_cast<std::uint8_t>(metric));
    event.sequence = sequence++;
    emit(emit_context, event);
}

void emit_gap(ProbeNvmeDevice& device, NvmeMetric metric, std::int64_t t_mono_ns,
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

bool parse_double(std::string_view text, double& out) noexcept {
    if (text.empty()) return false;
    const char* begin = text.data();
    const char* end = text.data() + text.size();
    while (begin != end && (*begin == ' ' || *begin == '\n' || *begin == '\r'))
        ++begin;
    const auto parsed = std::from_chars(begin, end, out);
    return parsed.ec == std::errc{} && parsed.ptr != begin;
}

void emit_all_gaps(ProbeNvmeDevice& device, bool skip_temperature, std::int64_t t_mono_ns,
                   std::uint64_t t_utc_ns, bool utc_valid, std::uint64_t& sequence,
                   ProbeSampleEmitter emit, void* emit_context) {
    for (std::size_t m = 0; m < 8U; ++m) {
        const auto metric = static_cast<NvmeMetric>(m);
        if (metric == NvmeMetric::TemperatureCelsius && skip_temperature) continue;
        emit_gap(device, metric, t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
    }
}

void emit_sysfs_temperature(ProbePlatform& platform, ProbeNvmeDevice& device,
                            std::int64_t t_mono_ns, std::uint64_t t_utc_ns, bool utc_valid,
                            std::uint64_t& sequence, ProbeSampleEmitter emit, void* emit_context) {
    if (!device.has_sysfs_temp) return;
    std::array<char, 64> buffer{};
    const auto read = platform.read_small_file(device.temp_path, buffer);
    double value = 0.0;
    if (read && *read > 0 && parse_double(std::string_view(buffer.data(), *read), value)) {
        emit_value(device, NvmeMetric::TemperatureCelsius, value, t_mono_ns, t_utc_ns, utc_valid,
                   sequence, emit, emit_context);
    } else {
        emit_gap(device, NvmeMetric::TemperatureCelsius, t_mono_ns, t_utc_ns, utc_valid, sequence,
                 emit, emit_context);
    }
}

void emit_smart_metrics(ProbeNvmeCollector& collector, ProbePlatform& platform,
                        ProbeNvmeDevice& device, std::int64_t t_mono_ns, std::uint64_t t_utc_ns,
                        bool utc_valid, std::uint64_t& sequence, ProbeSampleEmitter emit,
                        void* emit_context) {
    struct nvme_passthru_cmd cmd{};
    build_smart_cmd(cmd, collector.io_buffer);
    if (!allowed_admin_opcode(cmd.opcode)) return;
    std::memset(collector.io_buffer, 0, sizeof(collector.io_buffer));
    const auto result = platform.ioctl_read(device.fd, NVME_IOCTL_ADMIN_CMD, &cmd);
    if (!result) {
        device.admin_ok = false;
        if (collector.reason == ProbeDegradationReason::None) {
            collector.reason =
                static_cast<ProbeDegradationReason>(probe_reason_from_error(result.error()));
        }
        collector.state = protocol::ProbeSourceState::Degraded;
        if (result.error() == core::ErrorCode::NotFound) {
            if (device.fd >= 0) {
                platform.close_fd(device.fd);
                device.fd = -1;
            }
            device.alive = false;
        }
        emit_sysfs_temperature(platform, device, t_mono_ns, t_utc_ns, utc_valid, sequence, emit,
                               emit_context);
        const bool skip_temp = device.has_sysfs_temp;
        for (std::size_t m = 0; m < 8U; ++m) {
            const auto metric = static_cast<NvmeMetric>(m);
            if (metric == NvmeMetric::TemperatureCelsius && skip_temp) continue;
            emit_gap(device, metric, t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
        }
        return;
    }
    const std::uint8_t* log = collector.io_buffer;
    const std::uint16_t kelvin = read_le16(log + 1);
    const double temperature = kelvin > 273U ? static_cast<double>(kelvin) - 273.0 : 0.0;
    emit_value(device, NvmeMetric::CriticalWarning, static_cast<double>(log[0]), t_mono_ns,
               t_utc_ns, utc_valid, sequence, emit, emit_context);
    emit_value(device, NvmeMetric::TemperatureCelsius, temperature, t_mono_ns, t_utc_ns, utc_valid,
               sequence, emit, emit_context);
    emit_value(device, NvmeMetric::PercentageUsed, static_cast<double>(log[5]), t_mono_ns, t_utc_ns,
               utc_valid, sequence, emit, emit_context);
    emit_value(device, NvmeMetric::DataUnitsRead, static_cast<double>(read_le64(log + 32)),
               t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
    emit_value(device, NvmeMetric::DataUnitsWritten, static_cast<double>(read_le64(log + 48)),
               t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
    emit_value(device, NvmeMetric::HostReadCommands, static_cast<double>(read_le64(log + 64)),
               t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
    emit_value(device, NvmeMetric::HostWriteCommands, static_cast<double>(read_le64(log + 80)),
               t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
    emit_value(device, NvmeMetric::MediaErrors, static_cast<double>(read_le64(log + 160)),
               t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
}

std::string resolve_pci_to_nvme(ProbePlatform& platform, const std::string& address) {
    const auto entries = platform.list_dir("/sys/class/nvme", 64);
    if (!entries) return {};
    for (const auto& entry : *entries) {
        const auto link = platform.read_link("/sys/class/nvme/" + entry + "/device");
        if (link && link->ends_with(address)) {
            return entry;
        }
    }
    return {};
}

} // namespace

void try_open_nvme_device(ProbeNvmeCollector& collector, ProbePlatform& platform,
                          const ProbeResolvedSelectors& selectors, bool& any_admin_failed) {
    for (const auto& selector : selectors.devices) {
        if (collector.device_count >= probe_nvme_max_devices) return;
        if (!selector.selector.starts_with("nvme:") && !selector.selector.starts_with("pci:")) {
            continue;
        }
        const std::string sysname = selector.selector.starts_with("nvme:")
                                        ? selector.sysname
                                        : resolve_pci_to_nvme(platform, selector.pci_address);
        if (sysname.empty()) continue;
        auto& device = collector.devices[collector.device_count];
        probe_set_label(device.sysname, sysname);
        const std::string dev_path = "/dev/" + sysname;
        probe_set_label(device.device_path, dev_path);
        const std::string temp_path = "/sys/class/nvme/" + sysname + "/temperature";
        if (platform.lstat_path(temp_path)) {
            device.has_sysfs_temp = true;
            probe_set_label(device.temp_path, temp_path);
        }
        const bool has_sysfs_device = platform.lstat_path("/sys/class/nvme/" + sysname).has_value();
        const auto fd = platform.open_readonly(dev_path, false);
        if (!fd) {
            if (collector.reason == ProbeDegradationReason::None) {
                collector.reason =
                    static_cast<ProbeDegradationReason>(probe_reason_from_error(fd.error()));
            }
            ++collector.device_count;
            if (has_sysfs_device || device.has_sysfs_temp) {
                device.fd = -1;
                device.alive = true;
                device.admin_ok = false;
                any_admin_failed = true;
            } else {
                device.alive = false;
            }
            continue;
        }
        device.fd = *fd;
        device.alive = true;
        struct nvme_passthru_cmd identify{};
        build_identify_cmd(identify, collector.io_buffer);
        const auto identified = platform.ioctl_read(device.fd, NVME_IOCTL_ADMIN_CMD, &identify);
        if (identified) {
            device.admin_ok = true;
        } else {
            device.admin_ok = false;
            any_admin_failed = true;
            if (collector.reason == ProbeDegradationReason::None) {
                collector.reason = static_cast<ProbeDegradationReason>(
                    probe_reason_from_error(identified.error()));
            }
        }
        ++collector.device_count;
    }
}

void finalize_nvme_state(ProbeNvmeCollector& collector, bool any_admin_failed) {
    std::size_t alive = 0;
    for (std::size_t i = 0; i < collector.device_count; ++i) {
        if (collector.devices[i].alive) ++alive;
    }
    if (collector.device_count == 0 || alive == 0) {
        collector.state = protocol::ProbeSourceState::Unavailable;
        if (collector.reason == ProbeDegradationReason::None) {
            collector.reason = ProbeDegradationReason::HardwareMissing;
        }
        return;
    }
    if (any_admin_failed) {
        collector.state = protocol::ProbeSourceState::Degraded;
        return;
    }
    collector.state = protocol::ProbeSourceState::Available;
    collector.reason = ProbeDegradationReason::None;
}

core::Status nvme_collector_initialize(ProbeNvmeCollector& collector, ProbePlatform& platform,
                                       const ProbeConfig& config,
                                       const ProbeResolvedSelectors& selectors) {
    collector = ProbeNvmeCollector{};
    if (!config.sources[3].enabled) {
        collector.state = protocol::ProbeSourceState::Disabled;
        collector.reason = ProbeDegradationReason::DisabledByConfig;
        return {};
    }
    collector.reason = ProbeDegradationReason::None;
    bool any_admin_failed = false;
    try_open_nvme_device(collector, platform, selectors, any_admin_failed);
    finalize_nvme_state(collector, any_admin_failed);
    return {};
}

bool try_reopen_nvme_device(ProbeNvmeCollector& collector, ProbePlatform& platform,
                            ProbeNvmeDevice& device) {
    const auto fd = platform.open_readonly(device.device_path, false);
    if (!fd) return false;
    device.fd = *fd;
    device.alive = true;
    device.admin_ok = false;
    struct nvme_passthru_cmd identify{};
    build_identify_cmd(identify, collector.io_buffer);
    if (platform.ioctl_read(device.fd, NVME_IOCTL_ADMIN_CMD, &identify)) {
        device.admin_ok = true;
    }
    return true;
}

void update_nvme_sample_state(ProbeNvmeCollector& collector) noexcept {
    std::size_t alive = 0;
    bool admin_failed = false;
    for (std::size_t i = 0; i < collector.device_count; ++i) {
        const auto& device = collector.devices[i];
        if (!device.alive) continue;
        ++alive;
        if (!device.admin_ok) admin_failed = true;
    }
    if (alive == 0) {
        collector.state = protocol::ProbeSourceState::Unavailable;
        if (collector.reason == ProbeDegradationReason::None) {
            collector.reason = ProbeDegradationReason::HardwareMissing;
        }
        return;
    }
    if (alive < collector.device_count || admin_failed) {
        collector.state = protocol::ProbeSourceState::Degraded;
        if (collector.reason == ProbeDegradationReason::None) {
            collector.reason = ProbeDegradationReason::HardwareMissing;
        }
        return;
    }
    collector.state = protocol::ProbeSourceState::Available;
    collector.reason = ProbeDegradationReason::None;
}

core::Status nvme_collector_sample(ProbeNvmeCollector& collector, ProbePlatform& platform,
                                   std::int64_t t_mono_ns, std::uint64_t t_utc_ns, bool utc_valid,
                                   std::uint64_t& sequence, ProbeSampleEmitter emit,
                                   void* emit_context) noexcept {
    if (collector.state == protocol::ProbeSourceState::Disabled) {
        return {};
    }
    for (std::size_t i = 0; i < collector.device_count; ++i) {
        auto& device = collector.devices[i];
        if (!device.alive) {
            static_cast<void>(try_reopen_nvme_device(collector, platform, device));
        }
        if (!device.alive) {
            emit_all_gaps(device, false, t_mono_ns, t_utc_ns, utc_valid, sequence, emit,
                          emit_context);
            continue;
        }
        if (!device.admin_ok) {
            emit_sysfs_temperature(platform, device, t_mono_ns, t_utc_ns, utc_valid, sequence, emit,
                                   emit_context);
            const bool skip_temp = device.has_sysfs_temp;
            for (std::size_t m = 0; m < 8U; ++m) {
                const auto metric = static_cast<NvmeMetric>(m);
                if (metric == NvmeMetric::TemperatureCelsius && skip_temp) continue;
                emit_gap(device, metric, t_mono_ns, t_utc_ns, utc_valid, sequence, emit,
                         emit_context);
            }
            continue;
        }
        emit_smart_metrics(collector, platform, device, t_mono_ns, t_utc_ns, utc_valid, sequence,
                           emit, emit_context);
    }
    update_nvme_sample_state(collector);
    return {};
}

void nvme_collector_shutdown(ProbeNvmeCollector& collector, ProbePlatform& platform) noexcept {
    for (std::size_t i = 0; i < collector.device_count; ++i) {
        if (collector.devices[i].fd >= 0) {
            platform.close_fd(collector.devices[i].fd);
            collector.devices[i].fd = -1;
        }
    }
}

} // namespace nexigen::tools::probe
