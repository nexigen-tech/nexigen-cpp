// nexigen::tools::probe — bounded opt-in per-cgroup eBPF accounting collector.
#include "nexigen/tools/probe/probe_ebpf.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstring>
#include <linux/bpf.h>
#include <linux/perf_event.h>
#include <string_view>

#include "nexigen/tools/probe/ebpf_metric.hpp"
#include "nexigen/tools/probe/probe_capabilities.hpp"

namespace nexigen::tools::probe {

namespace {

using protocol::ProbeDegradationReason;

// Four reviewed tracepoint programs: net tx/rx bytes, block read/write bytes and
// off-CPU time. The programs are straight-line, bounded and use only cgroup-id,
// ktime and map lookup helpers on the probe's own preallocated maps.
constexpr std::size_t k_program_max_instructions = 128;
constexpr std::uint32_t k_counter_offset_rx = 0;
constexpr std::uint32_t k_counter_offset_tx = 8;
constexpr std::uint32_t k_counter_offset_block_read = 16;
constexpr std::uint32_t k_counter_offset_block_write = 24;
constexpr std::uint32_t k_counter_offset_offcpu = 32;
constexpr std::int16_t k_ctx_net_len_offset = 16;
constexpr std::int16_t k_ctx_block_bytes_offset = 28;
constexpr std::int16_t k_ctx_block_rwbs_offset = 34;

constexpr const char* k_tracepoint_groups[probe_ebpf_program_count] = {"net", "net", "block",
                                                                       "sched"};
constexpr const char* k_tracepoints[probe_ebpf_program_count] = {
    "net_dev_xmit", "netif_receive_skb", "block_rq_issue", "sched_switch"};
constexpr const char* k_program_names[probe_ebpf_program_count] = {"probe_net_tx", "probe_net_rx",
                                                                   "probe_block", "probe_offcpu"};

struct ProgramBuilder {
    std::array<struct bpf_insn, k_program_max_instructions> code{};
    std::size_t count = 0;
    bool ok = true;

    void append(std::uint8_t op, std::uint8_t dst, std::uint8_t src, std::int16_t off,
                std::int32_t imm) noexcept {
        if (!ok) return;
        if (count >= code.size()) {
            ok = false;
            return;
        }
        const struct bpf_insn insn = {op, static_cast<std::uint8_t>(dst & 0x0FU),
                                      static_cast<std::uint8_t>(src & 0x0FU), off, imm};
        code[count++] = insn;
    }
    void mov_reg(std::uint8_t dst, std::uint8_t src) noexcept {
        append(BPF_ALU64 | BPF_MOV | BPF_X, dst, src, 0, 0);
    }
    void mov_k(std::uint8_t dst, std::int32_t imm) noexcept {
        append(BPF_ALU64 | BPF_MOV | BPF_K, dst, 0, 0, imm);
    }
    void add_k(std::uint8_t dst, std::int32_t imm) noexcept {
        append(BPF_ALU64 | BPF_ADD | BPF_K, dst, 0, 0, imm);
    }
    void add_reg(std::uint8_t dst, std::uint8_t src) noexcept {
        append(BPF_ALU64 | BPF_ADD | BPF_X, dst, src, 0, 0);
    }
    void sub_reg(std::uint8_t dst, std::uint8_t src) noexcept {
        append(BPF_ALU64 | BPF_SUB | BPF_X, dst, src, 0, 0);
    }
    void stx_dw(std::uint8_t dst, std::uint8_t src, std::int16_t off) noexcept {
        append(BPF_STX | BPF_MEM | BPF_DW, dst, src, off, 0);
    }
    void st_w(std::uint8_t dst, std::int16_t off, std::int32_t imm) noexcept {
        append(BPF_ST | BPF_MEM | BPF_W, dst, 0, off, imm);
    }
    void ldx_w(std::uint8_t dst, std::uint8_t src, std::int16_t off) noexcept {
        append(BPF_LDX | BPF_MEM | BPF_W, dst, src, off, 0);
    }
    void ldx_b(std::uint8_t dst, std::uint8_t src, std::int16_t off) noexcept {
        append(BPF_LDX | BPF_MEM | BPF_B, dst, src, off, 0);
    }
    void ldx_dw(std::uint8_t dst, std::uint8_t src, std::int16_t off) noexcept {
        append(BPF_LDX | BPF_MEM | BPF_DW, dst, src, off, 0);
    }
    void call(std::int32_t helper) noexcept { append(BPF_JMP | BPF_CALL, 0, 0, 0, helper); }
    void exit_program() noexcept { append(BPF_JMP | BPF_EXIT, 0, 0, 0, 0); }
    void ld_map_fd(std::uint8_t dst, int map_fd) noexcept {
        append(BPF_LD | BPF_DW | BPF_IMM, dst, BPF_PSEUDO_MAP_FD, 0, map_fd);
        append(0, 0, 0, 0, 0);
    }
    std::size_t jeq_k(std::uint8_t dst, std::int32_t imm) noexcept {
        const std::size_t index = count;
        append(BPF_JMP | BPF_JEQ | BPF_K, dst, 0, 0, imm);
        return index;
    }
    void patch_jump(std::size_t index, std::size_t target) noexcept {
        if (!ok || index >= count || target <= index) return;
        const std::size_t distance = target - index - 1U;
        if (distance > 0x7FFFU) {
            ok = false;
            return;
        }
        code[index].off = static_cast<std::int16_t>(distance);
    }
};

void build_cgroup_lookup(ProgramBuilder& builder, int map_fd, std::size_t& null_jump) noexcept {
    builder.mov_reg(BPF_REG_6, BPF_REG_1);
    builder.call(BPF_FUNC_get_current_cgroup_id);
    builder.stx_dw(BPF_REG_10, BPF_REG_0, -8);
    builder.ld_map_fd(BPF_REG_1, map_fd);
    builder.mov_reg(BPF_REG_2, BPF_REG_10);
    builder.add_k(BPF_REG_2, -8);
    builder.call(BPF_FUNC_map_lookup_elem);
    null_jump = builder.jeq_k(BPF_REG_0, 0);
    builder.mov_reg(BPF_REG_7, BPF_REG_0);
}

void build_net_counter_program(ProgramBuilder& builder, int map_fd, std::uint32_t field_offset) {
    std::size_t null_jump = 0;
    build_cgroup_lookup(builder, map_fd, null_jump);
    builder.ldx_w(BPF_REG_8, BPF_REG_6, k_ctx_net_len_offset);
    builder.ldx_dw(BPF_REG_9, BPF_REG_7, static_cast<std::int16_t>(field_offset));
    builder.add_reg(BPF_REG_9, BPF_REG_8);
    builder.stx_dw(BPF_REG_7, BPF_REG_9, static_cast<std::int16_t>(field_offset));
    const std::size_t exit_index = builder.count;
    builder.mov_k(BPF_REG_0, 0);
    builder.exit_program();
    builder.patch_jump(null_jump, exit_index);
}

void build_block_counter_program(ProgramBuilder& builder, int map_fd) {
    std::size_t null_jump = 0;
    build_cgroup_lookup(builder, map_fd, null_jump);
    builder.ldx_w(BPF_REG_8, BPF_REG_6, k_ctx_block_bytes_offset);
    builder.ldx_b(BPF_REG_9, BPF_REG_6, k_ctx_block_rwbs_offset);
    const std::size_t write_jump = builder.jeq_k(BPF_REG_9, static_cast<std::int32_t>('W'));
    builder.ldx_dw(BPF_REG_9, BPF_REG_7, static_cast<std::int16_t>(k_counter_offset_block_read));
    builder.add_reg(BPF_REG_9, BPF_REG_8);
    builder.stx_dw(BPF_REG_7, BPF_REG_9, static_cast<std::int16_t>(k_counter_offset_block_read));
    const std::size_t read_exit = builder.count;
    builder.mov_k(BPF_REG_0, 0);
    builder.exit_program();
    const std::size_t write_target = builder.count;
    builder.ldx_dw(BPF_REG_9, BPF_REG_7, static_cast<std::int16_t>(k_counter_offset_block_write));
    builder.add_reg(BPF_REG_9, BPF_REG_8);
    builder.stx_dw(BPF_REG_7, BPF_REG_9, static_cast<std::int16_t>(k_counter_offset_block_write));
    builder.mov_k(BPF_REG_0, 0);
    builder.exit_program();
    builder.patch_jump(null_jump, read_exit);
    builder.patch_jump(write_jump, write_target);
}

void build_sched_offcpu_program(ProgramBuilder& builder, int main_map_fd, int scratch_fd) {
    builder.call(BPF_FUNC_ktime_get_ns);
    builder.mov_reg(BPF_REG_7, BPF_REG_0);
    builder.call(BPF_FUNC_get_current_cgroup_id);
    builder.mov_reg(BPF_REG_6, BPF_REG_0);
    builder.st_w(BPF_REG_10, -16, 0);
    builder.ld_map_fd(BPF_REG_1, scratch_fd);
    builder.mov_reg(BPF_REG_2, BPF_REG_10);
    builder.add_k(BPF_REG_2, -16);
    builder.call(BPF_FUNC_map_lookup_elem);
    const std::size_t null_scratch_jump = builder.jeq_k(BPF_REG_0, 0);
    builder.mov_reg(BPF_REG_8, BPF_REG_0);
    builder.ldx_dw(BPF_REG_9, BPF_REG_8, 0);
    const std::size_t zero_start_jump = builder.jeq_k(BPF_REG_9, 0);
    builder.ldx_dw(BPF_REG_3, BPF_REG_8, 8);
    builder.stx_dw(BPF_REG_10, BPF_REG_3, -24);
    builder.mov_reg(BPF_REG_4, BPF_REG_7);
    builder.sub_reg(BPF_REG_4, BPF_REG_9);
    builder.stx_dw(BPF_REG_10, BPF_REG_4, -32);
    builder.ld_map_fd(BPF_REG_1, main_map_fd);
    builder.mov_reg(BPF_REG_2, BPF_REG_10);
    builder.add_k(BPF_REG_2, -24);
    builder.call(BPF_FUNC_map_lookup_elem);
    const std::size_t null_map_jump = builder.jeq_k(BPF_REG_0, 0);
    builder.mov_reg(BPF_REG_4, BPF_REG_0);
    builder.ldx_dw(BPF_REG_5, BPF_REG_4, static_cast<std::int16_t>(k_counter_offset_offcpu));
    builder.ldx_dw(BPF_REG_9, BPF_REG_10, -32);
    builder.add_reg(BPF_REG_5, BPF_REG_9);
    builder.stx_dw(BPF_REG_4, BPF_REG_5, static_cast<std::int16_t>(k_counter_offset_offcpu));
    const std::size_t store_target = builder.count;
    builder.stx_dw(BPF_REG_8, BPF_REG_7, 0);
    builder.stx_dw(BPF_REG_8, BPF_REG_6, 8);
    const std::size_t exit_index = builder.count;
    builder.mov_k(BPF_REG_0, 0);
    builder.exit_program();
    builder.patch_jump(null_scratch_jump, exit_index);
    builder.patch_jump(zero_start_jump, store_target);
    builder.patch_jump(null_map_jump, store_target);
}

void build_program(ProgramBuilder& builder, std::size_t index, int map_fd, int scratch_fd) {
    if (index == 0U) {
        build_net_counter_program(builder, map_fd, k_counter_offset_tx);
    } else if (index == 1U) {
        build_net_counter_program(builder, map_fd, k_counter_offset_rx);
    } else if (index == 2U) {
        build_block_counter_program(builder, map_fd);
    } else {
        build_sched_offcpu_program(builder, map_fd, scratch_fd);
    }
}

void copy_program_name(char (&destination)[16], const char* name) noexcept {
    for (std::size_t i = 0; i < sizeof(destination); ++i)
        destination[i] = '\0';
    for (std::size_t i = 0; i + 1U < sizeof(destination) && name[i] != '\0'; ++i)
        destination[i] = name[i];
}

void cleanup_fds(ProbeEbpfCollector& collector, ProbePlatform& platform) noexcept {
    for (std::size_t i = 0; i < collector.perf_fd_count; ++i) {
        if (collector.perf_fds[i] >= 0) {
            platform.close_fd(collector.perf_fds[i]);
            collector.perf_fds[i] = -1;
        }
    }
    collector.perf_fd_count = 0;
    for (std::size_t i = 0; i < probe_ebpf_program_count; ++i) {
        if (collector.link_fds[i] >= 0) {
            platform.close_fd(collector.link_fds[i]);
            collector.link_fds[i] = -1;
        }
    }
    collector.attached_links = 0;
    for (std::size_t i = 0; i < collector.loaded_programs; ++i) {
        if (collector.prog_fds[i] >= 0) {
            platform.close_fd(collector.prog_fds[i]);
            collector.prog_fds[i] = -1;
        }
    }
    collector.loaded_programs = 0;
    if (collector.scratch_fd >= 0) {
        platform.close_fd(collector.scratch_fd);
        collector.scratch_fd = -1;
    }
    if (collector.map_fd >= 0) {
        platform.close_fd(collector.map_fd);
        collector.map_fd = -1;
    }
}

bool has_bpf_capabilities(ProbePlatform& platform) {
    const auto words = platform.read_capabilities();
    if (!words) return false;
    const std::uint64_t caps = (*words)[0];
    const bool perfmon_bpf = (caps & probe_capability_bit(probe_cap_bpf)) != 0 &&
                             (caps & probe_capability_bit(probe_cap_perfmon)) != 0;
    const bool legacy = (caps & probe_capability_bit(probe_cap_sys_admin)) != 0;
    return perfmon_bpf || legacy;
}

bool create_map(ProbePlatform& platform, int& fd, int map_type, std::uint32_t key_size,
                std::uint32_t value_size, std::uint32_t max_entries) {
    union bpf_attr attr{};
    attr.map_type = static_cast<__u32>(map_type);
    attr.key_size = key_size;
    attr.value_size = value_size;
    attr.max_entries = max_entries;
    const auto created = platform.bpf_syscall(BPF_MAP_CREATE, &attr, sizeof(attr));
    if (!created) return false;
    fd = *created;
    return true;
}

bool prepopulate_map(ProbeEbpfCollector& collector, ProbePlatform& platform) {
    std::array<std::uint64_t, 1> key{0};
    std::array<unsigned char, probe_ebpf_max_cpus * 56> zero_value{};
    for (std::size_t i = 0; i < collector.entry_count; ++i) {
        key[0] = collector.entries[i].cgroup_id;
        union bpf_attr attr{};
        attr.map_fd = static_cast<std::uint32_t>(collector.map_fd);
        attr.key = reinterpret_cast<std::uint64_t>(key.data());
        attr.value = reinterpret_cast<std::uint64_t>(zero_value.data());
        attr.flags = BPF_ANY;
        const auto updated = platform.bpf_syscall(BPF_MAP_UPDATE_ELEM, &attr, sizeof(attr));
        if (!updated) return false;
    }
    return true;
}

std::string_view trim_cpu_text(std::string_view text) noexcept {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\n' || text.front() == '\r'))
        text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\n' || text.back() == '\r'))
        text.remove_suffix(1);
    return text;
}

bool parse_u32_component(std::string_view text, std::uint32_t& out) noexcept {
    if (text.empty()) return false;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), out);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size();
}

bool parse_cpu_part(std::string_view part, std::uint32_t& first, std::uint32_t& last) noexcept {
    const std::size_t dash = part.find('-');
    if (dash == std::string_view::npos) {
        if (!parse_u32_component(part, first)) return false;
        last = first;
        return true;
    }
    const std::string_view left = part.substr(0, dash);
    const std::string_view right = part.substr(dash + 1);
    if (!parse_u32_component(left, first) || !parse_u32_component(right, last)) return false;
    return last >= first;
}

bool parse_cpu_list(std::string_view text, std::uint32_t* ids, std::size_t max_ids,
                    std::size_t& stored, std::uint64_t& total) noexcept {
    stored = 0;
    total = 0;
    const std::string_view trimmed = trim_cpu_text(text);
    std::size_t start = 0;
    while (start < trimmed.size()) {
        const std::size_t comma = trimmed.find(',', start);
        const std::string_view part = trimmed.substr(
            start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
        std::uint32_t first = 0;
        std::uint32_t last = 0;
        if (!parse_cpu_part(part, first, last)) return false;
        const std::uint64_t span = static_cast<std::uint64_t>(last) - first + 1U;
        if (total > max_ids || span > max_ids + 1U - total) {
            total = max_ids + 1U;
            return true;
        }
        for (std::uint32_t cpu = first;; ++cpu) {
            if (stored < max_ids && ids != nullptr) ids[stored] = cpu;
            ++stored;
            if (cpu == last) break;
        }
        total += span;
        if (comma == std::string_view::npos) break;
        start = comma + 1;
    }
    return total > 0;
}

bool read_cpu_topology(ProbeEbpfCollector& collector, ProbePlatform& platform) noexcept {
    std::size_t stored = 0;
    std::uint64_t total = 0;
    const auto possible = platform.read_file("/sys/devices/system/cpu/possible", 1024);
    if (possible) {
        if (!parse_cpu_list(*possible, nullptr, probe_ebpf_max_cpus, stored, total) ||
            total > probe_ebpf_max_cpus) {
            return false;
        }
        collector.nr_cpus = static_cast<std::size_t>(total);
    }
    const auto online = platform.read_file("/sys/devices/system/cpu/online", 1024);
    if (online) {
        if (!parse_cpu_list(*online, collector.online_cpu_ids, probe_ebpf_max_cpus, stored,
                            total) ||
            total > probe_ebpf_max_cpus) {
            return false;
        }
        collector.online_cpu_count = stored;
    }
    if (!possible) collector.nr_cpus = std::max<std::size_t>(collector.online_cpu_count, 1U);
    if (collector.online_cpu_count == 0U) {
        collector.online_cpu_ids[0] = 0;
        collector.online_cpu_count = 1U;
        if (collector.nr_cpus == 0U) collector.nr_cpus = 1U;
    }
    return collector.nr_cpus > 0U && collector.nr_cpus <= probe_ebpf_max_cpus;
}

bool parse_tracepoint_id(std::string_view text, std::uint32_t& out) noexcept {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\n' || text.front() == '\r'))
        text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\n' || text.back() == '\r'))
        text.remove_suffix(1);
    std::uint32_t value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() ||
        value == 0U) {
        return false;
    }
    out = value;
    return true;
}

bool read_tracepoint_id(ProbePlatform& platform, std::size_t index, std::uint32_t& out) {
    const char* roots[2] = {"/sys/kernel/tracing", "/sys/kernel/debug/tracing"};
    for (const char* root : roots) {
        const std::string path = std::string(root) + "/events/" + k_tracepoint_groups[index] + "/" +
                                 k_tracepoints[index] + "/id";
        const auto content = platform.read_file(path, 32);
        if (content && parse_tracepoint_id(*content, out)) return true;
    }
    return false;
}

bool resolve_tracepoint_ids(ProbePlatform& platform,
                            std::array<std::uint32_t, probe_ebpf_program_count>& ids) {
    for (std::size_t i = 0; i < probe_ebpf_program_count; ++i) {
        if (!read_tracepoint_id(platform, i, ids[i])) return false;
    }
    return true;
}

bool load_programs(ProbeEbpfCollector& collector, ProbePlatform& platform) {
    for (std::size_t i = 0; i < probe_ebpf_program_count; ++i) {
        ProgramBuilder builder{};
        build_program(builder, i, collector.map_fd, collector.scratch_fd);
        if (!builder.ok || builder.count == 0U || builder.count > k_program_max_instructions) {
            return false;
        }
        union bpf_attr attr{};
        attr.prog_type = BPF_PROG_TYPE_TRACEPOINT;
        attr.insn_cnt = static_cast<std::uint32_t>(builder.count);
        attr.insns = reinterpret_cast<std::uint64_t>(builder.code.data());
        attr.license = reinterpret_cast<std::uint64_t>("GPL");
        copy_program_name(attr.prog_name, k_program_names[i]);
        const auto loaded = platform.bpf_syscall(BPF_PROG_LOAD, &attr, sizeof(attr));
        if (!loaded) return false;
        collector.prog_fds[i] = *loaded;
        collector.loaded_programs = i + 1;
    }
    return true;
}

bool attach_programs(ProbeEbpfCollector& collector, ProbePlatform& platform,
                     const std::array<std::uint32_t, probe_ebpf_program_count>& ids) {
    for (std::size_t i = 0; i < probe_ebpf_program_count; ++i) {
        for (std::size_t c = 0; c < collector.online_cpu_count; ++c) {
            if (collector.perf_fd_count >=
                sizeof(collector.perf_fds) / sizeof(collector.perf_fds[0])) {
                return false;
            }
            struct perf_event_attr attr{};
            attr.type = PERF_TYPE_TRACEPOINT;
            attr.size = sizeof(attr);
            attr.config = ids[i];
            attr.sample_period = 1;
            attr.wakeup_events = 1;
            attr.disabled = 0;
            const auto fd = platform.perf_event_open(
                attr, -1, static_cast<int>(collector.online_cpu_ids[c]), -1, PERF_FLAG_FD_CLOEXEC);
            if (!fd) return false;
            collector.perf_fds[collector.perf_fd_count++] = *fd;
            const auto attached = platform.ioctl_read(
                *fd, PERF_EVENT_IOC_SET_BPF,
                reinterpret_cast<void*>(static_cast<std::intptr_t>(collector.prog_fds[i])));
            if (!attached) return false;
        }
        collector.attached_links = i + 1;
    }
    return true;
}

bool prepare_entries(ProbeEbpfCollector& collector, const ProbeResolvedSelectors& selectors) {
    for (const auto& cgroup : selectors.cgroups) {
        if (collector.entry_count >= probe_ebpf_max_cgroups) {
            collector.reason = ProbeDegradationReason::ResourceExhausted;
            break;
        }
        auto& entry = collector.entries[collector.entry_count];
        entry.cgroup_id = cgroup.cgroup_id;
        probe_set_label(entry.path, cgroup.path);
        probe_set_label(entry.entity, probe_cgroup_entity_label(cgroup));
        ++collector.entry_count;
    }
    return collector.entry_count > 0;
}

void emit_gap_event(ProbeEbpfCollector& /*collector*/, const ProbeEbpfCgroupEntry& entry,
                    EbpfMetric metric, std::int64_t t_mono_ns, std::uint64_t t_utc_ns,
                    bool utc_valid, std::uint64_t& sequence, ProbeSampleEmitter emit,
                    void* emit_context) {
    protocol::ProbeSeriesLabels labels{};
    labels.source = protocol::ProbeSourceKind::Ebpf;
    probe_set_label(labels.cgroup, entry.path);
    probe_set_label(labels.entity, entry.entity);
    probe_set_label(labels.metric, metric_name(metric));
    probe_set_label(labels.unit, metric_unit(metric));
    ProbeSampleEvent event =
        probe_make_sample(labels, t_mono_ns, t_utc_ns, utc_valid, 0.0, probe_sample_flag_gap,
                          static_cast<std::uint8_t>(metric));
    event.sequence = sequence++;
    emit(emit_context, event);
}

void emit_value(ProbeEbpfCollector& /*collector*/, ProbeEbpfCgroupEntry& entry, EbpfMetric metric,
                std::uint64_t raw, std::int64_t t_mono_ns, std::uint64_t t_utc_ns, bool utc_valid,
                std::uint64_t& sequence, ProbeSampleEmitter emit, void* emit_context) {
    const std::size_t index = static_cast<std::size_t>(metric);
    const std::uint8_t bit = static_cast<std::uint8_t>(1U << index);
    std::uint8_t flags = 0;
    if ((entry.has_previous_mask & bit) != 0 && raw < entry.previous[index]) {
        flags |= probe_sample_flag_gap | probe_sample_flag_counter_reset;
    }
    entry.previous[index] = raw;
    entry.has_previous_mask |= bit;
    protocol::ProbeSeriesLabels labels{};
    labels.source = protocol::ProbeSourceKind::Ebpf;
    probe_set_label(labels.cgroup, entry.path);
    probe_set_label(labels.entity, entry.entity);
    probe_set_label(labels.metric, metric_name(metric));
    probe_set_label(labels.unit, metric_unit(metric));
    ProbeSampleEvent event =
        probe_make_sample(labels, t_mono_ns, t_utc_ns, utc_valid, static_cast<double>(raw), flags,
                          static_cast<std::uint8_t>(metric));
    event.sequence = sequence++;
    emit(emit_context, event);
}

bool lookup_cgroup(const ProbeEbpfCollector& collector, ProbePlatform& platform,
                   std::uint64_t cgroup_id) {
    std::array<std::uint64_t, 1> key{cgroup_id};
    union bpf_attr attr{};
    attr.map_fd = static_cast<std::uint32_t>(collector.map_fd);
    attr.key = reinterpret_cast<std::uint64_t>(key.data());
    attr.value = reinterpret_cast<std::uint64_t>(&collector.lookup_values[0]);
    attr.flags = BPF_ANY;
    const auto result = platform.bpf_syscall(BPF_MAP_LOOKUP_ELEM, &attr, sizeof(attr));
    return result.has_value();
}

std::uint64_t sum_counter(const ProbeEbpfCollector& collector, std::size_t metric_index) {
    std::uint64_t total = 0;
    for (std::size_t cpu = 0; cpu < collector.nr_cpus; ++cpu) {
        total += collector.lookup_values[cpu * 7U + metric_index];
    }
    return total;
}

void set_ebpf_degraded(ProbeEbpfCollector& collector, ProbeDegradationReason reason,
                       const char* diagnostic) noexcept {
    collector.state = protocol::ProbeSourceState::Degraded;
    collector.reason = reason;
    collector.diagnostic = diagnostic;
}

bool initialize_ebpf_maps(ProbeEbpfCollector& collector, ProbePlatform& platform,
                          bool has_entries) {
    const std::uint32_t max_entries =
        static_cast<std::uint32_t>(collector.entry_count == 0 ? 1 : collector.entry_count);
    if (!create_map(platform, collector.map_fd, BPF_MAP_TYPE_PERCPU_HASH, 8, 56, max_entries) ||
        !create_map(platform, collector.scratch_fd, BPF_MAP_TYPE_PERCPU_ARRAY, 4, 16, 1)) {
        cleanup_fds(collector, platform);
        set_ebpf_degraded(collector, ProbeDegradationReason::ResourceExhausted,
                          "source=ebpf reason=map_create_failed");
        return false;
    }
    if (has_entries && !prepopulate_map(collector, platform)) {
        cleanup_fds(collector, platform);
        set_ebpf_degraded(collector, ProbeDegradationReason::ResourceExhausted,
                          "source=ebpf reason=map_prepopulate_failed");
        return false;
    }
    return true;
}

} // namespace

core::Status ebpf_collector_initialize(ProbeEbpfCollector& collector, ProbePlatform& platform,
                                       const ProbeConfig& config,
                                       const ProbeResolvedSelectors& selectors) {
    collector = ProbeEbpfCollector{};
    for (auto& fd : collector.perf_fds)
        fd = -1;
    if (!config.sources[2].enabled) {
        collector.state = protocol::ProbeSourceState::Disabled;
        collector.reason = ProbeDegradationReason::DisabledByConfig;
        return {};
    }
    collector.reason = ProbeDegradationReason::None;
    if (!has_bpf_capabilities(platform)) {
        set_ebpf_degraded(collector, ProbeDegradationReason::CapabilityMissing,
                          "source=ebpf reason=capability_missing capability=CAP_BPF,CAP_PERFMON");
        return {};
    }
    const auto controllers = platform.read_file("/sys/fs/cgroup/cgroup.controllers", 1024);
    if (!controllers) {
        set_ebpf_degraded(collector, ProbeDegradationReason::KernelUnsupported,
                          "source=ebpf reason=cgroup_v2_unavailable");
        return {};
    }
    if (!read_cpu_topology(collector, platform)) {
        set_ebpf_degraded(collector, ProbeDegradationReason::ResourceExhausted,
                          "source=ebpf reason=possible_cpus_exceed_hard_cap");
        return {};
    }
    std::array<std::uint32_t, probe_ebpf_program_count> tracepoint_ids{};
    if (!resolve_tracepoint_ids(platform, tracepoint_ids)) {
        set_ebpf_degraded(collector, ProbeDegradationReason::KernelUnsupported,
                          "source=ebpf reason=tracepoint_id_unavailable");
        return {};
    }
    const bool has_entries = prepare_entries(collector, selectors);
    const bool overflowed = collector.reason == ProbeDegradationReason::ResourceExhausted;
    if (!initialize_ebpf_maps(collector, platform, has_entries)) return {};
    if (!load_programs(collector, platform) ||
        !attach_programs(collector, platform, tracepoint_ids)) {
        cleanup_fds(collector, platform);
        set_ebpf_degraded(collector, ProbeDegradationReason::KernelUnsupported,
                          "source=ebpf reason=program_load_or_attach_failed");
        return {};
    }
    collector.state =
        overflowed ? protocol::ProbeSourceState::Degraded : protocol::ProbeSourceState::Available;
    if (overflowed) {
        collector.diagnostic = "source=ebpf reason=cgroup_selector_limit_exceeded";
    } else {
        collector.reason = ProbeDegradationReason::None;
    }
    return {};
}

core::Status ebpf_collector_sample(ProbeEbpfCollector& collector, ProbePlatform& platform,
                                   std::int64_t t_mono_ns, std::uint64_t t_utc_ns, bool utc_valid,
                                   std::uint64_t& sequence, ProbeSampleEmitter emit,
                                   void* emit_context) noexcept {
    if (collector.state == protocol::ProbeSourceState::Disabled) {
        return {};
    }
    bool all_ok = true;
    for (std::size_t i = 0; i < collector.entry_count; ++i) {
        auto& entry = collector.entries[i];
        if (!lookup_cgroup(collector, platform, entry.cgroup_id)) {
            all_ok = false;
            for (std::size_t m = 0; m < 5U; ++m) {
                emit_gap_event(collector, entry, static_cast<EbpfMetric>(m), t_mono_ns, t_utc_ns,
                               utc_valid, sequence, emit, emit_context);
            }
            if (collector.state == protocol::ProbeSourceState::Available) {
                collector.state = protocol::ProbeSourceState::Degraded;
                if (collector.reason == ProbeDegradationReason::None) {
                    collector.reason = ProbeDegradationReason::InternalError;
                }
            }
            continue;
        }
        for (std::size_t m = 0; m < 5U; ++m) {
            const std::uint64_t raw = sum_counter(collector, m);
            emit_value(collector, entry, static_cast<EbpfMetric>(m), raw, t_mono_ns, t_utc_ns,
                       utc_valid, sequence, emit, emit_context);
        }
    }
    if (all_ok) {
        collector.state = protocol::ProbeSourceState::Available;
        collector.reason = ProbeDegradationReason::None;
        collector.diagnostic.clear();
    }
    return {};
}

void ebpf_collector_shutdown(ProbeEbpfCollector& collector, ProbePlatform& platform) noexcept {
    cleanup_fds(collector, platform);
}

} // namespace nexigen::tools::probe
