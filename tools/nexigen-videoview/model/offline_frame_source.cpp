// nexigen-videoview — offline replay implementation (change video-streams).
#include "offline_frame_source.hpp"

#include <algorithm>
#include <cstring>
#include <span>

#include "decode.hpp"

namespace nexigen::videoview {

namespace {

struct RefCollector {
    std::vector<nexigen::recorder::VideoFrameRef>* refs{nullptr};
};

bool collect_ref(void* context, const nexigen::recorder::RecordHeader& header,
                 std::span<const std::byte> payload, std::uint64_t /*offset*/) {
    if (header.type != static_cast<std::uint16_t>(nexigen::recorder::RecordType::VideoFrameRef)) {
        return true;
    }
    nexigen::recorder::VideoFrameRef reference{};
    if (nexigen::recorder::decode_video_frame_ref(payload, reference)) {
        static_cast<RefCollector*>(context)->refs->push_back(reference);
    }
    return true;
}

[[nodiscard]] bool matches_stream(const nexigen::recorder::DatasetInfo& dataset,
                                  std::string_view stream_name) noexcept {
    return dataset.kind == nexigen::recorder::DatasetKind::Video &&
           (dataset.stream_name == stream_name || dataset.name == stream_name);
}

} // namespace

OfflineFrameSource::OfflineFrameSource(std::uint32_t max_width, std::uint32_t max_height) noexcept
    : max_width_(max_width), max_height_(max_height) {}

bool OfflineFrameSource::open(const std::string& session_directory,
                              std::string_view stream_name) noexcept {
    auto opened = nexigen::recorder::SessionReader::open(session_directory);
    if (!opened.has_value()) {
        return false;
    }
    owned_reader_ = std::make_unique<nexigen::recorder::SessionReader>(std::move(*opened));
    reader_ = owned_reader_.get();
    const auto datasets = reader_->datasets();
    if (!datasets.has_value()) {
        return false;
    }
    const auto dataset = std::find_if(datasets->begin(), datasets->end(),
                                      [&](const nexigen::recorder::DatasetInfo& value) {
                                          return matches_stream(value, stream_name);
                                      });
    if (dataset == datasets->end()) {
        return false;
    }
    stream_name_ = dataset->stream_name.empty() ? dataset->name : dataset->stream_name;
    channel_id_ = dataset->channel_id;
    dataset_codec_ = dataset->codec;
    dataset_width_ = dataset->width;
    dataset_height_ = dataset->height;
    refs_.clear();
    RefCollector collector{&refs_};
    if (!reader_->for_each(channel_id_, true, 0U, 0U, false, collect_ref, &collector).has_value()) {
        return false;
    }
    std::sort(refs_.begin(), refs_.end(), [](const auto& lhs, const auto& rhs) {
        if (lhs.capture_mono_ns != rhs.capture_mono_ns) {
            return lhs.capture_mono_ns < rhs.capture_mono_ns;
        }
        return lhs.source_sequence < rhs.source_sequence;
    });
    if (!refs_.empty()) {
        first_capture_ns_ = refs_.front().capture_mono_ns;
        last_capture_ns_ = refs_.back().capture_mono_ns;
    }
    cursor_ = 0U;
    has_current_ = false;
    position_ns_ = first_capture_ns_;
    playing_ = false;
    return true;
}

bool OfflineFrameSource::decode_at(std::size_t index, DecodedFrame& out) noexcept {
    if (index >= refs_.size() || reader_ == nullptr) {
        return false;
    }
    const auto& reference = refs_[index];
    const auto bytes = reader_->read_video(reference);
    if (!bytes.has_value()) {
        ++decode_rejections_;
        return false;
    }
    const auto codec = reference.codec != 0U
                           ? static_cast<nexigen::recorder::VideoCodec>(reference.codec)
                           : dataset_codec_;
    const std::uint32_t width = reference.width != 0U ? reference.width : dataset_width_;
    const std::uint32_t height = reference.height != 0U ? reference.height : dataset_height_;
    const auto status =
        decode_raw_frame(codec,
                         std::span<const std::uint8_t>(
                             reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size()),
                         width, height, out.rgb, max_width_, max_height_);
    if (status != DecodeStatus::Ok) {
        ++decode_rejections_;
        return false;
    }
    out.width = width;
    out.height = height;
    out.capture_mono_ns = reference.capture_mono_ns;
    out.source_sequence = reference.source_sequence;
    out.config_epoch = reference.config_epoch;
    current_ = index;
    has_current_ = true;
    position_ns_ = reference.capture_mono_ns;
    return true;
}

bool OfflineFrameSource::acquire_latest(DecodedFrame& out) noexcept {
    if (!playing_ || cursor_ >= refs_.size()) {
        return false;
    }
    const std::size_t start = cursor_;
    for (std::size_t index = start; index < refs_.size(); ++index) {
        if (decode_at(index, out)) {
            cursor_ = index + 1U;
            return true;
        }
        ++cursor_;
    }
    return false;
}

bool OfflineFrameSource::seek(std::uint64_t capture_mono_ns) noexcept {
    if (refs_.empty()) {
        return false;
    }
    const auto found = std::lower_bound(refs_.begin(), refs_.end(), capture_mono_ns,
                                        [](const auto& reference, std::uint64_t target) {
                                            return reference.capture_mono_ns < target;
                                        });
    cursor_ =
        found == refs_.end() ? refs_.size() - 1U : static_cast<std::size_t>(found - refs_.begin());
    has_current_ = false;
    return true;
}

bool OfflineFrameSource::step_forward(DecodedFrame& out) noexcept {
    if (refs_.empty()) {
        return false;
    }
    const std::size_t start = has_current_ ? current_ + 1U : cursor_;
    for (std::size_t index = start; index < refs_.size(); ++index) {
        if (decode_at(index, out)) {
            cursor_ = index + 1U;
            return true;
        }
    }
    return false;
}

void OfflineFrameSource::play() noexcept {
    playing_ = true;
}

void OfflineFrameSource::pause() noexcept {
    playing_ = false;
}

std::string_view OfflineFrameSource::stream_name() const noexcept {
    return stream_name_;
}

bool OfflineFrameSource::playing() const noexcept {
    return playing_;
}

} // namespace nexigen::videoview
