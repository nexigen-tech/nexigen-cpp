// nexigen-videoview — registry, decode, hand-off, replay, and config tests
// (change video-streams).
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <malloc.h>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/recorder/session_writer.hpp>
#include <nexigen/recorder/storage_settings.hpp>
#include <nexigen/recorder/wire_types.hpp>

#include "backend/replay_thread.hpp"
#include "backend/viewer_controller.hpp"
#include "decode.hpp"
#include "decode_status.hpp"
#include "frame_handoff.hpp"
#include "live_frame_source.hpp"
#include "offline_frame_source.hpp"
#include "stream_registry.hpp"
#include "ui/video_fit.hpp"
#include "videoview_config.hpp"
#include "suite.hpp"

namespace {
std::atomic<bool> g_count_allocations{false};
std::atomic<std::size_t> g_allocation_count{0};
} // namespace

void* operator new(std::size_t size) {
    if (g_count_allocations.load(std::memory_order_relaxed)) {
        g_allocation_count.fetch_add(1U, std::memory_order_relaxed);
    }
    void* pointer = std::malloc(size == 0U ? 1U : size);
    if (pointer == nullptr) {
        std::abort();
    }
    return pointer;
}

void* operator new[](std::size_t size) {
    return ::operator new(size);
}
void operator delete(void* pointer) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, std::size_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::size_t) noexcept {
    std::free(pointer);
}

namespace nexigen::videoview::tests {

namespace {

[[nodiscard]] std::string temp_root() {
    return "/tmp/nexigen-videoview-model-tests";
}

[[nodiscard]] StreamEntry make_entry(std::string name, StreamKind kind, std::uint64_t seen) {
    StreamEntry entry{};
    entry.name = std::move(name);
    entry.kind = kind;
    entry.last_seen_ns = seen;
    entry.codec = recorder::VideoCodec::RawRgb24;
    entry.width = 2U;
    entry.height = 2U;
    return entry;
}

void test_registry() {
    StreamRegistry registry(1'000U);
    NX_CHECK(registry.add_live(make_entry("front", StreamKind::Live, 100U)));
    NX_CHECK(registry.add_live(make_entry("rear", StreamKind::Live, 100U)));
    NX_CHECK(!registry.add_live(make_entry("front", StreamKind::Live, 200U)));
    NX_CHECK(registry.size() == 2U);
    NX_CHECK(registry.find("front") != nullptr);
    NX_CHECK(registry.find("front")->duplicate);
    NX_CHECK(registry.set_alias("front", "Upper right front"));
    NX_CHECK(registry.find("Upper right front") != nullptr);
    NX_CHECK(registry.find("Upper right front")->name == "front");
    registry.add_offline(make_entry("recorded", StreamKind::Offline, 0U));
    NX_CHECK(registry.size() == 3U);
    NX_CHECK(!to_string(registry).empty());
    {
        const nlohmann::json snapshot = registry;
        StreamRegistry restored{};
        from_json(snapshot, restored);
        NX_CHECK(restored.size() == registry.size());
    }
    NX_CHECK(registry.expire(100U + 2'001U) == 2U);
    NX_CHECK(registry.size() == 1U);
    NX_CHECK(registry.find("recorded") != nullptr);
    registry.clear_offline();
    NX_CHECK(registry.size() == 0U);
}

void test_decode_raw() {
    std::vector<std::uint8_t> out{};
    const std::array<std::uint8_t, 12> rgb{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    NX_CHECK(decode_raw_frame(recorder::VideoCodec::RawRgb24, rgb, 2U, 2U, out) ==
             DecodeStatus::Ok);
    NX_CHECK(out == std::vector<std::uint8_t>(rgb.begin(), rgb.end()));

    const std::array<std::uint8_t, 3> bgr{30, 20, 10};
    NX_CHECK(decode_raw_frame(recorder::VideoCodec::RawBgr24, bgr, 1U, 1U, out) ==
             DecodeStatus::Ok);
    NX_CHECK(out.size() == 3U && out[0] == 10U && out[1] == 20U && out[2] == 30U);

    const std::array<std::uint8_t, 6> nv12{16, 16, 16, 16, 128, 128};
    NX_CHECK(decode_raw_frame(recorder::VideoCodec::RawNv12, nv12, 2U, 2U, out) ==
             DecodeStatus::Ok);
    NX_CHECK(out.size() == 12U && out[0] == 0U && out[1] == 0U && out[2] == 0U);

    const std::array<std::uint8_t, 6> yuv420{16, 16, 16, 16, 128, 128};
    NX_CHECK(decode_raw_frame(recorder::VideoCodec::RawYuv420p, yuv420, 2U, 2U, out) ==
             DecodeStatus::Ok);
    NX_CHECK(out.size() == 12U && out[0] == 0U && out[1] == 0U && out[2] == 0U);

    const std::array<std::uint8_t, 16> bayer{128, 128, 128, 128, 128, 128, 128, 128,
                                             128, 128, 128, 128, 128, 128, 128, 128};
    NX_CHECK(decode_raw_frame(recorder::VideoCodec::RawBayer8, bayer, 4U, 4U, out) ==
             DecodeStatus::Ok);
    NX_CHECK(out.size() == 48U && out[0] == 128U && out[47] == 128U);

    NX_CHECK(decode_raw_frame(recorder::VideoCodec::H265, rgb, 2U, 2U, out) ==
             DecodeStatus::UnsupportedCodec);
    NX_CHECK(decode_raw_frame(static_cast<recorder::VideoCodec>(9999U), rgb, 2U, 2U, out) ==
             DecodeStatus::UnsupportedCodec);
    NX_CHECK(decode_raw_frame(recorder::VideoCodec::RawRgb24, rgb, 1921U, 2U, out) ==
             DecodeStatus::FrameTooLarge);
    NX_CHECK(decode_raw_frame(recorder::VideoCodec::RawRgb24,
                              std::span<const std::uint8_t>(rgb.data(), 3U), 2U, 2U,
                              out) == DecodeStatus::InvalidPayload);
}

void test_decode_status() {
    for (const auto& entry : nexigen::core::EnumTraits<DecodeStatus>::entries) {
        NX_CHECK(to_string(entry.value) == entry.name);
        DecodeStatus parsed{};
        NX_CHECK(from_string(entry.name, parsed) && parsed == entry.value);
        NX_CHECK(std::format("{}", entry.value) == entry.name);
        const nlohmann::json encoded = entry.value;
        DecodeStatus decoded{};
        from_json(encoded, decoded);
        NX_CHECK(decoded == entry.value);
    }
}

void test_aspect_fit() {
    const FitRect wide = aspect_fit(100.0F, 100.0F, 1920U, 1080U);
    NX_CHECK(wide.width == 100.0F);
    NX_CHECK(wide.height > 56.0F && wide.height < 57.0F);
    NX_CHECK(wide.y > 21.0F && wide.y < 22.0F);
    const FitRect tall = aspect_fit(100.0F, 100.0F, 100U, 200U);
    NX_CHECK(tall.height == 100.0F);
    NX_CHECK(tall.width == 50.0F);
    NX_CHECK(tall.x == 25.0F);
    const FitRect empty = aspect_fit(0.0F, 100.0F, 100U, 100U);
    NX_CHECK(empty.width == 0.0F && empty.height == 0.0F);
}

void test_handoff_and_sources() {
    FrameHandoff handoff(8U, 8U);
    DecodedFrame frame{};
    frame.width = 2U;
    frame.height = 2U;
    frame.capture_mono_ns = 1U;
    frame.rgb = {1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U};
    handoff.publish(frame);
    handoff.publish(frame);
    NX_CHECK(handoff.published() == 2U);
    NX_CHECK(handoff.dropped() == 1U);
    NX_CHECK(handoff.depth() == 2U);
    DecodedFrame acquired{};
    NX_CHECK(handoff.acquire(acquired));
    NX_CHECK(acquired.valid());
    NX_CHECK(acquired.rgb == frame.rgb);
    NX_CHECK(handoff.dropped() == 0U);
    NX_CHECK(handoff.acquired() == 1U);
    NX_CHECK(!handoff.to_string().empty());
    NX_CHECK(handoff.total_bytes() >= handoff.capacity_bytes());

    LiveFrameSource live("front", handoff);
    NX_CHECK(!live.seek(10U));
    NX_CHECK(live.stream_name() == "front");
    NX_CHECK(live.playing());
    live.pause();
    NX_CHECK(!live.playing());
    NX_CHECK(!live.acquire_latest(acquired));
    live.play();
    NX_CHECK(live.playing());

    FrameHandoff overflow(2U, 2U);
    DecodedFrame candidate{};
    candidate.width = 2U;
    candidate.height = 2U;
    candidate.rgb = {1U, 1U, 1U, 1U, 1U, 1U, 1U, 1U, 1U, 1U, 1U, 1U};
    for (std::uint64_t index = 0; index < 6U; ++index) {
        candidate.capture_mono_ns = index;
        overflow.publish(candidate);
    }
    DecodedFrame newest{};
    NX_CHECK(overflow.acquire(newest));
    NX_CHECK(newest.capture_mono_ns == 5U);

    FrameHandoff allocation_handoff(4U, 4U);
    DecodedFrame preallocated{};
    preallocated.width = 4U;
    preallocated.height = 4U;
    preallocated.rgb.assign(48U, 7U);
    allocation_handoff.publish(preallocated);
    const std::size_t before = g_allocation_count.load(std::memory_order_relaxed);
    g_count_allocations.store(true, std::memory_order_relaxed);
    for (int index = 0; index < 10; ++index) {
        allocation_handoff.publish(preallocated);
    }
    g_count_allocations.store(false, std::memory_order_relaxed);
    NX_CHECK(g_allocation_count.load(std::memory_order_relaxed) == before);
}

[[nodiscard]] bool write_replay_session(const std::string& root, std::uint64_t gap_ns = 1'000'000U,
                                        std::uint64_t frames = 2U) {
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 4096;
    settings.video_frame_buffer_bytes = 4096;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;
    settings.video_crc = recorder::VideoCrcMode::PerFrame;
    auto writer = recorder::SessionWriter::create(settings);
    if (!writer.has_value()) {
        return false;
    }
    recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Video";
    schema.encoding = "jsonschema";
    schema.data = std::vector<std::uint8_t>{'{', '}', '\n'};
    if (!writer->declare_schema(schema).has_value()) {
        return false;
    }
    struct Spec {
        const char* service;
        const char* name;
        std::uint8_t seed;
    };
    const std::array<Spec, 2> streams{{
        {"Nexigen/run/Video/up_right_front_cam", "up_right_front_cam", 0x10},
        {"Nexigen/run/Video/rear", "rear", 0x80},
    }};
    for (const auto& spec : streams) {
        const auto channel =
            writer->declare_channel(spec.service, 1, recorder::DatasetKind::Video, "nexigen.pod");
        if (!channel.has_value()) {
            return false;
        }
        recorder::VideoStreamConfig config{};
        config.set_stream_name(spec.name);
        config.codec = static_cast<std::uint16_t>(recorder::VideoCodec::RawRgb24);
        config.bitstream = static_cast<std::uint16_t>(recorder::BitstreamFormat::Raw);
        config.width = 2U;
        config.height = 2U;
        config.config_epoch = 1U;
        for (std::uint64_t index = 0; index < frames; ++index) {
            recorder::VideoFrameRef reference{};
            reference.set_stream_name(spec.name);
            reference.capture_mono_ns = 1'000'000U + index * gap_ns;
            reference.source_sequence = index;
            reference.config_epoch = 1U;
            const std::array<std::uint8_t, 12> pixels{static_cast<std::uint8_t>(spec.seed + index),
                                                      static_cast<std::uint8_t>(spec.seed + index),
                                                      static_cast<std::uint8_t>(spec.seed + index),
                                                      static_cast<std::uint8_t>(spec.seed + index),
                                                      static_cast<std::uint8_t>(spec.seed + index),
                                                      static_cast<std::uint8_t>(spec.seed + index),
                                                      static_cast<std::uint8_t>(spec.seed + index),
                                                      static_cast<std::uint8_t>(spec.seed + index),
                                                      static_cast<std::uint8_t>(spec.seed + index),
                                                      static_cast<std::uint8_t>(spec.seed + index),
                                                      static_cast<std::uint8_t>(spec.seed + index),
                                                      static_cast<std::uint8_t>(spec.seed + index)};
            const auto pixel_bytes = std::span<const std::byte>(
                reinterpret_cast<const std::byte*>(pixels.data()), pixels.size());
            if (!writer->append_video(*channel, config, reference, pixel_bytes).has_value()) {
                return false;
            }
        }
    }
    return writer->close().has_value();
}

void test_offline_source() {
    const std::string root = temp_root();
    NX_CHECK(write_replay_session(root));
    OfflineFrameSource source;
    NX_CHECK(source.open(root + "/sess", "up_right_front_cam"));
    NX_CHECK(source.frame_count() == 2U);
    NX_CHECK(source.first_capture_ns() == 1'000'000U);
    NX_CHECK(source.last_capture_ns() == 2'000'000U);
    NX_CHECK(source.stream_name() == "up_right_front_cam");
    NX_CHECK(!source.playing());
    source.play();
    DecodedFrame frame{};
    NX_CHECK(source.acquire_latest(frame));
    NX_CHECK(frame.valid());
    NX_CHECK(frame.rgb[0] == 0x10U);
    NX_CHECK(source.acquire_latest(frame));
    NX_CHECK(frame.rgb[0] == 0x11U);
    NX_CHECK(!source.acquire_latest(frame));
    NX_CHECK(source.seek(2'000'000U));
    source.play();
    NX_CHECK(source.acquire_latest(frame));
    NX_CHECK(frame.capture_mono_ns == 2'000'000U);
    NX_CHECK(source.seek(0U));
    source.pause();
    NX_CHECK(source.step_forward(frame));
    NX_CHECK(frame.capture_mono_ns == 1'000'000U);
    std::error_code error;
    std::filesystem::remove_all(root, error);
}

void test_offline_crc_failure() {
    const std::string root = temp_root() + "-crc";
    NX_CHECK(write_replay_session(root));
    auto reader = recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    const std::string vid_path = root + "/sess/" + reader->manifest().segments.front().vid_path;
    {
        std::fstream file(vid_path, std::ios::in | std::ios::out | std::ios::binary);
        NX_CHECK(static_cast<bool>(file));
        const char zero = 0;
        file.seekp(0);
        file.write(&zero, 1);
    }
    OfflineFrameSource source;
    NX_CHECK(source.open(root + "/sess", "up_right_front_cam"));
    source.play();
    DecodedFrame frame{};
    NX_CHECK(source.acquire_latest(frame));
    NX_CHECK(source.decode_rejections() == 1U);
    std::error_code error;
    std::filesystem::remove_all(root, error);
}

void test_offline_inventory_without_payload() {
    const std::string root = temp_root() + "-inventory";
    NX_CHECK(write_replay_session(root));
    auto reader = recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    const std::string vid_path = root + "/sess/" + reader->manifest().segments.front().vid_path;
    {
        std::ofstream truncate(vid_path, std::ios::trunc | std::ios::binary);
        NX_CHECK(static_cast<bool>(truncate));
    }
    OfflineFrameSource source;
    NX_CHECK(source.open(root + "/sess", "up_right_front_cam"));
    NX_CHECK(source.frame_count() == 2U);
    std::error_code error;
    std::filesystem::remove_all(root, error);
}

void test_replay_thread() {
    const std::string root = temp_root() + "-replay";
    NX_CHECK(write_replay_session(root));
    FrameHandoff handoff(8U, 8U);
    ReplayThread replay(handoff);
    NX_CHECK(replay.open(root + "/sess", "up_right_front_cam"));
    NX_CHECK(replay.frame_count() == 2U);
    NX_CHECK(replay.first_capture_ns() == 1'000'000U);
    NX_CHECK(replay.last_capture_ns() == 2'000'000U);
    for (int attempt = 0; attempt < 200 && handoff.published() == 0U; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    NX_CHECK(handoff.published() > 0U);
    replay.pause();
    NX_CHECK(!replay.playing());
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const std::uint64_t held = replay.position_ns();
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    NX_CHECK(replay.position_ns() == held);
    NX_CHECK(replay.seek(1'000'000U));
    NX_CHECK(replay.step());
    NX_CHECK(replay.stats().frames_decoded > 0U);
    replay.stop();
    std::error_code error;
    std::filesystem::remove_all(root, error);
}

void test_replay_timing() {
    const std::string root = temp_root() + "-timing";
    NX_CHECK(write_replay_session(root, 100'000'000U));
    FrameHandoff handoff(8U, 8U);
    ReplayThread replay(handoff);
    NX_CHECK(replay.open(root + "/sess", "up_right_front_cam"));
    for (int attempt = 0; attempt < 200 && handoff.published() < 1U; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    NX_CHECK(handoff.published() >= 1U);
    const auto first = std::chrono::steady_clock::now();
    for (int attempt = 0; attempt < 400 && handoff.published() < 2U; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    const auto second = std::chrono::steady_clock::now();
    NX_CHECK(handoff.published() >= 2U);
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(second - first);
    NX_CHECK(elapsed.count() >= 50);
    NX_CHECK(elapsed.count() <= 500);
    replay.stop();
    std::error_code error;
    std::filesystem::remove_all(root, error);
}

void test_large_offline_seek() {
    const std::string root = temp_root() + "-large";
    constexpr std::uint64_t kFrames = 1'000U;
    NX_CHECK(write_replay_session(root, 1'000'000U, kFrames));
    const std::size_t before = ::mallinfo2().uordblks;
    OfflineFrameSource source;
    NX_CHECK(source.open(root + "/sess", "up_right_front_cam"));
    const std::size_t after = ::mallinfo2().uordblks;
    NX_CHECK(source.frame_count() == kFrames);
    // Opening thousand-frame streams must hold metadata, not payload bytes.
    NX_CHECK(after <= before + (2U * 1024U * 1024U));

    auto reader = recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (reader.has_value()) {
        const std::string vid_path = root + "/sess/" + reader->manifest().segments.front().vid_path;
        std::fstream file(vid_path, std::ios::in | std::ios::out | std::ios::binary);
        NX_CHECK(static_cast<bool>(file));
        const char zero = 0;
        file.seekp(0);
        file.write(&zero, 1);
    }

    const std::uint64_t target = 1'000'000U + (kFrames - 1U) * 1'000'000U;
    NX_CHECK(source.seek(target));
    source.play();
    DecodedFrame frame{};
    NX_CHECK(source.acquire_latest(frame));
    NX_CHECK(frame.capture_mono_ns == target);
    NX_CHECK(source.decode_rejections() == 0U);
    std::error_code error;
    std::filesystem::remove_all(root, error);
}

void test_viewer_controller() {
    const std::string root = temp_root() + "-controller";
    NX_CHECK(write_replay_session(root));
    VideoViewConfig config{};
    config.resources.max_memory_mb = 64U;
    ViewerController controller(config, "");
    NX_CHECK(controller.initialize());
    NX_CHECK(controller.open_session(root + "/sess", "up_right_front_cam"));
    NX_CHECK(controller.mode() == ViewerMode::Replay);
    NX_CHECK(controller.selected_stream() == "up_right_front_cam");
    NX_CHECK(!to_string(controller).empty());
    NX_CHECK(!nlohmann::json(controller).is_null());
    NX_CHECK(controller.replay_active());
    controller.pause();
    NX_CHECK(!controller.playing());
    NX_CHECK(controller.seek(1'000'000U));
    NX_CHECK(controller.step());
    NX_CHECK(controller.stats().frames_decoded > 0U);
    const std::uint64_t generation = controller.source_generation();
    NX_CHECK(controller.select_stream("rear"));
    NX_CHECK(controller.selected_stream() == "rear");
    NX_CHECK(controller.replay_active());
    NX_CHECK(controller.source_generation() > generation);
    NX_CHECK(controller.set_mode(ViewerMode::Live));
    NX_CHECK(controller.mode() == ViewerMode::Live);
    NX_CHECK(controller.set_mode(ViewerMode::Replay));
    NX_CHECK(controller.mode() == ViewerMode::Replay);
    std::error_code error;
    std::filesystem::remove_all(root, error);
}

void test_live_discovery_expiry() {
    StreamRegistry registry(1'000U);
    StreamEntry entry{};
    entry.name = "stale";
    entry.kind = StreamKind::Live;
    entry.last_seen_ns = 0U;
    NX_CHECK(registry.add_live(entry));
    LiveDiscovery discovery(registry, "");
    discovery.poll(2'000U);
    NX_CHECK(registry.find("stale") == nullptr);
    NX_CHECK(!discovery.to_string().empty());
    NX_CHECK(!nlohmann::json(discovery).is_null());
}

void test_budget_rejection() {
    VideoViewConfig config{};
    config.resources.max_memory_mb = 8U;
    ViewerController controller(config, "");
    NX_CHECK(!controller.initialize());
    NX_CHECK(!controller.status_message().empty());
}

void test_config() {
    VideoViewConfig config{};
    config.service_name = "Nexigen/run-42/Video";
    config.max_streams = 4U;
    config.resources.max_memory_mb = 192U;
    config.resources.cpu_limit_percent = 40U;
    config.resources.eco_frame_rate = 12U;
    config.aliases.push_back(AliasEntry{"front", "Front camera"});
    config.state.mode = ViewerMode::Replay;
    config.state.selected_stream = "front";
    config.state.layout = "single";
    NX_CHECK(config.validate().has_value());
    const auto document = nlohmann::json(config);
    VideoViewConfig decoded{};
    from_json(document, decoded);
    NX_CHECK(decoded.service_name == config.service_name);
    NX_CHECK(decoded.max_streams == 4U);
    NX_CHECK(decoded.resources.max_memory_mb == 192U);
    NX_CHECK(decoded.resources.cpu_limit_percent == 40U);
    NX_CHECK(decoded.resources.eco_frame_rate == 12U);
    NX_CHECK(decoded.aliases.size() == 1U && decoded.aliases[0].label == "Front camera");
    NX_CHECK(decoded.state.mode == ViewerMode::Replay);
    NX_CHECK(decoded.state.selected_stream == "front");
    NX_CHECK(!decoded.to_string().empty());

    VideoViewConfig hostile = decoded;
    from_json(nlohmann::json::array(), hostile);
    NX_CHECK(hostile.service_name == config.service_name);
    from_json(
        nlohmann::json{
            {"resources", "wrong"}, {"max_streams", "wrong"}, {"aliases", 7}, {"state", 3}},
        hostile);
    NX_CHECK(hostile.max_streams == 4U);
    NX_CHECK(hostile.resources.max_memory_mb == 192U);
    NX_CHECK(hostile.state.selected_stream == "front");

    ResourceSettings bad{};
    bad.max_memory_mb = 0U;
    NX_CHECK(!bad.valid());
}

} // namespace

[[nodiscard]] std::optional<std::string> environment_value(const char* name) {
    const char* value = std::getenv(name);
    return value == nullptr ? std::nullopt : std::optional<std::string>{value};
}

void restore_environment(const char* name, const std::optional<std::string>& value) {
    if (value.has_value()) {
        static_cast<void>(::setenv(name, value->c_str(), 1));
    } else {
        static_cast<void>(::unsetenv(name));
    }
}

void test_config_io() {
    const auto old_xdg = environment_value("XDG_CONFIG_HOME");
    const auto old_home = environment_value("HOME");
    static_cast<void>(::setenv("XDG_CONFIG_HOME", "/tmp/xdg", 1));
    static_cast<void>(::unsetenv("HOME"));
    NX_CHECK(default_config_path() == "/tmp/xdg/nexigen/videoview.json");
    static_cast<void>(::unsetenv("XDG_CONFIG_HOME"));
    static_cast<void>(::setenv("HOME", "/tmp/home", 1));
    NX_CHECK(default_config_path() == "/tmp/home/.config/nexigen/videoview.json");
    static_cast<void>(::unsetenv("HOME"));
    NX_CHECK(default_config_path() == "videoview.json");
    restore_environment("XDG_CONFIG_HOME", old_xdg);
    restore_environment("HOME", old_home);

    const std::string root = temp_root() + "-config";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    VideoViewConfig config{};
    bool warning = true;
    NX_CHECK(load_config(root + "/missing.json", config, warning).has_value());
    NX_CHECK(!warning);
    NX_CHECK(config.service_name == VideoViewConfig{}.service_name);

    {
        std::ofstream out(root + "/corrupt.json", std::ios::trunc);
        out << "{not json\n";
    }
    NX_CHECK(!load_config(root + "/corrupt.json", config, warning).has_value());
    NX_CHECK(warning);
    {
        std::ofstream out(root + "/array.json", std::ios::trunc);
        out << "[]\n";
    }
    warning = false;
    NX_CHECK(!load_config(root + "/array.json", config, warning).has_value());
    NX_CHECK(warning);

    {
        std::ofstream out(root + "/valid.json", std::ios::trunc);
        out << R"({"service_name":"Svc","max_streams":4,"stream_ttl_ns":123,)"
               R"("storm_rate":9,"resources":{"max_memory_mb":96},)"
               R"("aliases":[{"name":"front","label":"Front"},7,{"name":"rear"}],)"
               R"("state":{"mode":"replay"}})";
    }
    VideoViewConfig loaded{};
    warning = true;
    NX_CHECK(load_config(root + "/valid.json", loaded, warning).has_value());
    NX_CHECK(!warning);
    NX_CHECK(loaded.service_name == "Svc");
    NX_CHECK(loaded.max_streams == 4U);
    NX_CHECK(loaded.stream_ttl_ns == 123U);
    NX_CHECK(loaded.storm_rate == 9U);
    NX_CHECK(loaded.resources.max_memory_mb == 96U);
    NX_CHECK(loaded.aliases.size() == 2U);
    NX_CHECK(loaded.state.mode == ViewerMode::Replay);

    loaded.aliases.push_back(AliasEntry{"rear", "Rear camera"});
    NX_CHECK(save_config(root + "/nested/dir/viewer.json", loaded).has_value());
    NX_CHECK(std::filesystem::is_regular_file(root + "/nested/dir/viewer.json"));
    VideoViewConfig roundtrip{};
    warning = true;
    NX_CHECK(load_config(root + "/nested/dir/viewer.json", roundtrip, warning).has_value());
    NX_CHECK(!warning);
    NX_CHECK(roundtrip.aliases.size() == 3U);
    NX_CHECK(roundtrip.resources.max_memory_mb == 96U);

    {
        std::ofstream blocker(root + "/blocker", std::ios::trunc);
        blocker << "x";
    }
    NX_CHECK(!save_config(root + "/blocker/sub/viewer.json", loaded).has_value());
    NX_CHECK(!save_config("/proc/nexigen-videoview-save.json", loaded).has_value());
    NX_CHECK(std::filesystem::create_directories(root + "/rename-dir", error));
    NX_CHECK(!save_config(root + "/rename-dir", loaded).has_value());

    VideoViewConfig invalid{};
    invalid.service_name.clear();
    NX_CHECK(!invalid.validate().has_value());
    invalid = VideoViewConfig{};
    invalid.max_streams = 0U;
    NX_CHECK(!invalid.validate().has_value());
    invalid = VideoViewConfig{};
    invalid.resources.max_memory_mb = 0U;
    NX_CHECK(!invalid.validate().has_value());
    NX_CHECK(!to_string(loaded).empty());
    NX_CHECK(std::format("{}", loaded) == loaded.to_string());
    std::filesystem::remove_all(root, error);
}

void test_telemetry_edges() {
    ViewerTelemetry telemetry;
    telemetry.record_received(3U);
    telemetry.record_dropped(2U);
    telemetry.record_rejections(4U);
    telemetry.record_transport_errors(5U);
    telemetry.set_handoff_depth(6);
    telemetry.set_decode_latency_ns(7);
    NX_CHECK(telemetry.received() == 3U);
    NX_CHECK(telemetry.dropped() == 2U);
    NX_CHECK(telemetry.rejections() == 4U);
    NX_CHECK(telemetry.transport_errors() == 5U);
    NX_CHECK(telemetry.handoff_depth() == 6);
    NX_CHECK(telemetry.decode_latency_ns() == 7);
    NX_CHECK(!telemetry.to_string().empty());
    NX_CHECK(std::format("{}", telemetry) == telemetry.to_string());
    telemetry.log_transport_error("transport boom");
    telemetry.log_decode_rejection("decode rejection");
}

void test_controller_and_discovery_edges() {
    const std::string root = temp_root() + "-edges";
    const std::string session = temp_root();
    NX_CHECK(write_replay_session(session));

    VideoViewConfig invalid_config{};
    invalid_config.service_name.clear();
    ViewerController invalid_controller(invalid_config, "");
    NX_CHECK(!invalid_controller.initialize());
    NX_CHECK(invalid_controller.status_message() == "invalid configuration");

    VideoViewConfig config{};
    config.resources.max_memory_mb = 64U;
    config.service_name = "Nexigen/Test/VideoViewEdges";
    ViewerController controller(config, "");
    NX_CHECK(controller.initialize());
    NX_CHECK(controller.set_mode(ViewerMode::Live));
    NX_CHECK(!controller.set_mode(ViewerMode::Replay));
    NX_CHECK(!controller.select_stream("missing"));
    NX_CHECK(controller.add_live_stream("front", 100U));
    NX_CHECK(controller.add_live_stream("front", 200U));
    NX_CHECK(controller.find("front") != nullptr);
    controller.pause();
    NX_CHECK(!controller.playing());
    controller.play();
    NX_CHECK(controller.playing());
    NX_CHECK(!controller.step());
    NX_CHECK(!controller.seek(1U));
    NX_CHECK(controller.first_capture_ns() == 0U);
    NX_CHECK(controller.last_capture_ns() == 0U);
    NX_CHECK(controller.position_ns() == 0U);
    static_cast<void>(controller.stats());
    NX_CHECK(controller.select_stream("front"));
    controller.refresh(300U);
    NX_CHECK(!controller.open_session(root + "/missing-session"));
    std::error_code directory_error;
    NX_CHECK(std::filesystem::create_directories(root + "/not-a-session", directory_error));
    NX_CHECK(!controller.open_session(root + "/not-a-session"));
    NX_CHECK(controller.open_session(session + "/sess"));
    NX_CHECK(controller.open_session(session + "/sess", "rear"));
    NX_CHECK(!to_string(controller).empty());
    controller.config().state.mode = ViewerMode::Live;

    VideoViewConfig invalid_run_config{};
    invalid_run_config.resources.max_memory_mb = 64U;
    const auto saved_run_id = environment_value("NEXIGEN_RUN_ID");
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
    ViewerController invalid_run_controller(invalid_run_config, "bad run");
    NX_CHECK(invalid_run_controller.initialize());
    NX_CHECK(invalid_run_controller.add_live_stream("front", 100U));
    NX_CHECK(!invalid_run_controller.select_stream("front"));
    NX_CHECK(invalid_run_controller.status_message() == "invalid stream service");
    restore_environment("NEXIGEN_RUN_ID", saved_run_id);

    StreamRegistry registry(1'000U, 1U);
    NX_CHECK(registry.add_live(make_entry("front", StreamKind::Live, 10U)));
    NX_CHECK(!registry.add_live(make_entry("rear", StreamKind::Live, 10U)));
    NX_CHECK(!registry.set_alias("missing", "label"));
    NX_CHECK(!to_string(StreamEntry{}).empty());
    NX_CHECK(!nlohmann::json(StreamEntry{}).is_null());
    StreamEntry ignored_entry{};
    ignored_entry.name = "keep";
    from_json(nlohmann::json::array(), ignored_entry);
    NX_CHECK(ignored_entry.name == "keep");
    registry.add_offline(make_entry("offline", StreamKind::Offline, 0U));
    registry.add_offline(make_entry("offline", StreamKind::Offline, 1U));
    NX_CHECK(registry.size() == 2U);
    from_json(nlohmann::json::array(), registry);
    NX_CHECK(registry.size() == 2U);

    LiveDiscovery blank_discovery(registry, "");
    NX_CHECK(!blank_discovery.start());
    blank_discovery.poll(2'000U);
    NX_CHECK(!blank_discovery.to_string().empty());
    LiveDiscovery stopped(registry, "stopped");
    stopped.stop();

    FrameHandoff empty_handoff(4U, 4U);
    DecodedFrame output{};
    NX_CHECK(!empty_handoff.acquire(output));
    DecodedFrame invalid_frame{};
    empty_handoff.publish(invalid_frame);
    NX_CHECK(empty_handoff.dropped() == 1U);
    FrameHandoff overflow(2U, 2U);
    DecodedFrame frame{};
    frame.width = 2U;
    frame.height = 2U;
    frame.rgb = {1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U};
    for (std::uint64_t index = 0; index < 10U; ++index) {
        frame.capture_mono_ns = index;
        overflow.publish(frame);
    }
    NX_CHECK(overflow.published() >= 4U);
    NX_CHECK(overflow.dropped() > 0U);

    OfflineFrameSource missing_source;
    NX_CHECK(!missing_source.open(root + "/missing", "front"));
    NX_CHECK(!missing_source.open(session + "/sess", "missing"));
    OfflineFrameSource tied_source;
    const std::string tied_root = temp_root() + "-tied";
    NX_CHECK(write_replay_session(tied_root, 0U));
    NX_CHECK(tied_source.open(tied_root + "/sess", "up_right_front_cam"));
    NX_CHECK(tied_source.frame_count() == 2U);

    std::vector<std::uint8_t> pixels{};
    const std::array<std::uint8_t, 12> rgb{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    NX_CHECK(decode_raw_frame(recorder::VideoCodec::RawRgb24, rgb, 0U, 2U, pixels) ==
             DecodeStatus::InvalidPayload);
    NX_CHECK(decode_raw_frame(recorder::VideoCodec::RawRgb24, rgb, 2U, 0U, pixels) ==
             DecodeStatus::InvalidPayload);

    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::remove_all(tied_root, error);
    std::filesystem::remove_all(session, error);
}

void test_model() {
    test_registry();
    test_decode_raw();
    test_decode_status();
    test_handoff_and_sources();
    test_aspect_fit();
    test_offline_source();
    test_offline_crc_failure();
    test_offline_inventory_without_payload();
    test_replay_thread();
    test_replay_timing();
    test_large_offline_seek();
    test_viewer_controller();
    test_live_discovery_expiry();
    test_budget_rejection();
    test_config();
    test_config_io();
    test_telemetry_edges();
    test_controller_and_discovery_edges();
}

} // namespace nexigen::videoview::tests
