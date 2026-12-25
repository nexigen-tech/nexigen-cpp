// nexigen::tools::host — shared host warning evaluator (change host-facts-layer).
#include "nexigen/tools/host/host_facts_warnings.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "host_facts_internal.hpp"

namespace nexigen::tools::host {

namespace {

void append_int(FixedText<192>& text, int value) noexcept {
    char buffer[16];
    const int written = std::snprintf(buffer, sizeof(buffer), "%d", value);
    if (written > 0) {
        text.append(std::string_view(buffer, static_cast<std::size_t>(written)));
    }
}

void emit_warning(HostWarning* out, std::uint16_t& count, std::uint16_t capacity,
                  HostWarningKind kind, std::string_view subject, std::string_view detail, int cpu,
                  double value, double threshold, std::uint64_t now) noexcept {
    HostWarning warning{};
    warning.kind = kind;
    warning.subject.assign(subject);
    warning.detail.assign(detail);
    warning.cpu = cpu;
    warning.value = value;
    warning.threshold = threshold;
    warning.mono_ns = now;
    detail::append_warning(out, count, capacity, warning);
}

double median_of(double* values, std::size_t count) noexcept {
    if (count == 0U) {
        return 0.0;
    }
    std::sort(values, values + count);
    const std::size_t middle = count / 2U;
    if ((count % 2U) == 0U) {
        return (values[middle - 1U] + values[middle]) / 2.0;
    }
    return values[middle];
}

void compute_per_cpu(const HostInterruptRows& rows, double* per_cpu, int& max_cpu) noexcept {
    max_cpu = 0;
    for (std::uint16_t i = 0U; i < rows.count; ++i) {
        const int count = static_cast<int>(rows.rows[i].cpu_count);
        if (count > max_cpu) {
            max_cpu = count;
        }
    }
    for (int cpu = 0; cpu < max_cpu; ++cpu) {
        per_cpu[cpu] = 0.0;
    }
    for (std::uint16_t i = 0U; i < rows.count; ++i) {
        const HostInterruptRow& row = rows.rows[i];
        for (std::uint16_t c = 0U; c < row.cpu_count && c < HostFactCaps::interrupt_cpus; ++c) {
            per_cpu[c] += row.rates[c];
        }
    }
}

void emit_imbalance(HostFactsSnapshot& snapshot, const HostWarningThresholds& thresholds,
                    std::uint64_t now, const char* subject, const double* per_cpu,
                    int max_cpu) noexcept {
    if (max_cpu <= 0) {
        return;
    }
    std::array<double, HostFactCaps::interrupt_cpus> values{};
    int busiest = 0;
    int least = 0;
    double busiest_value = -1.0;
    double least_value = 1e300;
    for (int cpu = 0; cpu < max_cpu; ++cpu) {
        const double value = per_cpu[cpu];
        values[static_cast<std::size_t>(cpu)] = value;
        if (value > busiest_value) {
            busiest_value = value;
            busiest = cpu;
        }
        if (value < least_value) {
            least_value = value;
            least = cpu;
        }
    }
    const double median = median_of(values.data(), static_cast<std::size_t>(max_cpu));
    if (busiest_value > thresholds.imbalance_factor * median &&
        busiest_value > thresholds.imbalance_min_rate) {
        FixedText<192> detail{};
        detail.assign("busiest cpu ");
        append_int(detail, busiest);
        detail.append(" least cpu ");
        append_int(detail, least);
        emit_warning(snapshot.warnings.data(), snapshot.warning_count,
                     static_cast<std::uint16_t>(snapshot.warnings.size()),
                     HostWarningKind::IrqImbalance, subject, detail.view(), busiest, busiest_value,
                     thresholds.imbalance_factor * median, now);
    }
}

bool is_space_char(char character) noexcept {
    return std::isspace(static_cast<unsigned char>(character)) != 0;
}

bool next_word(std::string_view& rest, std::string_view& token) noexcept {
    while (!rest.empty() && is_space_char(rest.front())) {
        rest.remove_prefix(1U);
    }
    if (rest.empty()) {
        return false;
    }
    std::size_t length = 0U;
    while (length < rest.size() && !is_space_char(rest[length])) {
        ++length;
    }
    token = rest.substr(0U, length);
    rest.remove_prefix(length);
    return true;
}

long long aer_counter_total(std::string_view content) noexcept {
    long long total = 0;
    std::size_t position = 0U;
    while (position < content.size()) {
        std::size_t end = content.find('\n', position);
        if (end == std::string_view::npos) {
            end = content.size();
        }
        std::string_view line = content.substr(position, end - position);
        position = end < content.size() ? end + 1U : content.size();
        std::string_view rest = line;
        std::string_view name{};
        std::string_view count_token{};
        if (!next_word(rest, name) || !next_word(rest, count_token)) {
            continue;
        }
        total += std::strtoll(count_token.data(), nullptr, 10);
    }
    return total;
}

} // namespace

void evaluate_interrupt_warnings(HostFactsSnapshot& snapshot,
                                 const HostWarningThresholds& thresholds,
                                 std::uint64_t now_mono_ns) noexcept {
    std::array<double, HostFactCaps::interrupt_cpus> per_cpu{};
    int max_cpu = 0;
    compute_per_cpu(snapshot.interrupts.interrupts, per_cpu.data(), max_cpu);
    double total_rate = 0.0;
    for (int cpu = 0; cpu < max_cpu; ++cpu) {
        total_rate += per_cpu[static_cast<std::size_t>(cpu)];
        if (per_cpu[static_cast<std::size_t>(cpu)] > thresholds.irq_per_cpu_rate) {
            emit_warning(
                snapshot.warnings.data(), snapshot.warning_count,
                static_cast<std::uint16_t>(snapshot.warnings.size()), HostWarningKind::IrqRate,
                "interrupts", "per-cpu interrupt rate above threshold", cpu,
                per_cpu[static_cast<std::size_t>(cpu)], thresholds.irq_per_cpu_rate, now_mono_ns);
        }
    }
    if (total_rate > thresholds.irq_total_rate) {
        emit_warning(snapshot.warnings.data(), snapshot.warning_count,
                     static_cast<std::uint16_t>(snapshot.warnings.size()), HostWarningKind::IrqRate,
                     "interrupts", "total interrupt rate above threshold", -1, total_rate,
                     thresholds.irq_total_rate, now_mono_ns);
    }
    emit_imbalance(snapshot, thresholds, now_mono_ns, "interrupts", per_cpu.data(), max_cpu);

    const HostInterruptRows& soft = snapshot.interrupts.softirqs;
    for (std::uint16_t r = 0U; r < soft.count; ++r) {
        const HostInterruptRow& row = soft.rows[r];
        for (std::uint16_t c = 0U; c < row.cpu_count && c < HostFactCaps::interrupt_cpus; ++c) {
            if (row.rates[c] > thresholds.softirq_per_cpu_rate) {
                emit_warning(snapshot.warnings.data(), snapshot.warning_count,
                             static_cast<std::uint16_t>(snapshot.warnings.size()),
                             HostWarningKind::SoftirqRate, "softirqs",
                             "per-cpu softirq rate above threshold", static_cast<int>(c),
                             row.rates[c], thresholds.softirq_per_cpu_rate, now_mono_ns);
            }
        }
    }
    compute_per_cpu(soft, per_cpu.data(), max_cpu);
    emit_imbalance(snapshot, thresholds, now_mono_ns, "softirqs", per_cpu.data(), max_cpu);
}

void evaluate_rt_overlap_warnings(HostFactsSnapshot& snapshot, const int* rt_cpus,
                                  std::size_t rt_cpu_count, std::uint64_t now_mono_ns) noexcept {
    for (std::uint16_t i = 0U; i < snapshot.interrupts.affinity_count; ++i) {
        const HostIrqAffinityEntry& entry = snapshot.interrupts.affinity[i];
        for (const char* attr : {"smp_affinity_list", "effective_affinity_list"}) {
            const FixedText<128>* value = entry.attrs.find(attr);
            if (value == nullptr) {
                continue;
            }
            std::array<int, HostFactCaps::rt_cpus> cpus{};
            const std::uint16_t cpu_count =
                detail::parse_cpu_list(value->view(), cpus.data(), cpus.size());
            std::array<int, HostFactCaps::rt_cpus> overlap{};
            std::uint16_t overlap_count = 0U;
            for (std::uint16_t c = 0U; c < cpu_count; ++c) {
                for (std::size_t r = 0U; r < rt_cpu_count; ++r) {
                    if (rt_cpus[r] == cpus[c]) {
                        overlap[overlap_count++] = cpus[c];
                        break;
                    }
                }
            }
            if (overlap_count == 0U) {
                continue;
            }
            FixedText<160> subject{};
            subject.assign("irq:");
            subject.append(entry.irq.view());
            FixedText<192> detail{};
            detail.assign(attr);
            detail.append(" overlaps RT CPUs ");
            for (std::uint16_t o = 0U; o < overlap_count; ++o) {
                if (o != 0U) {
                    detail.append(",");
                }
                append_int(detail, overlap[o]);
            }
            emit_warning(snapshot.warnings.data(), snapshot.warning_count,
                         static_cast<std::uint16_t>(snapshot.warnings.size()),
                         HostWarningKind::RtCoreOverlap, subject.view(), detail.view(), overlap[0],
                         0.0, 0.0, now_mono_ns);
            break;
        }
    }
}

namespace {

void emit_thermal_warnings(const HostSensorSection& sensors, HostWarning* out, std::uint16_t& count,
                           std::uint16_t capacity, std::uint64_t now) noexcept {
    for (std::uint16_t i = 0U; i < sensors.thermal_count; ++i) {
        const HostThermalZoneEntry& zone = sensors.thermal[i];
        if (!zone.has_temp_attr || !zone.has_trip_temp_attr) {
            continue;
        }
        const FixedText<128>* temp = zone.attrs.find("temp");
        const FixedText<128>* trip = zone.attrs.find("trip_point_0_temp");
        if (temp == nullptr || trip == nullptr) {
            continue;
        }
        const double value = static_cast<double>(detail::parse_atoll(temp->view()));
        const double limit = static_cast<double>(detail::parse_atoll(trip->view()));
        if (value >= limit) {
            emit_warning(out, count, capacity, HostWarningKind::SensorThreshold, zone.name.view(),
                         "thermal zone at/above trip point", -1, value, limit, now);
        }
    }
}

double hwmon_limit_for(const HostHwmonEntry& hw, std::string_view prefix) noexcept {
    for (const char* suffix : {"_max", "_crit"}) {
        FixedText<48> limit_key{};
        limit_key.assign(prefix);
        limit_key.append(suffix);
        const FixedText<128>* found = hw.attrs.find(limit_key.view());
        if (found != nullptr) {
            return detail::parse_atof(found->view());
        }
    }
    return 0.0;
}

bool is_temp_input_attr(std::string_view key) noexcept {
    return key.starts_with("temp") && key.size() > 6U && key.ends_with("_input");
}

void emit_hwmon_warnings(const HostSensorSection& sensors, HostWarning* out, std::uint16_t& count,
                         std::uint16_t capacity, std::uint64_t now) noexcept {
    for (std::uint16_t i = 0U; i < sensors.hwmon_count; ++i) {
        const HostHwmonEntry& hw = sensors.hwmon[i];
        for (std::uint16_t a = 0U; a < hw.attrs.count; ++a) {
            const HostKeyValueEntry<48, 128>& attr = hw.attrs.entries[a];
            const std::string_view key = attr.key.view();
            if (!is_temp_input_attr(key)) {
                continue;
            }
            const std::string_view prefix = key.substr(0U, key.size() - 6U);
            const double value = detail::parse_atof(attr.value.view());
            const double limit = hwmon_limit_for(hw, prefix);
            if (limit > 0.0 && value >= limit) {
                FixedText<160> subject{};
                subject.assign(hw.name.view());
                subject.append(":");
                subject.append(prefix);
                emit_warning(out, count, capacity, HostWarningKind::SensorThreshold, subject.view(),
                             "hwmon temperature above limit", -1, value, limit, now);
            }
        }
    }
}

void emit_edac_warnings(const HostSensorSection& sensors, HostWarning* out, std::uint16_t& count,
                        std::uint16_t capacity, std::uint64_t now) noexcept {
    static constexpr const char* kEdacAttrs[] = {"ce_count", "ue_count", "ce_noinfo_count",
                                                 "ue_noinfo_count"};
    for (std::uint16_t i = 0U; i < sensors.edac_count; ++i) {
        const HostEdacEntry& mc = sensors.edac[i];
        for (std::size_t a = 0U; a < 4U; ++a) {
            if (!mc.has[a] || mc.values[a] <= 0) {
                continue;
            }
            FixedText<160> subject{};
            subject.assign(mc.name.view());
            subject.append(":");
            subject.append(kEdacAttrs[a]);
            emit_warning(out, count, capacity, HostWarningKind::SensorThreshold, subject.view(),
                         "non-zero EDAC error counter", -1, static_cast<double>(mc.values[a]), 0.0,
                         now);
        }
    }
}

void emit_aer_warnings(const HostSensorSection& sensors, HostWarning* out, std::uint16_t& count,
                       std::uint16_t capacity, std::uint64_t now) noexcept {
    for (std::uint16_t i = 0U; i < sensors.aer_count; ++i) {
        const HostAerEntry& device = sensors.aer[i];
        for (std::uint16_t a = 0U; a < device.attrs.count; ++a) {
            const HostKeyValueEntry<48, 512>& attr = device.attrs.entries[a];
            const long long total = aer_counter_total(attr.value.view());
            if (total <= 0) {
                continue;
            }
            FixedText<160> subject{};
            subject.assign(device.device.view());
            subject.append(":");
            subject.append(attr.key.view());
            emit_warning(out, count, capacity, HostWarningKind::SensorThreshold, subject.view(),
                         "non-zero PCIe AER error counter", -1, static_cast<double>(total), 0.0,
                         now);
        }
    }
}

} // namespace

void evaluate_sensor_warnings(HostFactsSnapshot& snapshot, HostWarning* out,
                              std::uint16_t& out_count, std::uint16_t capacity,
                              std::uint64_t now_mono_ns) noexcept {
    emit_thermal_warnings(snapshot.sensors, out, out_count, capacity, now_mono_ns);
    emit_hwmon_warnings(snapshot.sensors, out, out_count, capacity, now_mono_ns);
    emit_edac_warnings(snapshot.sensors, out, out_count, capacity, now_mono_ns);
    emit_aer_warnings(snapshot.sensors, out, out_count, capacity, now_mono_ns);
}

} // namespace nexigen::tools::host
