// nexigen::runtime — compiled WorkerThread helpers (change split-core-runtime,
// design D3/D4). The class template stays inline; only the non-template
// `probe_thread_spec` is compiled here.
#include <nexigen/runtime/worker_thread.hpp>

#include <stop_token>

namespace nexigen::runtime {

core::Status probe_thread_spec(const ThreadSpec& spec) noexcept {
    /// @brief Empty probe body: the probe only needs the start sequence.
    struct Body {
        /// @brief Return immediately; the stop token is unused.
        void run(std::stop_token) noexcept {}
    };
    WorkerThread<Body> worker{};
    const core::Status started = worker.start(spec, Body{});
    if (!started) {
        return started;
    }
    worker.join();
    return {};
}

} // namespace nexigen::runtime
