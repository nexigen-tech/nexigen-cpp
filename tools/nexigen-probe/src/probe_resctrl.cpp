// nexigen::tools::probe — read-only resctrl monitoring collector.
#include "nexigen/tools/probe/probe_resctrl.hpp"

#include <cstdio>

#include "nexigen/tools/probe/resctrl_metric.hpp"

namespace nexigen::tools::probe {

namespace {

using protocol::ProbeDegradationReason;

bool parse_u64(std::string_view text, std::uint64_t& out) noexcept {
    if (text.empty()) return false;
    std::uint64_t value = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        const auto digit = static_cast<std::uint64_t>(c - '0');
        if (value > (UINT64_MAX - digit) / 10ULL) return false;
        value = value * 10ULL + digit;
    }
    out = value;
    return true;
}

void set_metric_labels(protocol::ProbeSeriesLabels& labels, ResctrlMetric metric,
                       const char* domain) noexcept {
    labels.source = protocol::ProbeSourceKind::Resctrl;
    probe_set_label(labels.metric, metric_name(metric));
    probe_set_label(labels.unit, metric_unit(metric));
    probe_set_label(labels.entity, domain);
    probe_set_label(labels.device, domain);
}

bool emit_metric(ProbeResctrlCollector& collector, ProbePlatform& platform, const char* path,
                 ResctrlMetric metric, ProbeResctrlDomain& domain, std::int64_t t_mono_ns,
                 std::uint64_t t_utc_ns, bool utc_valid, std::uint64_t& sequence,
                 ProbeSampleEmitter emit, void* emit_context) {
    std::array<char, 128> buffer{};
    const auto read = platform.read_small_file(path, buffer);
    protocol::ProbeSeriesLabels labels{};
    set_metric_labels(labels, metric, domain.name);
    if (!read) {
        if (collector.reason == ProbeDegradationReason::None) {
            collector.reason =
                static_cast<ProbeDegradationReason>(probe_reason_from_error(read.error()));
        }
        collector.state = protocol::ProbeSourceState::Degraded;
        ProbeSampleEvent event =
            probe_make_sample(labels, t_mono_ns, t_utc_ns, utc_valid, 0.0, probe_sample_flag_gap,
                              static_cast<std::uint8_t>(metric));
        event.sequence = sequence++;
        emit(emit_context, event);
        return false;
    }
    std::string_view text(buffer.data(), *read);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
        text.remove_suffix(1);
    }
    std::uint64_t value = 0;
    if (!parse_u64(text, value)) {
        collector.state = protocol::ProbeSourceState::Degraded;
        if (collector.reason == ProbeDegradationReason::None) {
            collector.reason = ProbeDegradationReason::InternalError;
        }
        ProbeSampleEvent event =
            probe_make_sample(labels, t_mono_ns, t_utc_ns, utc_valid, 0.0, probe_sample_flag_gap,
                              static_cast<std::uint8_t>(metric));
        event.sequence = sequence++;
        emit(emit_context, event);
        return false;
    }
    const std::size_t index = static_cast<std::size_t>(metric);
    std::uint8_t flags = 0;
    if (metric != ResctrlMetric::LlcOccupancyBytes) {
        const std::uint8_t bit = static_cast<std::uint8_t>(1U << index);
        if ((domain.has_previous_mask & bit) != 0 && value < domain.previous[index]) {
            flags |= probe_sample_flag_gap | probe_sample_flag_counter_reset;
        }
        domain.previous[index] = value;
        domain.has_previous_mask |= bit;
    }
    ProbeSampleEvent event =
        probe_make_sample(labels, t_mono_ns, t_utc_ns, utc_valid, static_cast<double>(value), flags,
                          static_cast<std::uint8_t>(metric));
    event.sequence = sequence++;
    emit(emit_context, event);
    return true;
}

void discover_domains(ProbeResctrlCollector& collector, ProbePlatform& platform) {
    const auto entries = platform.list_dir("/sys/fs/resctrl/mon_data", probe_resctrl_max_domains);
    if (!entries) {
        if (collector.reason == ProbeDegradationReason::None) {
            collector.reason =
                static_cast<ProbeDegradationReason>(probe_reason_from_error(entries.error()));
        }
        collector.state = protocol::ProbeSourceState::Degraded;
        return;
    }
    for (const auto& name : *entries) {
        if (collector.domain_count >= probe_resctrl_max_domains) break;
        if (!name.starts_with("mon_")) continue;
        auto& domain = collector.domains[collector.domain_count];
        char local_name[64]{};
        probe_set_label(local_name, name);
        probe_set_label(domain.name, name);
        static_cast<void>(std::snprintf(domain.occ_path, sizeof(domain.occ_path),
                                        "/sys/fs/resctrl/mon_data/%s/llc_occupancy", local_name));
        static_cast<void>(std::snprintf(domain.total_path, sizeof(domain.total_path),
                                        "/sys/fs/resctrl/mon_data/%s/mbm_total_bytes", local_name));
        static_cast<void>(std::snprintf(domain.local_path, sizeof(domain.local_path),
                                        "/sys/fs/resctrl/mon_data/%s/mbm_local_bytes", local_name));
        ++collector.domain_count;
    }
}

} // namespace

core::Status resctrl_collector_initialize(ProbeResctrlCollector& collector, ProbePlatform& platform,
                                          const ProbeConfig& config) {
    collector = ProbeResctrlCollector{};
    if (!config.sources[1].enabled) {
        collector.state = protocol::ProbeSourceState::Disabled;
        collector.reason = ProbeDegradationReason::DisabledByConfig;
        return {};
    }
    collector.reason = ProbeDegradationReason::None;
    const auto features = platform.read_file("/sys/fs/resctrl/info/L3_MON/mon_features", 4096);
    if (!features) {
        collector.reason =
            static_cast<ProbeDegradationReason>(probe_reason_from_error(features.error()));
        collector.state = protocol::ProbeSourceState::Unavailable;
        collector.diagnostic = "resctrl_mount_or_feature_unavailable";
        return {};
    }
    collector.feature_occupancy = features->find("llc_occupancy") != std::string::npos;
    collector.feature_mbm_total = features->find("mbm_total") != std::string::npos;
    collector.feature_mbm_local = features->find("mbm_local") != std::string::npos;
    if (!collector.feature_occupancy && !collector.feature_mbm_total &&
        !collector.feature_mbm_local) {
        collector.reason = ProbeDegradationReason::KernelUnsupported;
        collector.state = protocol::ProbeSourceState::Unavailable;
        collector.diagnostic = "resctrl_no_l3_monitoring_features";
        return {};
    }
    discover_domains(collector, platform);
    if (collector.domain_count == 0) {
        if (collector.reason == ProbeDegradationReason::None) {
            collector.reason = ProbeDegradationReason::HardwareMissing;
        }
        collector.state = protocol::ProbeSourceState::Unavailable;
        collector.diagnostic = "resctrl_no_monitoring_domains";
        return {};
    }
    const bool all =
        collector.feature_occupancy && collector.feature_mbm_total && collector.feature_mbm_local;
    collector.state =
        all ? protocol::ProbeSourceState::Available : protocol::ProbeSourceState::Degraded;
    if (!all && collector.reason == ProbeDegradationReason::None) {
        collector.reason = ProbeDegradationReason::KernelUnsupported;
    }
    return {};
}

core::Status resctrl_collector_sample(ProbeResctrlCollector& collector, ProbePlatform& platform,
                                      std::int64_t t_mono_ns, std::uint64_t t_utc_ns,
                                      bool utc_valid, std::uint64_t& sequence,
                                      ProbeSampleEmitter emit, void* emit_context) noexcept {
    if (collector.state == protocol::ProbeSourceState::Disabled ||
        collector.state == protocol::ProbeSourceState::Unavailable) {
        return {};
    }
    bool all_reads_ok = true;
    for (std::size_t i = 0; i < collector.domain_count; ++i) {
        auto& domain = collector.domains[i];
        if (collector.feature_occupancy) {
            all_reads_ok &=
                emit_metric(collector, platform, domain.occ_path, ResctrlMetric::LlcOccupancyBytes,
                            domain, t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
        }
        if (collector.feature_mbm_total) {
            all_reads_ok &=
                emit_metric(collector, platform, domain.total_path, ResctrlMetric::MbmTotalBytes,
                            domain, t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
        }
        if (collector.feature_mbm_local) {
            all_reads_ok &=
                emit_metric(collector, platform, domain.local_path, ResctrlMetric::MbmLocalBytes,
                            domain, t_mono_ns, t_utc_ns, utc_valid, sequence, emit, emit_context);
        }
    }
    if (all_reads_ok) {
        const bool all_features = collector.feature_occupancy && collector.feature_mbm_total &&
                                  collector.feature_mbm_local;
        collector.state = all_features ? protocol::ProbeSourceState::Available
                                       : protocol::ProbeSourceState::Degraded;
        if (all_features) {
            collector.reason = ProbeDegradationReason::None;
            collector.diagnostic.clear();
        } else if (collector.reason == ProbeDegradationReason::None) {
            collector.reason = ProbeDegradationReason::KernelUnsupported;
        }
    }
    return {};
}

} // namespace nexigen::tools::probe
