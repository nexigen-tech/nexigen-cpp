// nexigen-videoview — live frame source implementation.
#include "live_frame_source.hpp"

#include <utility>

namespace nexigen::videoview {

LiveFrameSource::LiveFrameSource(std::string stream_name, FrameHandoff& handoff)
    : stream_name_(std::move(stream_name)), handoff_(handoff) {}

bool LiveFrameSource::acquire_latest(DecodedFrame& out) noexcept {
    if (!playing_) {
        return false;
    }
    return handoff_.acquire(out);
}

bool LiveFrameSource::seek(std::uint64_t /*capture_mono_ns*/) noexcept {
    return false;
}

void LiveFrameSource::play() noexcept {
    playing_ = true;
}

void LiveFrameSource::pause() noexcept {
    playing_ = false;
}

std::string_view LiveFrameSource::stream_name() const noexcept {
    return stream_name_;
}

bool LiveFrameSource::playing() const noexcept {
    return playing_;
}

} // namespace nexigen::videoview
