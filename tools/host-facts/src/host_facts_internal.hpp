// nexigen::tools::host — internal shared parser/collector plumbing.
#pragma once

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#include "nexigen/tools/host/host_fact_types.hpp"
#include "nexigen/tools/host/host_facts_collector.hpp"
#include "nexigen/tools/host/host_source_registry.hpp"

namespace nexigen::tools::host::detail {

inline constexpr std::size_t kPathCapacity = 2048U;
inline constexpr std::size_t kDirCapacity = 128U;
inline constexpr std::size_t kScratchCapacity = 2U << 20U;

/// @brief Fixed path builder avoiding heap allocation on the sample path.
struct PathBuf {
    std::array<char, kPathCapacity> buffer{};
    std::size_t length{0};

    PathBuf() noexcept { buffer[0] = '\0'; }

    void assign(std::string_view text) noexcept {
        length = text.size() < (kPathCapacity - 1U) ? text.size() : (kPathCapacity - 1U);
        if (length > 0U) {
            std::memcpy(buffer.data(), text.data(), length);
        }
        buffer[length] = '\0';
    }
    void append(std::string_view text) noexcept {
        const std::size_t room = (kPathCapacity - 1U) - length;
        const std::size_t take = text.size() < room ? text.size() : room;
        if (take > 0U) {
            std::memcpy(buffer.data() + length, text.data(), take);
            length += take;
        }
        buffer[length] = '\0';
    }
    [[nodiscard]] const char* c_str() const noexcept { return buffer.data(); }
    [[nodiscard]] std::string_view view() const noexcept {
        return std::string_view(buffer.data(), length);
    }
};

/// @brief Read classification matching observe/bridge degradation classes.
enum class ReadOutcome : std::uint8_t { Ok, Missing, Permission, Transient };

/// @brief Result of one bounded read-only file load.
struct ReadResult {
    ReadOutcome outcome{ReadOutcome::Missing};
    std::size_t length{0};

    [[nodiscard]] bool ok() const noexcept { return outcome == ReadOutcome::Ok; }
    [[nodiscard]] HostSourceError error() const noexcept {
        switch (outcome) {
            case ReadOutcome::Ok:         return HostSourceError::None;
            case ReadOutcome::Missing:    return HostSourceError::Missing;
            case ReadOutcome::Permission: return HostSourceError::Permission;
            case ReadOutcome::Transient:  return HostSourceError::Transient;
        }
        return HostSourceError::Transient;
    }
};

/// @brief Bounded sorted directory listing.
struct DirListing {
    bool ok{false};
    HostSourceError error{HostSourceError::Missing};
    std::uint16_t count{0};
    std::array<FixedText<128>, kDirCapacity> names{};
};

/// @brief Trim surrounding whitespace (space/tab/CR/LF/FF/VT).
[[nodiscard]] std::string_view trim_view(std::string_view text) noexcept;

/// @brief Read a file with O_RDONLY|O_CLOEXEC into a caller buffer.
ReadResult read_file_text(const char* path, char* buffer, std::size_t capacity,
                          std::size_t max_bytes) noexcept;

/// @brief Read a file into a buffer and return its trimmed content.
template <std::size_t N>
[[nodiscard]] bool read_trimmed_file(const PathBuf& path, FixedText<N>& out,
                                     std::size_t max_bytes = 4096U) noexcept {
    std::array<char, 4097> buffer{};
    const std::size_t capacity = std::min(buffer.size(), max_bytes + 1U);
    const ReadResult result =
        read_file_text(path.c_str(), buffer.data(), capacity, std::min(max_bytes, capacity - 1U));
    if (!result.ok()) {
        return false;
    }
    const std::string_view content(buffer.data(), result.length);
    out.assign(trim_view(content));
    return true;
}

/// @brief List a directory into a bounded sorted listing.
DirListing list_directory(const char* path) noexcept;

/// @brief Build a root-relative path.
PathBuf make_path(std::string_view root, std::string_view relative) noexcept;
PathBuf join_path(const PathBuf& base, std::string_view child) noexcept;

/// @brief Text helpers.
[[nodiscard]] bool next_line(const char*& cursor, std::string_view& line) noexcept;
[[nodiscard]] bool parse_u64(const char*& cursor, std::uint64_t& out) noexcept;
[[nodiscard]] bool parse_u64_token(std::string_view text, std::uint64_t& out) noexcept;
[[nodiscard]] bool parse_double(const char*& cursor, double& out) noexcept;
[[nodiscard]] bool parse_long_value(const char* text, long& out) noexcept;
[[nodiscard]] long long parse_atoll(std::string_view text) noexcept;
[[nodiscard]] double parse_atof(std::string_view text) noexcept;
[[nodiscard]] int parse_atoi(std::string_view text) noexcept;

/// @brief Parse a CPU list ("0-3,5") into a sorted unique bounded array.
std::uint16_t parse_cpu_list(std::string_view text, int* out, std::size_t capacity) noexcept;

/// @brief Per-index CPU counter accumulator for bridge delta usage.
struct HostCpuCounters {
    bool valid{false};
    std::uint64_t total{0};
    std::uint64_t idle{0};
    std::uint64_t user{0};
    std::uint64_t nice{0};
    std::uint64_t system{0};
    std::uint64_t iowait{0};
    std::uint64_t irq{0};
    std::uint64_t softirq{0};
    std::uint64_t steal{0};
};

/// @brief Previous interrupt row state kept across samples.
struct PreviousInterruptRow {
    FixedText<384> key{};
    std::uint16_t cpu_count{0};
    std::array<std::uint64_t, HostFactCaps::interrupt_cpus> counts{};
};

struct PreviousInterruptRows {
    std::uint16_t count{0};
    std::array<PreviousInterruptRow, HostFactCaps::interrupt_rows> rows{};
};

/// @brief Shared collector state definition (pimpl target).
struct CollectorState {
    HostFactsOptions options{};
    HostFactsSnapshot snapshot{};
    std::array<HostCpuCounters, HostFactCaps::bridge_cpu_details + 1U> previous_cpu{};
    bool irq_have_prev{false};
    std::uint64_t irq_timestamp_ns{0};
    PreviousInterruptRows previous_irq{};
    bool soft_have_prev{false};
    std::uint64_t soft_timestamp_ns{0};
    PreviousInterruptRows previous_soft{};
    std::uint64_t last_cpu_mono_ns{0};
    std::uint64_t last_sensor_mono_ns{0};
    std::uint64_t last_inventory_mono_ns{0};
    std::uint16_t sensor_warning_count{0};
    std::array<HostWarning, 512U> sensor_warnings{};
    std::array<char, kScratchCapacity> scratch{};
};

/// @brief Source status access.
[[nodiscard]] HostSourceStatus& status_for(CollectorState& state, HostSourceId id) noexcept;
void reset_statuses(CollectorState& state) noexcept;
void mark_status(CollectorState& state, HostSourceId id, std::string_view path, bool available,
                 HostSourceError error, std::uint64_t now_mono_ns) noexcept;

/// @brief Parse procfs bridge/source groups.
void collect_proc_stat(CollectorState& state, std::uint64_t now_mono_ns) noexcept;
void collect_proc_loadavg(CollectorState& state, std::uint64_t now_mono_ns) noexcept;
void collect_proc_meminfo(CollectorState& state, std::uint64_t now_mono_ns) noexcept;
void collect_proc_diskstats(CollectorState& state, std::uint64_t now_mono_ns) noexcept;
void collect_proc_net_dev(CollectorState& state, std::uint64_t now_mono_ns) noexcept;

/// @brief Observe CPU/interrupt/inventory sections.
void collect_cpu_observe(CollectorState& state, std::uint64_t now_mono_ns) noexcept;
bool collect_interrupts_observe(CollectorState& state, std::uint64_t now_mono_ns) noexcept;
void collect_inventory_observe(CollectorState& state, std::uint64_t now_mono_ns) noexcept;

/// @brief Sensor parsers shared between bridge min mode and observe rich mode.
void collect_thermal(CollectorState& state, bool rich, std::uint64_t now_mono_ns) noexcept;
void collect_hwmon(CollectorState& state, bool rich, std::uint64_t now_mono_ns) noexcept;
void collect_power_supply(CollectorState& state, bool rich, std::uint64_t now_mono_ns) noexcept;
void collect_rapl(CollectorState& state, bool rich, std::uint64_t now_mono_ns) noexcept;
void collect_edac(CollectorState& state, std::uint64_t now_mono_ns) noexcept;
void collect_pci_aer(CollectorState& state, std::uint64_t now_mono_ns) noexcept;

/// @brief Collect RT CPU list from options and proc task trees.
std::uint16_t collect_rt_cpus(const CollectorState& state, int* out, std::size_t capacity) noexcept;

/// @brief Append a warning to a bounded warning list.
void append_warning(HostWarning* out, std::uint16_t& count, std::uint16_t capacity,
                    const HostWarning& warning) noexcept;

} // namespace nexigen::tools::host::detail

namespace nexigen::tools::host {

struct HostFactsCollector::Impl final : detail::CollectorState {};

} // namespace nexigen::tools::host
