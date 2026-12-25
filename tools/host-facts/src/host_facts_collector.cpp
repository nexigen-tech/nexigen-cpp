// nexigen::tools::host — shared collector orchestration and bounded helpers
// (change host-facts-layer; design D1/D3).
#include "nexigen/tools/host/host_facts_collector.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <string_view>

#include "host_facts_internal.hpp"

namespace nexigen::tools::host::detail {

namespace {

HostSourceError classify_errno(int error) noexcept {
    if (error == ENOENT || error == ENOTDIR) {
        return HostSourceError::Missing;
    }
    if (error == EACCES || error == EPERM) {
        return HostSourceError::Permission;
    }
    return HostSourceError::Transient;
}

} // namespace

ReadResult read_file_text(const char* path, char* buffer, std::size_t capacity,
                          std::size_t max_bytes) noexcept {
    ReadResult result{};
    if (capacity < 2U) {
        result.outcome = ReadOutcome::Transient;
        return result;
    }
    const std::size_t limit = std::min(capacity - 1U, max_bytes);
    buffer[0] = '\0';
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        result.outcome = errno == ENOENT || errno == ENOTDIR
                             ? ReadOutcome::Missing
                             : (errno == EACCES || errno == EPERM ? ReadOutcome::Permission
                                                                  : ReadOutcome::Transient);
        return result;
    }
    std::size_t length = 0U;
    while (length < limit) {
        const ssize_t got = ::read(fd, buffer + length, limit - length);
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            static_cast<void>(::close(fd));
            buffer[length] = '\0';
            result.outcome = ReadOutcome::Transient;
            result.length = length;
            return result;
        }
        if (got == 0) {
            break;
        }
        length += static_cast<std::size_t>(got);
    }
    static_cast<void>(::close(fd));
    buffer[length] = '\0';
    result.outcome = ReadOutcome::Ok;
    result.length = length;
    return result;
}

DirListing list_directory(const char* path) noexcept {
    DirListing listing{};
    DIR* const dir = ::opendir(path);
    if (dir == nullptr) {
        listing.error = classify_errno(errno);
        return listing;
    }
    listing.ok = true;
    listing.error = HostSourceError::None;
    while (struct dirent* const entry = ::readdir(dir)) {
        const std::string_view name(entry->d_name);
        if (name == "." || name == "..") {
            continue;
        }
        if (listing.count >= kDirCapacity) {
            continue;
        }
        FixedText<128> stored{};
        stored.assign(name);
        std::size_t position = listing.count;
        while (position > 0U && stored.view() < listing.names[position - 1U].view()) {
            listing.names[position] = listing.names[position - 1U];
            --position;
        }
        listing.names[position] = stored;
        ++listing.count;
    }
    static_cast<void>(::closedir(dir));
    return listing;
}

PathBuf make_path(std::string_view root, std::string_view relative) noexcept {
    PathBuf out;
    out.assign(root);
    if (!relative.empty()) {
        if (out.length > 0U && out.buffer[out.length - 1U] != '/') {
            out.append("/");
        }
        out.append(relative);
    }
    return out;
}

PathBuf join_path(const PathBuf& base, std::string_view child) noexcept {
    PathBuf out;
    out.assign(base.view());
    if (!child.empty()) {
        if (out.length > 0U && out.buffer[out.length - 1U] != '/') {
            out.append("/");
        }
        out.append(child);
    }
    return out;
}

std::string_view trim_view(std::string_view text) noexcept {
    while (!text.empty() &&
           (text.front() == ' ' || text.front() == '\t' || text.front() == '\r' ||
            text.front() == '\n' || text.front() == '\f' || text.front() == '\v')) {
        text.remove_prefix(1U);
    }
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r' ||
                             text.back() == '\n' || text.back() == '\f' || text.back() == '\v')) {
        text.remove_suffix(1U);
    }
    return text;
}

bool next_line(const char*& cursor, std::string_view& line) noexcept {
    if (*cursor == '\0') {
        return false;
    }
    const char* start = cursor;
    while (*cursor != '\0' && *cursor != '\n') {
        ++cursor;
    }
    const std::size_t size = static_cast<std::size_t>(cursor - start);
    line = std::string_view(start, size);
    if (*cursor == '\n') {
        ++cursor;
    }
    return true;
}

bool parse_u64(const char*& cursor, std::uint64_t& out) noexcept {
    while (*cursor == ' ' || *cursor == '\t') {
        ++cursor;
    }
    if (*cursor == '\0' || *cursor == '\n' || *cursor == ':') {
        return false;
    }
    char* end = nullptr;
    errno = 0;
    const unsigned long long value = std::strtoull(cursor, &end, 10);
    if (end == cursor || errno == ERANGE) {
        return false;
    }
    cursor = end;
    out = value;
    return true;
}

bool parse_u64_token(std::string_view text, std::uint64_t& out) noexcept {
    const std::string_view token = trim_view(text);
    if (token.empty()) {
        return false;
    }
    char* end = nullptr;
    errno = 0;
    const unsigned long long value = std::strtoull(token.data(), &end, 10);
    if (end == token.data() || errno == ERANGE) {
        return false;
    }
    out = static_cast<std::uint64_t>(value);
    return true;
}

bool parse_double(const char*& cursor, double& out) noexcept {
    while (*cursor == ' ' || *cursor == '\t') {
        ++cursor;
    }
    char* end = nullptr;
    errno = 0;
    const double value = std::strtod(cursor, &end);
    if (end == cursor || errno == ERANGE || !std::isfinite(value)) {
        return false;
    }
    cursor = end;
    out = value;
    return true;
}

bool parse_long_value(const char* text, long& out) noexcept {
    char* end = nullptr;
    errno = 0;
    const long value = std::strtol(text, &end, 10);
    if (end == text || errno == ERANGE) {
        return false;
    }
    out = value;
    return true;
}

long long parse_atoll(std::string_view text) noexcept {
    return std::strtoll(text.data(), nullptr, 10);
}

double parse_atof(std::string_view text) noexcept {
    return std::strtod(text.data(), nullptr);
}

int parse_atoi(std::string_view text) noexcept {
    return static_cast<int>(std::strtol(text.data(), nullptr, 10));
}

std::uint16_t parse_cpu_list(std::string_view text, int* out, std::size_t capacity) noexcept {
    std::size_t count = 0U;
    std::size_t position = 0U;
    while (position < text.size() && count < capacity) {
        std::size_t comma = text.find(',', position);
        if (comma == std::string_view::npos) {
            comma = text.size();
        }
        const std::string_view token = trim_view(text.substr(position, comma - position));
        const std::size_t dash = token.find('-');
        if (!token.empty()) {
            if (dash == std::string_view::npos) {
                out[count++] = parse_atoi(token);
            } else {
                const int first = parse_atoi(token.substr(0U, dash));
                const int last = parse_atoi(token.substr(dash + 1U));
                for (int cpu = first; cpu <= last && count < capacity; ++cpu) {
                    out[count++] = cpu;
                }
            }
        }
        position = comma + 1U;
    }
    if (count > 1U) {
        std::sort(out, out + count);
        std::size_t unique = 1U;
        for (std::size_t i = 1U; i < count; ++i) {
            if (out[i] != out[unique - 1U]) {
                out[unique++] = out[i];
            }
        }
        count = unique;
    }
    return static_cast<std::uint16_t>(count);
}

HostSourceStatus& status_for(CollectorState& state, HostSourceId id) noexcept {
    return state.snapshot.sources[host_source_index(id)];
}

void reset_statuses(CollectorState& state) noexcept {
    for (std::size_t index = 0U; index < kHostSourceCount; ++index) {
        const HostSourceDescriptor& descriptor = kHostSources[index];
        HostSourceStatus& status = state.snapshot.sources[index];
        status = HostSourceStatus{};
        status.id.assign(descriptor.id);
        const std::string_view root = std::string_view(descriptor.root) == "proc"
                                          ? std::string_view(state.options.proc_root)
                                          : std::string_view(state.options.sys_root);
        const PathBuf path = make_path(root, descriptor.path);
        status.path.assign(path.view());
        status.available = false;
        status.error = HostSourceError::Missing;
        status.last_update_mono_ns = 0;
    }
}

void mark_status(CollectorState& state, HostSourceId id, std::string_view path, bool available,
                 HostSourceError error, std::uint64_t now_mono_ns) noexcept {
    HostSourceStatus& status = status_for(state, id);
    status.path.assign(path);
    status.available = available;
    status.error = available ? HostSourceError::None : error;
    status.detail.clear();
    status.last_update_mono_ns = available ? now_mono_ns : 0U;
}

void append_warning(HostWarning* out, std::uint16_t& count, std::uint16_t capacity,
                    const HostWarning& warning) noexcept {
    if (count < capacity) {
        out[count++] = warning;
    }
}

} // namespace nexigen::tools::host::detail

namespace nexigen::tools::host {

HostFactsCollector::HostFactsCollector(HostFactsOptions options) : impl_(std::make_unique<Impl>()) {
    impl_->options = std::move(options);
    detail::reset_statuses(*impl_);
}

HostFactsCollector::~HostFactsCollector() = default;
HostFactsCollector::HostFactsCollector(HostFactsCollector&&) noexcept = default;
HostFactsCollector& HostFactsCollector::operator=(HostFactsCollector&&) noexcept = default;

const HostFactsOptions& HostFactsCollector::options() const noexcept {
    return impl_->options;
}

std::string HostFactsCollector::to_string() const {
    return "HostFactsCollector(proc_root=" + impl_->options.proc_root +
           ", sys_root=" + impl_->options.sys_root +
           ", rich=" + (impl_->options.enable_observe_rich ? "true" : "false") + ")";
}

namespace detail {
namespace {
std::uint64_t clock_mono_ns() noexcept {
    timespec now{};
    static_cast<void>(::clock_gettime(CLOCK_MONOTONIC_RAW, &now));
    return static_cast<std::uint64_t>(now.tv_sec) * 1000000000ULL +
           static_cast<std::uint64_t>(now.tv_nsec);
}
} // namespace
} // namespace detail

namespace {

bool cache_due(std::uint64_t last, std::uint64_t now, std::uint64_t interval) noexcept {
    if (last == 0U) {
        return true;
    }
    if (now < last) {
        return true;
    }
    return now - last >= interval;
}

void collect_bridge_fast(detail::CollectorState& impl, std::uint64_t now) noexcept {
    detail::collect_proc_stat(impl, now);
    detail::collect_proc_loadavg(impl, now);
    detail::collect_proc_meminfo(impl, now);
    detail::collect_proc_diskstats(impl, now);
    detail::collect_proc_net_dev(impl, now);
}

void collect_bridge_sensors(detail::CollectorState& impl, std::uint64_t now) noexcept {
    detail::collect_thermal(impl, false, now);
    detail::collect_hwmon(impl, false, now);
    detail::collect_power_supply(impl, false, now);
    detail::collect_rapl(impl, false, now);
}

void collect_rich_cpu(detail::CollectorState& impl, std::uint64_t now) noexcept {
    const bool refresh = cache_due(impl.last_cpu_mono_ns, now, impl.options.cpu_cache_interval_ns);
    impl.snapshot.cpu_refreshed = refresh;
    if (refresh) {
        detail::collect_cpu_observe(impl, now);
        impl.last_cpu_mono_ns = now;
    }
}

void collect_rich_interrupts(detail::CollectorState& impl, std::uint64_t now) noexcept {
    impl.snapshot.warning_count = 0U;
    const bool emit_rate_warnings = detail::collect_interrupts_observe(impl, now);
    if (!impl.options.evaluate_warnings) {
        return;
    }
    if (emit_rate_warnings) {
        evaluate_interrupt_warnings(impl.snapshot, impl.options.warning_thresholds(), now);
    }
    std::array<int, HostFactCaps::rt_cpus> rt_cpus{};
    const std::uint16_t rt_count = detail::collect_rt_cpus(impl, rt_cpus.data(), rt_cpus.size());
    evaluate_rt_overlap_warnings(impl.snapshot, rt_cpus.data(), rt_count, now);
}

void collect_rich_sensors(detail::CollectorState& impl, std::uint64_t now) noexcept {
    const bool refresh =
        cache_due(impl.last_sensor_mono_ns, now, impl.options.sensor_cache_interval_ns);
    impl.snapshot.sensors_refreshed = refresh;
    if (!refresh) {
        return;
    }
    detail::collect_thermal(impl, true, now);
    detail::collect_hwmon(impl, true, now);
    detail::collect_power_supply(impl, true, now);
    detail::collect_rapl(impl, true, now);
    detail::collect_edac(impl, now);
    detail::collect_pci_aer(impl, now);
    impl.sensor_warning_count = 0U;
    evaluate_sensor_warnings(impl.snapshot, impl.sensor_warnings.data(), impl.sensor_warning_count,
                             static_cast<std::uint16_t>(impl.sensor_warnings.size()), now);
    impl.last_sensor_mono_ns = now;
}

void collect_rich_inventory(detail::CollectorState& impl, std::uint64_t now) noexcept {
    const bool refresh =
        cache_due(impl.last_inventory_mono_ns, now, impl.options.inventory_cache_interval_ns);
    impl.snapshot.inventory_refreshed = refresh;
    if (!refresh) {
        return;
    }
    detail::collect_inventory_observe(impl, now);
    impl.last_inventory_mono_ns = now;
}

void append_cached_sensor_warnings(detail::CollectorState& impl) noexcept {
    if (!impl.options.evaluate_warnings) {
        return;
    }
    for (std::uint16_t i = 0U; i < impl.sensor_warning_count; ++i) {
        detail::append_warning(impl.snapshot.warnings.data(), impl.snapshot.warning_count,
                               static_cast<std::uint16_t>(impl.snapshot.warnings.size()),
                               impl.sensor_warnings[i]);
    }
}

} // namespace

const HostFactsSnapshot& HostFactsCollector::collect(std::uint64_t now_mono_ns) noexcept {
    Impl& impl = *impl_;
    const std::uint64_t now = now_mono_ns == 0U ? detail::clock_mono_ns() : now_mono_ns;
    impl.snapshot.generated_mono_ns = now;
    collect_bridge_fast(impl, now);
    if (!impl.options.enable_observe_rich) {
        collect_bridge_sensors(impl, now);
        impl.snapshot.cpu_refreshed = false;
        impl.snapshot.sensors_refreshed = false;
        impl.snapshot.inventory_refreshed = false;
        impl.snapshot.warning_count = 0U;
        return impl.snapshot;
    }
    collect_rich_cpu(impl, now);
    collect_rich_interrupts(impl, now);
    collect_rich_sensors(impl, now);
    collect_rich_inventory(impl, now);
    append_cached_sensor_warnings(impl);
    return impl.snapshot;
}

} // namespace nexigen::tools::host
