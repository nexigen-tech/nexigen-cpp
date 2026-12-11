// nexigen-videoview — live/replay source owner implementation.
#include "viewer_controller.hpp"

#include <algorithm>
#include <cstdio>

#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/recorder/session_reader.hpp>

namespace nexigen::videoview {

namespace {

constexpr std::uint32_t kMaxWidth = 1920U;
constexpr std::uint32_t kMaxHeight = 1080U;
constexpr std::uint64_t kMebibyte = 1024ULL * 1024ULL;

[[nodiscard]] bool is_video(const recorder::DatasetInfo& dataset) noexcept {
    return dataset.kind == recorder::DatasetKind::Video;
}

[[nodiscard]] StreamEntry entry_from_dataset(const recorder::DatasetInfo& dataset) {
    StreamEntry entry{};
    entry.name = dataset.stream_name.empty() ? dataset.name : dataset.stream_name;
    const auto slash = entry.name.find_last_of('/');
    if (slash != std::string::npos) {
        entry.name = entry.name.substr(slash + 1U);
    }
    entry.kind = StreamKind::Offline;
    entry.codec = dataset.codec;
    entry.bitstream = dataset.bitstream;
    entry.width = dataset.width;
    entry.height = dataset.height;
    entry.records = dataset.records;
    entry.first_event_ns = dataset.first_event_ns;
    entry.last_event_ns = dataset.last_event_ns;
    return entry;
}

} // namespace

ViewerController::ViewerController(VideoViewConfig& config, std::string run_id)
    : config_(config), run_id_(std::move(run_id)),
      live_registry_(config.stream_ttl_ns, config.max_streams),
      offline_registry_(config.stream_ttl_ns), handoff_(kMaxWidth, kMaxHeight) {}

ViewerController::~ViewerController() {
    release_source();
}

bool ViewerController::initialize() {
    if (!config_.validate()) {
        status_ = "invalid configuration";
        return false;
    }
    const std::uint64_t budget =
        static_cast<std::uint64_t>(config_.resources.max_memory_mb) * kMebibyte;
    const std::uint64_t required =
        handoff_.total_bytes() + static_cast<std::uint64_t>(kMaxWidth) * kMaxHeight * 3U / 2U;
    if (required > budget) {
        status_ = "max_memory_mb is too small for one 1080p stream";
        return false;
    }
    apply_aliases();
    if (!run_id_.empty()) {
        discovery_ = std::make_unique<LiveDiscovery>(live_registry_, run_id_);
        if (!discovery_->start()) {
            status_ = "live discovery unavailable";
        }
    }
    return true;
}

void ViewerController::refresh(std::uint64_t now_ns) {
    if (discovery_ != nullptr && discovery_->active()) {
        discovery_->poll(now_ns);
    }
    if (live_ != nullptr && !selected_.empty()) {
        if (const StreamEntry* entry = live_registry_.find(selected_); entry != nullptr) {
            if (entry->width != live_width_ || entry->height != live_height_ ||
                static_cast<std::uint32_t>(entry->codec) != live_codec_) {
                live_width_ = entry->width;
                live_height_ = entry->height;
                live_codec_ = static_cast<std::uint32_t>(entry->codec);
                live_->update_config(entry->codec, entry->width, entry->height);
            }
        }
    }
    update_telemetry(stats());
}

const std::vector<StreamEntry>& ViewerController::entries() const noexcept {
    return mode_ == ViewerMode::Live ? live_registry_.entries() : offline_registry_.entries();
}

const StreamEntry* ViewerController::find(std::string_view name) const noexcept {
    return mode_ == ViewerMode::Live ? live_registry_.find(name) : offline_registry_.find(name);
}

bool ViewerController::set_mode(ViewerMode mode) {
    if (mode == mode_) {
        return true;
    }
    if (mode == ViewerMode::Replay && !session_open_) {
        status_ = "open a session first";
        return false;
    }
    release_source();
    selected_.clear();
    mode_ = mode;
    if (mode_ == ViewerMode::Replay && offline_registry_.size() == 0U) {
        static_cast<void>(load_offline_entries());
    }
    if (mode_ == ViewerMode::Live && discovery_ != nullptr && !discovery_->active()) {
        static_cast<void>(discovery_->start());
    }
    config_.state.mode = mode_;
    status_ = mode_ == ViewerMode::Live ? "live" : "replay";
    return true;
}

bool ViewerController::add_live_stream(std::string_view name, std::uint64_t now_ns) {
    if (live_registry_.find(name) != nullptr) {
        return true;
    }
    StreamEntry entry{};
    entry.name = std::string(name);
    entry.kind = StreamKind::Live;
    entry.last_seen_ns = now_ns;
    return live_registry_.add_live(entry);
}

bool ViewerController::open_session(const std::string& directory, std::string_view stream_name) {
    const auto reader = recorder::SessionReader::open(directory);
    if (!reader.has_value()) {
        status_ = "cannot open session";
        return false;
    }
    session_ = directory;
    config_.state.last_session = directory;
    offline_registry_.clear();
    const auto datasets = reader->datasets();
    if (!datasets.has_value()) {
        status_ = "cannot inventory session";
        return false;
    }
    for (const auto& dataset : *datasets) {
        if (is_video(dataset)) {
            offline_registry_.add_offline(entry_from_dataset(dataset));
        }
    }
    if (offline_registry_.size() == 0U) {
        status_ = "no video streams in session";
        return false;
    }
    session_open_ = true;
    static_cast<void>(set_mode(ViewerMode::Replay));
    const std::string target =
        stream_name.empty() ? offline_registry_.entries().front().name : std::string(stream_name);
    return select_stream(target);
}

bool ViewerController::select_stream(std::string_view name) {
    if (mode_ == ViewerMode::Replay && !session_open_) {
        status_ = "open a session first";
        return false;
    }
    const StreamEntry* entry = find(name);
    if (entry == nullptr) {
        status_ = "stream not found";
        return false;
    }
    release_source();
    selected_ = entry->name;
    config_.state.selected_stream = selected_;
    const bool opened = mode_ == ViewerMode::Live ? open_live(*entry) : open_replay(*entry);
    if (!opened) {
        selected_.clear();
        return false;
    }
    status_ = "stream active";
    return true;
}

void ViewerController::play() noexcept {
    if (replay_ != nullptr) {
        replay_->play();
    }
    live_playing_ = true;
}

void ViewerController::pause() noexcept {
    if (replay_ != nullptr) {
        replay_->pause();
    }
    live_playing_ = false;
}

bool ViewerController::step() {
    return replay_ != nullptr && replay_->step();
}

bool ViewerController::seek(std::uint64_t capture_mono_ns) noexcept {
    return replay_ != nullptr && replay_->seek(capture_mono_ns);
}

bool ViewerController::playing() const noexcept {
    return replay_ != nullptr ? replay_->playing() : live_playing_;
}

std::uint64_t ViewerController::first_capture_ns() const noexcept {
    return replay_ != nullptr ? replay_->first_capture_ns() : 0U;
}

std::uint64_t ViewerController::last_capture_ns() const noexcept {
    return replay_ != nullptr ? replay_->last_capture_ns() : 0U;
}

std::uint64_t ViewerController::position_ns() const noexcept {
    return replay_ != nullptr ? replay_->position_ns() : 0U;
}

CaptureStats ViewerController::stats() const noexcept {
    if (live_ != nullptr) {
        return live_->stats();
    }
    if (replay_ != nullptr) {
        return replay_->stats();
    }
    return {};
}

void ViewerController::release_source() noexcept {
    live_.reset();
    replay_.reset();
    ++source_generation_;
}

bool ViewerController::load_offline_entries() {
    if (session_.empty()) {
        return false;
    }
    const auto reader = recorder::SessionReader::open(session_);
    if (!reader.has_value()) {
        return false;
    }
    const auto datasets = reader->datasets();
    if (!datasets.has_value()) {
        return false;
    }
    offline_registry_.clear();
    for (const auto& dataset : *datasets) {
        if (is_video(dataset)) {
            offline_registry_.add_offline(entry_from_dataset(dataset));
        }
    }
    return offline_registry_.size() > 0U;
}

void ViewerController::apply_aliases() {
    for (const auto& alias : config_.aliases) {
        static_cast<void>(live_registry_.set_alias(alias.name, alias.label));
        static_cast<void>(offline_registry_.set_alias(alias.name, alias.label));
    }
}

bool ViewerController::open_live(const StreamEntry& entry) {
    CaptureConfig capture{};
    if (!run_id_.empty()) {
        const auto service = com::video_stream_service(run_id_, entry.name);
        if (!service.has_value()) {
            status_ = "invalid stream service";
            return false;
        }
        capture.service = *service;
    } else {
        capture.service = config_.service_name;
        if (!capture.service.empty() && capture.service.back() != '/') {
            capture.service.push_back('/');
        }
        capture.service += entry.name;
    }
    capture.codec = entry.codec;
    capture.bitstream = entry.bitstream;
    capture.width = entry.width;
    capture.height = entry.height;
    live_ = std::make_unique<LiveCaptureThread>(handoff_, capture);
    if (!live_->start()) {
        live_.reset();
        status_ = "cannot start live capture";
        return false;
    }
    live_codec_ = static_cast<std::uint32_t>(entry.codec);
    live_width_ = entry.width;
    live_height_ = entry.height;
    live_playing_ = true;
    return true;
}

bool ViewerController::open_replay(const StreamEntry& entry) {
    replay_ = std::make_unique<ReplayThread>(handoff_);
    if (!replay_->open(session_, entry.name)) {
        replay_.reset();
        status_ = "cannot replay stream";
        return false;
    }
    return true;
}

std::string ViewerController::to_string() const {
    return std::format("ViewerController(mode={}, selected={}, status={}, entries={}, "
                       "replay_active={}, playing={}, stats={})",
                       videoview::to_string(mode_), selected_, status_, entries().size(),
                       replay_active() ? "true" : "false", playing() ? "true" : "false",
                       stats().to_string());
}

void ViewerController::update_telemetry(const CaptureStats& current) {
    const auto delta = [](std::uint64_t now, std::uint64_t before) {
        return now > before ? now - before : 0U;
    };
    telemetry_.record_received(delta(current.frames_received, last_stats_.frames_received));
    telemetry_.record_dropped(delta(current.frames_dropped, last_stats_.frames_dropped));
    telemetry_.record_rejections(delta(current.decode_rejections, last_stats_.decode_rejections));
    telemetry_.record_transport_errors(
        delta(current.transport_errors, last_stats_.transport_errors));
    telemetry_.set_handoff_depth(static_cast<std::int64_t>(current.handoff_depth));
    telemetry_.set_decode_latency_ns(static_cast<std::int64_t>(current.last_decode_ns));
    if (delta(current.decode_rejections, last_stats_.decode_rejections) > 0U) {
        telemetry_.log_decode_rejection(selected_);
    }
    if (delta(current.transport_errors, last_stats_.transport_errors) > 0U) {
        telemetry_.log_transport_error(selected_);
    }
    last_stats_ = current;
}

} // namespace nexigen::videoview
