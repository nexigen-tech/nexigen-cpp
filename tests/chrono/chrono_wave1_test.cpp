// Tests nexigen::chrono — mutation-wave1 regression behavior group.
#include "chrono_test_support.hpp"
#include "../support/chrono_config_drafts.hpp"

namespace {

// --- mutation-wave1 behavior tests (change mutation-wave1, ADR 0070).

struct Wave1Meter {
    struct Counter {
        std::uint64_t value{0};
        void add(std::uint64_t delta) noexcept { value += delta; }
        void inc() noexcept { ++value; }
    };
    Counter calibration_failed{};
    Counter acquire_exhausted{};
    Counter snapshot_failed{};

    template <class... Policies>
    [[nodiscard]] core::Result<Counter*> create_counter(std::string_view name,
                                                        std::string_view = {}) noexcept {
        if (name == "calibration_failed") {
            return &calibration_failed;
        }
        if (name == "acquire_exhausted") {
            return &acquire_exhausted;
        }
        if (name == "snapshot_failed") {
            return &snapshot_failed;
        }
        return std::unexpected(ErrorCode::InvalidArgument);
    }
};
static_assert(nexigen::core::concepts::MeterLike<Wave1Meter>);

void test_wave1_domain_coefficient_json() {
    DomainCoefficient coefficient{};
    coefficient.domain_id = 7U;
    coefficient.domain_class = TimeDomainClass::SystemClock;
    coefficient.lock = LockState::Holdover;
    coefficient.flags = 3U;
    coefficient.epoch = 42U;
    coefficient.native_anchor = 100U;
    coefficient.canonical_anchor_ns = -1000;
    coefficient.scale_fwd_q32 = 2ULL << 20U;
    coefficient.scale_rev_q32 = 3ULL << 20U;
    coefficient.unc_ns = 55U;
    coefficient.valid_from_native = 10U;
    coefficient.valid_to_native = 1000U;
    coefficient.valid_from_canonical = 900U;
    coefficient.valid_to_canonical = 3000U;
    const char name[] = "clock7";
    for (std::size_t i = 0; i < sizeof(name); ++i) {
        coefficient.name[i] = name[i];
    }

    nlohmann::json encoded;
    to_json(encoded, coefficient);
    DomainCoefficient decoded{};
    from_json(encoded, decoded);
    NX_CHECK(decoded.domain_id == 7U);
    NX_CHECK(decoded.domain_class == TimeDomainClass::SystemClock);
    NX_CHECK(decoded.lock == LockState::Holdover);
    NX_CHECK(decoded.flags == 3U);
    NX_CHECK(decoded.epoch == 42U);
    NX_CHECK(decoded.native_anchor == 100U);
    NX_CHECK(decoded.canonical_anchor_ns == -1000);
    NX_CHECK(decoded.scale_fwd_q32 == coefficient.scale_fwd_q32);
    NX_CHECK(decoded.scale_rev_q32 == coefficient.scale_rev_q32);
    NX_CHECK(decoded.unc_ns == 55U);
    NX_CHECK(decoded.valid_from_native == 10U);
    NX_CHECK(decoded.valid_to_native == 1000U);
    NX_CHECK(decoded.valid_from_canonical == 900U);
    NX_CHECK(decoded.valid_to_canonical == 3000U);
    NX_CHECK(decoded.name_view() == "clock7");
    NX_CHECK(decoded.to_string().find("clock7") != std::string::npos);

    // Name copy truncates at 15 characters and terminates.
    nlohmann::json named = encoded;
    DomainCoefficient name_target{};
    named["name"] = "abcdefghijklmno";
    from_json(named, name_target);
    NX_CHECK(name_target.name_view() == "abcdefghijklmno");
    named["name"] = "abcdefghijklmnopq";
    from_json(named, name_target);
    NX_CHECK(name_target.name_view() == "abcdefghijklmno");

    // Full 16-byte name view stops at the array bound, not at reserved[0].
    DomainCoefficient full_name{};
    std::memset(full_name.name, 'A', sizeof(full_name.name));
    full_name.reserved[0] = static_cast<std::uint8_t>('X');
    NX_CHECK(full_name.name_view().size() == sizeof(full_name.name));

    // Unsigned fields accept max and ignore out-of-range values.
    DomainCoefficient bounds{};
    bounds.domain_id = 123U;
    bounds.flags = 7U;
    from_json(nlohmann::json{{"domain_id", 65535U}, {"flags", 65535U}}, bounds);
    NX_CHECK(bounds.domain_id == 65535U);
    NX_CHECK(bounds.flags == 65535U);
    DomainCoefficient kept{};
    kept.domain_id = 123U;
    kept.flags = 7U;
    from_json(nlohmann::json{{"domain_id", 65536U}, {"flags", 65536U}}, kept);
    NX_CHECK(kept.domain_id == 123U);
    NX_CHECK(kept.flags == 7U);

    // Signed field accepts both int64 extremes and ordinary negatives.
    DomainCoefficient signed_row{};
    from_json(nlohmann::json{{"canonical_anchor_ns", std::numeric_limits<std::int64_t>::min()}},
              signed_row);
    NX_CHECK(signed_row.canonical_anchor_ns == std::numeric_limits<std::int64_t>::min());
    from_json(nlohmann::json{{"canonical_anchor_ns", std::numeric_limits<std::int64_t>::max()}},
              signed_row);
    NX_CHECK(signed_row.canonical_anchor_ns == std::numeric_limits<std::int64_t>::max());
    from_json(nlohmann::json{{"canonical_anchor_ns", -16000000000LL}}, signed_row);
    NX_CHECK(signed_row.canonical_anchor_ns == -16000000000LL);

    // Hostile and non-object documents leave fields untouched.
    DomainCoefficient untouched = coefficient;
    from_json(nlohmann::json(7), untouched);
    NX_CHECK(untouched.domain_id == coefficient.domain_id);
    from_json(
        nlohmann::json{{"domain_id", "bad"}, {"domain_class", 7}, {"lock", false}, {"name", 3}},
        untouched);
    NX_CHECK(untouched.domain_class == coefficient.domain_class);
    NX_CHECK(untouched.lock == coefficient.lock);
    NX_CHECK(untouched.name_view() == coefficient.name_view());
}

void test_wave1_timebase_serialization() {
    TimeBaseBlock block{};
    block.status = TimeBaseStatus::Degraded;
    block.sync_mode = SyncMode::PtpSynced;
    block.domain_count = 2U;
    block.generation = 9U;
    block.rows[0].domain_id = 1U;
    block.rows[0].canonical_anchor_ns = 100;
    block.rows[1].domain_id = 2U;
    block.rows[1].canonical_anchor_ns = 200;
    NX_CHECK(block.to_string().find("TimeBaseBlock") != std::string::npos);
    NX_CHECK(to_string(block) == block.to_string());
    NX_CHECK(std::format("{}", block) == block.to_string());
    nlohmann::json block_json;
    to_json(block_json, block);
    NX_CHECK(block_json["domain_count"] == 2U);
    NX_CHECK(block_json["rows"].is_array() && block_json["rows"].size() == 2U);
    NX_CHECK(block_json["rows"][1]["domain_id"] == 2U);
    TimeBaseBlock decoded_block{};
    from_json(block_json, decoded_block);
    NX_CHECK(decoded_block.domain_count == 2U);
    NX_CHECK(decoded_block.rows[0].domain_id == 1U);
    NX_CHECK(decoded_block.rows[1].canonical_anchor_ns == 200);
    from_json(nlohmann::json::array(), decoded_block);
    NX_CHECK(decoded_block.domain_count == 2U);

    nlohmann::json too_many_rows = block_json;
    too_many_rows["rows"] = nlohmann::json::array();
    for (int i = 0; i < 33; ++i) {
        too_many_rows["rows"].push_back(block_json["rows"][0]);
    }
    TimeBaseBlock capped_block{};
    from_json(too_many_rows, capped_block);
    NX_CHECK(capped_block.domain_count == 32U);

    TimeBaseBlock count_only{};
    count_only.domain_count = 7U;
    from_json(nlohmann::json{{"domain_count", 65535U}}, count_only);
    NX_CHECK(count_only.domain_count == 65535U);
    count_only.domain_count = 7U;
    from_json(nlohmann::json{{"domain_count", 65536U}}, count_only);
    NX_CHECK(count_only.domain_count == 7U);

    TimeSnapshot snapshot{};
    snapshot.generation = 11U;
    snapshot.boot_token = 0x1234U;
    snapshot.status = TimeBaseStatus::Ready;
    snapshot.sync_mode = SyncMode::PtpSynced;
    snapshot.service_flags = ServiceFlags{static_cast<std::uint32_t>(ServiceFlag::PhcPresent) |
                                          static_cast<std::uint32_t>(ServiceFlag::TaiSynchronized)};
    snapshot.monotonic_raw_ns = 5000U;
    snapshot.domain_count = 2U;
    snapshot.domains[0].domain_id = 1U;
    snapshot.domains[0].value = 100U;
    snapshot.domains[1].domain_id = 4U;
    snapshot.domains[1].value = 7000U;
    NX_CHECK(snapshot.to_string().find("TimeSnapshot") != std::string::npos);
    NX_CHECK(to_string(snapshot) == snapshot.to_string());
    // @scenario chrono/time-sync#Diagnostics expose flags
    NX_CHECK(snapshot.to_string().find("phc_present") != std::string::npos);
    NX_CHECK(snapshot.to_string().find("tai_synchronized") != std::string::npos);
    NX_CHECK(std::format("{}", snapshot) == snapshot.to_string());
    nlohmann::json snapshot_json;
    to_json(snapshot_json, snapshot);
    NX_CHECK(snapshot_json["domains"].size() == 2U);
    NX_CHECK(snapshot_json["domains"][1]["value"] == 7000U);
    TimeSnapshot decoded_snapshot{};
    from_json(snapshot_json, decoded_snapshot);
    NX_CHECK(decoded_snapshot.domain_count == 2U);
    NX_CHECK(decoded_snapshot.domains[1].value == 7000U);
    NX_CHECK(decoded_snapshot.service_flags.has(ServiceFlag::PhcPresent));
    from_json(nlohmann::json::array(), decoded_snapshot);
    NX_CHECK(decoded_snapshot.domain_count == 2U);

    nlohmann::json many_domains = snapshot_json;
    many_domains["domains"] = nlohmann::json::array();
    for (int i = 0; i < 33; ++i) {
        many_domains["domains"].push_back(snapshot_json["domains"][0]);
    }
    TimeSnapshot capped_snapshot{};
    from_json(many_domains, capped_snapshot);
    NX_CHECK(capped_snapshot.domain_count == 32U);

    nlohmann::json mixed_domains = snapshot_json;
    mixed_domains["domains"].push_back(7);
    TimeSnapshot mixed_snapshot{};
    from_json(mixed_domains, mixed_snapshot);
    NX_CHECK(mixed_snapshot.domain_count == 2U);

    TimeBaseHistoryEntry entry{};
    entry.generation = 9U;
    entry.status = TimeBaseStatus::Degraded;
    entry.sync_mode = SyncMode::PtpSynced;
    entry.gap = true;
    entry.coefficient.domain_id = 3U;
    entry.set_boot_uuid("short");
    NX_CHECK(entry.boot_uuid_view() == "short");
    std::array<char, 40> uuid_buf{};
    uuid_buf.fill('Y');
    entry.set_boot_uuid(std::string_view(uuid_buf.data(), 10U));
    NX_CHECK(entry.boot_uuid_view().size() == 10U);
    entry.set_boot_uuid(std::string_view(uuid_buf.data(), 37U));
    NX_CHECK(entry.boot_uuid_view().size() == 36U);
    const std::string full_uuid = "01234567-89ab-cdef-0123-456789abcdef";
    entry.set_boot_uuid(full_uuid);
    NX_CHECK(entry.boot_uuid_view() == full_uuid);
    nlohmann::json entry_json;
    to_json(entry_json, entry);
    TimeBaseHistoryEntry decoded_entry{};
    from_json(entry_json, decoded_entry);
    NX_CHECK(decoded_entry.boot_uuid_view() == full_uuid);
    NX_CHECK(decoded_entry.gap);
    NX_CHECK(decoded_entry.coefficient.domain_id == 3U);
}

void test_wave1_time_sync_monitor() {
    TimeSyncPolicy negative_window{};
    negative_window.max_step_ns = 100;
    negative_window.max_rate_ppm = 1000;
    negative_window.min_window_ns = -2;
    NX_CHECK(TimeSyncMonitor::classify(0, 1, -1, negative_window) == TimeSyncStatus::Ok);

    TimeSyncPolicy unbounded{};
    unbounded.max_step_ns = std::numeric_limits<std::int64_t>::max();
    unbounded.max_rate_ppm = std::numeric_limits<std::int64_t>::max();
    unbounded.min_window_ns = 1;
    TimeSyncMonitor scaled{unbounded};
    NX_CHECK(scaled.sample(0, 0).has_value());
    const auto scaled_sample = scaled.sample(115, 10);
    NX_CHECK(scaled_sample.has_value());
    if (scaled_sample.has_value()) {
        NX_CHECK(scaled_sample->step_ns == 105);
        NX_CHECK(scaled_sample->rate_ppm == 10'000'000LL);
        NX_CHECK(scaled_sample->status == TimeSyncStatus::Ok);
    }

    TimeSyncPolicy guard_edge{};
    guard_edge.max_step_ns = std::numeric_limits<std::int64_t>::max() / 1'000'000LL;
    guard_edge.max_rate_ppm = 2'250'000;
    guard_edge.min_window_ns = 1;
    TimeSyncMonitor threshold{guard_edge};
    NX_CHECK(threshold.sample(0, 0).has_value());
    const auto threshold_sample = threshold.sample(70, 20);
    NX_CHECK(threshold_sample.has_value());
    if (threshold_sample.has_value()) {
        NX_CHECK(threshold_sample->step_ns == 50);
        NX_CHECK(threshold_sample->status == TimeSyncStatus::RateExceeded);
    }

    TimeSyncPolicy rate_edge{};
    rate_edge.max_step_ns = 1000;
    rate_edge.max_rate_ppm = 1'000'000;
    rate_edge.min_window_ns = 1;
    TimeSyncMonitor edge_monitor{rate_edge};
    NX_CHECK(edge_monitor.sample(0, 0).has_value());
    const auto neg_edge = edge_monitor.sample(999'999'000, 1'000'000'000);
    NX_CHECK(neg_edge.has_value());
    if (neg_edge.has_value()) {
        NX_CHECK(neg_edge->step_ns == -1000);
        NX_CHECK(neg_edge->rate_ppm == -1);
        NX_CHECK(neg_edge->status == TimeSyncStatus::Ok);
    }

    const auto to_ns = [](const timespec& ts) -> std::int64_t {
        return static_cast<std::int64_t>(ts.tv_sec) * 1'000'000'000LL +
               static_cast<std::int64_t>(ts.tv_nsec);
    };
    for (int probe = 0; probe < 4; ++probe) {
        timespec rt_before{};
        timespec mono_before{};
        timespec mono_after{};
        timespec rt_after{};
        NX_CHECK(::clock_gettime(CLOCK_REALTIME, &rt_before) == 0);
        NX_CHECK(::clock_gettime(CLOCK_MONOTONIC_RAW, &mono_before) == 0);
        const auto wall_sample = TimeSyncMonitor{}.sample();
        NX_CHECK(::clock_gettime(CLOCK_MONOTONIC_RAW, &mono_after) == 0);
        NX_CHECK(::clock_gettime(CLOCK_REALTIME, &rt_after) == 0);
        NX_CHECK(wall_sample.has_value());
        if (wall_sample.has_value()) {
            const std::int64_t lower = to_ns(rt_before) - to_ns(mono_after);
            const std::int64_t upper = to_ns(rt_after) - to_ns(mono_before);
            NX_CHECK(wall_sample->offset_ns >= lower - 1'000'000LL);
            NX_CHECK(wall_sample->offset_ns <= upper + 1'000'000LL);
        }
    }
}

void test_wave1_provider() {
    ChronoProviderDraft config{};
    {
        RecordingSink sink;
        {
            Provider<> direct{config, sink};
            static_cast<void>(direct);
        }
        // @scenario chrono/provider#Destruction flushes the bound sink
        NX_CHECK(sink.flushes == 1);
    }
    {
        Wave1Meter meter{};
        RecordingSink sink;
        Provider<1, Wave1Meter> provider{config, sink, &meter};
        NX_CHECK(provider.prepare().has_value());
        NX_CHECK(provider.acquire().has_value());
        const auto exhausted = provider.acquire();
        NX_CHECK(!exhausted.has_value());
        NX_CHECK(exhausted.error() == ErrorCode::ResourceExhausted);
        // @scenario chrono/provider#Exhausted bank increments the counter
        NX_CHECK(meter.acquire_exhausted.value == 1U);
        sink.snapshot_status = std::unexpected(ErrorCode::SystemError);
        NX_CHECK(!provider.snapshot_now().has_value());
        // @scenario chrono/provider#Snapshot failure increments the counter
        NX_CHECK(meter.snapshot_failed.value == 1U);
    }
    {
        RecordingSink sink;
        Provider<> provider{config, sink};
        for (int probe = 0; probe < 16; ++probe) {
            timespec before{};
            timespec after{};
            NX_CHECK(::clock_gettime(CLOCK_REALTIME, &before) == 0);
            NX_CHECK(provider.snapshot_now().has_value());
            NX_CHECK(::clock_gettime(CLOCK_REALTIME, &after) == 0);
            const std::int64_t before_ns =
                static_cast<std::int64_t>(before.tv_sec) * 1'000'000'000LL + before.tv_nsec;
            const std::int64_t after_ns =
                static_cast<std::int64_t>(after.tv_sec) * 1'000'000'000LL + after.tv_nsec;
            const Snapshot& snap = sink.snapshots.back();
            const std::int64_t rebuilt =
                static_cast<std::int64_t>(snap.stamp.nanoseconds()) + snap.realtime_offset_ns;
            // @scenario chrono/chrono-snapshot#Re-binding reproduces wall-clock time
            NX_CHECK(rebuilt >= before_ns - 2'000'000LL);
            NX_CHECK(rebuilt <= after_ns + 2'000'000LL);
        }
    }
}

void test_wave1_sinks_and_writer() {
    const int saved_stdin = ::dup(STDIN_FILENO);
    NX_CHECK(saved_stdin >= 0);
    char sink_path[] = "/tmp/opencode/nexigen-chrono-fd0-XXXXXX";
    const int sink_probe = ::mkstemp(sink_path);
    NX_CHECK(sink_probe >= 0);
    if (sink_probe >= 0) {
        ::close(sink_probe);
    }
    ::unlink(sink_path);
    NX_CHECK(::close(STDIN_FILENO) == 0);
    {
        JsonFileSinkConfig config;
        config.path = sink_path;
        config.append = true;
        JsonFileSink sink{config};
        NX_CHECK(sink.is_open());
        NX_CHECK(sink.to_string().find("fd=0") != std::string::npos);
        NX_CHECK(sink.on_event(Snapshot{Timestamp{1ULL}, 2}).has_value());
        NX_CHECK(sink.flush().has_value());
        nlohmann::json j;
        to_json(j, sink);
        NX_CHECK(j["open"] == true);
    }
    errno = 0;
    NX_CHECK(::fcntl(STDIN_FILENO, F_GETFD) == -1 && errno == EBADF);
    if (saved_stdin >= 0) {
        NX_CHECK(::dup2(saved_stdin, STDIN_FILENO) == STDIN_FILENO);
        ::close(saved_stdin);
    }
    ::unlink(sink_path);

    // Console sink emits the complete line including the trailing newline.
    {
        int fds[2] = {-1, -1};
        NX_CHECK(::pipe(fds) == 0);
        if (fds[0] >= 0 && fds[1] >= 0) {
            ConsoleSink console{fds[1]};
            NX_CHECK(
                console
                    .on_event(Snapshot{Timestamp{12345678901234567890ULL}, -1234567890123456789LL})
                    .has_value());
            NX_CHECK(console.flush().has_value());
            ::close(fds[1]);
            char buf[256]{};
            const ssize_t got = ::read(fds[0], buf, sizeof(buf) - 1U);
            ::close(fds[0]);
            NX_CHECK(got > 0);
            const std::string line(buf, got > 0 ? static_cast<std::size_t>(got) : 0U);
            NX_CHECK(line ==
                     "stamp_ns=12345678901234567890 realtime_offset_ns=-1234567890123456789\n");
        }
    }

    // History writer fd 0 lifecycle and thunk.
    TimeBaseHistoryEntry entry{};
    entry.generation = 5U;
    entry.coefficient.domain_id = 2U;
    char writer_path[] = "/tmp/opencode/nexigen-chrono-writer-XXXXXX";
    const int writer_probe = ::mkstemp(writer_path);
    NX_CHECK(writer_probe >= 0);
    if (writer_probe >= 0) {
        ::close(writer_probe);
    }
    ::unlink(writer_path);
    {
        JsonFileSinkConfig config;
        config.path = writer_path;
        config.append = true;
        TimeBaseHistoryWriter writer{config};
        NX_CHECK(writer.is_open());
        NX_CHECK(writer.append(entry));
        NX_CHECK(writer.flush().has_value());
        auto sink = writer.sink();
        NX_CHECK(sink.append != nullptr);
        if (sink.append != nullptr) {
            NX_CHECK(sink.append(sink.self, entry));
        }
    }
    const int saved_stdin2 = ::dup(STDIN_FILENO);
    NX_CHECK(saved_stdin2 >= 0);
    NX_CHECK(::close(STDIN_FILENO) == 0);
    {
        JsonFileSinkConfig config;
        config.path = writer_path;
        config.append = true;
        TimeBaseHistoryWriter writer{config};
        NX_CHECK(writer.is_open());
        NX_CHECK(writer.to_string().find("fd=0") != std::string::npos);
        NX_CHECK(writer.append(entry));
        NX_CHECK(writer.flush().has_value());
        nlohmann::json j;
        to_json(j, writer);
        NX_CHECK(j["open"] == true);
    }
    errno = 0;
    NX_CHECK(::fcntl(STDIN_FILENO, F_GETFD) == -1 && errno == EBADF);
    if (saved_stdin2 >= 0) {
        NX_CHECK(::dup2(saved_stdin2, STDIN_FILENO) == STDIN_FILENO);
        ::close(saved_stdin2);
    }
    ::unlink(writer_path);
}

void test_wave1_flags_civil_and_config() {
    const ServiceFlags none{};
    NX_CHECK(to_string(none) == "none");
    ServiceFlags flags = ServiceFlag::PhcPresent | ServiceFlag::TaiSynchronized;
    NX_CHECK(flags.has(ServiceFlag::PhcPresent));
    NX_CHECK(flags.has(ServiceFlag::TaiSynchronized));
    NX_CHECK(!flags.has(ServiceFlag::StepDetected));
    NX_CHECK(to_string(flags) == "phc_present|tai_synchronized");
    NX_CHECK(std::format("{}", flags) == to_string(flags));
    nlohmann::json flags_array;
    to_json(flags_array, flags);
    NX_CHECK(flags_array.is_array() && flags_array.size() == 2U);
    ServiceFlags from_array{};
    from_json(flags_array, from_array);
    NX_CHECK(from_array == flags);
    ServiceFlags array_mixed{};
    from_json(nlohmann::json::array({"phc_present", 7, "bogus"}), array_mixed);
    NX_CHECK(array_mixed.has(ServiceFlag::PhcPresent));
    NX_CHECK(!array_mixed.has(ServiceFlag::TaiSynchronized));
    ServiceFlags from_text{};
    from_json(nlohmann::json("phc_present|tai_synchronized,tai_available"), from_text);
    NX_CHECK(from_text.has(ServiceFlag::PhcPresent));
    NX_CHECK(from_text.has(ServiceFlag::TaiSynchronized));
    NX_CHECK(from_text.has(ServiceFlag::TaiAvailable));
    ServiceFlags from_number{};
    from_json(nlohmann::json(2U), from_number);
    NX_CHECK(from_number.has(ServiceFlag::TaiAvailable));

    const auto days_ns = [](std::int64_t days) { return days * 86'400'000'000'000LL; };
    const CivilTime d1900 = civil_from_utc_ns(days_ns(-25508));
    NX_CHECK(d1900.year == 1900 && d1900.month == 3 && d1900.day == 1);
    const CivilTime leap2000 = civil_from_utc_ns(days_ns(11016));
    NX_CHECK(leap2000.year == 2000 && leap2000.month == 2 && leap2000.day == 29);
    const CivilTime d2100 = civil_from_utc_ns(days_ns(47541));
    NX_CHECK(d2100.year == 2100 && d2100.month == 3 && d2100.day == 1);
    CivilTime zero_year{};
    zero_year.month = 1U;
    zero_year.day = 1U;
    NX_CHECK(zero_year.to_string().find("0000-01-01") == 0U);

    ChronoProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{5};
    from_json(nlohmann::json{{"collect_interval_ns", 0}}, config);
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{0});
    from_json(nlohmann::json{{"collect_interval_ns", -1}}, config);
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{0});
    from_json(nlohmann::json{{"collect_interval_ns", 9}}, config);
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{9});
}

void test_wave1_stamp_source() {
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION) && defined(__x86_64__)
    const std::uint64_t ticks = __rdtsc();
    const std::uint64_t anchor = ticks > 1'000'000ULL ? ticks - 1'000'000ULL : 0ULL;
    StampSource probe{};
    probe.set_test_state(anchor, 1'000'000'000ULL, 42ULL, 1ULL << 20U, 42ULL, true);
    const Timestamp stamp = probe.sample();
    NX_CHECK(probe.mono_anchor_ns_for_test() == 42ULL);
    NX_CHECK(stamp.nanoseconds() >= 42ULL);
#else
    StampSource probe{};
    NX_CHECK(probe.sample().nanoseconds() > 0U);
#endif
}

void test_wave1_provider_authority_and_config() {
    using namespace nexigen::runtime;
    {
        RecordingSink sink;
        ChronoProviderDraft config{};
        config.kind = ProviderKind::manual;
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        Provider<> provider{config, sink};
        NX_CHECK(sink.snapshots.empty());
        const auto to_ns = [](const timespec& ts) -> std::int64_t {
            return static_cast<std::int64_t>(ts.tv_sec) * 1'000'000'000LL +
                   static_cast<std::int64_t>(ts.tv_nsec);
        };
        timespec rt_before{};
        timespec mono_before{};
        timespec mono_after{};
        timespec rt_after{};
        NX_CHECK(::clock_gettime(CLOCK_REALTIME, &rt_before) == 0);
        NX_CHECK(::clock_gettime(CLOCK_MONOTONIC_RAW, &mono_before) == 0);
        const std::int64_t offset = provider.utc_offset();
        NX_CHECK(::clock_gettime(CLOCK_MONOTONIC_RAW, &mono_after) == 0);
        NX_CHECK(::clock_gettime(CLOCK_REALTIME, &rt_after) == 0);
        const std::int64_t lower = to_ns(rt_before) - to_ns(mono_after);
        const std::int64_t upper = to_ns(rt_after) - to_ns(mono_before);
        // @scenario chrono/provider#Offset magnitude follows the clock relationship
        NX_CHECK(offset >= lower - 1'000'000LL);
        NX_CHECK(offset <= upper + 1'000'000LL);

        const auto system_ns = []() -> std::int64_t {
            return std::chrono::duration_cast<std::chrono::nanoseconds>(
                       std::chrono::system_clock::now().time_since_epoch())
                .count();
        };
        const std::int64_t wall_before = system_ns();
        const std::int64_t first_now = provider.utc_now_ns();
        const std::int64_t second_now = provider.utc_now_ns();
        const std::int64_t wall_after = system_ns();
        // @scenario chrono/provider#utc now renders a plausible UTC instant
        NX_CHECK(first_now >= 1'500'000'000'000'000'000LL);
        NX_CHECK(first_now <= 4'100'000'000'000'000'000LL);
        NX_CHECK(second_now >= first_now);
        NX_CHECK(second_now - first_now <= 1'000'000'000LL);
        NX_CHECK(first_now >= wall_before - 5'000'000LL);
        NX_CHECK(first_now <= wall_after + 5'000'000LL);

        const Result<Timestamp> mono = Timestamp::now();
        NX_CHECK(mono.has_value());
        if (mono.has_value()) {
            const std::int64_t offset_now = provider.utc_offset();
            const std::int64_t converted = utc_from_mono_ns(mono->nanoseconds(), offset_now);
            // @scenario chrono/provider#Conversion composes with the stored offset
            NX_CHECK(converted == static_cast<std::int64_t>(mono->nanoseconds()) + offset_now);
        }
        NX_CHECK(provider.snapshot_now().has_value());
        NX_CHECK(sink.snapshots.size() == 1U);
    }
    {
        ThreadSpec thread{};
        NX_CHECK(thread.set_name("daemon-thread").has_value());
        const std::uint32_t ids[] = {0U, 63U, 64U, 70U};
        const Result<CpuSet> cpus = CpuSet::from_cpus(ids);
        NX_CHECK(cpus.has_value());
        if (cpus.has_value()) {
            thread.set_cpus(*cpus);
        }
        NX_CHECK(thread.set_scheduler(SchedulingPolicy::FIFO, 10).has_value());
        thread.set_apply_mode(ThreadApplyMode::Required);
        ValidatedProviderConfig::Builder builder;
        builder.set_collect_interval(std::chrono::nanoseconds{2'500'000})
            .set_worker_thread(thread)
            .set_kind(ProviderKind::daemon);
        const auto built = builder.build();
        NX_CHECK(built.has_value());
        if (built.has_value()) {
            nlohmann::json encoded;
            to_json(encoded, *built);
            NX_CHECK(encoded["collect_interval_ns"] == 2'500'000);
            NX_CHECK(encoded["kind"] == "daemon");
            NX_CHECK(encoded["worker_thread"].is_object());
            // @scenario chrono/provider#Configuration JSON round-trip
            const auto parsed = ValidatedProviderConfig::from_json(encoded);
            NX_CHECK(parsed.has_value());
            if (parsed.has_value()) {
                NX_CHECK(parsed->collect_interval() == std::chrono::nanoseconds{2'500'000});
                NX_CHECK(parsed->worker_thread() == thread);
                NX_CHECK(parsed->kind() == ProviderKind::daemon);
                NX_CHECK(parsed->worker_thread().name() == "daemon-thread");
                NX_CHECK(parsed->worker_thread().cpus().contains(64U));
                NX_CHECK(parsed->worker_thread().cpus().contains(70U));
            }
            const std::string rendered = built->to_string();
            NX_CHECK(!rendered.empty());
            // @scenario chrono/provider#Configuration renders and formats
            NX_CHECK(to_string(*built) == rendered);
            NX_CHECK(std::format("{}", *built) == rendered);
            NX_CHECK(rendered.find("collect_interval_ns=2500000") != std::string::npos);
            RecordingSink sink;
            Provider<> provider{*built, sink};
            NX_CHECK(provider.prepare().has_value());
            NX_CHECK(provider.acquire().has_value());
            const std::string ptext = provider.to_string();
            NX_CHECK(ptext.find("collect_interval_ns=2500000") != std::string::npos);
            NX_CHECK(ptext.find("kind=daemon") != std::string::npos);
            NX_CHECK(ptext.find("prepared=true") != std::string::npos);
            NX_CHECK(ptext.find("issued=1") != std::string::npos);
            NX_CHECK(ptext.find("capacity=64") != std::string::npos);
            NX_CHECK(std::format("{}", provider) == ptext);
        }
        ChronoProviderDraft draft{};
        draft.collect_interval = std::chrono::nanoseconds{5};
        draft.kind = ProviderKind::manual;
        NX_CHECK(draft.worker_thread.set_name("keep").has_value());
        from_json(nlohmann::json{{"kind", 7}}, draft);
        from_json(nlohmann::json{{"kind", nullptr}}, draft);
        from_json(nlohmann::json{{"worker_thread", 7}}, draft);
        // @scenario chrono/provider#Invalid JSON degrades without terminating
        NX_CHECK(draft.kind == ProviderKind::manual);
        NX_CHECK(draft.collect_interval == std::chrono::nanoseconds{5});
        NX_CHECK(draft.worker_thread.name() == "keep");
    }
    {
        RecordingSink sink;
        ChronoProviderDraft config{};
        {
            Provider<> provider{config, sink};
            NX_CHECK(provider.prepare().has_value());
            NX_CHECK(provider.acquire().has_value());
            NX_CHECK(provider.snapshot_now().has_value());
            NX_CHECK(sink.snapshots.size() == 1U);
        }
        // @scenario chrono/provider#Destruction delivers no hidden snapshot
        NX_CHECK(sink.snapshots.size() == 1U);
    }
    {
        const char* settings_path = "/tmp/opencode/chrono-settings-snapshot-trace.json";
        NX_CHECK(write_file(settings_path, R"({"collect_interval_ns":0,"kind":"manual"})"));
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{settings_path}, settings).has_value());
        const auto validated = make_validated_provider_config(settings);
        NX_CHECK(validated.has_value());
        if (validated.has_value()) {
            NullSink sink;
            Provider<> provider{*validated, sink};
            NX_CHECK(provider.prepare().has_value());
            const std::size_t before = g_alloc_used;
            for (int i = 0; i < 32; ++i) {
                NX_CHECK(provider.snapshot_now().has_value());
            }
            // @scenario chrono/chrono-settings#Snapshot path is untouched
            // @scenario core/settings-vocabulary#Hot paths are untouched
            NX_CHECK(g_alloc_used == before);
        }
        ::unlink(settings_path);
    }
}

void test_wave1_worker_lifecycle_edges() {
    using namespace nexigen::runtime;
    {
        RecordingSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
        }
        // @scenario chrono/worker#Unstarted worker destroys cleanly
        NX_CHECK(sink.flushes >= 1);
    }
    {
        RecordingSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000'000};
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start().has_value());
            std::this_thread::sleep_for(std::chrono::milliseconds{20});
            const std::size_t before = sink.snapshots.size();
            NX_CHECK(before == 0U);
            NX_CHECK(provider.snapshot_now().has_value());
            // @scenario chrono/worker#Manual snapshot is deterministic during daemon operation
            NX_CHECK(sink.snapshots.size() == before + 1U);
        }
    }
    {
        cpu_set_t allowed{};
        CPU_ZERO(&allowed);
        NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
        std::uint64_t allowed_mask = 0ULL;
        for (int cpu = 0; cpu < 64; ++cpu) {
            if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
                allowed_mask |= 1ULL << cpu;
            }
        }
        RecordingSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{5'000'000};
        config.worker_thread = ThreadSpec{};
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start().has_value());
            for (int i = 0; i < 200 && worker.worker_mask() == 0ULL; ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
            // @scenario chrono/worker#Empty CPU set leaves affinity alone
            NX_CHECK(worker.startup_status().has_value());
            NX_CHECK(worker.worker_mask() == allowed_mask);
            NX_CHECK((worker.worker_thread_report().requested() &
                      ThreadApplyReport::affinity_mask) == 0U);
        }
    }
    {
        const std::uint32_t high_ids[] = {64U, 65U};
        const auto high = CpuSet::from_cpus(high_ids);
        NX_CHECK(high.has_value());
        if (high.has_value()) {
            // @scenario chrono/worker#CPU above 63 is supported
            NX_CHECK(high->contains(64U));
            NX_CHECK(high->contains(65U));
            NX_CHECK(high->count() == 2U);
        }
        cpu_set_t allowed{};
        CPU_ZERO(&allowed);
        NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
        int high_cpu = -1;
        for (int cpu = 64; cpu < CPU_SETSIZE; ++cpu) {
            if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
                high_cpu = cpu;
                break;
            }
        }
        if (high_cpu >= 0) {
            RecordingSink sink;
            ChronoProviderDraft config{};
            config.collect_interval = std::chrono::nanoseconds{1'000'000};
            const std::uint32_t one[] = {static_cast<std::uint32_t>(high_cpu)};
            const auto one_set = CpuSet::from_cpus(one);
            NX_CHECK(one_set.has_value());
            if (one_set.has_value()) {
                config.worker_thread.set_cpus(*one_set);
            }
            config.worker_thread.set_apply_mode(ThreadApplyMode::Required);
            {
                Provider<> provider{config, sink};
                ChronoWorker worker{provider, config};
                NX_CHECK(worker.start().has_value());
                NX_CHECK(worker.startup_status().has_value());
                NX_CHECK((worker.worker_thread_report().applied() &
                          ThreadApplyReport::affinity_mask) != 0U);
                std::this_thread::sleep_for(std::chrono::milliseconds{20});
            }
            NX_CHECK(!sink.snapshots.empty());
        } else {
            std::printf("worker_cpu_above_63: no permitted CPU above 63; runtime probe skipped\n");
        }
    }
}
} // namespace

void suite_wave1_domain_coefficient_json() {
    run_suite("wave1_domain_coefficient_json", test_wave1_domain_coefficient_json);
}

void suite_wave1_timebase_serialization() {
    run_suite("wave1_timebase_serialization", test_wave1_timebase_serialization);
}

void suite_wave1_time_sync_monitor() {
    run_suite("wave1_time_sync_monitor", test_wave1_time_sync_monitor);
}

void suite_wave1_provider() {
    run_suite("wave1_provider", test_wave1_provider);
}

void suite_wave1_sinks_and_writer() {
    run_suite("wave1_sinks_and_writer", test_wave1_sinks_and_writer);
}

void suite_wave1_flags_civil_and_config() {
    run_suite("wave1_flags_civil_and_config", test_wave1_flags_civil_and_config);
}

void suite_wave1_stamp_source() {
    run_suite("wave1_stamp_source", test_wave1_stamp_source);
}

void suite_wave1_provider_authority_and_config() {
    run_suite("wave1_provider_authority_and_config", test_wave1_provider_authority_and_config);
}

void suite_wave1_worker_lifecycle_edges() {
    run_suite("wave1_worker_lifecycle_edges", test_wave1_worker_lifecycle_edges);
}
