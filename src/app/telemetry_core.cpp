// Explicit instantiations of the COM-free built-in TelemetryCore policies.
// The definitions-support header holds the templates; the library compiles
// one instantiation per built-in policy so consumers link without instantiating.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <stop_token>
#include <utility>

#include <poll.h>
#include <signal.h>
#include <sys/signalfd.h>
#include <unistd.h>

#include "bootstrap_diagnostics.hpp"
#include <nexigen/app/command_line.hpp>
#include <nexigen/chrono/time_base_client.hpp>
#include <nexigen/chrono/time_base_clock.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/core/diagnostic_binding.hpp>
#include <nexigen/app/detail/policies_impl.hpp>
#include <nexigen/app/detail/telemetry_core_impl.hpp>
#include <nexigen/app/stop_reason.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/worker_thread.hpp>

#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/app/policies/file_policy.hpp>
#include <nexigen/app/policies/null_policy.hpp>

namespace nexigen::app::detail {

/// @brief Compiled watcher state behind `SignalWatcher`.
class SignalWatcher::Impl {
public:
    /// @brief Worker body forwarding the stop token to the compiled poll loop.
    struct Body {
        Impl* owner{nullptr}; ///< Owning watcher; outlived by the worker.

        /// @brief Worker entry point; polls until stop is requested.
        /// @param stop Stop token owned by the worker thread.
        void run(std::stop_token stop) noexcept { owner->run(stop); }
    };

    /// @brief Poll the signalfd until the stop token is requested.
    /// @param stop Stop token owned by the worker thread.
    void run(std::stop_token stop) noexcept {
        while (!stop.stop_requested()) {
            pollfd descriptor{fd, POLLIN, 0};
            const int ready = ::poll(&descriptor, 1, 100);
            if (ready <= 0) {
                continue; // timeout: re-check the stop token
            }
            signalfd_siginfo info{};
            const ssize_t got = ::read(fd, &info, sizeof info);
            if (got != static_cast<ssize_t>(sizeof info)) {
                continue;
            }
            StopReason reason = StopReason::None;
            if (info.ssi_signo == static_cast<std::uint32_t>(SIGINT)) {
                reason = StopReason::Sigint;
            } else if (info.ssi_signo == static_cast<std::uint32_t>(SIGTERM)) {
                reason = StopReason::Sigterm;
            } else if (info.ssi_signo == static_cast<std::uint32_t>(SIGHUP)) {
                reason = StopReason::Sighup;
            } else {
                continue;
            }
            if (dispatch != nullptr) {
                dispatch(target, reason);
            }
        }
    }

    int fd{-1};                                     ///< Open signalfd descriptor, or -1.
    void* target{nullptr};                          ///< Type-erased receiver; never owned.
    SignalWatcher::StopDispatch dispatch{nullptr};  ///< Receiver stop callback.
    nexigen::runtime::WorkerThread<Body> worker_{}; ///< LAST member: joins before fd closes.
};

SignalWatcher::SignalWatcher() noexcept = default;
SignalWatcher::~SignalWatcher() {
    stop();
}

core::Status SignalWatcher::start_erased(void* target, const sigset_t& mask,
                                         const nexigen::runtime::ThreadSpec& spec,
                                         StopDispatch dispatch) noexcept {
    // Double-start guard (app/application "the second call returns
    // Conflict and installs no watcher"; analysis #22): a second
    // signalfd would leak a descriptor and a second watcher thread.
    if (active() || (impl_ && impl_->worker_.joinable())) {
        return std::unexpected(core::ErrorCode::Conflict);
    }
    const int fd = ::signalfd(-1, &mask, SFD_CLOEXEC | SFD_NONBLOCK);
    if (fd < 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    if (!impl_) {
        impl_.reset(new (std::nothrow) Impl{});
        if (!impl_) {
            static_cast<void>(::close(fd));
            return std::unexpected(core::ErrorCode::ResourceExhausted);
        }
    }
    impl_->fd = fd;
    impl_->target = target;
    impl_->dispatch = dispatch;
    const core::Status started = impl_->worker_.start(spec, Impl::Body{impl_.get()});
    if (!started) {
        impl_->target = nullptr;
        impl_->dispatch = nullptr;
        static_cast<void>(::close(fd));
        impl_->fd = -1;
        return started;
    }
    return {};
}

void SignalWatcher::stop() noexcept {
    if (!impl_) {
        return;
    }
    impl_->worker_.stop();
    if (impl_->fd >= 0) {
        static_cast<void>(::close(impl_->fd));
        impl_->fd = -1;
    }
    impl_->target = nullptr;
    impl_->dispatch = nullptr;
}

bool SignalWatcher::active() const noexcept {
    return impl_ && impl_->fd >= 0;
}

bool SignalWatcher::thread_ready() const noexcept {
    return impl_ && impl_->worker_.ready();
}

std::uint64_t SignalWatcher::thread_mask() const noexcept {
    return impl_ ? impl_->worker_.mask() : 0U;
}

const nexigen::runtime::ThreadApplyReport& SignalWatcher::thread_report() const noexcept {
    if (impl_) {
        return impl_->worker_.report();
    }
    static const nexigen::runtime::ThreadApplyReport empty{};
    return empty;
}

core::Status load_telemetry_core_settings(const CommandLineOptions& options,
                                          Settings& loaded) noexcept {
    if (options.help) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Settings settings{};
    const core::Status status = load_app_settings(options, settings);
    loaded = std::move(settings);
    return status;
}

/// @brief Compiled runtime state behind `TelemetryCoreRuntime`.
class TelemetryCoreRuntime::Impl {
public:
    [[nodiscard]] core::Status attach_time_base(const Settings& settings) noexcept {
        chrono::TimeBaseClientConfig client{};
        if (settings.chrono().required_domains().size() > client.required_domains.size()) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        for (std::size_t i = 0; i < settings.chrono().required_domains().size(); ++i) {
            client.required_domains[i] = settings.chrono().required_domains()[i];
        }
        client.required_count =
            static_cast<std::uint8_t>(settings.chrono().required_domains().size());
        client.stale_after = settings.chrono().stale_after();
        client.holdover = settings.chrono().holdover();

        const core::DiagnosticBinding bootstrap_binding{
            &bootstrap_, [](void* self, const core::DiagnosticEvent& event) noexcept {
                static_cast<detail::BootstrapDiagnostics*>(self)->diagnostic(event);
            }};
        auto attached = chrono::TimeBaseClient::attach(settings.chrono().segment_name(), client,
                                                       bootstrap_binding);
        if (!attached) {
            return std::unexpected(attached.error());
        }
        time_base_.emplace(std::move(*attached));

        // Telemetry renderers derive UTC from the same published calibration;
        // binding the segment here keeps the sinks independent of the client
        // object's lifetime and of the settings plumbing.
        return chrono::TimeBaseClock::attach(settings.chrono().segment_name());
    }

    [[nodiscard]] bool begin_tick() noexcept {
        const core::Result<chrono::Timestamp> now = chrono::Timestamp::now();
        if (!now || !time_base_ ||
            time_base_->on_tick(now->nanoseconds()) == chrono::ClientState::Lost) {
            return false;
        }
        return true;
    }

    void bind_diagnostics(core::DiagnosticBinding binding) noexcept {
        if (time_base_) {
            time_base_->bind_diagnostics(binding);
        }
    }

    void detach_time_base() noexcept {
        chrono::TimeBaseClock::detach();
        time_base_.reset();
    }

    [[nodiscard]] chrono::TimeBaseClient& chrono() noexcept {
        if (!time_base_.has_value()) {
            std::unreachable();
        }
        return *time_base_;
    }

    std::optional<chrono::TimeBaseClient> time_base_{};
    detail::BootstrapDiagnostics bootstrap_{};
};

TelemetryCoreRuntime::TelemetryCoreRuntime() noexcept = default;
TelemetryCoreRuntime::~TelemetryCoreRuntime() {
    delete impl_;
}

core::Status TelemetryCoreRuntime::attach_time_base(const Settings& settings) noexcept {
    if (impl_ == nullptr) {
        impl_ = new (std::nothrow) Impl{};
        if (impl_ == nullptr) {
            return std::unexpected(core::ErrorCode::ResourceExhausted);
        }
    }
    return impl_->attach_time_base(settings);
}

void TelemetryCoreRuntime::bind_time_base_diagnostics(core::DiagnosticBinding binding) noexcept {
    if (impl_ != nullptr) {
        impl_->bind_diagnostics(binding);
    }
}

bool TelemetryCoreRuntime::begin_tick() noexcept {
    return impl_ != nullptr && impl_->begin_tick();
}

void TelemetryCoreRuntime::detach_time_base() noexcept {
    if (impl_ != nullptr) {
        impl_->detach_time_base();
    }
}

chrono::TimeBaseClient& TelemetryCoreRuntime::chrono() noexcept {
    return impl_->chrono();
}

} // namespace nexigen::app::detail

namespace nexigen::app {

template class TelemetryCore<policies::ConsolePolicy, 256, 8>;
template class TelemetryCore<policies::FilePolicy, 256, 8>;
template class TelemetryCore<policies::NullPolicy, 256, 8>;

template core::Result<std::unique_ptr<TelemetryCore<policies::ConsolePolicy, 256, 8>>>
make_telemetry_core<policies::ConsolePolicy, 256, 8>() noexcept;
template core::Result<std::unique_ptr<TelemetryCore<policies::FilePolicy, 256, 8>>>
make_telemetry_core<policies::FilePolicy, 256, 8>() noexcept;
template core::Result<std::unique_ptr<TelemetryCore<policies::NullPolicy, 256, 8>>>
make_telemetry_core<policies::NullPolicy, 256, 8>() noexcept;

} // namespace nexigen::app
