// nexigen-videoview — offline replay thread implementation.
#include "replay_thread.hpp"

#include <algorithm>
#include <chrono>

namespace nexigen::videoview {

ReplayThread::ReplayThread(FrameHandoff& handoff, std::uint32_t max_width, std::uint32_t max_height)
    : handoff_(handoff), source_(max_width, max_height) {}

ReplayThread::~ReplayThread() {
    stop();
}

bool ReplayThread::open(const std::string& session_directory, std::string_view stream_name) {
    if (!source_.open(session_directory, stream_name)) {
        return false;
    }
    stream_name_ = std::string(source_.stream_name());
    frame_count_.store(source_.frame_count(), std::memory_order_relaxed);
    first_capture_.store(source_.first_capture_ns(), std::memory_order_relaxed);
    last_capture_.store(source_.last_capture_ns(), std::memory_order_relaxed);
    position_.store(source_.position_ns(), std::memory_order_relaxed);
    source_.play();
    paused_.store(false, std::memory_order_relaxed);
    stop_.store(false, std::memory_order_release);
    thread_ = std::thread([this] { run(); });
    return true;
}

void ReplayThread::stop() noexcept {
    stop_.store(true, std::memory_order_release);
    if (thread_.joinable()) {
        thread_.join();
    }
}

bool ReplayThread::seek(std::uint64_t capture_mono_ns) noexcept {
    if (frame_count_.load(std::memory_order_relaxed) == 0U) {
        return false;
    }
    seek_target_.store(capture_mono_ns, std::memory_order_release);
    return true;
}

void ReplayThread::play() noexcept {
    paused_.store(false, std::memory_order_release);
}

void ReplayThread::pause() noexcept {
    paused_.store(true, std::memory_order_release);
}

bool ReplayThread::step() {
    if (frame_count_.load(std::memory_order_relaxed) == 0U) {
        return false;
    }
    const std::uint64_t sequence = step_request_.load(std::memory_order_relaxed) + 1U;
    step_request_.store(sequence, std::memory_order_release);
    for (int attempt = 0; attempt < 2000; ++attempt) {
        if (step_completed_.load(std::memory_order_acquire) >= sequence) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

CaptureStats ReplayThread::stats() const noexcept {
    CaptureStats snapshot{};
    snapshot.frames_received = frame_count_.load(std::memory_order_relaxed);
    snapshot.frames_decoded = published_.load(std::memory_order_relaxed);
    snapshot.frames_dropped = handoff_.dropped();
    snapshot.decode_rejections = rejected_.load(std::memory_order_relaxed);
    snapshot.handoff_depth = handoff_.depth();
    return snapshot;
}

bool ReplayThread::apply_seek() {
    const std::uint64_t target = seek_target_.exchange(UINT64_MAX, std::memory_order_acq_rel);
    if (target == UINT64_MAX) {
        return false;
    }
    return source_.seek(target);
}

void ReplayThread::publish(const DecodedFrame& frame, bool paced) {
    if (paced) {
        const std::uint64_t previous = position_.load(std::memory_order_relaxed);
        if (frame.capture_mono_ns > previous) {
            const auto delta = std::chrono::nanoseconds(frame.capture_mono_ns - previous);
            const auto limit = std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::milliseconds(100));
            std::this_thread::sleep_for(std::min(delta, limit));
        }
    }
    handoff_.publish(frame);
    position_.store(frame.capture_mono_ns, std::memory_order_relaxed);
    published_.fetch_add(1U, std::memory_order_relaxed);
}

void ReplayThread::run() {
    while (!stop_.load(std::memory_order_acquire)) {
        static_cast<void>(apply_seek());
        if (paused_.load(std::memory_order_acquire)) {
            const std::uint64_t requested = step_request_.load(std::memory_order_acquire);
            if (requested > step_completed_.load(std::memory_order_acquire)) {
                DecodedFrame frame{};
                if (source_.step_forward(frame)) {
                    publish(frame, false);
                }
                rejected_.store(source_.decode_rejections(), std::memory_order_relaxed);
                step_completed_.store(requested, std::memory_order_release);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            continue;
        }
        DecodedFrame frame{};
        if (!source_.acquire_latest(frame)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }
        rejected_.store(source_.decode_rejections(), std::memory_order_relaxed);
        publish(frame, true);
    }
}

} // namespace nexigen::videoview
