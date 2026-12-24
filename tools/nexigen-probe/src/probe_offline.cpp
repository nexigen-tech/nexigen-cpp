// nexigen::tools::probe — bounded offline snapshot writer and streaming reader.
#include "nexigen/tools/probe/probe_offline.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <vector>

#include <nexigen/core/integrity/crc32c.hpp>
#include <nexigen/tools/probe/protocol/probe_codec.hpp>

namespace nexigen::tools::probe {

namespace {

constexpr std::size_t k_header_size = protocol::probe_offline_snapshot_header_encoded_size;
constexpr std::size_t k_record_header_size = protocol::probe_offline_record_header_encoded_size;
constexpr std::uint64_t k_hard_max_snapshot_file_bytes = 256ULL * 1024ULL * 1024ULL;

bool write_all(int fd, const void* data, std::size_t size) noexcept {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    std::size_t offset = 0;
    while (offset < size) {
        const ssize_t written = ::write(fd, bytes + offset, size - offset);
        if (written < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (written == 0) return false;
        offset += static_cast<std::size_t>(written);
    }
    return true;
}

bool read_exact(int fd, void* data, std::size_t size) noexcept {
    auto* bytes = static_cast<std::uint8_t*>(data);
    std::size_t offset = 0;
    while (offset < size) {
        const ssize_t got = ::read(fd, bytes + offset, size - offset);
        if (got < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (got == 0) return false;
        offset += static_cast<std::size_t>(got);
    }
    return true;
}

std::uint64_t align8(std::uint64_t value) noexcept {
    return (value + 7ULL) & ~7ULL;
}

std::int64_t monotonic_raw() noexcept {
    struct timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) return 0;
    return static_cast<std::int64_t>(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

std::uint64_t realtime_utc() noexcept {
    struct timespec ts{};
    if (::clock_gettime(CLOCK_REALTIME, &ts) != 0) return 0;
    return static_cast<std::uint64_t>(ts.tv_sec) * 1000000000ULL +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

bool valid_record_type(std::uint16_t record_type) noexcept {
    return record_type >= probe_offline_record_batch && record_type <= probe_offline_record_health;
}

bool write_record_parts(int fd, const protocol::ProbeOfflineRecordHeader& header,
                        std::span<const std::uint8_t> payload, std::uint64_t padded,
                        std::string& error) {
    std::array<std::uint8_t, k_record_header_size> header_bytes{};
    if (!protocol::encode_probe_offline_record_header(header_bytes, header)) {
        error = "offline snapshot: record header encode failed";
        return false;
    }
    if (!write_all(fd, header_bytes.data(), header_bytes.size())) {
        error = "offline snapshot: record header write failed";
        return false;
    }
    if (!payload.empty() && !write_all(fd, payload.data(), payload.size())) {
        error = "offline snapshot: payload write failed";
        return false;
    }
    if (padded > payload.size()) {
        std::array<std::uint8_t, 8> padding{};
        if (!write_all(fd, padding.data(), padded - payload.size())) {
            error = "offline snapshot: padding write failed";
            return false;
        }
    }
    return true;
}

std::string validate_snapshot_header(const protocol::ProbeOfflineSnapshotHeader& header,
                                     const std::array<std::uint8_t, k_header_size>& bytes) {
    if (header.magic != protocol::probe_offline_snapshot_magic) {
        return "offline inspect: bad magic";
    }
    if (header.format_version != 1U || header.header_size != k_header_size) {
        return "offline inspect: unsupported format version/header size";
    }
    if (header.schema_version != protocol::probe_schema_version) {
        return "offline inspect: unsupported schema version";
    }
    constexpr std::uint32_t known_flags = protocol::probe_offline_flag_complete |
                                          protocol::probe_offline_flag_limit_truncated |
                                          protocol::probe_offline_flag_utc_valid;
    if ((header.flags & ~known_flags) != 0U ||
        (header.flags & protocol::probe_offline_flag_complete) == 0U) {
        return "offline inspect: invalid snapshot flags";
    }
    if (core::integrity::crc32c(std::span<const std::uint8_t>(bytes).first(56)) !=
        header.header_crc32c) {
        return "offline inspect: header CRC mismatch";
    }
    return {};
}

std::string validate_record_fields(const protocol::ProbeOfflineRecordHeader& record,
                                   std::uint64_t index, std::uint32_t payload_limit) {
    if (!valid_record_type(record.record_type)) {
        return "offline inspect: unknown record type";
    }
    if (record.payload_size > payload_limit ||
        record.payload_size > protocol::probe_hard_max_payload_bytes) {
        return "offline inspect: record payload exceeds bound";
    }
    if (record.sequence != static_cast<std::uint32_t>(index + 1ULL)) {
        return "offline inspect: non-monotonic record sequence";
    }
    return {};
}

std::string validate_record_payload(std::uint16_t record_type,
                                    std::span<const std::uint8_t> payload) {
    if (record_type == probe_offline_record_batch) {
        protocol::ProbeBatch decoded{};
        return protocol::decode_probe_batch(payload, decoded)
                   ? std::string{}
                   : std::string("offline inspect: malformed batch record");
    }
    if (record_type == probe_offline_record_gap) {
        protocol::ProbeGapMarker decoded{};
        return protocol::decode_probe_gap_marker(payload, decoded)
                   ? std::string{}
                   : std::string("offline inspect: malformed gap record");
    }
    protocol::ProbeHealthStatus decoded{};
    return protocol::decode_probe_health_status(payload, decoded)
               ? std::string{}
               : std::string("offline inspect: malformed health record");
}

void count_record_type(std::uint16_t record_type, ProbeSnapshotSummary& summary) noexcept {
    if (record_type == probe_offline_record_batch) {
        ++summary.batch_records;
    } else if (record_type == probe_offline_record_gap) {
        ++summary.gap_records;
    } else {
        ++summary.health_records;
    }
}

std::string read_snapshot_record(int fd, std::uint64_t file_size, std::uint64_t& offset,
                                 std::uint64_t index, std::uint32_t payload_limit,
                                 std::vector<std::uint8_t>& payload_buffer,
                                 ProbeSnapshotSummary& summary,
                                 std::uint64_t& total_payload_bytes) {
    if (offset + k_record_header_size > file_size) {
        return "offline inspect: truncated record header";
    }
    std::array<std::uint8_t, k_record_header_size> record_bytes{};
    if (!read_exact(fd, record_bytes.data(), record_bytes.size())) {
        return "offline inspect: record header read failed";
    }
    offset += k_record_header_size;
    protocol::ProbeOfflineRecordHeader record{};
    if (!protocol::decode_probe_offline_record_header(record_bytes, record)) {
        return "offline inspect: malformed record header";
    }
    const std::string field_error = validate_record_fields(record, index, payload_limit);
    if (!field_error.empty()) return field_error;
    const std::uint64_t padded = align8(record.payload_size);
    if (offset + padded > file_size) {
        return "offline inspect: truncated record payload";
    }
    if (record.payload_size > 0U && !read_exact(fd, payload_buffer.data(), record.payload_size)) {
        return "offline inspect: payload read failed";
    }
    const auto payload_span =
        std::span<const std::uint8_t>(payload_buffer.data(), record.payload_size);
    if (core::integrity::crc32c(payload_span) != record.payload_crc32c) {
        return "offline inspect: record CRC mismatch";
    }
    if (padded > record.payload_size) {
        std::array<std::uint8_t, 8> padding{};
        if (!read_exact(fd, padding.data(), padded - record.payload_size)) {
            return "offline inspect: padding read failed";
        }
    }
    offset += padded;
    const std::string payload_error = validate_record_payload(record.record_type, payload_span);
    if (!payload_error.empty()) return payload_error;
    count_record_type(record.record_type, summary);
    total_payload_bytes += record.payload_size;
    return {};
}

} // namespace

ProbeOfflineWriter::~ProbeOfflineWriter() {
    abort();
}

core::Result<void, std::string> ProbeOfflineWriter::open(const std::string& path,
                                                         std::uint64_t max_bytes,
                                                         std::uint32_t max_samples,
                                                         std::uint32_t max_payload_bytes) {
    abort();
    if (path.empty()) {
        return std::unexpected("offline capture path is empty");
    }
    if (max_payload_bytes == 0U || max_payload_bytes > protocol::probe_hard_max_payload_bytes) {
        return std::unexpected("offline max_payload_bytes out of bounds");
    }
    target_path_ = path;
    temp_path_ = path + ".tmp." + std::to_string(static_cast<long long>(::getpid()));
    fd_ = ::open(temp_path_.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd_ < 0) {
        temp_path_.clear();
        return std::unexpected("offline snapshot: cannot create temp file: " +
                               std::string(std::strerror(errno)));
    }
    max_bytes_ = max_bytes;
    max_samples_ = max_samples;
    max_payload_bytes_ = max_payload_bytes;
    file_size_ = 0;
    record_count_ = 0;
    payload_bytes_ = 0;
    limit_reached_ = false;
    created_mono_ns_ = monotonic_raw();
    created_utc_ns_ = realtime_utc();
    std::array<std::uint8_t, k_header_size> placeholder{};
    if (!write_all(fd_, placeholder.data(), placeholder.size())) {
        const std::string error = "offline snapshot: header write failed";
        abort();
        return std::unexpected(error);
    }
    file_size_ = k_header_size;
    return {};
}

core::Result<bool, std::string>
ProbeOfflineWriter::write_record(std::uint16_t record_type, std::uint16_t flags,
                                 std::span<const std::uint8_t> payload) {
    if (fd_ < 0) return std::unexpected("offline snapshot: not open");
    if (!valid_record_type(record_type)) {
        return std::unexpected("offline snapshot: unknown record type");
    }
    if (payload.size() > max_payload_bytes_ ||
        payload.size() > protocol::probe_hard_max_payload_bytes) {
        return std::unexpected("offline snapshot: payload exceeds bound");
    }
    const std::uint64_t padded = align8(payload.size());
    const std::uint64_t record_bytes = k_record_header_size + padded;
    if ((max_samples_ != 0U && record_count_ >= max_samples_) ||
        (max_bytes_ != 0U && file_size_ + record_bytes > max_bytes_)) {
        limit_reached_ = true;
        return false;
    }
    protocol::ProbeOfflineRecordHeader header{};
    header.record_type = record_type;
    header.flags = flags;
    header.payload_size = static_cast<std::uint32_t>(payload.size());
    header.payload_crc32c = core::integrity::crc32c(payload);
    header.sequence = static_cast<std::uint32_t>(record_count_ + 1ULL);
    std::string error;
    if (!write_record_parts(fd_, header, payload, padded, error)) {
        return std::unexpected(error);
    }
    file_size_ += record_bytes;
    ++record_count_;
    payload_bytes_ += payload.size();
    return true;
}

core::Result<void, std::string> ProbeOfflineWriter::finalize(bool limit_truncated) {
    if (fd_ < 0) {
        return std::unexpected("offline snapshot: not open");
    }
    if (limit_truncated || limit_reached_) {
        limit_reached_ = true;
    }
    protocol::ProbeOfflineSnapshotHeader header{};
    header.magic = protocol::probe_offline_snapshot_magic;
    header.format_version = 1;
    header.header_size = static_cast<std::uint16_t>(k_header_size);
    header.schema_version = protocol::probe_schema_version;
    header.flags = protocol::probe_offline_flag_complete;
    if (limit_reached_) header.flags |= protocol::probe_offline_flag_limit_truncated;
    if (created_utc_ns_ != 0ULL) header.flags |= protocol::probe_offline_flag_utc_valid;
    header.created_mono_ns = created_mono_ns_;
    header.created_utc_ns = created_utc_ns_;
    header.record_count = record_count_;
    header.payload_bytes = payload_bytes_;
    header.max_bytes = max_bytes_;
    header.header_crc32c = 0;
    std::array<std::uint8_t, k_header_size> bytes{};
    if (!protocol::encode_probe_offline_snapshot_header(bytes, header)) {
        abort();
        return std::unexpected("offline snapshot: header encode failed");
    }
    header.header_crc32c = core::integrity::crc32c(std::span<const std::uint8_t>(bytes).first(56));
    if (!protocol::encode_probe_offline_snapshot_header(bytes, header)) {
        abort();
        return std::unexpected("offline snapshot: header encode failed");
    }
    if (::lseek(fd_, 0, SEEK_SET) != 0 || !write_all(fd_, bytes.data(), bytes.size()) ||
        ::fsync(fd_) != 0) {
        const std::string error = "offline snapshot: finalization failed";
        abort();
        return std::unexpected(error);
    }
    if (::close(fd_) != 0) {
        fd_ = -1;
        const std::string error = "offline snapshot: close failed";
        abort();
        return std::unexpected(error);
    }
    fd_ = -1;
    if (::rename(temp_path_.c_str(), target_path_.c_str()) != 0) {
        const std::string error = "offline snapshot: rename failed";
        abort();
        return std::unexpected(error);
    }
    temp_path_.clear();
    return {};
}

void ProbeOfflineWriter::abort() noexcept {
    if (fd_ >= 0) {
        static_cast<void>(::close(fd_));
        fd_ = -1;
    }
    if (!temp_path_.empty()) {
        static_cast<void>(::unlink(temp_path_.c_str()));
        temp_path_.clear();
    }
}

struct SnapshotHeaderInfo {
    int fd = -1;
    protocol::ProbeOfflineSnapshotHeader header{};
    std::uint64_t file_size = 0;
};

bool load_snapshot_header(const std::string& path, SnapshotHeaderInfo& info, std::string& error) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        error = "offline inspect: cannot open snapshot: " + std::string(std::strerror(errno));
        return false;
    }
    const auto fail = [&](std::string message) {
        static_cast<void>(::close(fd));
        error = std::move(message);
        return false;
    };
    struct stat stat_info{};
    if (::fstat(fd, &stat_info) != 0 || stat_info.st_size < static_cast<off_t>(k_header_size)) {
        return fail("offline inspect: truncated or unreadable header");
    }
    info.file_size = static_cast<std::uint64_t>(stat_info.st_size);
    if (info.file_size > k_hard_max_snapshot_file_bytes) {
        return fail("offline inspect: file exceeds hard size bound");
    }
    std::array<std::uint8_t, k_header_size> header_bytes{};
    if (!read_exact(fd, header_bytes.data(), header_bytes.size())) {
        return fail("offline inspect: truncated header");
    }
    if (!protocol::decode_probe_offline_snapshot_header(header_bytes, info.header)) {
        return fail("offline inspect: malformed header");
    }
    if (const std::string header_error = validate_snapshot_header(info.header, header_bytes);
        !header_error.empty()) {
        return fail(header_error);
    }
    if (info.header.max_bytes == 0U || info.file_size > info.header.max_bytes) {
        return fail("offline inspect: file exceeds header max_bytes");
    }
    if (info.header.record_count > (info.file_size - k_header_size) / k_record_header_size) {
        return fail("offline inspect: header record_count exceeds file bound");
    }
    info.fd = fd;
    return true;
}

core::Result<ProbeSnapshotSummary, std::string>
inspect_probe_snapshot(const std::string& path, std::uint32_t max_payload_bytes) {
    if (path.empty()) return std::unexpected("offline inspect: empty path");
    const std::uint32_t payload_limit =
        std::min<std::uint32_t>(max_payload_bytes, protocol::probe_hard_max_payload_bytes);
    SnapshotHeaderInfo info{};
    std::string error;
    if (!load_snapshot_header(path, info, error)) return std::unexpected(error);
    const auto& header = info.header;
    ProbeSnapshotSummary summary{};
    summary.format_version = header.format_version;
    summary.schema_version = header.schema_version;
    summary.flags = header.flags;
    summary.created_mono_ns = header.created_mono_ns;
    summary.created_utc_ns = header.created_utc_ns;
    summary.record_count = header.record_count;
    summary.payload_bytes = header.payload_bytes;
    summary.max_bytes = header.max_bytes;
    std::vector<std::uint8_t> payload_buffer(protocol::probe_hard_max_payload_bytes);
    std::uint64_t offset = k_header_size;
    std::uint64_t total_payload_bytes = 0;
    const auto fail = [&](std::string message) -> core::Result<ProbeSnapshotSummary, std::string> {
        static_cast<void>(::close(info.fd));
        info.fd = -1;
        return std::unexpected(std::move(message));
    };
    for (std::uint64_t index = 0; index < header.record_count; ++index) {
        if (const std::string record_error =
                read_snapshot_record(info.fd, info.file_size, offset, index, payload_limit,
                                     payload_buffer, summary, total_payload_bytes);
            !record_error.empty()) {
            return fail(record_error);
        }
    }
    if (offset != info.file_size) {
        return fail("offline inspect: trailing bytes after last record");
    }
    if (total_payload_bytes != header.payload_bytes) {
        return fail("offline inspect: payload byte count mismatch");
    }
    static_cast<void>(::close(info.fd));
    return summary;
}
} // namespace nexigen::tools::probe
