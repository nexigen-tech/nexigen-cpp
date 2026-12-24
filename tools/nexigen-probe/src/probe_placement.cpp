// nexigen::tools::probe — per-role thread placement resolution and application.
#include "nexigen/tools/probe/probe_placement.hpp"

#include <array>

namespace nexigen::tools::probe {

namespace {

const ProbeThreadPlacement& empty_placement() noexcept {
    static const ProbeThreadPlacement empty{};
    return empty;
}

const ProbeThreadPlacement& source_placement(const ProbeSourcePlacements& sources,
                                             ProbeThreadRole role) noexcept {
    switch (role) {
        case ProbeThreadRole::SourcePmu:     return sources.pmu;
        case ProbeThreadRole::SourceResctrl: return sources.resctrl;
        case ProbeThreadRole::SourceEbpf:    return sources.ebpf;
        case ProbeThreadRole::SourceNvme:    return sources.nvme;
        case ProbeThreadRole::SourceGpu:     return sources.gpu;
        default:                             return empty_placement();
    }
}

const ProbeThreadPlacement& role_placement(const ProbePlacementConfig& config,
                                           ProbeThreadRole role) noexcept {
    switch (role) {
        case ProbeThreadRole::Main:          return config.main_placement;
        case ProbeThreadRole::Dispatcher:    return config.dispatcher;
        case ProbeThreadRole::Endpoint:      return config.endpoint;
        case ProbeThreadRole::OfflineWriter: return config.offline_writer;
        default:                             return source_placement(config.sources, role);
    }
}

} // namespace

std::string_view probe_role_name(ProbeThreadRole role) noexcept {
    switch (role) {
        case ProbeThreadRole::Main:          return "main";
        case ProbeThreadRole::Dispatcher:    return "dispatcher";
        case ProbeThreadRole::Endpoint:      return "endpoint";
        case ProbeThreadRole::OfflineWriter: return "offline_writer";
        case ProbeThreadRole::SourcePmu:     return "pmu";
        case ProbeThreadRole::SourceResctrl: return "resctrl";
        case ProbeThreadRole::SourceEbpf:    return "ebpf";
        case ProbeThreadRole::SourceNvme:    return "nvme";
        case ProbeThreadRole::SourceGpu:     return "gpu";
    }
    return "unknown";
}

const ProbeThreadPlacement& resolve_thread_placement(const ProbePlacementConfig& config,
                                                     ProbeThreadRole role) noexcept {
    const ProbeThreadPlacement& own = role_placement(config, role);
    if (!own.cpus.empty()) {
        return own;
    }
    if (!config.default_placement.cpus.empty()) {
        return config.default_placement;
    }
    if (own.apply_mode != runtime::ThreadApplyMode::BestEffort) {
        return own;
    }
    return config.default_placement;
}

runtime::ThreadSpec build_role_thread_spec(const ProbePlacementConfig& config, ProbeThreadRole role,
                                           std::string_view name) noexcept {
    runtime::ThreadSpec spec{};
    const ProbeThreadPlacement& placement = resolve_thread_placement(config, role);
    spec.set_cpus(placement.cpus);
    static_cast<void>(spec.set_name(name));
    static_cast<void>(spec.set_scheduler(runtime::SchedulingPolicy::Other, 0));
    spec.set_apply_mode(placement.apply_mode);
    return spec;
}

core::Status apply_role_placement(ProbePlatform& platform, const ProbePlacementConfig& config,
                                  ProbeThreadRole role, std::string_view name,
                                  protocol::ProbePlacementStatus& status) {
    const runtime::ThreadSpec spec = build_role_thread_spec(config, role, name);
    runtime::ThreadApplyReport report{};
    const core::Status applied = platform.apply_self(spec, report);
    if (applied) {
        status.applied_roles_mask |= probe_role_bit(role);
        return {};
    }
    status.failed_roles_mask |= probe_role_bit(role);
    if (spec.apply_mode() == runtime::ThreadApplyMode::Required) {
        return applied;
    }
    return {};
}

} // namespace nexigen::tools::probe
