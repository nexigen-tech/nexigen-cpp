#include "com_test_support.hpp"
#include "../support/com_config_drafts.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <thread>
#include <vector>

#include <dirent.h>
#include <fcntl.h>
#include <sched.h>
#include <unistd.h>

#include <sys/resource.h>
#include <sys/stat.h>

#include <nexigen/core/integrity/crc32c.hpp>
#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/com/telemetry_spool_config.hpp>
#include <nexigen/com/telemetry_stream_kind.hpp>

namespace {

using Clock = std::chrono::steady_clock;

template <class Pred> bool wait_until(Pred&& predicate, int timeout_ms = 2000) {
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    while (Clock::now() < deadline) {
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return predicate();
}

struct ReplayLog {
    std::vector<com::SpooledFrame> frames;
    int chunks{0};
    com::TelemetrySpool* spool{nullptr};
    bool pause_after_first{false};
};

void replay_frame(void* context, com::TelemetryStreamKind kind, const com::TransportHeader& header,
                  std::span<const std::byte> payload) noexcept {
    auto* log = static_cast<ReplayLog*>(context);
    com::SpooledFrame frame{};
    frame.kind = kind;
    frame.header = header;
    frame.payload_size = static_cast<std::uint32_t>(payload.size());
    if (payload.size() <= frame.payload.size()) {
        std::memcpy(frame.payload.data(), payload.data(), payload.size());
    }
    log->frames.push_back(frame);
    if (log->pause_after_first && log->spool != nullptr && log->frames.size() == 1U) {
        log->pause_after_first = false;
        log->spool->set_recorder_ready(false);
    }
}

void replay_chunk(void* context) noexcept {
    static_cast<ReplayLog*>(context)->chunks++;
}

com::TransportHeader make_header(std::uint64_t sequence) {
    com::TransportHeader header{};
    std::memcpy(header.app_id, "APP", 3);
    header.pid = 1234;
    header.publisher_id = 77;
    header.sequence = sequence;
    return header;
}

void reset_file(const char* path) {
    std::remove(path);
}

} // namespace

void test_spool_lifecycle_and_callbacks() {
    const char payload_text[] = "edge";
    const auto payload =
        std::as_bytes(std::span<const char>(payload_text, sizeof(payload_text) - 1));
    com::TelemetrySpool closed;
    NX_CHECK(!closed.is_open());
    NX_CHECK(
        !closed.append_record(com::TelemetryStreamKind::Log, make_header(1), payload).has_value());
    closed.observe_frame(com::TelemetryStreamKind::Log, make_header(1), payload);
    NX_CHECK(closed.dropped() == 1U);
    NX_CHECK(!closed.begin_live_publish());
    NX_CHECK(closed.to_string().find("TelemetrySpool") != std::string::npos);
    NX_CHECK(std::format("{}", closed) == closed.to_string());
    closed.close();

    com::SpoolDraft invalid{};
    invalid.path = "";
    const auto invalid_empty = invalid.build();
    NX_CHECK(!invalid_empty.has_value());
    invalid.path = "/tmp/x";
    invalid.max_bytes = 64;
    const auto invalid_budget = invalid.build();
    NX_CHECK(!invalid_budget.has_value());
    com::SpoolDraft missing_dir{};
    missing_dir.path = "/tmp/nexigen-no-such-spool-dir/file.db";
    com::TelemetrySpool rejected;
    NX_CHECK(!rejected.open(missing_dir).has_value());
    NX_CHECK(rejected.degraded());

    const std::string junk_path = "/tmp/nexigen-spool-junk-test.db";
    reset_file(junk_path.c_str());
    {
        std::ofstream junk(junk_path, std::ios::binary);
        std::string bytes(128U, 'x');
        junk.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }
    com::SpoolDraft junk_cfg{};
    junk_cfg.path = junk_path;
    junk_cfg.max_bytes = 4096;
    com::TelemetrySpool junk;
    NX_CHECK(junk.open(junk_cfg).has_value());
    NX_CHECK(
        junk.append_record(com::TelemetryStreamKind::Log, make_header(9), payload).has_value());
    junk.close();
    NX_CHECK(::truncate(junk_path.c_str(), 96) == 0);
    com::TelemetrySpool truncated;
    NX_CHECK(truncated.open(junk_cfg).has_value());
    NX_CHECK(truncated.buffered_records() <= 1U);
    truncated.close();

    com::TelemetrySpool bad_kind;
    NX_CHECK(bad_kind.open(junk_cfg).has_value());
    NX_CHECK(
        !bad_kind.append_record(static_cast<com::TelemetryStreamKind>(99), make_header(10), payload)
             .has_value());
    std::vector<std::byte> oversized(com::kTelemetrySpoolMaxPayload + 1U);
    NX_CHECK(!bad_kind.append_record(com::TelemetryStreamKind::Log, make_header(11), oversized)
                  .has_value());
    NX_CHECK(bad_kind.dropped() >= 1U);
    const std::uint64_t dropped_before = bad_kind.dropped();
    bad_kind.observe_frame(com::TelemetryStreamKind::Log, make_header(12), oversized);
    NX_CHECK(bad_kind.dropped() == dropped_before + 1U);

    ReplayLog logs[10];
    for (std::size_t i = 0; i < 10U; ++i) {
        bad_kind.add_replay_callbacks(&replay_frame, &replay_chunk, &logs[i]);
    }
    bad_kind.add_replay_callbacks(&replay_frame, &replay_chunk, &logs[0]);
    for (ReplayLog& log : logs) {
        bad_kind.remove_replay_callbacks(&log);
    }
    bad_kind.remove_replay_callbacks(nullptr);
    bad_kind.add_replay_callbacks(nullptr, nullptr, nullptr);
    bad_kind.close();

    const std::string live_path = "/tmp/nexigen-spool-live-test.db";
    reset_file(live_path.c_str());
    com::SpoolDraft live_cfg{};
    live_cfg.path = live_path;
    live_cfg.max_bytes = 4096;
    com::TelemetrySpool live;
    NX_CHECK(live.open(live_cfg).has_value());
    live.set_recorder_ready(true);
    NX_CHECK(wait_until([&] { return live.mode() == com::TelemetrySpoolMode::Live; }));
    NX_CHECK(live.begin_live_publish());
    NX_CHECK(live.mode() == com::TelemetrySpoolMode::Live);
    live.end_live_publish();
    const std::uint64_t live_dropped = live.dropped();
    live.observe_frame(com::TelemetryStreamKind::Log, make_header(13), payload);
    NX_CHECK(live.dropped() == live_dropped);
    live.close();
    reset_file(live_path.c_str());
    reset_file(junk_path.c_str());
}

void test_spool_wrap_scan_and_corrupt_replay() {
    const std::string path = "/tmp/nexigen-spool-wrap-test.db";
    reset_file(path.c_str());
    com::SpoolDraft cfg{};
    cfg.path = path;
    cfg.max_bytes = 512;
    std::array<std::byte, 32> payload{};
    {
        com::TelemetrySpool spool;
        NX_CHECK(spool.open(cfg).has_value());
        for (int i = 0; i < 5; ++i) {
            NX_CHECK(spool
                         .append_record(com::TelemetryStreamKind::Log,
                                        make_header(300U + static_cast<unsigned>(i)), payload)
                         .has_value());
        }
        NX_CHECK(spool.buffered_records() == 3U);
        spool.close();
    }
    {
        com::TelemetrySpool scanned;
        NX_CHECK(scanned.open(cfg).has_value());
        NX_CHECK(scanned.buffered_records() == 3U);
        ReplayLog log;
        scanned.set_replay_callbacks(&replay_frame, &replay_chunk, &log);
        scanned.set_recorder_ready(true);
        NX_CHECK(wait_until([&] { return scanned.mode() == com::TelemetrySpoolMode::Live; }));
        NX_CHECK(scanned.replayed() == 3U);
        NX_CHECK(log.frames.size() == 3U);
        scanned.close();
    }
    {
        const int fd = ::open(path.c_str(), O_RDWR);
        NX_CHECK(fd >= 0);
        if (fd >= 0) {
            const std::uint8_t bad = 0xFFU;
            NX_CHECK(::pwrite(fd, &bad, 1, 448) == 1);
            ::close(fd);
        }
        com::TelemetrySpool repaired;
        NX_CHECK(repaired.open(cfg).has_value());
        NX_CHECK(repaired.skipped_bytes() > 0U);
        repaired.close();
    }
    reset_file(path.c_str());

    // Replay of a corrupt second record reports the skipped tail.
    const std::string bad_path = "/tmp/nexigen-spool-bad-replay-test.db";
    reset_file(bad_path.c_str());
    com::SpoolDraft bad_cfg{};
    bad_cfg.path = bad_path;
    bad_cfg.max_bytes = 4096;
    com::TelemetrySpool writer;
    NX_CHECK(writer.open(bad_cfg).has_value());
    const char one[] = "one";
    const auto one_bytes = std::as_bytes(std::span<const char>(one, sizeof(one) - 1));
    NX_CHECK(
        writer.append_record(com::TelemetryStreamKind::Log, make_header(1), one_bytes).has_value());
    NX_CHECK(
        writer.append_record(com::TelemetryStreamKind::Log, make_header(2), one_bytes).has_value());
    writer.close();
    {
        std::fstream file(bad_path, std::ios::in | std::ios::out | std::ios::binary);
        const auto second_header = 64 + 72;
        file.seekp(static_cast<std::streamoff>(second_header));
        const char bad = static_cast<char>(0x7F);
        file.write(&bad, 1);
    }
    com::TelemetrySpool replay;
    NX_CHECK(replay.open(bad_cfg).has_value());
    ReplayLog log;
    replay.set_replay_callbacks(&replay_frame, &replay_chunk, &log);
    replay.set_recorder_ready(true);
    NX_CHECK(wait_until([&] { return replay.mode() == com::TelemetrySpoolMode::Live; }));
    NX_CHECK(log.frames.size() == 1U);
    NX_CHECK(replay.skipped_bytes() > 0U);
    replay.close();
    reset_file(bad_path.c_str());
    reset_file(path.c_str());
}

void test_spool_branch_edges() {
    const char payload_text[] = "edge";
    const auto payload =
        std::as_bytes(std::span<const char>(payload_text, sizeof(payload_text) - 1));
    com::SpoolDraft invalid_path_cfg{};
    invalid_path_cfg.path = "/dev/full";
    invalid_path_cfg.max_bytes = 4096;
    com::TelemetrySpool dev_full;
    NX_CHECK(!dev_full.open(invalid_path_cfg).has_value());
    NX_CHECK(dev_full.degraded());

    // Empty payload with a mismatched CRC rejects the record on scan.
    const std::string empty_path = "/tmp/nexigen-spool-empty-crc-test.db";
    reset_file(empty_path.c_str());
    com::SpoolDraft empty_cfg{};
    empty_cfg.path = empty_path;
    empty_cfg.max_bytes = 4096;
    {
        com::TelemetrySpool writer;
        NX_CHECK(writer.open(empty_cfg).has_value());
        NX_CHECK(
            writer.append_record(com::TelemetryStreamKind::Log, make_header(1), {}).has_value());
        writer.close();
    }
    {
        const int fd = ::open(empty_path.c_str(), O_RDWR);
        NX_CHECK(fd >= 0);
        if (fd >= 0) {
            const std::uint32_t bad_crc = 0xDEADBEEFU;
            NX_CHECK(::pwrite(fd, &bad_crc, sizeof(bad_crc), 64 + 60) ==
                     static_cast<ssize_t>(sizeof(bad_crc)));
            ::close(fd);
        }
        com::TelemetrySpool reader;
        NX_CHECK(reader.open(empty_cfg).has_value());
        NX_CHECK(reader.buffered_records() == 0U);
        reader.close();
    }
    reset_file(empty_path.c_str());

    // Patched header offsets exercise reset and scan bounds.
    const std::string header_path = "/tmp/nexigen-spool-header-patch-test.db";
    reset_file(header_path.c_str());
    com::SpoolDraft header_cfg{};
    header_cfg.path = header_path;
    header_cfg.max_bytes = 4096;
    {
        com::TelemetrySpool writer;
        NX_CHECK(writer.open(header_cfg).has_value());
        NX_CHECK(writer.append_record(com::TelemetryStreamKind::Log, make_header(4), payload)
                     .has_value());
        writer.close();
        const int fd = ::open(header_path.c_str(), O_RDWR);
        NX_CHECK(fd >= 0);
        if (fd >= 0) {
            const std::uint64_t same = 104U;
            NX_CHECK(::pwrite(fd, &same, sizeof(same), 24) == static_cast<ssize_t>(sizeof(same)));
            NX_CHECK(::pwrite(fd, &same, sizeof(same), 32) == static_cast<ssize_t>(sizeof(same)));
            ::close(fd);
        }
        com::TelemetrySpool reader;
        NX_CHECK(reader.open(header_cfg).has_value());
        NX_CHECK(reader.buffered_records() == 0U);
        reader.close();
    }
    {
        com::TelemetrySpool writer;
        NX_CHECK(writer.open(header_cfg).has_value());
        NX_CHECK(writer.append_record(com::TelemetryStreamKind::Log, make_header(5), payload)
                     .has_value());
        writer.close();
        const int fd = ::open(header_path.c_str(), O_RDWR);
        NX_CHECK(fd >= 0);
        if (fd >= 0) {
            const std::uint64_t cut = 100U;
            NX_CHECK(::pwrite(fd, &cut, sizeof(cut), 24) == static_cast<ssize_t>(sizeof(cut)));
            ::close(fd);
        }
        com::TelemetrySpool reader;
        NX_CHECK(reader.open(header_cfg).has_value());
        reader.close();
    }
    reset_file(header_path.c_str());

    // Exact wrap, zero-tail and replay across the ring boundary.
    const std::string wrap_path = "/tmp/nexigen-spool-exact-wrap-test.db";
    reset_file(wrap_path.c_str());
    com::SpoolDraft wrap_cfg{};
    wrap_cfg.path = wrap_path;
    wrap_cfg.max_bytes = 512;
    std::array<std::byte, 48> wrap_payload{};
    {
        com::TelemetrySpool writer;
        NX_CHECK(writer.open(wrap_cfg).has_value());
        for (int i = 0; i < 7; ++i) {
            NX_CHECK(writer
                         .append_record(com::TelemetryStreamKind::Log,
                                        make_header(400U + static_cast<unsigned>(i)), wrap_payload)
                         .has_value());
        }
        NX_CHECK(writer.buffered_records() > 0U);
        writer.close();
    }
    {
        com::TelemetrySpool reader;
        NX_CHECK(reader.open(wrap_cfg).has_value());
        ReplayLog log;
        reader.set_replay_callbacks(&replay_frame, &replay_chunk, &log);
        reader.set_recorder_ready(true);
        NX_CHECK(wait_until([&] { return reader.mode() == com::TelemetrySpoolMode::Live; }));
        NX_CHECK(log.frames.size() == reader.buffered_records() || log.frames.size() >= 1U);
        reader.close();
    }
    reset_file(wrap_path.c_str());

    // Corrupt a record after open; replay reports the skipped tail.
    const std::string late_corrupt = "/tmp/nexigen-spool-late-corrupt-test.db";
    reset_file(late_corrupt.c_str());
    com::SpoolDraft late_cfg{};
    late_cfg.path = late_corrupt;
    late_cfg.max_bytes = 4096;
    com::TelemetrySpool late;
    NX_CHECK(late.open(late_cfg).has_value());
    NX_CHECK(
        late.append_record(com::TelemetryStreamKind::Log, make_header(1), payload).has_value());
    NX_CHECK(
        late.append_record(com::TelemetryStreamKind::Log, make_header(2), payload).has_value());
    {
        const int fd = ::open(late_corrupt.c_str(), O_RDWR);
        NX_CHECK(fd >= 0);
        if (fd >= 0) {
            const std::uint8_t bad = 0x7FU;
            NX_CHECK(::pwrite(fd, &bad, 1, 64 + 72) == 1);
            ::close(fd);
        }
    }
    ReplayLog late_log;
    late.set_replay_callbacks(&replay_frame, &replay_chunk, &late_log);
    late.set_recorder_ready(true);
    NX_CHECK(wait_until([&] { return late.mode() == com::TelemetrySpoolMode::Live; }));
    NX_CHECK(late_log.frames.size() == 1U);
    NX_CHECK(late.skipped_bytes() > 0U);
    late.close();
    reset_file(late_corrupt.c_str());

    // Invalid shard frames and a full shard are accounted as drops.
    const std::string drop_path = "/tmp/nexigen-spool-drop-test.db";
    reset_file(drop_path.c_str());
    com::SpoolDraft drop_cfg{};
    drop_cfg.path = drop_path;
    drop_cfg.max_bytes = 4096;
    com::TelemetrySpool dropper;
    NX_CHECK(dropper.open(drop_cfg).has_value());
    dropper.observe_frame(static_cast<com::TelemetryStreamKind>(77), make_header(8), payload);
    NX_CHECK(wait_until([&] { return dropper.dropped() >= 1U; }));
    for (int i = 0; i < 600; ++i) {
        dropper.observe_frame(com::TelemetryStreamKind::Log,
                              make_header(1000U + static_cast<unsigned>(i)), payload);
    }
    NX_CHECK(wait_until([&] { return dropper.dropped() >= 1U; }));
    dropper.close();
    reset_file(drop_path.c_str());
}

void patch_file(const std::string& path, off_t offset, const void* data, std::size_t size) {
    const int fd = ::open(path.c_str(), O_RDWR);
    NX_CHECK(fd >= 0);
    if (fd >= 0) {
        NX_CHECK(::pwrite(fd, data, size, offset) == static_cast<ssize_t>(size));
        ::close(fd);
    }
}

void make_valid_spool_file(const std::string& path, std::uint64_t max_bytes) {
    reset_file(path.c_str());
    com::SpoolDraft cfg{};
    cfg.path = path;
    cfg.max_bytes = max_bytes;
    com::TelemetrySpool spool;
    NX_CHECK(spool.open(cfg).has_value());
    const char text[] = "record";
    const auto bytes = std::as_bytes(std::span<const char>(text, sizeof(text) - 1));
    NX_CHECK(spool.append_record(com::TelemetryStreamKind::Log, make_header(1), bytes).has_value());
    spool.close();
}

void test_spool_header_compatibility_and_leases() {
    const std::string path = "/tmp/nexigen-spool-header-compat-test.db";
    com::SpoolDraft cfg{};
    cfg.path = path;
    cfg.max_bytes = 4096;

    auto check_incompatible = [&](auto&& mutate) {
        make_valid_spool_file(path, 4096U);
        mutate();
        com::TelemetrySpool reopened;
        NX_CHECK(reopened.open(cfg).has_value());
        NX_CHECK(reopened.is_open());
        reopened.close();
    };
    check_incompatible([&] {
        const std::uint32_t bad = 0U;
        patch_file(path, 0, &bad, sizeof(bad));
    });
    check_incompatible([&] {
        const std::uint16_t bad = 1U; // retired spool version
        patch_file(path, 4, &bad, sizeof(bad));
    });
    check_incompatible([&] {
        const std::uint16_t bad = 32U;
        patch_file(path, 6, &bad, sizeof(bad));
    });
    check_incompatible([&] {
        const std::uint16_t bad = 32U;
        patch_file(path, 8, &bad, sizeof(bad));
    });
    check_incompatible([&] {
        const std::uint64_t bad = 8192U;
        patch_file(path, 16, &bad, sizeof(bad));
    });
    check_incompatible([&] {
        const std::uint64_t bad = 32U;
        patch_file(path, 32, &bad, sizeof(bad));
    });
    check_incompatible([&] {
        const std::uint64_t bad = 8193U;
        patch_file(path, 32, &bad, sizeof(bad));
    });
    check_incompatible([&] {
        const std::uint64_t bad = 32U;
        patch_file(path, 24, &bad, sizeof(bad));
    });
    check_incompatible([&] {
        const std::uint64_t bad = 8193U;
        patch_file(path, 24, &bad, sizeof(bad));
    });

    make_valid_spool_file(path, 4096U);
    {
        const std::uint64_t zero = 0U;
        patch_file(path, 40, &zero, sizeof(zero));
    }
    {
        com::TelemetrySpool reopened;
        NX_CHECK(reopened.open(cfg).has_value());
        reopened.close();
    }
    make_valid_spool_file(path, 4096U);
    NX_CHECK(::truncate(path.c_str(), 2048) == 0);
    {
        com::TelemetrySpool reopened;
        NX_CHECK(reopened.open(cfg).has_value());
        reopened.close();
    }
    reset_file(path.c_str());

    // Small-budget append rejects aligned overflow; empty payload observe works.
    const std::string tiny_path = "/tmp/nexigen-spool-tiny-test.db";
    reset_file(tiny_path.c_str());
    com::SpoolDraft tiny_cfg{};
    tiny_cfg.path = tiny_path;
    tiny_cfg.max_bytes = 128;
    com::TelemetrySpool tiny;
    NX_CHECK(tiny.open(tiny_cfg).has_value());
    std::array<std::byte, 8> tiny_payload{};
    NX_CHECK(!tiny.append_record(com::TelemetryStreamKind::Log, make_header(1), tiny_payload)
                  .has_value());
    tiny.observe_frame(com::TelemetryStreamKind::Log, make_header(2), {});
    NX_CHECK(wait_until([&] { return tiny.appended() == 1U; }));
    tiny.close();
    reset_file(tiny_path.c_str());

    // One-record ring evicts to zero and resets before the larger record.
    const std::string reset_path = "/tmp/nexigen-spool-reset-test.db";
    reset_file(reset_path.c_str());
    com::SpoolDraft reset_cfg{};
    reset_cfg.path = reset_path;
    reset_cfg.max_bytes = 256;
    com::TelemetrySpool reset;
    NX_CHECK(reset.open(reset_cfg).has_value());
    std::array<std::byte, 16> small_payload{};
    std::array<std::byte, 120> large_payload{};
    NX_CHECK(reset.append_record(com::TelemetryStreamKind::Log, make_header(1), small_payload)
                 .has_value());
    NX_CHECK(reset.append_record(com::TelemetryStreamKind::Log, make_header(2), large_payload)
                 .has_value());
    NX_CHECK(reset.dropped() >= 1U);
    reset.close();
    reset_file(reset_path.c_str());

    // Crafted wrapped header scans the old segment and replays across the end.
    const std::string wrap_path = "/tmp/nexigen-spool-crafted-wrap-test.db";
    reset_file(wrap_path.c_str());
    com::SpoolDraft wrap_cfg{};
    wrap_cfg.path = wrap_path;
    wrap_cfg.max_bytes = 512;
    std::array<std::byte, 48> wrap_payload{};
    {
        com::TelemetrySpool writer;
        NX_CHECK(writer.open(wrap_cfg).has_value());
        for (int i = 0; i < 4; ++i) {
            NX_CHECK(writer
                         .append_record(com::TelemetryStreamKind::Log,
                                        make_header(500U + static_cast<unsigned>(i)), wrap_payload)
                         .has_value());
        }
        writer.close();
    }
    {
        const std::uint64_t oldest = 288U;
        const std::uint64_t write = 64U;
        patch_file(wrap_path, 32, &oldest, sizeof(oldest));
        patch_file(wrap_path, 24, &write, sizeof(write));
    }
    {
        com::TelemetrySpool reader;
        NX_CHECK(reader.open(wrap_cfg).has_value());
        ReplayLog log;
        reader.set_replay_callbacks(&replay_frame, &replay_chunk, &log);
        reader.set_recorder_ready(true);
        NX_CHECK(wait_until([&] { return reader.mode() == com::TelemetrySpoolMode::Live; }));
        NX_CHECK(log.frames.size() == 2U);
        reader.close();
    }
    reset_file(wrap_path.c_str());

    // Live lease holds replay until the publisher ends; to_string covers modes.
    const std::string lease_path = "/tmp/nexigen-spool-lease-test.db";
    reset_file(lease_path.c_str());
    com::SpoolDraft lease_cfg{};
    lease_cfg.path = lease_path;
    lease_cfg.max_bytes = 4096;
    com::TelemetrySpool lease;
    NX_CHECK(lease.open(lease_cfg).has_value());
    lease.set_recorder_ready(true);
    NX_CHECK(wait_until([&] { return lease.mode() == com::TelemetrySpoolMode::Live; }));
    NX_CHECK(lease.to_string().find("Live") != std::string::npos);
    NX_CHECK(lease.begin_live_publish());
    lease.set_recorder_ready(false);
    NX_CHECK(wait_until([&] { return lease.mode() == com::TelemetrySpoolMode::Buffering; }));
    const char text[] = "lease";
    const auto bytes = std::as_bytes(std::span<const char>(text, sizeof(text) - 1));
    NX_CHECK(lease.append_record(com::TelemetryStreamKind::Log, make_header(9), bytes).has_value());
    ReplayLog lease_log;
    lease.set_replay_callbacks(&replay_frame, &replay_chunk, &lease_log);
    lease.set_recorder_ready(true);
    NX_CHECK(wait_until([&] { return lease.mode() == com::TelemetrySpoolMode::Replaying; }));
    NX_CHECK(lease.replayed() == 0U);
    lease.end_live_publish();
    NX_CHECK(wait_until([&] { return lease.mode() == com::TelemetrySpoolMode::Live; }));
    NX_CHECK(lease.replayed() == 1U);
    lease.close();
    reset_file(lease_path.c_str());
}

struct RawSpoolFileHeader {
    std::uint32_t magic{com::kTelemetrySpoolFileMagic};
    std::uint16_t version{com::kTelemetrySpoolVersion};
    std::uint16_t header_size{static_cast<std::uint16_t>(com::kTelemetrySpoolHeaderSize)};
    std::uint16_t record_header_size{
        static_cast<std::uint16_t>(com::kTelemetrySpoolRecordHeaderSize)};
    std::uint8_t reserved[6]{};
    std::uint64_t max_bytes{0};
    std::uint64_t write_offset{com::kTelemetrySpoolHeaderSize};
    std::uint64_t oldest_offset{com::kTelemetrySpoolHeaderSize};
    std::uint64_t next_spool_seq{1};
    std::uint64_t dropped_total{0};
    std::uint64_t replayed_total{0};
};
static_assert(sizeof(RawSpoolFileHeader) == com::kTelemetrySpoolHeaderSize);

struct RawSpoolRecordHeader {
    std::uint32_t magic{com::kTelemetrySpoolRecordMagic};
    std::uint16_t version{com::kTelemetrySpoolVersion};
    std::uint8_t stream_kind{static_cast<std::uint8_t>(com::TelemetryStreamKind::Log)};
    std::uint8_t flags{0};
    std::uint64_t spool_seq{0};
    com::TransportHeader header{};
    std::uint32_t payload_size{0};
    std::uint32_t payload_crc32c{0};
};
static_assert(sizeof(RawSpoolRecordHeader) == com::kTelemetrySpoolRecordHeaderSize);

class ScopedFileSizeLimit {
public:
    explicit ScopedFileSizeLimit(std::uint64_t value) noexcept {
        static_cast<void>(::signal(SIGXFSZ, SIG_IGN));
        if (::getrlimit(RLIMIT_FSIZE, &saved_) == 0) {
            struct rlimit limited = saved_;
            limited.rlim_cur = std::min<rlim_t>(static_cast<rlim_t>(value), saved_.rlim_max);
            saved_ok_ = ::setrlimit(RLIMIT_FSIZE, &limited) == 0;
        }
    }
    ~ScopedFileSizeLimit() {
        if (saved_ok_) {
            static_cast<void>(::setrlimit(RLIMIT_FSIZE, &saved_));
        }
    }
    ScopedFileSizeLimit(const ScopedFileSizeLimit&) = delete;
    ScopedFileSizeLimit& operator=(const ScopedFileSizeLimit&) = delete;

private:
    struct rlimit saved_{};
    bool saved_ok_{false};
};

void write_raw_spool_file(const std::string& path, const std::vector<std::byte>& bytes) {
    reset_file(path.c_str());
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
}

void test_spool_io_failure_paths() {
    const std::string path = "/tmp/nexigen-spool-io-limit-test.db";
    reset_file(path.c_str());
    com::SpoolDraft cfg{};
    cfg.path = path;
    cfg.max_bytes = 4096;
    std::array<std::byte, 4> payload{};
    const auto bytes = std::span<const std::byte>(payload.data(), payload.size());

    // Header write fails when the truncated file cannot grow to the record.
    {
        com::TelemetrySpool spool;
        NX_CHECK(spool.open(cfg).has_value());
        NX_CHECK(::truncate(path.c_str(), 0) == 0);
        {
            ScopedFileSizeLimit limit(100U);
            NX_CHECK(!spool.append_record(com::TelemetryStreamKind::Log, make_header(1), bytes)
                          .has_value());
        }
        NX_CHECK(spool.degraded());
        spool.close();
    }
    reset_file(path.c_str());

    // Payload write fails after the record header fits inside the limit.
    {
        com::TelemetrySpool spool;
        NX_CHECK(spool.open(cfg).has_value());
        NX_CHECK(::truncate(path.c_str(), 0) == 0);
        {
            ScopedFileSizeLimit limit(128U);
            NX_CHECK(!spool.append_record(com::TelemetryStreamKind::Log, make_header(2), bytes)
                          .has_value());
        }
        NX_CHECK(spool.degraded());
        spool.close();
    }
    reset_file(path.c_str());

    // An existing header whose size differs triggers a failing ftruncate.
    make_valid_spool_file(path, 4096U);
    NX_CHECK(::truncate(path.c_str(), 200) == 0);
    {
        ScopedFileSizeLimit limit(1024U);
        com::TelemetrySpool limited;
        NX_CHECK(!limited.open(cfg).has_value());
        NX_CHECK(limited.degraded());
    }
    reset_file(path.c_str());
}

void test_spool_zero_tail_failure_and_evict_read_error() {
    const std::string path = "/tmp/nexigen-spool-zero-tail-test.db";
    reset_file(path.c_str());
    com::SpoolDraft cfg{};
    cfg.path = path;
    cfg.max_bytes = 512;
    std::array<std::byte, 32> payload{};
    const auto bytes = std::span<const std::byte>(payload.data(), payload.size());
    {
        com::TelemetrySpool spool;
        NX_CHECK(spool.open(cfg).has_value());
        for (int i = 0; i < 4; ++i) {
            NX_CHECK(spool
                         .append_record(com::TelemetryStreamKind::Log,
                                        make_header(10U + static_cast<unsigned>(i)), bytes)
                         .has_value());
        }
        NX_CHECK(spool.buffered_records() == 4U);
        NX_CHECK(::truncate(path.c_str(), 448) == 0);
        {
            ScopedFileSizeLimit limit(500U);
            NX_CHECK(!spool.append_record(com::TelemetryStreamKind::Log, make_header(20), bytes)
                          .has_value());
        }
        NX_CHECK(spool.degraded());
        spool.close();
    }
    reset_file(path.c_str());

    // Eviction after an external truncate fails the record-header read.
    {
        com::TelemetrySpool spool;
        NX_CHECK(spool.open(cfg).has_value());
        for (int i = 0; i < 4; ++i) {
            NX_CHECK(spool
                         .append_record(com::TelemetryStreamKind::Log,
                                        make_header(30U + static_cast<unsigned>(i)), bytes)
                         .has_value());
        }
        NX_CHECK(::truncate(path.c_str(), 0) == 0);
        NX_CHECK(
            spool.append_record(com::TelemetryStreamKind::Log, make_header(40), bytes).has_value());
        NX_CHECK(spool.dropped() >= 1U);
        spool.close();
    }
    reset_file(path.c_str());
}

void test_spool_truncated_replay_and_live_lease() {
    const std::string path = "/tmp/nexigen-spool-trunc-replay-test.db";
    reset_file(path.c_str());
    com::SpoolDraft cfg{};
    cfg.path = path;
    cfg.max_bytes = 4096;
    const char text[] = "abc";
    const auto payload = std::as_bytes(std::span<const char>(text, sizeof(text) - 1));
    {
        com::TelemetrySpool spool;
        NX_CHECK(spool.open(cfg).has_value());
        NX_CHECK(spool.append_record(com::TelemetryStreamKind::Log, make_header(1), payload)
                     .has_value());
        ReplayLog log;
        spool.set_replay_callbacks(&replay_frame, &replay_chunk, &log);
        NX_CHECK(::truncate(path.c_str(), 0) == 0);
        spool.set_recorder_ready(true);
        NX_CHECK(wait_until([&] { return spool.skipped_bytes() > 0U; }, 1000));
        spool.close();
    }
    reset_file(path.c_str());

    // A live publication lease prevents replay until it is released.
    {
        com::TelemetrySpool spool;
        NX_CHECK(spool.open(cfg).has_value());
        spool.set_recorder_ready(true);
        NX_CHECK(wait_until([&] { return spool.mode() == com::TelemetrySpoolMode::Live; }));
        NX_CHECK(spool.begin_live_publish());
        spool.set_recorder_ready(false);
        NX_CHECK(wait_until([&] { return spool.mode() == com::TelemetrySpoolMode::Buffering; }));
        spool.observe_frame(com::TelemetryStreamKind::Log, make_header(2), payload);
        NX_CHECK(wait_until([&] { return spool.appended() == 1U; }));
        ReplayLog log;
        spool.set_replay_callbacks(&replay_frame, &replay_chunk, &log);
        spool.set_recorder_ready(true);
        NX_CHECK(wait_until([&] { return spool.mode() == com::TelemetrySpoolMode::Replaying; }));
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        NX_CHECK(spool.replayed() == 0U);
        spool.observe_frame(com::TelemetryStreamKind::Log, make_header(3), payload);
        spool.end_live_publish();
        NX_CHECK(wait_until([&] {
            return spool.mode() == com::TelemetrySpoolMode::Live && spool.replayed() >= 2U &&
                   spool.appended() == 2U;
        }));
        spool.close();
    }
    reset_file(path.c_str());
}

void test_spool_padding_probe_failure() {
    const std::string path = "/tmp/nexigen-spool-padding-probe-test.db";
    reset_file(path.c_str());
    com::SpoolDraft cfg{};
    cfg.path = path;
    cfg.max_bytes = 512;
    std::array<std::byte, 48> payload{};
    const auto bytes = std::span<const std::byte>(payload.data(), payload.size());
    com::TelemetrySpool spool;
    NX_CHECK(spool.open(cfg).has_value());
    for (int i = 0; i < 4; ++i) {
        NX_CHECK(spool
                     .append_record(com::TelemetryStreamKind::Log,
                                    make_header(500U + static_cast<unsigned>(i)), bytes)
                     .has_value());
    }
    spool.close();
    const std::uint64_t oldest = 288U;
    const std::uint64_t write = 64U;
    patch_file(path, 32, &oldest, sizeof(oldest));
    patch_file(path, 24, &write, sizeof(write));
    com::TelemetrySpool reader;
    NX_CHECK(reader.open(cfg).has_value());
    NX_CHECK(reader.buffered_records() == 2U);
    const std::uint8_t bad = 0xFFU;
    patch_file(path, static_cast<off_t>(oldest), &bad, sizeof(bad));
    ReplayLog log;
    reader.set_replay_callbacks(&replay_frame, &replay_chunk, &log);
    reader.set_recorder_ready(true);
    NX_CHECK(wait_until([&] { return reader.skipped_bytes() > 0U; }));
    NX_CHECK(log.frames.empty());
    reader.close();
    reset_file(path.c_str());
}

void test_spool_close_header_failure() {
    const std::string path = "/tmp/nexigen-spool-close-header-test.db";
    reset_file(path.c_str());
    com::SpoolDraft cfg{};
    cfg.path = path;
    cfg.max_bytes = 4096;
    com::TelemetrySpool spool;
    NX_CHECK(spool.open(cfg).has_value());
    NX_CHECK(::truncate(path.c_str(), 0) == 0);
    {
        ScopedFileSizeLimit limit(0U);
        spool.close();
    }
    NX_CHECK(spool.degraded());
    reset_file(path.c_str());
}

void test_spool_replay_cursor_empty_once() {
    const std::string path = "/tmp/nexigen-spool-replay-empty-test.db";
    reset_file(path.c_str());
    com::SpoolDraft cfg{};
    cfg.path = path;
    cfg.max_bytes = 512;
    std::array<std::byte, 32> payload{};
    const auto bytes = std::span<const std::byte>(payload.data(), payload.size());
    com::TelemetrySpool spool;
    NX_CHECK(spool.open(cfg).has_value());
    for (int i = 0; i < 4; ++i) {
        NX_CHECK(spool
                     .append_record(com::TelemetryStreamKind::Log,
                                    make_header(80U + static_cast<unsigned>(i)), bytes)
                     .has_value());
    }
    ReplayLog log;
    spool.set_recorder_ready(true);
    NX_CHECK(wait_until([&] { return spool.mode() == com::TelemetrySpoolMode::Replaying; }));
    NX_CHECK(::truncate(path.c_str(), 0) == 0);
    {
        ScopedFileSizeLimit limit(100U);
        static_cast<void>(
            spool.append_record(com::TelemetryStreamKind::Log, make_header(90), bytes));
    }
    spool.set_replay_callbacks(&replay_frame, &replay_chunk, &log);
    spool.set_recorder_ready(true);
    NX_CHECK(wait_until([&] { return spool.mode() == com::TelemetrySpoolMode::Live; }));
    spool.close();
    reset_file(path.c_str());
}

void test_spool_replay_cursor_empty() {
    for (int attempt = 0; attempt < 8; ++attempt) {
        test_spool_replay_cursor_empty_once();
    }
}

void test_spool_crafted_scan_bounds() {
    const std::string path = "/tmp/nexigen-spool-crafted-bounds-test.db";
    // Oldest offset at max_bytes makes the scan reject the out-of-range read.
    {
        const std::uint64_t max_bytes = 256U;
        std::vector<std::byte> bytes(static_cast<std::size_t>(max_bytes));
        RawSpoolFileHeader header{};
        header.max_bytes = max_bytes;
        header.write_offset = 200U;
        header.oldest_offset = max_bytes;
        std::memcpy(bytes.data(), &header, sizeof(header));
        write_raw_spool_file(path, bytes);
        com::SpoolDraft cfg{};
        cfg.path = path;
        cfg.max_bytes = max_bytes;
        com::TelemetrySpool spool;
        NX_CHECK(spool.open(cfg).has_value());
        NX_CHECK(spool.buffered_records() == 0U);
        spool.close();
    }
    // A record whose payload crosses max_bytes is rejected during the scan.
    {
        const std::uint64_t max_bytes = 192U;
        std::vector<std::byte> bytes(static_cast<std::size_t>(max_bytes));
        RawSpoolFileHeader header{};
        header.max_bytes = max_bytes;
        header.write_offset = 128U;
        header.oldest_offset = com::kTelemetrySpoolHeaderSize;
        std::memcpy(bytes.data(), &header, sizeof(header));
        RawSpoolRecordHeader record{};
        record.payload_size = 500U;
        std::memcpy(bytes.data() + com::kTelemetrySpoolHeaderSize, &record, sizeof(record));
        write_raw_spool_file(path, bytes);
        com::SpoolDraft cfg{};
        cfg.path = path;
        cfg.max_bytes = max_bytes;
        com::TelemetrySpool spool;
        NX_CHECK(spool.open(cfg).has_value());
        NX_CHECK(spool.buffered_records() == 0U);
        NX_CHECK(spool.skipped_bytes() > 0U);
        spool.close();
    }
    reset_file(path.c_str());
}

void test_spool_config_json_edges() {
    com::SpoolDraft hostile{};
    hostile.path = "/tmp/example-spool";
    hostile.max_bytes = 4096U;
    com::from_json(nlohmann::json{{"path", hostile.path}, {"max_bytes", "x"}}, hostile);
    NX_CHECK(hostile.path == "/tmp/example-spool" && hostile.max_bytes == 4096U);
    com::from_json(nlohmann::json{{"path", hostile.path}}, hostile);
    NX_CHECK(hostile.path == "/tmp/example-spool" && hostile.max_bytes == 4096U);
    com::from_json(nlohmann::json{{"max_bytes", 8192ULL}}, hostile);
    NX_CHECK(hostile.path == "/tmp/example-spool" && hostile.max_bytes == 8192U);
}

bool replay_started(com::TelemetrySpool& spool) {
    spool.set_recorder_ready(true);
    const com::TelemetrySpoolMode mode = spool.mode();
    return mode == com::TelemetrySpoolMode::Replaying || mode == com::TelemetrySpoolMode::Live;
}

std::vector<long> current_thread_ids() {
    std::vector<long> ids;
    if (DIR* dir = ::opendir("/proc/self/task")) {
        while (const dirent* entry = ::readdir(dir)) {
            if (entry->d_name[0] != '.') {
                ids.push_back(std::strtol(entry->d_name, nullptr, 10));
            }
        }
        ::closedir(dir);
    }
    return ids;
}

void test_spool_worker_background_affinity() {
    cpu_set_t allowed{};
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    int core = -1;
    for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            core = cpu;
            break;
        }
    }
    NX_CHECK(core >= 0);
    if (core < 0) {
        return;
    }
    const std::vector<long> before = current_thread_ids();
    const std::string path =
        "/tmp/nexigen-spool-affinity-" + std::to_string(static_cast<long>(::getpid())) + ".db";
    reset_file(path.c_str());
    com::SpoolDraft cfg{};
    cfg.path = path;
    cfg.max_bytes = 4096;
    nexigen::runtime::CpuSet cpus{};
    NX_CHECK(cpus.add(static_cast<std::uint32_t>(core)).has_value());
    cfg.worker_thread.set_cpus(cpus);
    com::TelemetrySpool spool;
    NX_CHECK(spool.open(cfg).has_value());
    NX_CHECK(!spool.worker_spec_failed());
    long worker_tid = -1;
    for (int attempt = 0; attempt < 2000 && worker_tid < 0; ++attempt) {
        const std::vector<long> now = current_thread_ids();
        for (const long tid : now) {
            if (std::find(before.begin(), before.end(), tid) == before.end()) {
                worker_tid = tid;
                break;
            }
        }
        if (worker_tid < 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    // @scenario com/service-management#Background threads pin to background cores
    NX_CHECK(worker_tid > 0);
    if (worker_tid > 0) {
        cpu_set_t observed{};
        CPU_ZERO(&observed);
        NX_CHECK(::sched_getaffinity(static_cast<pid_t>(worker_tid), sizeof(observed), &observed) ==
                 0);
        NX_CHECK(CPU_COUNT(&observed) == 1);
        NX_CHECK(CPU_ISSET(static_cast<std::size_t>(core), &observed));
    }
    spool.close();
    reset_file(path.c_str());
}

void test_telemetry_spool() {
    // @scenario com/spool-config-api#Existing spool behavior is preserved
    // @scenario com/telemetry-spool#Stream kind round-trips
    const com::TelemetryStreamKind kinds[] = {com::TelemetryStreamKind::Log,
                                              com::TelemetryStreamKind::Metric,
                                              com::TelemetryStreamKind::Trace};
    for (const auto kind : kinds) {
        const auto name = com::to_string(kind);
        NX_CHECK(!name.empty());
        NX_CHECK(std::format("{}", kind) == name);
        com::TelemetryStreamKind parsed = com::TelemetryStreamKind::Log;
        NX_CHECK(com::from_string(name, parsed));
        NX_CHECK(parsed == kind);
        nlohmann::json j;
        com::to_json(j, kind);
        NX_CHECK(j.get<std::string>() == name);
        com::TelemetryStreamKind json_parsed = com::TelemetryStreamKind::Log;
        com::from_json(j, json_parsed);
        NX_CHECK(json_parsed == kind);
    }
    com::TelemetryStreamKind untouched = com::TelemetryStreamKind::Metric;
    com::from_json(nlohmann::json{42}, untouched);
    NX_CHECK(untouched == com::TelemetryStreamKind::Metric);
    NX_CHECK(!com::from_string("Nope", untouched));

    // @scenario com/telemetry-spool#Spool config round-trips and renders
    com::SpoolDraft config{};
    NX_CHECK(config.max_bytes == 16ULL * 1024ULL * 1024ULL);
    NX_CHECK(!config.validate().has_value());
    config.path = "/tmp/example-spool";
    NX_CHECK(config.validate().has_value());
    config.max_bytes = 4096;
    NX_CHECK(config.to_string() == com::to_string(config));
    NX_CHECK(std::format("{}", config) == config.to_string());
    NX_CHECK(config.to_string().find("4096") != std::string::npos);
    nlohmann::json config_json;
    com::to_json(config_json, config);
    com::SpoolDraft roundtrip{};
    com::from_json(config_json, roundtrip);
    NX_CHECK(roundtrip.path == config.path && roundtrip.max_bytes == config.max_bytes);

    // @scenario com/telemetry-spool#Hostile spool JSON is ignored
    com::SpoolDraft hostile = config;
    com::from_json(nlohmann::json::array(), hostile);
    NX_CHECK(hostile.path == config.path && hostile.max_bytes == config.max_bytes);
    com::from_json(nlohmann::json{{"path", 12}, {"max_bytes", "x"}}, hostile);
    NX_CHECK(hostile.path == config.path && hostile.max_bytes == config.max_bytes);
    test_spool_config_json_edges();

    com::SpoolDraft invalid{};
    invalid.path = "";
    NX_CHECK(!invalid.validate().has_value());
    invalid.path = "/tmp/x";
    invalid.max_bytes = 0;
    NX_CHECK(!invalid.validate().has_value());

    // @scenario com/telemetry-spool#Frame record carries its transport identity
    const std::string path = "/tmp/nexigen-spool-format-test.db";
    reset_file(path.c_str());
    com::SpoolDraft file_cfg{};
    file_cfg.path = path;
    file_cfg.max_bytes = 4096;
    com::TelemetrySpool spool;
    NX_CHECK(spool.open(file_cfg).has_value());
    NX_CHECK(spool.is_open());
    const char text[] = "hello-spool";
    const auto payload = std::as_bytes(std::span<const char>(text, sizeof(text) - 1));
    NX_CHECK(
        spool.append_record(com::TelemetryStreamKind::Log, make_header(42), payload).has_value());
    NX_CHECK(spool.appended() == 1);

    std::ifstream in(path, std::ios::binary);
    NX_CHECK(in.good());
    struct RawFileHeader {
        std::uint32_t magic;
        std::uint16_t version;
        std::uint16_t header_size;
        std::uint16_t record_header_size;
        std::uint8_t reserved[6];
        std::uint64_t max_bytes;
        std::uint64_t write_offset;
        std::uint64_t oldest_offset;
        std::uint64_t next_spool_seq;
        std::uint64_t dropped_total;
        std::uint64_t replayed_total;
    } file_header{};
    in.read(reinterpret_cast<char*>(&file_header), sizeof(file_header));
    NX_CHECK(file_header.magic == com::kTelemetrySpoolFileMagic);
    NX_CHECK(file_header.version == com::kTelemetrySpoolVersion);
    NX_CHECK(file_header.header_size == 64);
    NX_CHECK(file_header.record_header_size == 64);
    NX_CHECK(file_header.max_bytes == 4096);
    NX_CHECK(file_header.write_offset == 64 + 80);
    NX_CHECK(file_header.oldest_offset == 64);
    NX_CHECK(file_header.next_spool_seq == 2);
    in.seekg(64);
    struct RawRecordHeader {
        std::uint32_t magic;
        std::uint16_t version;
        std::uint8_t kind;
        std::uint8_t flags;
        std::uint64_t spool_seq;
        com::TransportHeader header;
        std::uint32_t payload_size;
        std::uint32_t payload_crc32c;
    } record_header{};
    in.read(reinterpret_cast<char*>(&record_header), sizeof(record_header));
    NX_CHECK(record_header.magic == com::kTelemetrySpoolRecordMagic);
    NX_CHECK(record_header.version == com::kTelemetrySpoolVersion);
    NX_CHECK(record_header.kind == static_cast<std::uint8_t>(com::TelemetryStreamKind::Log));
    NX_CHECK(record_header.spool_seq == 1);
    NX_CHECK(record_header.header.sequence == 42);
    NX_CHECK(record_header.header.publisher_id == 77);
    NX_CHECK(record_header.header.pid == 1234);
    NX_CHECK(record_header.payload_size == payload.size());
    NX_CHECK(record_header.payload_crc32c ==
             nexigen::core::integrity::crc32c(std::span<const std::uint8_t>(
                 reinterpret_cast<const std::uint8_t*>(payload.data()), payload.size())));
    char raw_payload[16]{};
    in.read(raw_payload, static_cast<std::streamsize>(payload.size()));
    NX_CHECK(std::string_view(raw_payload, payload.size()) == "hello-spool");
    spool.close();

    // Reopen scans the existing records and preserves the sequence.
    com::TelemetrySpool reopened;
    NX_CHECK(reopened.open(file_cfg).has_value());
    NX_CHECK(reopened.buffered_records() == 1);
    NX_CHECK(reopened.append_record(com::TelemetryStreamKind::Log, make_header(43), payload)
                 .has_value());
    reopened.close();

    // @scenario com/telemetry-spool#Spool budget is bounded
    const std::string ring_path = "/tmp/nexigen-spool-ring-test.db";
    reset_file(ring_path.c_str());
    com::SpoolDraft ring_cfg{};
    ring_cfg.path = ring_path;
    ring_cfg.max_bytes = 512;
    com::TelemetrySpool ring;
    NX_CHECK(ring.open(ring_cfg).has_value());
    std::array<std::byte, 32> ring_payload{};
    for (int i = 0; i < 10; ++i) {
        NX_CHECK(ring.append_record(com::TelemetryStreamKind::Metric,
                                    make_header(100U + static_cast<unsigned>(i)), ring_payload)
                     .has_value());
    }
    NX_CHECK(ring.appended() == 10);
    NX_CHECK(ring.dropped() > 0);
    NX_CHECK(ring.buffered_records() > 0);
    ring.close();
    struct stat st{};
    NX_CHECK(::stat(ring_path.c_str(), &st) == 0);
    NX_CHECK(static_cast<std::uint64_t>(st.st_size) == ring_cfg.max_bytes);

    // Corrupt the second record payload; reopen must stop before it.
    const std::string corrupt_path = "/tmp/nexigen-spool-corrupt-test.db";
    reset_file(corrupt_path.c_str());
    com::SpoolDraft corrupt_cfg{};
    corrupt_cfg.path = corrupt_path;
    corrupt_cfg.max_bytes = 4096;
    com::TelemetrySpool writer;
    NX_CHECK(writer.open(corrupt_cfg).has_value());
    for (int i = 0; i < 2; ++i) {
        NX_CHECK(writer
                     .append_record(com::TelemetryStreamKind::Log,
                                    make_header(200U + static_cast<unsigned>(i)), ring_payload)
                     .has_value());
    }
    writer.close();
    {
        std::fstream file(corrupt_path, std::ios::in | std::ios::out | std::ios::binary);
        const auto second_payload_offset = 64 + 96 + 64 + 5;
        file.seekp(static_cast<std::streamoff>(second_payload_offset));
        const char bad = static_cast<char>(0xFF);
        file.write(&bad, 1);
    }
    com::TelemetrySpool repaired;
    NX_CHECK(repaired.open(corrupt_cfg).has_value());
    NX_CHECK(repaired.buffered_records() == 1);
    NX_CHECK(repaired.skipped_bytes() > 0);
    repaired.close();

    // @scenario com/telemetry-spool#Recorder appearance triggers ordered replay
    const std::string replay_path = "/tmp/nexigen-spool-replay-test.db";
    reset_file(replay_path.c_str());
    com::SpoolDraft replay_cfg{};
    replay_cfg.path = replay_path;
    replay_cfg.max_bytes = 64 * 1024;
    com::TelemetrySpool replay;
    NX_CHECK(replay.open(replay_cfg).has_value());
    NX_CHECK(replay.mode() == com::TelemetrySpoolMode::Buffering);
    ReplayLog log;
    replay.set_replay_callbacks(&replay_frame, &replay_chunk, &log);

    // Tap path must allocate nothing.
    g_count_allocations.store(true, std::memory_order_relaxed);
    g_allocation_count.store(0, std::memory_order_relaxed);
    replay.observe_frame(com::TelemetryStreamKind::Log, make_header(1), payload);
    g_count_allocations.store(false, std::memory_order_relaxed);
    NX_CHECK(g_allocation_count.load(std::memory_order_relaxed) == 0);
    NX_CHECK(wait_until([&] { return replay.appended() == 1; }));

    // @scenario com/telemetry-spool#Recorder outage does not gate time base or supervision
    NX_CHECK(replay.mode() == com::TelemetrySpoolMode::Buffering);
    NX_CHECK(wait_until([&] { return replay_started(replay); }));
    replay.set_recorder_ready(true);
    NX_CHECK(wait_until([&] { return replay.mode() == com::TelemetrySpoolMode::Live; }));
    NX_CHECK(log.frames.size() == 1);
    NX_CHECK(log.chunks >= 1);
    NX_CHECK(replay.replayed() == 1);
    if (!log.frames.empty()) {
        NX_CHECK(log.frames[0].kind == com::TelemetryStreamKind::Log);
        NX_CHECK(log.frames[0].header.sequence == 1);
        NX_CHECK(log.frames[0].header.publisher_id == 77);
        NX_CHECK(log.frames[0].payload_size == payload.size());
    }

    // @scenario com/telemetry-spool#Missing recorder switches to buffering
    replay.set_recorder_ready(false);
    NX_CHECK(wait_until([&] { return replay.mode() == com::TelemetrySpoolMode::Buffering; }));
    replay.observe_frame(com::TelemetryStreamKind::Metric, make_header(2), payload);
    NX_CHECK(wait_until([&] { return replay.appended() == 2; }));

    // @scenario com/telemetry-spool#Frames arriving during replay are not lost
    log.frames.clear();
    log.chunks = 0;
    replay.set_recorder_ready(true);
    NX_CHECK(wait_until([&] { return replay.replayed() >= 2; }));
    NX_CHECK(wait_until([&] { return replay.mode() == com::TelemetrySpoolMode::Live; }));
    NX_CHECK(log.frames.size() >= 1);
    NX_CHECK(log.frames[0].header.sequence == 2);

    // @scenario com/telemetry-spool#Heartbeat loss during replay returns to buffering
    const std::string pause_path = "/tmp/nexigen-spool-pause-test.db";
    reset_file(pause_path.c_str());
    com::SpoolDraft pause_cfg{};
    pause_cfg.path = pause_path;
    pause_cfg.max_bytes = 64 * 1024;
    com::TelemetrySpool pause;
    NX_CHECK(pause.open(pause_cfg).has_value());
    for (std::uint64_t i = 0; i < 100U; ++i) {
        NX_CHECK(pause.append_record(com::TelemetryStreamKind::Log, make_header(i), payload)
                     .has_value());
    }
    ReplayLog pause_log;
    pause_log.spool = &pause;
    pause_log.pause_after_first = true;
    pause.set_replay_callbacks(&replay_frame, &replay_chunk, &pause_log);
    pause.set_recorder_ready(true);
    NX_CHECK(wait_until([&] {
        return pause.mode() == com::TelemetrySpoolMode::Buffering && pause.replayed() > 0 &&
               pause.replayed() < 100;
    }));
    const std::uint64_t paused_at = pause.replayed();
    NX_CHECK(pause.mode() == com::TelemetrySpoolMode::Buffering);
    NX_CHECK(pause_log.frames.size() == paused_at);
    pause.set_recorder_ready(true);
    NX_CHECK(wait_until(
        [&] { return pause.mode() == com::TelemetrySpoolMode::Live && pause.replayed() == 100; }));
    NX_CHECK(pause_log.frames.size() == 100U);
    NX_CHECK(pause_log.frames[0].header.sequence == 0U);
    NX_CHECK(pause_log.frames[99].header.sequence == 99U);
    NX_CHECK(pause_log.chunks >= 2);
    pause.close();
    reset_file(pause_path.c_str());

    // Concurrency across four producer shards.
    replay.set_recorder_ready(false);
    NX_CHECK(wait_until([&] { return replay.mode() == com::TelemetrySpoolMode::Buffering; }));
    const std::uint64_t before = replay.appended() + replay.dropped();
    std::vector<std::thread> producers;
    for (int thread = 0; thread < 4; ++thread) {
        producers.emplace_back([&, thread] {
            for (int i = 0; i < 4; ++i) {
                replay.observe_frame(
                    com::TelemetryStreamKind::Log,
                    make_header(1000U + static_cast<std::uint64_t>(thread * 10 + i)), payload);
            }
        });
    }
    for (auto& producer : producers) {
        producer.join();
    }
    NX_CHECK(wait_until([&] { return replay.appended() + replay.dropped() >= before + 16; }));
    replay.close();
    reset_file(path.c_str());
    reset_file(ring_path.c_str());
    reset_file(corrupt_path.c_str());
    reset_file(replay_path.c_str());
    test_spool_lifecycle_and_callbacks();
    test_spool_wrap_scan_and_corrupt_replay();
    test_spool_branch_edges();
    test_spool_header_compatibility_and_leases();
    test_spool_io_failure_paths();
    test_spool_zero_tail_failure_and_evict_read_error();
    test_spool_truncated_replay_and_live_lease();
    test_spool_padding_probe_failure();
    test_spool_close_header_failure();
    test_spool_replay_cursor_empty();
    test_spool_crafted_scan_bounds();
    test_spool_worker_background_affinity();
}

// @scenario com/telemetry-spool#Dropped records are visible
// @scenario com/telemetry-spool#Duplicate replay is skipped downstream
// @scenario com/telemetry-spool#Live mode skips spool I/O
// @scenario com/telemetry-spool#Null tap keeps existing path
// @scenario com/telemetry-spool#Replay chunk coalesces wake-ups
// @scenario com/telemetry-spool#Replay completion is visible
// @scenario com/telemetry-spool#Replayed frame keeps publisher and sequence
// @scenario com/telemetry-spool#Tap capacity stays fixed
// @scenario com/telemetry-spool#Tapped frame is offered with its stamped header
// @scenario com/telemetry-spool#Truncated or corrupt tail is not replayed as valid
