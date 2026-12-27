// nexigen::logging — rotation and writer-thread retention implementation
// (design.md D11 and bounded-retention design D2-D3). Consumer-thread only; the
// buffers come from the caller's pre-allocated scratch or fixed stack storage,
// and the path building/scanning never explicitly touches the heap.
#include <cerrno>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string_view>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <nexigen/core/result.hpp>
#include <nexigen/chrono/civil_time.hpp>
#include <nexigen/logging/file_sink.hpp>
#include <nexigen/logging/rotation_config.hpp>

namespace nexigen::logging::detail {

using namespace std::literals::string_view_literals;

namespace {

/// Append src into buf at *pos; false on overflow (nothing written).
[[nodiscard]] bool put(std::string_view src, char (&buf)[560], std::size_t& pos) noexcept {
    if (src.size() > sizeof buf - pos - 1) {
        return false;
    }
    std::memcpy(buf + pos, src.data(), src.size());
    pos += src.size();
    buf[pos] = '\0';
    return true;
}

/// Render the Custom-period label "epoch-<idx>" into buf; returns length or 0.
std::size_t put_epoch_label(std::int64_t value, char (&buf)[64]) noexcept {
    std::size_t out = 0;
    const bool neg = value < 0;
    std::uint64_t v =
        neg ? static_cast<std::uint64_t>(-(value + 1)) + 1ULL : static_cast<std::uint64_t>(value);
    char digits[24];
    std::size_t n = 0;
    do {
        digits[n++] = static_cast<char>('0' + (v % 10ULL));
        v /= 10ULL;
    } while (v != 0ULL);
    const std::size_t need = n + (neg ? 1U : 0U) + 6U; // + "epoch-"
    if (need > sizeof buf) {
        return 0;
    }
    for (std::string_view p = "epoch-"sv; const char c : p) {
        buf[out++] = c;
    }
    if (neg) {
        buf[out++] = '-';
    }
    while (n > 0) {
        buf[out++] = digits[--n];
    }
    buf[out] = '\0';
    return out;
}

/// Render `file_name` with an optional ".<segment>" suffix before its last
/// extension into `out` (max 255 bytes by config validation). Returns the
/// resulting length, or 0 when it would not fit (never truncates).
[[nodiscard]] std::size_t segment_name(std::string_view file_name, std::uint64_t segment,
                                       char (&out)[288]) noexcept {
    if (segment == 0U) {
        if (file_name.size() > sizeof out) {
            return 0;
        }
        std::memcpy(out, file_name.data(), file_name.size());
        out[file_name.size()] = '\0';
        return file_name.size();
    }
    char digits[24];
    const auto converted = std::to_chars(digits, digits + sizeof digits, segment);
    if (converted.ec != std::errc{}) {
        return 0;
    }
    const std::size_t digit_len = static_cast<std::size_t>(converted.ptr - digits);
    const std::size_t dot = file_name.rfind('.');
    const bool has_extension = dot != std::string_view::npos && dot != 0U;
    const std::size_t stem_len = has_extension ? dot : file_name.size();
    const std::size_t ext_len = has_extension ? file_name.size() - dot : 0U;
    const std::size_t need = stem_len + 1U + digit_len + ext_len;
    if (need >= sizeof out) {
        return 0;
    }
    std::size_t pos = 0;
    std::memcpy(out + pos, file_name.data(), stem_len);
    pos += stem_len;
    out[pos++] = '.';
    std::memcpy(out + pos, digits, digit_len);
    pos += digit_len;
    if (has_extension) {
        std::memcpy(out + pos, file_name.data() + dot, ext_len);
        pos += ext_len;
    }
    out[pos] = '\0';
    return pos;
}

/// Validate the caller-supplied path inputs once (never NUL-terminated here).
[[nodiscard]] bool validate_segment_request(std::string_view base_dir,
                                            std::string_view file_name) noexcept {
    return !base_dir.empty() && !file_name.empty() && base_dir.size() <= 511U &&
           file_name.size() <= 255U && base_dir.find('\0') == std::string_view::npos &&
           file_name.find('\0') == std::string_view::npos;
}

/// mkdirat with the steady-state EEXIST tolerance; other errno -> SystemError.
[[nodiscard]] core::Status ensure_directory(const char* path) noexcept {
    if (::mkdirat(AT_FDCWD, path, 0755) != 0 && errno != EEXIST) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

/// Stage the base directory into scratch.file and create it if missing.
[[nodiscard]] core::Status prepare_base_directory(std::string_view base_dir,
                                                  RotationScratch& scratch) noexcept {
    std::size_t bpos = 0;
    if (!put(base_dir, scratch.file, bpos)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return ensure_directory(scratch.file);
}

/// Render "<base_dir>[/<label>]" into scratch.dir (label only when rotating).
[[nodiscard]] core::Status build_rotation_dir(RotationSchedule kind, std::uint64_t custom_ns,
                                              std::int64_t utc_ns, std::string_view base_dir,
                                              RotationScratch& scratch) noexcept {
    std::size_t pos = 0;
    if (!put(base_dir, scratch.dir, pos)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (kind == RotationSchedule::None) {
        return {};
    }
    char label[64];
    const std::size_t label_len = period_label(kind, custom_ns, utc_ns, label);
    if (label_len == 0U || !put("/"sv, scratch.dir, pos) ||
        !put(std::string_view(label, label_len), scratch.dir, pos)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

/// Render "<dir>/<effective_name>" into scratch.file.
[[nodiscard]] bool build_segment_file(RotationScratch& scratch, const char (&effective_name)[288],
                                      std::size_t effective_len) noexcept {
    std::size_t fpos = 0;
    return put(std::string_view(scratch.dir), scratch.file, fpos) &&
           put("/"sv, scratch.file, fpos) &&
           put(std::string_view(effective_name, effective_len), scratch.file, fpos);
}

/// Open the staged path for append, creating it if absent.
[[nodiscard]] core::Status open_append(const char* path, int& fd_out) noexcept {
    const int fd = ::openat(AT_FDCWD, path, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    fd_out = fd;
    return {};
}

} // namespace

std::int64_t period_key(RotationSchedule kind, std::uint64_t custom_ns,
                        std::int64_t utc_ns) noexcept {
    switch (kind) {
        case RotationSchedule::Hourly: {
            // Same civil decomposition the labels use, so key changes and
            // visible boundaries cannot disagree.
            const chrono::CivilTime ct = chrono::civil_from_utc_ns(utc_ns);
            return chrono::days_from_utc_ns(utc_ns) * 24 + static_cast<std::int64_t>(ct.hour);
        }
        case RotationSchedule::Daily:  return chrono::days_from_utc_ns(utc_ns);
        case RotationSchedule::Custom: {
            if (custom_ns == 0ULL) {
                return 0; // config error is surfaced at initialize(); stay monotone
            }
            const std::uint64_t u = static_cast<std::uint64_t>(utc_ns); // UTC >= epoch in practice
            return static_cast<std::int64_t>(u / custom_ns);
        }
        case RotationSchedule::None:
        default:                     return 0;
    }
}

std::size_t period_label(RotationSchedule kind, std::uint64_t custom_ns, std::int64_t utc_ns,
                         char (&buf)[64]) noexcept {
    buf[0] = '\0';
    switch (kind) {
        case RotationSchedule::Hourly:
        case RotationSchedule::Daily:  {
            char iso[31];
            chrono::format_utc_iso8601_ns(utc_ns, iso);
            // Hourly: "YYYY-MM-DDTHH" (13 chars); Daily: "YYYY-MM-DD" (10).
            const std::size_t len = (kind == RotationSchedule::Hourly) ? 13U : 10U;
            std::memcpy(buf, iso, len);
            buf[len] = '\0';
            return len;
        }
        case RotationSchedule::Custom:
            return put_epoch_label(period_key(kind, custom_ns, utc_ns), buf);
        case RotationSchedule::None:
        default:                     return 0;
    }
}

core::Status open_period(RotationSchedule kind, std::uint64_t custom_ns, std::int64_t utc_ns,
                         std::string_view base_dir, std::string_view file_name,
                         RotationScratch& scratch, int& fd_out) noexcept {
    return open_segment(kind, custom_ns, utc_ns, base_dir, file_name, 0U, scratch, fd_out);
}

core::Status open_segment(RotationSchedule kind, std::uint64_t custom_ns, std::int64_t utc_ns,
                          std::string_view base_dir, std::string_view file_name,
                          std::uint64_t segment, RotationScratch& scratch, int& fd_out) noexcept {
    fd_out = -1;
    if (!validate_segment_request(base_dir, file_name)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }

    char effective_name[288];
    const std::size_t effective_len = segment_name(file_name, segment, effective_name);
    if (effective_len == 0U) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }

    // Ensure the base directory itself exists first (fresh deployment root;
    // EEXIST covers steady state). scratch.file is reused for the NUL-staged
    // base path — it is rebuilt in place below anyway.
    if (const core::Status base = prepare_base_directory(base_dir, scratch); !base) {
        return base;
    }

    // Directory: base_dir, or base_dir/<label> when rotating.
    if (const core::Status directory =
            build_rotation_dir(kind, custom_ns, utc_ns, base_dir, scratch);
        !directory) {
        return directory;
    }
    if (const core::Status created = ensure_directory(scratch.dir); !created) {
        return created;
    }

    // File: <dir>/<effective_name>, staged in the second fixed buffer.
    if (!build_segment_file(scratch, effective_name, effective_len)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return open_append(scratch.file, fd_out);
}

bool FileSink::parse_segment_number(std::string_view digits, std::uint64_t& out) noexcept {
    if (digits.empty() || digits.front() < '1' || digits.front() > '9') {
        return false;
    }
    std::uint64_t value = 0;
    for (const char c : digits) {
        if (c < '0' || c > '9') {
            return false;
        }
        const std::uint64_t digit = static_cast<std::uint64_t>(c - '0');
        if (value > (std::numeric_limits<std::uint64_t>::max() - digit) / 10ULL) {
            return false;
        }
        value = value * 10ULL + digit;
    }
    out = value;
    return true;
}

bool FileSink::candidate_name_matches(std::string_view configured, std::string_view name,
                                      std::uint64_t& segment) noexcept {
    if (configured == name) {
        segment = 0U;
        return true;
    }
    const std::size_t dot = configured.rfind('.');
    const bool has_extension = dot != std::string_view::npos && dot != 0U;
    const std::size_t stem_len = has_extension ? dot : configured.size();
    const std::size_t ext_len = has_extension ? configured.size() - dot : 0U;
    if (name.size() <= stem_len + 1U + ext_len ||
        name.substr(0U, stem_len) != configured.substr(0U, stem_len) || name[stem_len] != '.') {
        return false;
    }
    const std::size_t digit_end = name.size() - ext_len;
    if (has_extension && name.substr(digit_end) != configured.substr(dot)) {
        return false;
    }
    return parse_segment_number(name.substr(stem_len + 1U, digit_end - stem_len - 1U), segment);
}

bool FileSink::decimal_field(std::string_view text, std::size_t pos, std::size_t len,
                             std::uint32_t& out) noexcept {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < len; ++i) {
        const char c = text[pos + i];
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10U + static_cast<std::uint32_t>(c - '0');
    }
    out = value;
    return true;
}

bool FileSink::iso_date_fields(std::string_view name, std::uint32_t& year, std::uint32_t& month,
                               std::uint32_t& day) noexcept {
    if (name.size() < 10U || name[4] != '-' || name[7] != '-') {
        return false;
    }
    if (!decimal_field(name, 0U, 4U, year) || !decimal_field(name, 5U, 2U, month) ||
        !decimal_field(name, 8U, 2U, day)) {
        return false;
    }
    return month >= 1U && month <= 12U && day >= 1U && day <= 31U;
}

bool FileSink::iso_period_key(RotationSchedule kind, std::string_view name,
                              std::int64_t& key_out) noexcept {
    const std::size_t expected = kind == RotationSchedule::Hourly ? 13U : 10U;
    if (name.size() != expected) {
        return false;
    }
    std::uint32_t year = 0;
    std::uint32_t month = 0;
    std::uint32_t day = 0;
    std::uint32_t hour = 0;
    if (!iso_date_fields(name, year, month, day)) {
        return false;
    }
    std::uint64_t key = (static_cast<std::uint64_t>(year) * 100ULL + month) * 100ULL + day;
    if (kind == RotationSchedule::Hourly) {
        if (name[10] != 'T' || !decimal_field(name, 11U, 2U, hour) || hour > 23U) {
            return false;
        }
        key = key * 100ULL + hour;
    }
    key_out = static_cast<std::int64_t>(key);
    return true;
}

bool FileSink::bounded_magnitude(std::string_view digits, std::uint64_t limit,
                                 std::uint64_t& out) noexcept {
    if (digits.empty() || (digits.front() == '0' && digits.size() > 1U) || digits.front() < '0' ||
        digits.front() > '9') {
        return false;
    }
    std::uint64_t magnitude = 0;
    for (const char c : digits) {
        if (c < '0' || c > '9') {
            return false;
        }
        const std::uint64_t digit = static_cast<std::uint64_t>(c - '0');
        if (magnitude > (limit - digit) / 10ULL) {
            return false;
        }
        magnitude = magnitude * 10ULL + digit;
    }
    out = magnitude;
    return true;
}

bool FileSink::custom_period_key(std::string_view name, std::int64_t& key_out) noexcept {
    if (name.size() <= 6U || name.substr(0U, 6U) != "epoch-") {
        return false;
    }
    std::string_view rest = name.substr(6U);
    const bool negative = rest.front() == '-';
    if (negative) {
        rest.remove_prefix(1U);
    }
    constexpr std::uint64_t positive_limit =
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    constexpr std::uint64_t negative_limit = positive_limit + 1ULL;
    const std::uint64_t limit = negative ? negative_limit : positive_limit;
    std::uint64_t magnitude = 0;
    if (!bounded_magnitude(rest, limit, magnitude)) {
        return false;
    }
    if (negative && magnitude == 0ULL) {
        return false;
    }
    if (negative) {
        key_out = magnitude == negative_limit ? std::numeric_limits<std::int64_t>::min()
                                              : -static_cast<std::int64_t>(magnitude);
    } else {
        key_out = static_cast<std::int64_t>(magnitude);
    }
    return true;
}

void FileSink::join_path(const char* dir, std::string_view name, char (&out)[1024]) noexcept {
    const std::size_t dir_len = std::strlen(dir);
    std::memcpy(out, dir, dir_len);
    out[dir_len] = '/';
    std::memcpy(out + dir_len + 1U, name.data(), name.size());
    out[dir_len + 1U + name.size()] = '\0';
}

FileSink::ActiveFileIdentity FileSink::active_file_identity() const noexcept {
    ActiveFileIdentity active{};
    struct stat st{};
    if (::fstat(fd_, &st) != 0) {
        return active;
    }
    active.valid = true;
    active.dev = st.st_dev;
    active.ino = st.st_ino;
    active.size = st.st_size > 0 ? static_cast<std::uint64_t>(st.st_size) : 0ULL;
    return active;
}

bool FileSink::is_active_file(const struct stat& st, const char* path,
                              const ActiveFileIdentity& active) const noexcept {
    if (active.valid && st.st_dev == active.dev && st.st_ino == active.ino) {
        return true;
    }
    return paths_.file[0] != '\0' && std::strcmp(path, paths_.file) == 0;
}

bool FileSink::candidate_precedes(const struct stat& st, std::int64_t period_key,
                                  std::uint64_t segment,
                                  const RetentionCandidate& current) noexcept {
    if (!current.valid) {
        return true;
    }
    if (st.st_mtim.tv_sec != current.mtime_sec) {
        return st.st_mtim.tv_sec < current.mtime_sec;
    }
    if (st.st_mtim.tv_nsec != current.mtime_nsec) {
        return st.st_mtim.tv_nsec < current.mtime_nsec;
    }
    if (period_key != current.period_key) {
        return period_key < current.period_key;
    }
    return segment < current.segment;
}

void FileSink::consider_candidate(RetentionTotals& totals, const struct stat& st, const char* path,
                                  std::int64_t period_key, std::uint64_t segment) noexcept {
    if (!candidate_precedes(st, period_key, segment, totals.oldest)) {
        return;
    }
    const std::size_t len = std::strlen(path);
    std::memcpy(totals.oldest.path, path, len + 1U);
    totals.oldest.mtime_sec = static_cast<std::int64_t>(st.st_mtim.tv_sec);
    totals.oldest.mtime_nsec = static_cast<std::int64_t>(st.st_mtim.tv_nsec);
    totals.oldest.period_key = period_key;
    totals.oldest.segment = segment;
    totals.oldest.valid = true;
}

bool FileSink::scan_candidate_entry(const char* dir_path, std::string_view name,
                                    std::int64_t period_key, const ActiveFileIdentity& active,
                                    RetentionTotals& totals) const noexcept {
    std::uint64_t segment = 0;
    if (!candidate_name_matches(std::string_view(settings_.file_name, settings_.file_name_len),
                                name, segment)) {
        return true;
    }
    char path[1024];
    join_path(dir_path, name, path);
    struct stat st{};
    if (::lstat(path, &st) != 0) {
        return errno == ENOENT;
    }
    if (!S_ISREG(st.st_mode)) {
        return true; // symlinks, directories, and special files are foreign
    }
    const bool active_match = is_active_file(st, path, active);
    if (active.valid && active_match) {
        return true; // counted from the active descriptor's fstat
    }
    ++totals.count;
    totals.bytes += static_cast<std::uint64_t>(st.st_size);
    if (!active_match) {
        consider_candidate(totals, st, path, period_key, segment);
    }
    return true;
}

bool FileSink::scan_candidate_dir(const char* dir_path, std::int64_t period_key,
                                  const ActiveFileIdentity& active,
                                  RetentionTotals& totals) const noexcept {
    DIR* const dir = ::opendir(dir_path);
    if (dir == nullptr) {
        return false;
    }
    for (;;) {
        errno = 0;
        const dirent* const entry = ::readdir(dir);
        if (entry == nullptr) {
            const int read_errno = errno;
            static_cast<void>(::closedir(dir));
            return read_errno == 0;
        }
        const std::string_view name{entry->d_name};
        if (name == "." || name == "..") {
            continue;
        }
        if (!scan_candidate_entry(dir_path, name, period_key, active, totals)) {
            static_cast<void>(::closedir(dir));
            return false;
        }
    }
}

bool FileSink::scan_period_entries(const char* base_dir, const ActiveFileIdentity& active,
                                   RetentionTotals& totals) const noexcept {
    DIR* const dir = ::opendir(base_dir);
    if (dir == nullptr) {
        return false;
    }
    for (;;) {
        errno = 0;
        const dirent* const entry = ::readdir(dir);
        if (entry == nullptr) {
            const int read_errno = errno;
            static_cast<void>(::closedir(dir));
            return read_errno == 0;
        }
        const std::string_view name{entry->d_name};
        if (name == "." || name == "..") {
            continue;
        }
        std::int64_t period_key = 0;
        const bool recognized = settings_.kind == RotationSchedule::Custom
                                    ? custom_period_key(name, period_key)
                                    : iso_period_key(settings_.kind, name, period_key);
        if (!recognized) {
            continue;
        }
        char dir_path[1024];
        join_path(base_dir, name, dir_path);
        struct stat st{};
        if (::lstat(dir_path, &st) != 0) {
            static_cast<void>(::closedir(dir));
            return false;
        }
        if (!S_ISDIR(st.st_mode)) {
            continue;
        }
        if (!scan_candidate_dir(dir_path, period_key, active, totals)) {
            static_cast<void>(::closedir(dir));
            return false;
        }
    }
}

bool FileSink::scan_retention_totals(const ActiveFileIdentity& active,
                                     RetentionTotals& totals) const noexcept {
    char base[1024];
    std::memcpy(base, settings_.base_dir, settings_.base_len);
    base[settings_.base_len] = '\0';
    if (settings_.kind == RotationSchedule::None) {
        return scan_candidate_dir(base, 0, active, totals);
    }
    return scan_period_entries(base, active, totals);
}

bool FileSink::retention_exceeded(const RetentionTotals& totals) const noexcept {
    if (settings_.max_files != 0U && totals.count > settings_.max_files) {
        return true;
    }
    return settings_.max_total_bytes != 0U && totals.bytes > settings_.max_total_bytes;
}

void FileSink::prune_retention() noexcept {
    if (settings_.max_files == 0U && settings_.max_total_bytes == 0U) {
        return;
    }
    const ActiveFileIdentity active = active_file_identity();
    for (;;) {
        RetentionTotals totals{};
        if (active.valid) {
            totals.count = 1U;
            totals.bytes = active.size;
        }
        if (!scan_retention_totals(active, totals)) {
            pending_write_error_ = 1U;
            return;
        }
        if (!retention_exceeded(totals) || !totals.oldest.valid) {
            return;
        }
        if (::unlink(totals.oldest.path) == 0) {
            continue;
        }
        pending_write_error_ = 1U;
        return;
    }
}

} // namespace nexigen::logging::detail

namespace nexigen::logging {

std::string FileLogPolicy::to_string() const {
    return "FileLogPolicy(rotation=" + rotation_.to_string() +
           ", max_file_size_bytes=" + std::to_string(max_file_size_bytes_) +
           ", max_files=" + std::to_string(max_files_) +
           ", max_total_bytes=" + std::to_string(max_total_bytes_) + ")";
}

} // namespace nexigen::logging
