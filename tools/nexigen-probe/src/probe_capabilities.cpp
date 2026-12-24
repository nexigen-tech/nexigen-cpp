// nexigen::tools::probe — least-privilege capability planning and dropping.
#include "nexigen/tools/probe/probe_capabilities.hpp"

#include <format>

#include <nexigen/tools/probe/protocol/probe_source_kind.hpp>

namespace nexigen::tools::probe {

namespace {

using protocol::ProbeSourceKind;

std::uint32_t source_index(ProbeSourceKind kind) noexcept {
    return static_cast<std::uint32_t>(kind);
}

bool source_enabled(const ProbeConfig& config, ProbeSourceKind kind) noexcept {
    return config.sources[source_index(kind)].enabled;
}

std::uint64_t pmu_required_mask(const ProbeConfig& config) noexcept {
    std::uint64_t required = probe_capability_bit(probe_cap_perfmon);
    if (!config.selectors.allowed_processes.empty()) {
        required |= probe_capability_bit(probe_cap_sys_ptrace);
    }
    return required;
}

std::uint64_t bpf_required_mask() noexcept {
    return probe_capability_bit(probe_cap_bpf) | probe_capability_bit(probe_cap_perfmon);
}

bool has_legacy_admin(const ProbeCapabilityAssessment& assessment) noexcept {
    return (assessment.effective_caps & probe_capability_bit(probe_cap_sys_admin)) != 0;
}

void assess_pmu(const ProbeConfig& config, ProbeCapabilityAssessment& out) noexcept {
    if (!source_enabled(config, ProbeSourceKind::Pmu)) {
        return;
    }
    const std::uint64_t mask = pmu_required_mask(config);
    out.required_caps |= mask;
    const std::uint64_t available =
        out.effective_caps |
        (has_legacy_admin(out) ? (mask & ~probe_capability_bit(probe_cap_sys_ptrace)) : 0ULL);
    const std::uint64_t missing = mask & ~available;
    if (missing != 0) {
        out.missing_caps |= missing;
        out.blocked_sources_mask |=
            static_cast<std::uint8_t>(1U << source_index(ProbeSourceKind::Pmu));
        if (!out.diagnostic.empty()) {
            out.diagnostic += "; ";
        }
        out.diagnostic += "source=pmu reason=capability_missing";
        if ((missing & probe_capability_bit(probe_cap_perfmon)) != 0) {
            out.diagnostic += " capability=CAP_PERFMON";
        }
        if ((missing & probe_capability_bit(probe_cap_sys_ptrace)) != 0) {
            out.diagnostic += " capability=CAP_SYS_PTRACE";
        }
    }
}

void assess_ebpf(const ProbeConfig& config, ProbeCapabilityAssessment& out) noexcept {
    if (!source_enabled(config, ProbeSourceKind::Ebpf)) {
        return;
    }
    const std::uint64_t mask = bpf_required_mask();
    out.required_caps |= mask;
    const std::uint64_t missing = mask & ~out.effective_caps;
    if (missing != 0 && !has_legacy_admin(out)) {
        out.missing_caps |= missing;
        out.blocked_sources_mask |=
            static_cast<std::uint8_t>(1U << source_index(ProbeSourceKind::Ebpf));
        if (!out.diagnostic.empty()) {
            out.diagnostic += "; ";
        }
        out.diagnostic += "source=ebpf reason=capability_missing capability=CAP_BPF,CAP_PERFMON";
    }
}

void assess_nvme(const ProbeConfig& config, ProbeCapabilityAssessment& out) noexcept {
    if (!source_enabled(config, ProbeSourceKind::Nvme)) {
        return;
    }
    const std::uint64_t mask = probe_capability_bit(probe_cap_sys_admin);
    out.required_caps |= mask;
    if ((out.effective_caps & mask) == 0) {
        out.missing_caps |= mask;
        if (!out.diagnostic.empty()) {
            out.diagnostic += "; ";
        }
        out.diagnostic += "source=nvme reason=capability_missing capability=CAP_SYS_ADMIN";
    }
}

core::Status apply_effective_capabilities(ProbePlatform& platform,
                                          const std::array<std::uint64_t, 8>& words,
                                          std::uint64_t effective) {
    if (effective == words[0]) return {};
    std::array<std::uint64_t, 8> temporary = words;
    temporary[0] = effective;
    temporary[2] = 0;
    temporary[3] = 0;
    return platform.write_capabilities(temporary);
}

core::Status drop_nonretained_bounding_capabilities(ProbePlatform& platform,
                                                    std::uint64_t retained) {
    for (std::uint32_t cap = 0; cap < 64U; ++cap) {
        const std::uint64_t bit = probe_capability_bit(cap);
        if ((retained & bit) != 0ULL) continue;
        const auto dropped = platform.drop_bounding_capability(cap);
        if (!dropped) return dropped;
    }
    return {};
}

core::Status apply_final_capabilities(ProbePlatform& platform,
                                      const std::array<std::uint64_t, 8>& words,
                                      std::uint64_t retained) {
    std::array<std::uint64_t, 8> final_words = words;
    final_words[0] = words[0] & retained;
    final_words[1] = words[1] & retained;
    final_words[2] = 0;
    final_words[3] = 0;
    if (const auto written = platform.write_capabilities(final_words); !written) return written;
    return platform.set_no_new_privs();
}

} // namespace

std::string_view probe_capability_name(std::uint32_t capability) noexcept {
    if (capability == probe_cap_sys_ptrace) return "CAP_SYS_PTRACE";
    if (capability == probe_cap_sys_admin) return "CAP_SYS_ADMIN";
    if (capability == probe_cap_perfmon) return "CAP_PERFMON";
    if (capability == probe_cap_bpf) return "CAP_BPF";
    return "CAP_UNKNOWN";
}

std::string ProbeCapabilityAssessment::to_string() const {
    const std::string_view diag = diagnostic.empty() ? "none" : std::string_view(diagnostic);
    return std::format("ProbeCapabilityAssessment(root_euid={}, effective=0x{:x}, required=0x{:x}, "
                       "missing=0x{:x}, blocked_sources=0x{:x}, diagnostic={})",
                       root_euid ? 1 : 0, effective_caps, required_caps, missing_caps,
                       static_cast<unsigned>(blocked_sources_mask), diag);
}

std::string to_string(const ProbeCapabilityAssessment& value) {
    return value.to_string();
}

core::Result<ProbeCapabilityAssessment, core::ErrorCode>
assess_capabilities(ProbePlatform& platform, const ProbeConfig& config) {
    const auto words = platform.read_capabilities();
    if (!words) {
        return std::unexpected(words.error());
    }
    ProbeCapabilityAssessment assessment{};
    assessment.effective_caps = (*words)[0];
    assessment.permitted_caps = (*words)[1];
    assessment.root_euid = platform.geteuid() == 0;
    assess_pmu(config, assessment);
    assess_ebpf(config, assessment);
    assess_nvme(config, assessment);
    assessment.has_all_required = assessment.missing_caps == 0;
    return assessment;
}

bool config_retains_capability_after_init(const ProbeConfig& config) noexcept {
    return source_enabled(config, ProbeSourceKind::Nvme);
}

core::Status drop_capabilities_after_init(ProbePlatform& platform, const ProbeConfig& config,
                                          bool retain_admin) {
    const auto words = platform.read_capabilities();
    if (!words) return std::unexpected(words.error());
    const auto ambient = platform.read_ambient_capabilities();
    if (!ambient) return std::unexpected(ambient.error());
    if (const auto cleared = platform.clear_ambient_capabilities(); !cleared) return cleared;
    const std::uint64_t retained = retain_admin && source_enabled(config, ProbeSourceKind::Nvme)
                                       ? probe_capability_bit(probe_cap_sys_admin)
                                       : 0ULL;
    const bool drops_identity = config.run_as_uid != 0U || config.run_as_gid != 0U;
    std::uint64_t control = probe_capability_bit(probe_cap_setpcap);
    if (drops_identity) {
        control |= probe_capability_bit(probe_cap_setuid) | probe_capability_bit(probe_cap_setgid);
    }
    const std::uint64_t working_effective = ((*words)[0] | control) & (*words)[1];
    if (const auto effective = apply_effective_capabilities(platform, *words, working_effective);
        !effective) {
        return effective;
    }
    if ((working_effective & probe_capability_bit(probe_cap_setpcap)) != 0ULL) {
        if (const auto dropped = drop_nonretained_bounding_capabilities(platform, retained);
            !dropped) {
            return dropped;
        }
    }
    if (drops_identity) {
        if (retained != 0ULL) return std::unexpected(core::ErrorCode::InvalidArgument);
        if (const auto identity =
                platform.setresgid_setresuid(config.run_as_gid, config.run_as_uid);
            !identity) {
            return identity;
        }
    }
    return apply_final_capabilities(platform, *words, retained);
}
} // namespace nexigen::tools::probe
