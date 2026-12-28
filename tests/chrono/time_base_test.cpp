// Tests nexigen::chrono time-base service — C++23, zero-dependency harness.
// Split along the existing suite seams; shared declarations live in
// time_base_test_support.hpp. This TU keeps main and the first group.
#include "time_base_test_support.hpp"
#include "../support/config_constructors.hpp"
#include "../support/chrono_config_drafts.hpp"

namespace {

// --- vocabularies (spec chrono/time-base "Time-base status", "Domain
// coefficient row").

void test_time_base_status() {
    check_enum_roundtrip(TimeBaseStatus::NotReady, "not_ready");
    check_enum_roundtrip(TimeBaseStatus::Ready, "ready");
    check_enum_roundtrip(TimeBaseStatus::Degraded, "degraded");
    check_enum_roundtrip(TimeBaseStatus::Lost, "lost");

    // Out-of-table values render "Unknown" and never parse.
    const auto bogus =
        std::bit_cast<TimeBaseStatus>(static_cast<std::underlying_type_t<TimeBaseStatus>>(0x7FU));
    NX_CHECK(to_string(bogus) == "Unknown");

    TimeBaseStatus untouched = TimeBaseStatus::Ready;
    NX_CHECK(!from_string("unknown_status", untouched));
    NX_CHECK(untouched == TimeBaseStatus::Ready);

    // Hostile JSON leaves the destination unchanged without aborting.
    from_json(nlohmann::json(42), untouched);
    NX_CHECK(untouched == TimeBaseStatus::Ready);
    from_json(nlohmann::json(nullptr), untouched);
    NX_CHECK(untouched == TimeBaseStatus::Ready);
    from_json(nlohmann::json("bogus"), untouched);
    NX_CHECK(untouched == TimeBaseStatus::Ready);
}

void test_domain_kind() {
    check_enum_roundtrip(TimeDomainClass::SystemClock, "system_clock");
    check_enum_roundtrip(TimeDomainClass::CycleCounter, "cycle_counter");
    check_enum_roundtrip(TimeDomainClass::DeviceClock, "device_clock");
    // @scenario chrono/time-sync#Mode round-trips
    check_enum_roundtrip(SyncMode::Standalone, "standalone");
    check_enum_roundtrip(SyncMode::PtpSynced, "ptp_synced");
    check_enum_roundtrip(SyncMode::Holdover, "holdover");

    // ServiceFlags is a bitmask: names, formatter and JSON round-trip.
    ServiceFlags flags{};
    flags.set(ServiceFlag::PhcPresent);
    flags.set(ServiceFlag::TaiSynchronized);
    NX_CHECK(to_string(flags) == "phc_present|tai_synchronized");
    NX_CHECK(std::format("{}", flags) == to_string(flags));
    const nlohmann::json flags_json = flags;
    ServiceFlags decoded{};
    from_json(flags_json, decoded);
    NX_CHECK(decoded == flags);
    ServiceFlag single = ServiceFlag::SlewActive;
    NX_CHECK(from_string("slew_active", single));
    NX_CHECK(single == ServiceFlag::SlewActive);
    NX_CHECK(!from_string("bogus", single));
    ServiceFlags empty{};
    NX_CHECK(to_string(empty) == "none");

    // JSON accepts an array of names, a pipe/space/comma separated string, and
    // the legacy numeric bitmask.
    ServiceFlags parsed_from_text{};
    from_json(nlohmann::json("phc_present|tai_synchronized"), parsed_from_text);
    NX_CHECK(parsed_from_text.has(ServiceFlag::PhcPresent));
    NX_CHECK(parsed_from_text.has(ServiceFlag::TaiSynchronized));
    from_json(nlohmann::json("phc_present, step_detected slew_active"), parsed_from_text);
    NX_CHECK(parsed_from_text.has(ServiceFlag::PhcPresent));
    NX_CHECK(parsed_from_text.has(ServiceFlag::StepDetected));
    NX_CHECK(parsed_from_text.has(ServiceFlag::SlewActive));
    from_json(nlohmann::json("bogus|tai_available"), parsed_from_text);
    NX_CHECK(parsed_from_text.has(ServiceFlag::TaiAvailable));
    NX_CHECK(!parsed_from_text.has(ServiceFlag::PhcPresent));
    from_json(nlohmann::json(static_cast<std::uint64_t>(5)), parsed_from_text);
    NX_CHECK(parsed_from_text.bits == 5U);
    // Array form skips non-string entries and keeps the string names.
    from_json(nlohmann::json::array({5, "phc_present", true, "tai_synchronized"}),
              parsed_from_text);
    NX_CHECK(parsed_from_text.has(ServiceFlag::PhcPresent));
    NX_CHECK(parsed_from_text.has(ServiceFlag::TaiSynchronized));
    ServiceFlags cleared{};
    cleared.set(ServiceFlag::PhcPresent);
    cleared.clear(ServiceFlag::PhcPresent);
    NX_CHECK(!cleared.has(ServiceFlag::PhcPresent));
}

void test_lock_state() {
    check_enum_roundtrip(LockState::Locked, "locked");
    check_enum_roundtrip(LockState::Holdover, "holdover");
    check_enum_roundtrip(LockState::FreeRun, "free_run");
    check_enum_roundtrip(LockState::Unsupported, "unsupported");
}

// --- layout and map evaluation (spec chrono/time-base "Domain coefficient
// row", "Shared-memory publication contract").

void test_time_base_layout() {
    NX_CHECK(sizeof(DomainCoefficient) == 128U);
    NX_CHECK(alignof(DomainCoefficient) == 64U);
    NX_CHECK(sizeof(TimeBaseBlock) == time_base_block_bytes);
    NX_CHECK(alignof(TimeBaseBlock) == 64U);
    NX_CHECK(offsetof(TimeBaseBlock, generation) == 24U);
    NX_CHECK(offsetof(TimeBaseBlock, heartbeat_ns) == 64U);
    NX_CHECK(offsetof(TimeBaseBlock, rows) == 128U);
    NX_CHECK(offsetof(TimeBaseBlock, last_snapshot) == 4224U);
    NX_CHECK(sizeof(TimeBaseBlock) == 5120U);
    NX_CHECK(sizeof(TimeSnapshot) == 896U);
    NX_CHECK(alignof(TimeSnapshot) == 64U);
    NX_CHECK(std::is_trivially_copyable_v<TimeBaseBlock>);
    NX_CHECK(std::is_trivially_copyable_v<DomainCoefficient>);

    TimeBaseBlock block{};
    NX_CHECK(block.magic == time_base_magic);
    NX_CHECK(block.version == time_base_version);
    NX_CHECK(block.capacity == time_base_max_domains);
    NX_CHECK(block.domain_count == 0U);
    NX_CHECK(block.find(0U) == nullptr);

    block.rows[0].domain_id = 0U;
    block.rows[0].domain_class = TimeDomainClass::SystemClock;
    block.rows[0].native_anchor = 1'000U;
    block.rows[0].canonical_anchor_ns = 5'000;
    block.rows[0].scale_fwd_q32 = 1ULL << 32U; // one canonical ns per native unit
    block.rows[0].scale_rev_q32 = 1ULL << 32U;
    block.rows[0].flags = DomainCoefficient::has_reverse_bit;
    block.rows[0].valid_from_native = 0U;
    block.rows[0].valid_to_native = 10'000U;
    block.rows[0].valid_from_canonical = 5'000U;
    block.rows[0].valid_to_canonical = 6'000U;
    block.rows[1].domain_id = 7U;
    block.domain_count = 2U;

    const DomainCoefficient* found = block.find(7U);
    NX_CHECK(found != nullptr && found->domain_id == 7U);
    NX_CHECK(block.find(9U) == nullptr);

    // Affine evaluation, positive and negative deltas.
    // @scenario chrono/time-base#Map converts a native instant
    NX_CHECK(canonical_from_native(block.rows[0], 1'500U) == 5'500);
    NX_CHECK(canonical_from_native(block.rows[0], 500U) == 4'500);
    // @scenario chrono/time-base#Reverse map converts a hub instant
    NX_CHECK(native_from_canonical(block.rows[0], 5'500) == 1'500U);

    // Validity in both domains.
    // @scenario chrono/time-base#Validity is expressed in both domains
    NX_CHECK(contains_native(block.rows[0], 0U));
    NX_CHECK(contains_native(block.rows[0], 10'000U));
    NX_CHECK(!contains_native(block.rows[0], 10'001U));
    NX_CHECK(contains_canonical(block.rows[0], 5'000U));
    NX_CHECK(!contains_canonical(block.rows[0], 9'999U));
}

// --- serialization (spec chrono/time-base "Time-base serialization").

void test_time_base_serialization() {
    DomainCoefficient coefficient{};
    coefficient.domain_id = 3U;
    coefficient.domain_class = TimeDomainClass::DeviceClock;
    coefficient.lock = LockState::Holdover;
    coefficient.epoch = 42U;
    coefficient.native_anchor = 100U;
    coefficient.canonical_anchor_ns = 1'000;
    coefficient.scale_fwd_q32 = 2ULL << 20U;
    coefficient.scale_rev_q32 = 3ULL << 20U;
    coefficient.flags = DomainCoefficient::has_reverse_bit;
    coefficient.unc_ns = 55U;
    coefficient.valid_from_native = 10U;
    coefficient.valid_to_native = 1'000U;
    coefficient.valid_from_canonical = 900U;
    coefficient.valid_to_canonical = 3'000U;
    const char coefficient_name[] = "coeff3";
    for (std::size_t i = 0; i < sizeof(coefficient_name); ++i) {
        coefficient.name[i] = coefficient_name[i];
    }

    NX_CHECK(!coefficient.to_string().empty());
    // @scenario chrono/time-base#Diagnostics are deterministic
    NX_CHECK(std::format("{}", coefficient) == coefficient.to_string());
    NX_CHECK(to_string(coefficient) == coefficient.to_string());

    nlohmann::json row_json;
    to_json(row_json, coefficient);
    DomainCoefficient decoded{};
    from_json(row_json, decoded);
    // @scenario chrono/time-base#Value structs round-trip
    NX_CHECK(decoded.domain_id == coefficient.domain_id);
    NX_CHECK(decoded.domain_class == coefficient.domain_class);
    NX_CHECK(decoded.name_view() == "coeff3");
    NX_CHECK(decoded.lock == coefficient.lock);
    NX_CHECK(decoded.flags == coefficient.flags);
    NX_CHECK(decoded.epoch == coefficient.epoch);
    NX_CHECK(decoded.native_anchor == coefficient.native_anchor);
    NX_CHECK(decoded.canonical_anchor_ns == coefficient.canonical_anchor_ns);
    NX_CHECK(decoded.scale_fwd_q32 == coefficient.scale_fwd_q32);
    NX_CHECK(decoded.scale_rev_q32 == coefficient.scale_rev_q32);
    NX_CHECK(decoded.unc_ns == coefficient.unc_ns);
    NX_CHECK(decoded.valid_from_native == coefficient.valid_from_native);
    NX_CHECK(decoded.valid_to_native == coefficient.valid_to_native);
    NX_CHECK(decoded.valid_from_canonical == coefficient.valid_from_canonical);
    NX_CHECK(decoded.valid_to_canonical == coefficient.valid_to_canonical);

    // Hostile input leaves the row untouched.
    DomainCoefficient untouched = coefficient;
    from_json(nlohmann::json(7), untouched);
    NX_CHECK(untouched.domain_id == coefficient.domain_id);
    from_json(nlohmann::json{{"kind", 5}, {"lock", "bogus"}}, untouched);
    NX_CHECK(untouched.domain_class == coefficient.domain_class);
    NX_CHECK(untouched.lock == coefficient.lock);

    TimeSnapshot snapshot{};
    snapshot.generation = 11U;
    snapshot.boot_token = 0x1234U;
    snapshot.status = TimeBaseStatus::Ready;
    snapshot.sync_mode = SyncMode::PtpSynced;
    snapshot.service_flags = ServiceFlags{static_cast<std::uint32_t>(ServiceFlag::PhcPresent) |
                                          static_cast<std::uint32_t>(ServiceFlag::TaiSynchronized)};
    snapshot.monotonic_raw_ns = 5'000U;
    snapshot.monotonic_ns = 5'100U;
    snapshot.tai_ns = 5'200U;
    snapshot.realtime_ns = 5'300U;
    snapshot.tai_offset_ns = 37'000'000'000LL;
    snapshot.utc_offset_ns = -1'000;
    snapshot.unc_ns = 42U;
    snapshot.domain_count = 1U;
    snapshot.domains[0].domain_id = k_realtime_domain_id;
    snapshot.domains[0].domain_class = TimeDomainClass::SystemClock;
    snapshot.domains[0].lock = LockState::Locked;
    snapshot.domains[0].flags = 0x5U;
    snapshot.domains[0].epoch = 3U;
    snapshot.domains[0].value = 7'000U;
    NX_CHECK(!snapshot.to_string().empty());
    NX_CHECK(to_string(snapshot) == snapshot.to_string());
    const nlohmann::json snapshot_json = snapshot;
    TimeSnapshot snapshot_back{};
    from_json(snapshot_json, snapshot_back);
    // @scenario chrono/time-base#Snapshot serializes losslessly
    NX_CHECK(snapshot_back.generation == 11U);
    NX_CHECK(snapshot_back.boot_token == 0x1234U);
    NX_CHECK(snapshot_back.status == TimeBaseStatus::Ready);
    NX_CHECK(snapshot_back.sync_mode == SyncMode::PtpSynced);
    NX_CHECK(snapshot_back.service_flags.has(ServiceFlag::PhcPresent));
    NX_CHECK(snapshot_back.service_flags.has(ServiceFlag::TaiSynchronized));
    NX_CHECK(snapshot_back.monotonic_raw_ns == 5'000U);
    NX_CHECK(snapshot_back.monotonic_ns == 5'100U);
    NX_CHECK(snapshot_back.tai_ns == 5'200U);
    NX_CHECK(snapshot_back.realtime_ns == 5'300U);
    NX_CHECK(snapshot_back.tai_offset_ns == 37'000'000'000LL);
    NX_CHECK(snapshot_back.utc_offset_ns == -1'000);
    NX_CHECK(snapshot_back.unc_ns == 42U);
    NX_CHECK(snapshot_back.domain_count == 1U);
    NX_CHECK(snapshot_back.domains[0].domain_id == k_realtime_domain_id);
    NX_CHECK(snapshot_back.domains[0].domain_class == TimeDomainClass::SystemClock);
    NX_CHECK(snapshot_back.domains[0].lock == LockState::Locked);
    NX_CHECK(snapshot_back.domains[0].flags == 0x5U);
    NX_CHECK(snapshot_back.domains[0].epoch == 3U);
    NX_CHECK(snapshot_back.domains[0].value == 7'000U);
    const TimeSnapshot snapshot_before_hostile = snapshot_back;
    from_json(nlohmann::json{{"generation", "x"}, {"domains", 5}}, snapshot_back);
    NX_CHECK(snapshot_back.generation == snapshot_before_hostile.generation);
    NX_CHECK(snapshot_back.domain_count == snapshot_before_hostile.domain_count);

    TimeBaseBlock block{};
    block.status = TimeBaseStatus::Degraded;
    block.sync_mode = SyncMode::Holdover;
    block.service_flags.set(ServiceFlag::PhcPresent);
    block.domain_count = 1U;
    block.generation = 9U;
    block.boot_token = 0x5678U;
    block.tai_offset_ns = 37;
    block.utc_offset_ns = -5;
    block.utc_unc_ns = 77U;
    block.heartbeat_ns = 123'456U;
    block.last_snapshot = snapshot;
    block.rows[0] = coefficient;

    NX_CHECK(!block.to_string().empty());
    NX_CHECK(std::format("{}", block) == block.to_string());
    NX_CHECK(to_string(block) == block.to_string());

    nlohmann::json block_json;
    to_json(block_json, block);
    TimeBaseBlock decoded_block{};
    from_json(block_json, decoded_block);
    NX_CHECK(decoded_block.magic == time_base_magic);
    NX_CHECK(decoded_block.version == time_base_version);
    NX_CHECK(decoded_block.capacity == time_base_max_domains);
    NX_CHECK(decoded_block.status == TimeBaseStatus::Degraded);
    NX_CHECK(decoded_block.sync_mode == SyncMode::Holdover);
    NX_CHECK(decoded_block.service_flags.has(ServiceFlag::PhcPresent));
    NX_CHECK(decoded_block.generation == 9U);
    NX_CHECK(decoded_block.boot_token == 0x5678U);
    NX_CHECK(decoded_block.tai_offset_ns == 37);
    NX_CHECK(decoded_block.utc_offset_ns == -5);
    NX_CHECK(decoded_block.utc_unc_ns == 77U);
    NX_CHECK(decoded_block.heartbeat_ns == 123'456U);
    NX_CHECK(decoded_block.last_snapshot.generation == snapshot.generation);
    NX_CHECK(decoded_block.domain_count == 1U);
    NX_CHECK(decoded_block.rows[0].domain_id == 3U);
    NX_CHECK(decoded_block.rows[0].scale_fwd_q32 == coefficient.scale_fwd_q32);
    NX_CHECK(decoded_block.rows[0].scale_rev_q32 == coefficient.scale_rev_q32);

    TimeBaseHistoryEntry entry{};
    entry.generation = 9U;
    entry.status = TimeBaseStatus::Degraded;
    entry.sync_mode = SyncMode::Holdover;
    entry.service_flags.set(ServiceFlag::StepDetected);
    entry.gap = true;
    entry.coefficient = coefficient;
    entry.set_boot_uuid("01234567-89ab-cdef-0123-456789abcdef");
    NX_CHECK(entry.boot_uuid_view() == "01234567-89ab-cdef-0123-456789abcdef");
    NX_CHECK(std::format("{}", entry) == entry.to_string());
    NX_CHECK(to_string(entry) == entry.to_string());

    nlohmann::json entry_json;
    to_json(entry_json, entry);
    TimeBaseHistoryEntry decoded_entry{};
    from_json(entry_json, decoded_entry);
    NX_CHECK(decoded_entry.generation == 9U);
    NX_CHECK(decoded_entry.status == TimeBaseStatus::Degraded);
    NX_CHECK(decoded_entry.sync_mode == SyncMode::Holdover);
    NX_CHECK(decoded_entry.service_flags.has(ServiceFlag::StepDetected));
    NX_CHECK(decoded_entry.gap);
    NX_CHECK(decoded_entry.boot_uuid_view() == entry.boot_uuid_view());
    NX_CHECK(decoded_entry.coefficient.domain_id == 3U);
    NX_CHECK(decoded_entry.coefficient.scale_fwd_q32 == coefficient.scale_fwd_q32);
}

// --- seqlock (spec chrono/time-base "Shared-memory publication contract").

void test_time_base_seqlock() {
    using nexigen::chrono::detail::TimeBaseReader;
    using nexigen::chrono::detail::TimeBaseWriter;

    TimeBaseBlock shared{};
    TimeBaseWriter writer{shared};
    TimeBaseReader reader{shared};

    // Late reader: a fresh view immediately sees the published value.
    TimeBaseBlock staged{};
    staged.utc_offset_ns = 77;
    staged.rows[0].domain_id = 77U;
    staged.rows[0].canonical_anchor_ns = 77;
    staged.domain_count = 1U;
    writer.publish(staged, 12'345U);

    TimeBaseBlock snapshot{};
    // @scenario chrono/time-base#Late reader gets the current block
    NX_CHECK(reader.read(snapshot));
    NX_CHECK(snapshot.utc_offset_ns == 77);
    NX_CHECK(snapshot.rows[0].domain_id == 77U);
    NX_CHECK(reader.heartbeat_ns() == 12'345U);

    // Concurrent writer/reader: every accepted copy is internally consistent.
    std::atomic<bool> stop{false};
    std::atomic<std::uint64_t> accepted{0};
    std::atomic<std::uint64_t> torn{0};

    std::thread producer{[&] {
        for (std::uint64_t i = 0; i < 4'000U; ++i) {
            TimeBaseBlock stage{};
            stage.utc_offset_ns = static_cast<std::int64_t>(i);
            stage.rows[0].canonical_anchor_ns = static_cast<std::int64_t>(i);
            stage.rows[0].domain_id = static_cast<std::uint16_t>(i & 0xFFFFU);
            stage.domain_count = 1U;
            writer.publish(stage, i);
        }
        stop.store(true, std::memory_order_release);
    }};

    std::thread consumer{[&] {
        while (!stop.load(std::memory_order_acquire)) {
            TimeBaseBlock copy{};
            if (!reader.read(copy)) {
                continue;
            }
            // Both fields are written inside the same seqlock section.
            if (copy.utc_offset_ns != copy.rows[0].canonical_anchor_ns) {
                torn.fetch_add(1U, std::memory_order_relaxed);
            }
            accepted.fetch_add(1U, std::memory_order_relaxed);
        }
    }};

    producer.join();
    consumer.join();

    // @scenario chrono/time-base#Readers never observe a torn block
    NX_CHECK(torn.load() == 0U);
    NX_CHECK(accepted.load() > 0U);

    // The final value is visible after the writer stopped.
    NX_CHECK(reader.read(snapshot));
    NX_CHECK(snapshot.utc_offset_ns == 3'999);
    NX_CHECK(reader.heartbeat_ns() == 3'999U);
}

// --- segment lifecycle (spec chrono/time-base "Shared-memory publication
// contract"; design D-B).

void test_time_base_segment() {
    using nexigen::chrono::detail::TimeBaseReader;
    using nexigen::chrono::detail::TimeBaseSegment;
    using nexigen::chrono::detail::TimeBaseWriter;

    const std::string name = "/nexigen-tb-test-" + std::to_string(static_cast<long>(::getpid()));

    // Malformed names are rejected before any OS call.
    NX_CHECK(!TimeBaseSegment::create("no-slash", 1U).has_value());
    NX_CHECK(!TimeBaseSegment::create("/two/slashes", 1U).has_value());

    auto created = TimeBaseSegment::create(name, 0xABCDEF0123456789ULL);
    NX_CHECK(created.has_value());
    if (!created) {
        return;
    }
    std::optional<TimeBaseSegment> owner{std::move(*created)};
    NX_CHECK(owner->is_owner());
    NX_CHECK(owner->block() != nullptr);
    NX_CHECK(owner->block()->boot_token == 0xABCDEF0123456789ULL);
    NX_CHECK(owner->block()->magic == time_base_magic);
    NX_CHECK(owner->block()->heartbeat_ns == 0U);

    // The segment is world-readable so an application under another uid can read it.
    const int probe_fd = ::shm_open(name.c_str(), O_RDONLY, 0);
    NX_CHECK(probe_fd >= 0);
    if (probe_fd >= 0) {
        struct stat info{};
        NX_CHECK(::fstat(probe_fd, &info) == 0);
        NX_CHECK((info.st_mode & 0777) == 0644);
        ::close(probe_fd);
    }

    // A reader attaches read-only and observes publications.
    auto attached = TimeBaseSegment::attach(name);
    NX_CHECK(attached.has_value());
    if (attached) {
        TimeBaseWriter writer{*owner->block()};
        TimeBaseReader reader{*attached->block()};

        TimeBaseBlock staged{};
        staged.utc_offset_ns = 123;
        staged.rows[0].domain_id = 5U;
        staged.domain_count = 1U;
        writer.publish(staged, 999U);

        TimeBaseBlock copy{};
        NX_CHECK(reader.read(copy));
        NX_CHECK(copy.utc_offset_ns == 123);
        NX_CHECK(copy.rows[0].domain_id == 5U);
        NX_CHECK(reader.heartbeat_ns() == 999U);
    }

    // A second live owner is rejected, not silently shared.
    auto second = TimeBaseSegment::create(name, 1U);
    // @scenario chrono/time-base#Single writer is enforced
    NX_CHECK(!second.has_value());
    if (!second) {
        NX_CHECK(second.error() == nexigen::core::ErrorCode::Conflict);
    }
    NX_CHECK(owner->is_owner());

    // An empty shared segment is rejected as corrupt instead of mapped.
    {
        const std::string empty_name = name + "-empty";
        const int empty_fd = ::shm_open(empty_name.c_str(), O_CREAT | O_RDWR, 0644);
        NX_CHECK(empty_fd >= 0);
        if (empty_fd >= 0) {
            ::close(empty_fd);
        }
        auto empty = TimeBaseSegment::attach(empty_name);
        NX_CHECK(!empty.has_value());
        ::shm_unlink(empty_name.c_str());
    }

    // Clean shutdown unlinks the name.
    owner.reset();
    auto gone = TimeBaseSegment::attach(name);
    NX_CHECK(!gone.has_value());
    if (!gone) {
        NX_CHECK(gone.error() == nexigen::core::ErrorCode::NotFound);
    }

    // Crash takeover: a leftover segment with no live lock is re-initialized.
    const std::string stale = name + "-stale";
    {
        const int fd = ::shm_open(stale.c_str(), O_CREAT | O_EXCL | O_RDWR, 0644);
        NX_CHECK(fd >= 0);
        if (fd >= 0) {
            NX_CHECK(::ftruncate(fd, static_cast<off_t>(sizeof(TimeBaseBlock))) == 0);
            void* const mapping =
                ::mmap(nullptr, sizeof(TimeBaseBlock), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            NX_CHECK(mapping != MAP_FAILED);
            if (mapping != MAP_FAILED) {
                auto* const block = static_cast<TimeBaseBlock*>(mapping);
                *block = TimeBaseBlock{};
                block->boot_token = 111U;
                block->heartbeat_ns = 222U;
                ::munmap(mapping, sizeof(TimeBaseBlock));
            }
            ::close(fd); // releases the lock, leaves the name behind
        }
    }
    auto taken = TimeBaseSegment::create(stale, 333U);
    NX_CHECK(taken.has_value());
    if (taken) {
        NX_CHECK(taken->is_owner());
        NX_CHECK(taken->block()->boot_token == 333U);
        NX_CHECK(taken->block()->heartbeat_ns == 0U);
        NX_CHECK(taken->block()->generation == 2U);
    }
}

// --- daemon configuration (spec chrono/time-base "Daemon configuration").

std::string write_temp_text(std::string_view text) {
    char path[] = "/tmp/nexigen-tb-cfg-XXXXXX";
    const int fd = ::mkstemp(path);
    if (fd < 0) {
        return {};
    }
    const ssize_t ignored = ::write(fd, text.data(), text.size());
    static_cast<void>(ignored);
    ::close(fd);
    return path;
}

void test_time_base_daemon_config() {
    ChronoDaemonDraft config{};
    NX_CHECK(config.segment_name == "/nexigen-timebase");
    NX_CHECK(config.publish_interval == std::chrono::milliseconds{100});
    NX_CHECK(config.publish_tsc);
    NX_CHECK(config.domains.empty());
    NX_CHECK(!config.to_string().empty());
    NX_CHECK(std::format("{}", config) == config.to_string());

    // JSON round-trip, including one declared hardware domain.
    config.segment_name = "/nexigen-timebase-test";
    config.publish_interval = std::chrono::milliseconds{250};
    config.domains.push_back(nexigen::test_support::domain_config(
        "fpga0", "abcdef", "/dev/ptp2", 100'000'000U, DeviceAccessMode::RegisterPair, true));
    config.sync_mode = SyncMode::PtpSynced;
    config.time_sync.max_step_ns = 2'000'000;
    config.time_sync.max_rate_ppm = 250;
    config.time_sync.min_window_ns = 50'000'000;
    config.holdover_window = std::chrono::milliseconds{750};
    config.record_session_path = "/tmp/nexigen-session";
    NX_CHECK(!config.domains.front().to_string().empty());
    NX_CHECK(std::format("{}", config.domains.front()) == config.domains.front().to_string());
    NX_CHECK(to_string(config.domains.front()) == config.domains.front().to_string());
    NX_CHECK(to_string(config) == config.to_string());

    nlohmann::json document;
    to_json(document, config);
    ChronoDaemonDraft decoded{};
    from_json(document, decoded);
    NX_CHECK(decoded.segment_name == config.segment_name);
    NX_CHECK(decoded.publish_interval == config.publish_interval);
    NX_CHECK(decoded.domains.size() == 1U);
    NX_CHECK(decoded.domains.front().uuid() == "abcdef");
    NX_CHECK(decoded.domains.front().mode() == DeviceAccessMode::RegisterPair);
    NX_CHECK(decoded.domains.front().simulate());
    NX_CHECK(decoded.sync_mode == SyncMode::PtpSynced);
    NX_CHECK(decoded.time_sync.max_step_ns == 2'000'000);
    NX_CHECK(decoded.time_sync.max_rate_ppm == 250);
    NX_CHECK(decoded.time_sync.min_window_ns == 50'000'000);
    NX_CHECK(decoded.holdover_window == std::chrono::milliseconds{750});
    NX_CHECK(decoded.record_session_path == "/tmp/nexigen-session");

    // File loader: a valid document replaces the destination.
    const std::string valid = write_temp_text(R"({
        "segment_name": "/nexigen-timebase-loaded",
        "publish_interval_ns": 500000000,
        "publish_tsc": false,
        "domains": [{"name": "fpga0", "uuid": "u", "access": "/dev/ptp2"}]
    })");
    NX_CHECK(!valid.empty());
    ChronoDaemonDraft loaded{};
    NX_CHECK(load_time_base_daemon_config(valid, loaded).has_value());
    NX_CHECK(loaded.segment_name == "/nexigen-timebase-loaded");
    NX_CHECK(loaded.publish_interval == std::chrono::milliseconds{500});
    NX_CHECK(!loaded.publish_tsc);
    NX_CHECK(loaded.domains.size() == 1U);
    ::unlink(valid.c_str());

    // Host-only configuration is valid.
    const std::string host_only = write_temp_text(R"({"domains": []})");
    ChronoDaemonDraft host{};
    NX_CHECK(load_time_base_daemon_config(host_only, host).has_value());
    NX_CHECK(host.domains.empty());
    ::unlink(host_only.c_str());

    // Missing, malformed and invalid documents are rejected without mutating `loaded`.
    ChronoDaemonDraft untouched = loaded;
    NX_CHECK(
        !load_time_base_daemon_config("/tmp/nexigen-tb-does-not-exist", untouched).has_value());
    NX_CHECK(untouched.segment_name == loaded.segment_name);

    const std::string malformed = write_temp_text("{ not json");
    NX_CHECK(!load_time_base_daemon_config(malformed, untouched).has_value());
    ::unlink(malformed.c_str());

    const std::string negative = write_temp_text(R"({"publish_interval_ns": -1})");
    NX_CHECK(!load_time_base_daemon_config(negative, untouched).has_value());
    ::unlink(negative.c_str());

    const std::string unnamed = write_temp_text(R"({"domains": [{"access": "/dev/ptp0"}]})");
    NX_CHECK(!load_time_base_daemon_config(unnamed, untouched).has_value());
    ::unlink(unnamed.c_str());

    NX_CHECK(untouched.segment_name == loaded.segment_name);
    NX_CHECK(untouched.publish_interval == loaded.publish_interval);
    NX_CHECK(untouched.domains.size() == loaded.domains.size());

    // An invalid domain declaration fails initialization and leaves no block.
    const std::string invalid_name =
        "/nexigen-tb-invalid-cfg-" + std::to_string(static_cast<long>(::getpid()));
    const std::string invalid_config = write_temp_text(
        std::string{"{\"segment_name\":\""} + invalid_name + "\",\"domains\":[{\"name\":\"\"}]}");
    NX_CHECK(!invalid_config.empty());
    ChronoDaemonDraft invalid_destination{};
    NX_CHECK(!load_time_base_daemon_config(invalid_config, invalid_destination).has_value());
    ::unlink(invalid_config.c_str());
    const auto unpublished = nexigen::chrono::detail::TimeBaseSegment::attach(invalid_name);
    // @scenario chrono/time-base#Invalid configuration is rejected before publication
    NX_CHECK(!unpublished.has_value());
    NX_CHECK(!unpublished.has_value() && unpublished.error() == nexigen::core::ErrorCode::NotFound);
}

// --- host-domain sampling (spec chrono/time-base "Canonical monotonic scale",
// "Domain coefficient row").

namespace {

struct FakeHostState {
    std::uint64_t mono_ns{1'000'000};
    std::uint64_t ticks{3'000'000};
    bool is_tsc{true};
    bool synchronized{true};
    bool fail_clock{false};
};

std::uint64_t fake_mono(void* self) noexcept {
    const auto* const state = static_cast<const FakeHostState*>(self);
    return state->fail_clock ? 0U : state->mono_ns;
}

std::uint64_t fake_ticks(void* self) noexcept {
    const auto* const state = static_cast<const FakeHostState*>(self);
    return state->ticks;
}

bool fake_is_tsc(void* self) noexcept {
    return static_cast<const FakeHostState*>(self)->is_tsc;
}

bool fake_sync(void* self) noexcept {
    return static_cast<const FakeHostState*>(self)->synchronized;
}

std::uint64_t real_mono(void*) noexcept {
    const auto now = Timestamp::now();
    return now ? now->nanoseconds() : 0U;
}

std::uint64_t real_ticks_x3(void*) noexcept {
    const auto now = Timestamp::now();
    return now ? now->nanoseconds() * 3U : 0U;
}

HostClockSource fake_source(FakeHostState& state) noexcept {
    return HostClockSource{&state,  &fake_mono, &fake_ticks,  nullptr,
                           nullptr, nullptr,    &fake_is_tsc, &fake_sync};
}

} // namespace

void test_host_domains() {
    FakeHostState state{};
    HostClockSource source = fake_source(state);
    TimeBaseBlock block{};

    // A source with no callbacks is reported as Lost, and the scale probe
    // rejects the same incomplete source without touching a clock.
    {
        const HostClockSource missing{};
        TimeBaseBlock lost_block{};
        const HostDomainResult lost =
            sample_host_domains(missing, lost_block, 0U, 0U, 1ULL << 32U, false);
        NX_CHECK(lost.status == TimeBaseStatus::Lost);
        NX_CHECK(measure_counter_scale(missing, std::chrono::milliseconds{1}) == 0U);
    }

    // Canonical only when TSC publication is disabled.
    HostDomainResult result =
        sample_host_domains(source, block, 0x42U, 1'000'000U,
                            /*counter_scale_fwd_q32=*/0U, /*publish_tsc=*/false);
    NX_CHECK(result.rows == 1U);
    // @scenario chrono/time-base#Ready with no hardware
    NX_CHECK(result.status == TimeBaseStatus::Ready);
    NX_CHECK(block.domain_count == 1U);
    // @scenario chrono/time-base#Canonical row is always present
    NX_CHECK(block.rows[0].domain_id == k_monotonic_raw_domain_id);
    NX_CHECK(block.rows[0].domain_class == TimeDomainClass::SystemClock);
    NX_CHECK(block.rows[0].scale_fwd_q32 == (1ULL << 32U));
    NX_CHECK(block.rows[0].scale_rev_q32 == (1ULL << 32U));
    NX_CHECK(block.rows[0].flags == DomainCoefficient::has_reverse_bit);
    NX_CHECK(block.rows[0].epoch == 0x42U);
    NX_CHECK(block.rows[0].unc_ns == 0U);
    NX_CHECK(canonical_from_native(block.rows[0], state.mono_ns) ==
             static_cast<std::int64_t>(state.mono_ns));

    // A non-TSC clocksource withdraws the TSC row and degrades the base.
    state.is_tsc = false;
    result = sample_host_domains(source, block, 0x42U, 1'000'000U, 1ULL << 32U, true);
    NX_CHECK(result.rows == 1U);
    NX_CHECK(result.status == TimeBaseStatus::Degraded);
    NX_CHECK(block.find(k_host_counter_domain_id) == nullptr);

    // A failed synchronization probe has the same effect.
    state.is_tsc = true;
    state.synchronized = false;
    result = sample_host_domains(source, block, 0x42U, 1'000'000U, 1ULL << 32U, true);
    NX_CHECK(result.rows == 1U);
    // @scenario chrono/time-base#Incoherent counters are rejected
    NX_CHECK(result.status == TimeBaseStatus::Degraded);
    NX_CHECK(block.find(k_host_counter_domain_id) == nullptr);

    // Eligible counter publishes a measured TSC row.
    state.synchronized = true;
    result = sample_host_domains(source, block, 0x42U, 1'000'000U, 1ULL << 32U, true);
    NX_CHECK(result.rows == 2U);
    NX_CHECK(result.status == TimeBaseStatus::Ready);
    const DomainCoefficient* tsc = block.find(k_host_counter_domain_id);
    NX_CHECK(tsc != nullptr);
    if (tsc != nullptr) {
        // @scenario chrono/time-base#Coherent counter is published
        NX_CHECK(tsc->domain_class == TimeDomainClass::CycleCounter);
        NX_CHECK(tsc->lock == LockState::Locked);
        NX_CHECK(tsc->scale_fwd_q32 == (1ULL << 32U));
        NX_CHECK(tsc->unc_ns > 0U);
        NX_CHECK(canonical_from_native(*tsc, state.ticks + 500U) ==
                 static_cast<std::int64_t>(state.mono_ns + 500U));
        NX_CHECK(block.rows[0].domain_id == k_monotonic_raw_domain_id);
    }
    // @scenario chrono/time-base#Host cycle counter is an ordinary domain
    NX_CHECK(tsc != nullptr && tsc->domain_class == TimeDomainClass::CycleCounter);

    // A zero measured scale is rejected and degrades the settled block.
    TimeBaseBlock zero_scale_block{};
    const HostDomainResult zero_scale =
        sample_host_domains(source, zero_scale_block, 0x42U, 1'000'000U, 0U, true);
    DomainCoefficient zero_reverse{};
    zero_reverse.domain_id = 7U;
    zero_reverse.scale_fwd_q32 = 1ULL << 32U;
    zero_reverse.scale_rev_q32 = 0U;
    zero_reverse.flags = DomainCoefficient::has_reverse_bit;
    // @scenario chrono/time-base#Non-positive scale is rejected
    NX_CHECK(!TimeBasePublisher::row_publishable(zero_reverse));
    NX_CHECK(zero_scale.status == TimeBaseStatus::Degraded);
    NX_CHECK(zero_scale.rows == 1U);
    NX_CHECK(zero_scale_block.find(k_host_counter_domain_id) == nullptr);

    // A zero counter read is not a valid domain.
    state.ticks = 0U;
    result = sample_host_domains(source, block, 0x42U, 1'000'000U, 1ULL << 32U, true);
    NX_CHECK(result.rows == 1U);
    NX_CHECK(result.status == TimeBaseStatus::Degraded);

    // A failed canonical read loses the base entirely.
    state.ticks = 3'000'000U;
    state.fail_clock = true;
    result = sample_host_domains(source, block, 0x42U, 1'000'000U, 1ULL << 32U, true);
    NX_CHECK(result.rows == 0U);
    NX_CHECK(result.status == TimeBaseStatus::Lost);
    NX_CHECK(block.domain_count == 0U);

    // Scale measurement over a real clock: the fake advances 3 ticks per ns.
    FakeHostState measured{};
    const HostClockSource real_source{&measured, &real_mono, &real_ticks_x3, nullptr,
                                      nullptr,   nullptr,    &fake_is_tsc,   &fake_sync};
    const std::uint64_t scale = measure_counter_scale(real_source, std::chrono::milliseconds{2});
    NX_CHECK(scale > 0U);
    const std::uint64_t expected = (1ULL << 32U) / 3U;
    const std::uint64_t tolerance = expected / 20U;
    NX_CHECK(scale + tolerance >= expected && scale <= expected + tolerance);
}

// --- estimator (spec chrono/time-base "Domain coefficient row"; design D-F).
void test_time_base_estimator() {
    TimeBaseEstimator estimator{};
    NX_CHECK(estimator.sample_count() == 0U);
    NX_CHECK(!estimator.estimate(5U, 1U, 1'000U).has_value());

    // A clean linear domain: one canonical ns per tick.
    for (std::uint64_t i = 0; i < 10U; ++i) {
        estimator.add_sample(i * 1'000U, 1'000'000 + static_cast<std::int64_t>(i * 1'000U));
    }
    NX_CHECK(estimator.sample_count() == 10U);
    auto row = estimator.estimate(5U, 7U, 5'000U);
    NX_CHECK(row.has_value());
    if (row) {
        NX_CHECK(row->domain_id == 5U);
        NX_CHECK(row->epoch == 7U);
        NX_CHECK(row->domain_class == TimeDomainClass::DeviceClock);
        NX_CHECK(row->lock == LockState::Locked);
        NX_CHECK(row->scale_fwd_q32 == (1ULL << 32U));
        NX_CHECK(row->unc_ns == 1U);
        NX_CHECK(row->valid_from_native == 0U);
        NX_CHECK(row->valid_to_native == 9'000U);
    }

    // Drift: 1.002 ns per tick.
    TimeBaseEstimator drifting{};
    for (std::uint64_t i = 0; i < 10U; ++i) {
        drifting.add_sample(i * 1'000U, 1'000'000 + static_cast<std::int64_t>(i * 1'002U));
    }
    auto drifted = drifting.estimate(6U, 1U, 5'000U);
    NX_CHECK(drifted.has_value());
    if (drifted) {
        const std::uint64_t expected_scale = (1'002ULL << 32U) / 1'000U;
        NX_CHECK(drifted->scale_fwd_q32 == expected_scale);
    }

    // One delayed pair inflates the uncertainty but keeps the lock.
    TimeBaseEstimator delayed{};
    for (std::uint64_t i = 0; i < 10U; ++i) {
        const std::int64_t extra = i == 4U ? 900 : 0;
        delayed.add_sample(i * 1'000U, 1'000'000 + static_cast<std::int64_t>(i * 1'000U) + extra);
    }
    auto delayed_row = delayed.estimate(8U, 1U, 5'000U);
    NX_CHECK(delayed_row.has_value());
    if (delayed_row) {
        NX_CHECK(delayed_row->lock == LockState::Locked);
        NX_CHECK(delayed_row->unc_ns >= 900U);
    }

    // The same spread with a tight bound becomes holdover.
    auto held = delayed.estimate(8U, 1U, 100U);
    NX_CHECK(held.has_value());
    if (held) {
        NX_CHECK(held->lock == LockState::Holdover);
    }

    // Step detection is a function of the residual bound, not a special path.
    NX_CHECK(TimeBaseEstimator::is_significant_change(*row, *row, 0U) == false);

    DomainCoefficient changed_epoch = *row;
    changed_epoch.epoch = 8U;
    NX_CHECK(TimeBaseEstimator::is_significant_change(changed_epoch, *row, 0U));

    DomainCoefficient changed_scale = *row;
    changed_scale.scale_fwd_q32 += 10'000U; // ~2.3 ppm
    NX_CHECK(TimeBaseEstimator::is_significant_change(changed_scale, *row, 0U));

    DomainCoefficient changed_anchor = *row;
    changed_anchor.native_anchor += 1'000U;
    changed_anchor.canonical_anchor_ns += 2'000; // 1000 ns drift beyond the map
    NX_CHECK(TimeBaseEstimator::is_significant_change(changed_anchor, *row, 10U));

    NX_CHECK(!estimator.to_string().empty());
    NX_CHECK(std::format("{}", estimator) == estimator.to_string());

    estimator.reset();
    NX_CHECK(estimator.sample_count() == 0U);
}

} // namespace

void suite_time_base_status() {
    run_suite("time_base_status", test_time_base_status);
}

void suite_domain_kind() {
    run_suite("domain_kind", test_domain_kind);
}

void suite_lock_state() {
    run_suite("lock_state", test_lock_state);
}

void suite_time_base_layout() {
    run_suite("time_base_layout", test_time_base_layout);
}

void suite_time_base_serialization() {
    run_suite("time_base_serialization", test_time_base_serialization);
}

void suite_time_base_seqlock() {
    run_suite("time_base_seqlock", test_time_base_seqlock);
}

void suite_time_base_segment() {
    run_suite("time_base_segment", test_time_base_segment);
}

void suite_time_base_daemon_config() {
    run_suite("time_base_daemon_config", test_time_base_daemon_config);
}

void suite_host_domains() {
    run_suite("host_domains", test_host_domains);
}

void suite_time_base_estimator() {
    run_suite("time_base_estimator", test_time_base_estimator);
}

int main() {
    static_assert(std::is_enum_v<TimeBaseStatus>);
    static_assert(std::is_enum_v<TimeDomainClass>);
    static_assert(std::is_enum_v<LockState>);
    static_assert(sizeof(TimeBaseStatus) == 1U);

    suite_time_base_status();
    suite_domain_kind();
    suite_lock_state();
    suite_time_base_layout();
    suite_time_base_serialization();
    suite_time_base_seqlock();
    suite_time_base_segment();
    suite_time_base_daemon_config();
    suite_host_domains();
    suite_host_domain_production();
    suite_tsc_probe_tolerates_jitter();
    suite_tsc_probe_rejects_skew();
    suite_time_base_client();
    suite_time_base_diagnostics();
    suite_time_base_estimator();
    suite_time_base_publisher();
    suite_time_base_history_writer();
    suite_time_base_history_restart();
    suite_boot_identity();
    suite_time_base_clock();
    suite_device_backend();
    suite_time_base_hardware();
    suite_time_base_step_detection();
    suite_sync_mode_transitions();
    suite_domain_map_saturation();
    suite_kalman2();
    suite_kalman2_overflow_safety();
    suite_kalman2_sigma();
    suite_adjtimex_status();
    suite_adjtimex_verdict();
    suite_time_sync_monitor_guards();
    suite_daemon_runtime();
    suite_time_base_contract_gaps();
    suite_tai_deadline();
    suite_deadline_arithmetic();
    suite_publisher_holdover_paths();
    suite_allocation_free_paths();
    suite_time_base_enum_roundtrip();
    suite_time_base_multiple_hardware_domains();
    suite_time_base_post_hoc_resolution();
    suite_daemon_required_failure();

    std::printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures;
}
