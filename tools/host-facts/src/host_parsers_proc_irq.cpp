// nexigen::tools::host — procfs interrupt/softirq, PCIe and IRQ affinity parsers.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "host_facts_internal.hpp"
#include "host_parsers_proc_util.hpp"

namespace nexigen::tools::host::detail {

namespace {

struct ParsedInterruptTable {
    std::uint16_t cpu_count{0};
    HostInterruptRows rows{};
};

void row_insert_or_replace(HostInterruptRows& rows, std::string_view key,
                           const std::uint64_t* counts, std::uint16_t cpu_count) noexcept {
    for (std::uint16_t i = 0U; i < rows.count; ++i) {
        if (rows.rows[i].key.equals(key)) {
            rows.rows[i].cpu_count = cpu_count;
            for (std::uint16_t c = 0U; c < HostFactCaps::interrupt_cpus; ++c) {
                rows.rows[i].counts[c] = c < cpu_count ? counts[c] : 0U;
                rows.rows[i].rates[c] = 0.0;
            }
            return;
        }
    }
    if (rows.count >= HostFactCaps::interrupt_rows) {
        return;
    }
    std::uint16_t position = rows.count;
    while (position > 0U && std::string_view(key) < rows.rows[position - 1U].key.view()) {
        rows.rows[position] = rows.rows[position - 1U];
        --position;
    }
    HostInterruptRow& row = rows.rows[position];
    row = HostInterruptRow{};
    row.key.assign(key);
    row.cpu_count = cpu_count;
    for (std::uint16_t c = 0U; c < cpu_count && c < HostFactCaps::interrupt_cpus; ++c) {
        row.counts[c] = counts[c];
    }
    ++rows.count;
}

std::uint16_t parse_header_cpus(std::string_view line) noexcept {
    std::string_view rest = line;
    std::string_view token{};
    std::uint16_t count = 0U;
    while (next_token(rest, token)) {
        if (token.starts_with("CPU") && count < HostFactCaps::interrupt_cpus) {
            ++count;
        }
    }
    return count;
}

void parse_interrupts_table(std::string_view content, HostInterruptRows& rows) noexcept {
    bool header = true;
    std::uint16_t cpu_count = 0U;
    std::size_t position = 0U;
    while (position < content.size()) {
        std::size_t end = content.find('\n', position);
        if (end == std::string_view::npos) {
            end = content.size();
        }
        const std::string_view line = content.substr(position, end - position);
        position = end < content.size() ? end + 1U : content.size();
        if (header) {
            header = false;
            cpu_count = parse_header_cpus(line);
            continue;
        }
        const std::size_t colon = line.find(':');
        if (colon == std::string_view::npos || cpu_count == 0U) {
            continue;
        }
        const std::string_view irq = trim_view(line.substr(0U, colon));
        std::string_view rest = line.substr(colon + 1U);
        std::uint64_t counts[HostFactCaps::interrupt_cpus]{};
        std::string_view token{};
        std::uint16_t parsed = 0U;
        while (parsed < cpu_count && next_token(rest, token)) {
            std::uint64_t value = 0U;
            static_cast<void>(parse_u64_token(token, value));
            if (parsed < HostFactCaps::interrupt_cpus) {
                counts[parsed] = value;
            }
            ++parsed;
        }
        FixedText<384> key{};
        key.assign(irq);
        key.append(" ");
        bool first = true;
        while (next_token(rest, token)) {
            if (!first) {
                key.append(" ");
            }
            first = false;
            key.append(token);
        }
        row_insert_or_replace(rows, key.view(), counts, cpu_count);
    }
}

void parse_softirqs_table(std::string_view content, HostInterruptRows& rows) noexcept {
    bool header = true;
    std::uint16_t cpu_count = 0U;
    std::size_t position = 0U;
    while (position < content.size()) {
        std::size_t end = content.find('\n', position);
        if (end == std::string_view::npos) {
            end = content.size();
        }
        const std::string_view line = content.substr(position, end - position);
        position = end < content.size() ? end + 1U : content.size();
        if (header) {
            header = false;
            cpu_count = parse_header_cpus(line);
            continue;
        }
        std::string_view rest = line;
        std::string_view name{};
        if (!next_token(rest, name) || cpu_count == 0U) {
            continue;
        }
        std::uint64_t counts[HostFactCaps::interrupt_cpus]{};
        std::uint16_t i = 0U;
        bool failed = false;
        std::string_view token{};
        while (i < cpu_count && next_token(rest, token)) {
            std::uint64_t value = 0U;
            if (!failed && parse_u64_token(token, value)) {
                if (i < HostFactCaps::interrupt_cpus) {
                    counts[i] = value;
                }
            } else {
                failed = true;
            }
            ++i;
        }
        row_insert_or_replace(rows, name, counts, cpu_count);
    }
}

const PreviousInterruptRow* find_previous_row(const PreviousInterruptRows& previous,
                                              std::string_view key) noexcept {
    for (std::uint16_t j = 0U; j < previous.count; ++j) {
        if (previous.rows[j].key.equals(key)) {
            return &previous.rows[j];
        }
    }
    return nullptr;
}

void compute_row_rates(HostInterruptRow& row, const PreviousInterruptRow* old_row,
                       double elapsed) noexcept {
    for (std::uint16_t c = 0U; c < HostFactCaps::interrupt_cpus; ++c) {
        if (c >= row.cpu_count) {
            row.rates[c] = 0.0;
            continue;
        }
        const std::uint64_t old_value =
            old_row != nullptr && c < old_row->cpu_count ? old_row->counts[c] : 0U;
        const std::uint64_t delta =
            elapsed > 0.0 && row.counts[c] >= old_value ? row.counts[c] - old_value : 0U;
        row.rates[c] = static_cast<double>(delta) / (elapsed > 0.0 ? elapsed : 1.0);
    }
}

void compute_rates(HostInterruptRows& rows, const PreviousInterruptRows& previous, bool have_prev,
                   std::uint64_t previous_timestamp, std::uint64_t now) noexcept {
    double elapsed = 0.0;
    if (have_prev && now > previous_timestamp) {
        elapsed = static_cast<double>(now - previous_timestamp) / 1e9;
    }
    for (std::uint16_t i = 0U; i < rows.count; ++i) {
        HostInterruptRow& row = rows.rows[i];
        const PreviousInterruptRow* old_row = find_previous_row(previous, row.key.view());
        compute_row_rates(row, old_row, elapsed);
    }
}

void update_previous(const HostInterruptRows& rows, PreviousInterruptRows& previous) noexcept {
    previous.count = rows.count < HostFactCaps::interrupt_rows
                         ? rows.count
                         : static_cast<std::uint16_t>(HostFactCaps::interrupt_rows);
    for (std::uint16_t i = 0U; i < previous.count; ++i) {
        previous.rows[i].key = rows.rows[i].key;
        previous.rows[i].cpu_count = rows.rows[i].cpu_count;
        for (std::uint16_t c = 0U; c < HostFactCaps::interrupt_cpus; ++c) {
            previous.rows[i].counts[c] = rows.rows[i].counts[c];
        }
    }
}

} // namespace

void collect_irq_affinity(CollectorState& state, HostInterruptSection& section,
                          std::uint64_t now) noexcept {
    const PathBuf irq_base = make_path(state.options.proc_root, "irq");
    const DirListing irq_dirs = list_directory(irq_base.c_str());
    mark_status(state, HostSourceId::ProcIrq, irq_base.view(), irq_dirs.ok, irq_dirs.error, now);
    for (std::uint16_t i = 0U; i < irq_dirs.count; ++i) {
        const std::string_view irq_dir = irq_dirs.names[i].view();
        if (!is_digits(irq_dir) || section.affinity_count >= HostFactCaps::irq_affinity) {
            continue;
        }
        HostIrqAffinityEntry entry{};
        entry.irq.assign(irq_dir);
        read_attr_list(join_path(irq_base, irq_dir),
                       {"smp_affinity_list", "effective_affinity_list", "affinity_hint"},
                       entry.attrs, 1024U);
        if (entry.attrs.count > 0U) {
            section.affinity[section.affinity_count++] = entry;
        }
    }
}

void collect_pcie_interrupts(CollectorState& state, HostInterruptSection& section,
                             std::uint64_t now) noexcept {
    const PathBuf pci_base = make_path(state.options.sys_root, "bus/pci/devices");
    const DirListing devices = list_directory(pci_base.c_str());
    mark_status(state, HostSourceId::SysPci, pci_base.view(), devices.ok, devices.error, now);
    if (!devices.ok) {
        return;
    }
    for (std::uint16_t i = 0U; i < devices.count && section.pcie_count < HostFactCaps::pcie_devices;
         ++i) {
        HostPcieEntry entry{};
        entry.device.assign(devices.names[i].view());
        read_attr_list(
            join_path(pci_base, devices.names[i].view()),
            {"irq", "link/current_speed", "link/current_width", "link/max_speed", "link/max_width"},
            entry.attrs, 1024U);
        if (entry.attrs.count > 0U) {
            section.pcie[section.pcie_count++] = entry;
        }
    }
}

bool parse_interrupt_sources(CollectorState& state, HostInterruptSection& section,
                             std::uint64_t now) noexcept {
    const PathBuf interrupts_path = make_path(state.options.proc_root, "interrupts");
    ReadResult interrupts = read_file_text(interrupts_path.c_str(), state.scratch.data(),
                                           state.scratch.size(), 2U << 20);
    mark_status(state, HostSourceId::ProcInterrupts, interrupts_path.view(), interrupts.ok(),
                interrupts.error(), now);
    if (interrupts.ok()) {
        parse_interrupts_table(std::string_view(state.scratch.data(), interrupts.length),
                               section.interrupts);
    }
    const PathBuf softirqs_path = make_path(state.options.proc_root, "softirqs");
    ReadResult softirqs =
        read_file_text(softirqs_path.c_str(), state.scratch.data(), state.scratch.size(), 1U << 20);
    mark_status(state, HostSourceId::ProcSoftirqs, softirqs_path.view(), softirqs.ok(),
                softirqs.error(), now);
    if (softirqs.ok()) {
        parse_softirqs_table(std::string_view(state.scratch.data(), softirqs.length),
                             section.softirqs);
    }
    const bool irq_elapsed = state.irq_have_prev && now > state.irq_timestamp_ns;
    compute_rates(section.interrupts, state.previous_irq, state.irq_have_prev,
                  state.irq_timestamp_ns, now);
    compute_rates(section.softirqs, state.previous_soft, state.soft_have_prev,
                  state.soft_timestamp_ns, now);
    state.irq_have_prev = true;
    state.irq_timestamp_ns = now;
    update_previous(section.interrupts, state.previous_irq);
    state.soft_have_prev = true;
    state.soft_timestamp_ns = now;
    update_previous(section.softirqs, state.previous_soft);
    return irq_elapsed;
}

bool collect_interrupts_observe(CollectorState& state, std::uint64_t now_mono_ns) noexcept {
    HostInterruptSection& section = state.snapshot.interrupts;
    section = HostInterruptSection{};
    const bool elapsed = parse_interrupt_sources(state, section, now_mono_ns);
    collect_irq_affinity(state, section, now_mono_ns);
    collect_pcie_interrupts(state, section, now_mono_ns);
    return elapsed;
}

} // namespace nexigen::tools::host::detail
