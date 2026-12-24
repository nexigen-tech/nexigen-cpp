// nexigen::tools::probe — bounded offline snapshot writer and streaming reader.
#pragma once

#include <cstdint>
#include <span>
#include <string>

#include <nexigen/core/result.hpp>

#include "nexigen/tools/probe/probe_snapshot_summary.hpp"

namespace nexigen::tools::probe {

/// @brief Offline record type values in the 16-byte record header.
inline constexpr std::uint16_t probe_offline_record_batch = 1;
inline constexpr std::uint16_t probe_offline_record_gap = 2;
inline constexpr std::uint16_t probe_offline_record_health = 3;

/// @brief Bounded atomic offline snapshot writer (temp + fsync + rename).
class ProbeOfflineWriter {
public:
    ProbeOfflineWriter() = default;
    ~ProbeOfflineWriter();
    ProbeOfflineWriter(const ProbeOfflineWriter&) = delete;
    ProbeOfflineWriter& operator=(const ProbeOfflineWriter&) = delete;

    /// @brief Open a temp file beside `path` with a 64-byte placeholder header.
    /// @param path Final snapshot target path.
    /// @param max_bytes Maximum total file bytes.
    /// @param max_samples Maximum records.
    /// @param max_payload_bytes Maximum accepted record payload.
    /// @return `Ok` or diagnostic.
    [[nodiscard]] nexigen::core::Result<void, std::string> open(const std::string& path,
                                                                std::uint64_t max_bytes,
                                                                std::uint32_t max_samples,
                                                                std::uint32_t max_payload_bytes);

    /// @brief Append one bounded, CRC-protected record.
    /// @param record_type `probe_offline_record_*`.
    /// @param flags Record flags.
    /// @param payload Encoded protocol payload bytes.
    /// @return `true` when written; `false` when a configured limit was reached
    ///         (limits flag set); error message on write failure.
    [[nodiscard]] nexigen::core::Result<bool, std::string>
    write_record(std::uint16_t record_type, std::uint16_t flags,
                 std::span<const std::uint8_t> payload);

    /// @brief Finalize header, fsync, close and atomically rename to target.
    /// @param limit_truncated Mark bit1 when a limit stopped capture.
    /// @return `Ok` or diagnostic (temp file removed on failure).
    [[nodiscard]] nexigen::core::Result<void, std::string> finalize(bool limit_truncated);

    /// @brief Close and remove the temporary file without creating target.
    void abort() noexcept;

    /// @brief Whether a record limit has been reached.
    [[nodiscard]] bool limit_reached() const noexcept { return limit_reached_; }
    /// @brief Number of records successfully written.
    [[nodiscard]] std::uint64_t records_written() const noexcept { return record_count_; }
    /// @brief Target path given to open.
    [[nodiscard]] const std::string& target_path() const noexcept { return target_path_; }

private:
    int fd_ = -1;
    std::string target_path_{};
    std::string temp_path_{};
    std::uint64_t max_bytes_ = 0;
    std::uint32_t max_samples_ = 0;
    std::uint32_t max_payload_bytes_ = 0;
    std::uint64_t file_size_ = 0;
    std::uint64_t record_count_ = 0;
    std::uint64_t payload_bytes_ = 0;
    std::int64_t created_mono_ns_ = 0;
    std::uint64_t created_utc_ns_ = 0;
    bool limit_reached_ = false;
};

/// @brief Stream-validate one offline snapshot and produce its summary.
/// @param path Snapshot path.
/// @param max_payload_bytes Configured payload bound (hard cap 65536).
/// @return Summary or diagnostic.
[[nodiscard]] nexigen::core::Result<ProbeSnapshotSummary, std::string>
inspect_probe_snapshot(const std::string& path, std::uint32_t max_payload_bytes = 65536U);

} // namespace nexigen::tools::probe
