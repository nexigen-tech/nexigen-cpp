// nexigen::sm — transition audit log implementation (change add-sm).
#include <nexigen/sm/transition_audit.hpp>

#include <chrono>

namespace nexigen::sm {

TransitionAudit::TransitionAudit(std::string path, nexigen::runtime::ThreadSpec spec,
                                 TransitionMirrorFn mirror, void* mirror_context) noexcept
    : path_(std::move(path)), mirror_(mirror), mirror_context_(mirror_context) {
    file_ = std::fopen(path_.c_str(), "a");
    if (file_ == nullptr) {
        open_failed_ = true;
    } else {
        static_cast<void>(std::setvbuf(file_, nullptr, _IONBF, 0));
    }
    static_cast<void>(worker_.start(spec, Body{this}));
}

TransitionAudit::~TransitionAudit() {
    worker_.stop();
    if (file_ != nullptr) {
        std::fclose(file_);
        file_ = nullptr;
    }
}

void TransitionAudit::record(const TransitionRecord& record) noexcept {
    const auto pushed = queue_.try_push(record);
    if (!pushed.has_value()) {
        dropped_.fetch_add(1, std::memory_order_relaxed);
    }
}

void TransitionAudit::worker_loop(std::stop_token stop) noexcept {
    TransitionRecord record;
    for (;;) {
        bool drained_any = false;
        while (queue_.try_pop(record).has_value()) {
            drained_any = true;
            bool persisted = false;
            if (file_ != nullptr) {
                const int written = std::fprintf(
                    file_, "%llu %s %s->%s by %s: %.*s\n",
                    static_cast<unsigned long long>(record.timestamp_ns), record.function_group,
                    record.old_state, record.new_state, record.requester_id,
                    static_cast<int>(nexigen::contracts::to_string(record.result).size()),
                    nexigen::contracts::to_string(record.result).data());
                persisted = written >= 0;
            }
            if (!persisted) {
                write_failures_.fetch_add(1, std::memory_order_relaxed);
            }
            if (mirror_ != nullptr) {
                mirror_(mirror_context_, record);
            }
            recorded_.fetch_add(1, std::memory_order_relaxed);
        }
        if (stop.stop_requested()) {
            return;
        }
        if (!drained_any) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
}

} // namespace nexigen::sm
