// nexigen::tools::probe — service initialization, placement, thread start and public API.
#include "probe_service_impl.hpp"

namespace nexigen::tools::probe {

namespace {

std::string trim_token(std::string text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ' ||
                             text.back() == '\t')) {
        text.pop_back();
    }
    return text;
}

} // namespace

core::Result<void, std::string>
ProbeService::Impl::allocate_service_storage(const ProbeConfig& cfg) {
    const ProbeResourcePlan plan = compute_probe_resource_plan(cfg);
    static_cast<void>(latest.initialize(static_cast<std::size_t>(plan.latest_values_entries)));
    payload_scratch.resize(cfg.ipc.max_payload_bytes);
    response_scratch.resize(cfg.ipc.max_payload_bytes);
    batch_scratch.resize(proto::probe_batch_encoded_size);
    cold_scratch.resize(cfg.ipc.max_payload_bytes);
    for (std::size_t i = 0; i < 5U; ++i) {
        if (cfg.sources[i].enabled && !rings[i].initialize(cfg.sources[i].ring_slots)) {
            return std::unexpected("service: ring allocation failed");
        }
    }
    for (std::size_t i = 0; i < sessions.size(); ++i) {
        static_cast<void>(
            sessions[i].queue.initialize(cfg.ipc.max_queued_batches, cfg.ipc.max_payload_bytes));
        sessions[i].recv_buffer.resize(cfg.ipc.max_payload_bytes + 32U);
    }
    return {};
}

core::Result<void, std::string> ProbeService::Impl::load_service_token(const ProbeConfig& cfg) {
    if (!cfg.ipc.enabled) return {};
    auto raw_token = platform->read_file(cfg.ipc.auth_token_file, 4096);
    if (!raw_token) {
        return std::unexpected("ipc.auth_token_file: cannot read token file");
    }
    token = trim_token(std::move(*raw_token));
    if (token.empty() || token.size() > 4096U) {
        return std::unexpected("ipc.auth_token_file: token must be 1..4096 bytes");
    }
    return {};
}

void ProbeService::Impl::init_or_block_pmu(const ProbeConfig& cfg,
                                           const ProbeResolvedSelectors& selectors) {
    if ((capabilities.blocked_sources_mask & 1U) != 0U) {
        pmu.state = proto::ProbeSourceState::Degraded;
        pmu.reason = proto::ProbeDegradationReason::CapabilityMissing;
        pmu.diagnostic = capabilities.diagnostic;
        return;
    }
    if (!pmu_collector_initialize(pmu, *platform, cfg, selectors)) collectors_ok = false;
}

void ProbeService::Impl::init_or_block_resctrl(const ProbeConfig& cfg) {
    if ((capabilities.blocked_sources_mask & 2U) != 0U) {
        resctrl.state = proto::ProbeSourceState::Degraded;
        resctrl.reason = proto::ProbeDegradationReason::CapabilityMissing;
        return;
    }
    if (!resctrl_collector_initialize(resctrl, *platform, cfg)) collectors_ok = false;
}

void ProbeService::Impl::init_or_block_ebpf(const ProbeConfig& cfg,
                                            const ProbeResolvedSelectors& selectors) {
    if ((capabilities.blocked_sources_mask & 4U) != 0U) {
        ebpf.state = proto::ProbeSourceState::Degraded;
        ebpf.reason = proto::ProbeDegradationReason::CapabilityMissing;
        ebpf.diagnostic = capabilities.diagnostic;
        return;
    }
    if (!ebpf_collector_initialize(ebpf, *platform, cfg, selectors)) collectors_ok = false;
}

void ProbeService::Impl::init_or_block_nvme(const ProbeConfig& cfg,
                                            const ProbeResolvedSelectors& selectors) {
    if (!nvme_collector_initialize(nvme, *platform, cfg, selectors)) collectors_ok = false;
}

void ProbeService::Impl::init_or_block_gpu(const ProbeConfig& cfg,
                                           const ProbeResolvedSelectors& selectors) {
    if ((capabilities.blocked_sources_mask & 16U) != 0U) {
        gpu.state = proto::ProbeSourceState::Degraded;
        gpu.reason = proto::ProbeDegradationReason::CapabilityMissing;
        return;
    }
    if (!gpu_collector_initialize(gpu, *platform, cfg, selectors)) collectors_ok = false;
}

void ProbeService::Impl::publish_initial_source_states(const ProbeConfig& cfg) {
    const proto::ProbeSourceState states[5] = {pmu.state, resctrl.state, ebpf.state, nvme.state,
                                               gpu.state};
    const proto::ProbeDegradationReason reasons[5] = {pmu.reason, resctrl.reason, ebpf.reason,
                                                      nvme.reason, gpu.reason};
    for (std::size_t i = 0; i < 5U; ++i) {
        const auto kind = static_cast<proto::ProbeSourceKind>(i);
        if ((enabled_mask & (1U << i)) == 0U) {
            health->set_source_state(kind, proto::ProbeSourceState::Disabled,
                                     proto::ProbeDegradationReason::DisabledByConfig);
        } else if ((capabilities.blocked_sources_mask & (1U << i)) != 0U) {
            health->set_source_state(kind, proto::ProbeSourceState::Degraded,
                                     proto::ProbeDegradationReason::CapabilityMissing);
        } else {
            health->set_source_state(kind, states[i], reasons[i]);
        }
        (void)cfg;
    }
}

void ProbeService::Impl::configure_source_loops(const ProbeConfig& cfg,
                                                std::atomic<bool>& stop_flag) {
    for (std::size_t i = 0; i < 5U; ++i) {
        auto& loop = loops[i];
        loop = ProbeSourceLoopContext{};
        loop.platform = platform;
        loop.placement = cfg.placement;
        loop.source_config = cfg.sources[i];
        loop.role = static_cast<ProbeThreadRole>(
            static_cast<std::uint8_t>(ProbeThreadRole::SourcePmu) + static_cast<std::uint8_t>(i));
        loop.source = static_cast<proto::ProbeSourceKind>(i);
        loop.thread_name = "probe-src";
        loop.sampling_interval_ms = cfg.sampling_interval_ms;
        loop.stop = &stop_flag;
        loop.ring = &rings[i];
        loop.health = health;
        loop.startup_result = &source_startup[i];
        source_startup[i].store(0, std::memory_order_relaxed);
        tick_states[i] = Impl::SourceTickState{this, static_cast<int>(i)};
    }
}

core::Result<void, std::string> ProbeService::Impl::apply_main_placement() {
    proto::ProbePlacementStatus placement{};
    const core::Status applied = apply_role_placement(
        *platform, config->placement, ProbeThreadRole::Main, "probe-main", placement);
    const bool role_ok = applied.has_value() &&
                         (placement.failed_roles_mask & probe_role_bit(ProbeThreadRole::Main)) == 0;
    if (health != nullptr) {
        health->mark_placement_role(probe_role_bit(ProbeThreadRole::Main), role_ok);
    }
    if (!applied) return std::unexpected("placement.main: required placement failed");
    return {};
}

core::Result<void, std::string> ProbeService::Impl::spawn_service_threads() {
    thread_args[0] = ThreadArg{this, 0};
    if (pthread_create(&dispatcher_thread, nullptr, &Impl::dispatcher_thread_entry,
                       &thread_args[0]) != 0) {
        return std::unexpected("service: dispatcher thread creation failed");
    }
    dispatcher_started = true;
    if (listen_fd >= 0) {
        thread_args[1] = ThreadArg{this, 1};
        if (pthread_create(&endpoint_thread, nullptr, &Impl::endpoint_thread_entry,
                           &thread_args[1]) != 0) {
            return std::unexpected("service: endpoint thread creation failed");
        }
        endpoint_started = true;
    }
    for (std::size_t i = 0; i < 5U; ++i) {
        if ((enabled_mask & (1U << i)) == 0U) continue;
        thread_args[2 + i] = ThreadArg{this, static_cast<int>(i)};
        if (pthread_create(&source_threads[i], nullptr, &Impl::source_thread_entry,
                           &thread_args[2 + i]) != 0) {
            return std::unexpected("service: source thread creation failed");
        }
        source_started[i] = true;
    }
    return {};
}

void ProbeService::Impl::publish_service_lifecycle() {
    if (health == nullptr) return;
    bool any_degraded = false;
    for (std::size_t i = 0; i < 5U; ++i) {
        if ((enabled_mask & (1U << i)) == 0U) continue;
        const auto state = health->snapshot().sources[i].state;
        if (state == proto::ProbeSourceState::Degraded ||
            state == proto::ProbeSourceState::Unavailable) {
            any_degraded = true;
        }
    }
    health->set_lifecycle(any_degraded ? proto::ProbeLifecycleState::Degraded
                                       : proto::ProbeLifecycleState::Running);
}

core::Result<void, std::string> ProbeService::initialize(const ProbeConfig& config,
                                                         ProbePlatform& platform,
                                                         ProbeHealthRegistry& health,
                                                         std::atomic<bool>& stop) {
    Impl& impl = *impl_;
    impl.config = std::make_unique<ProbeConfig>(config);
    impl.platform = &platform;
    impl.health = &health;
    impl.stop = &stop;
    impl.enabled_mask = probe_enabled_source_mask(config);
    if (impl.enabled_mask == 0U) return std::unexpected("service: no enabled source");
    if (auto placement = impl.apply_main_placement(); !placement) return placement;
    const auto assessment = assess_capabilities(platform, config);
    if (!assessment) return std::unexpected("capabilities: probing failed");
    impl.capabilities = *assessment;
    if (auto storage = impl.allocate_service_storage(config); !storage) return storage;
    if (auto token = impl.load_service_token(config); !token) return token;
    std::string unresolved;
    const auto selectors = resolve_probe_selectors(platform, config, unresolved);
    if (!selectors) return std::unexpected("selectors: resolution failed");
    impl.selector_diagnostics = unresolved;
    impl.collectors_ok = true;
    impl.init_or_block_pmu(config, *selectors);
    impl.init_or_block_resctrl(config);
    impl.init_or_block_ebpf(config, *selectors);
    impl.init_or_block_nvme(config, *selectors);
    impl.init_or_block_gpu(config, *selectors);
    if (!impl.collectors_ok) return std::unexpected("collectors: initialization failed");
    impl.publish_initial_source_states(config);
    if (config.ipc.enabled && !impl.validate_endpoint_path(config.ipc.socket_path)) {
        return std::unexpected("ipc.socket_path: endpoint preparation failed");
    }
    impl.configure_source_loops(config, stop);
    impl.dispatcher_startup.store(0, std::memory_order_relaxed);
    impl.endpoint_startup.store(0, std::memory_order_relaxed);
    return {};
}

core::Result<void, std::string> ProbeService::start() {
    Impl& impl = *impl_;
    if (!impl.config) return std::unexpected("service: not initialized");
    if (impl.config->ipc.enabled && impl.listen_fd < 0 &&
        !impl.prepare_endpoint(impl.config->ipc.socket_path)) {
        return std::unexpected("ipc.socket_path: endpoint preparation failed");
    }
    if (auto spawn = impl.spawn_service_threads(); !spawn) {
        stop_and_join();
        return spawn;
    }
    if (auto ready = impl.wait_service_startup(); !ready) {
        stop_and_join();
        return ready;
    }
    impl.publish_service_lifecycle();
    return {};
}

void ProbeService::stop_and_join() noexcept {
    if (!impl_) return;
    Impl& impl = *impl_;
    if (impl.stop != nullptr) {
        impl.stop->store(true, std::memory_order_release);
    }
    if (impl.endpoint_started) {
        static_cast<void>(pthread_join(impl.endpoint_thread, nullptr));
        impl.endpoint_started = false;
    }
    if (impl.dispatcher_started) {
        static_cast<void>(pthread_join(impl.dispatcher_thread, nullptr));
        impl.dispatcher_started = false;
    }
    for (std::size_t i = 0; i < 5U; ++i) {
        if (impl.source_started[i]) {
            static_cast<void>(pthread_join(impl.source_threads[i], nullptr));
            impl.source_started[i] = false;
        }
    }
    if (impl.platform != nullptr) {
        if (impl.pmu.state != proto::ProbeSourceState::Disabled) {
            pmu_collector_shutdown(impl.pmu, *impl.platform);
        }
        ebpf_collector_shutdown(impl.ebpf, *impl.platform);
        nvme_collector_shutdown(impl.nvme, *impl.platform);
    }
    for (std::size_t i = 0; i < impl.sessions.size(); ++i) {
        if (impl.sessions[i].active.load(std::memory_order_acquire)) {
            impl.reset_session(i);
        }
    }
    impl.close_endpoint();
    if (!impl.token.empty()) {
        std::span<char> token_span(impl.token.data(), impl.token.size());
        proto::zeroize_token(token_span);
        impl.token.clear();
    }
}

void ProbeService::set_resource_status(const proto::ProbeResourceLimitsStatus& status) noexcept {
    if (impl_ && impl_->health != nullptr) impl_->health->set_resource_status(status);
}

bool ProbeService::endpoint_ready() const noexcept {
    return impl_ && impl_->listen_fd >= 0;
}

const std::string& ProbeService::socket_path() const noexcept {
    return impl_->socket_path;
}

const std::string& ProbeService::selector_diagnostics() const noexcept {
    return impl_->selector_diagnostics;
}

ProbeLatestValues& ProbeService::latest_values() noexcept {
    return impl_->latest;
}
ProbeClientRegistry& ProbeService::clients() noexcept {
    return impl_->registry;
}

ProbeClientQueue* ProbeService::client_queue(std::size_t session_index) noexcept {
    if (session_index >= impl_->sessions.size()) return nullptr;
    return &impl_->sessions[session_index].queue;
}

void ProbeService::inject_sample_for_test(const ProbeSampleEvent& event) noexcept {
    Impl& impl = *impl_;
    impl.latest.update_sample(event);
    for (std::size_t c = 0; c < impl.sessions.size(); ++c) {
        if (impl.session_accepts_event(c, event)) {
            impl.enqueue_batch_to_session(c, event);
        }
    }
}

bool ProbeService::test_push_source_ring(std::size_t source_index,
                                         const ProbeSampleEvent& event) noexcept {
    if (!impl_ || source_index >= 5U) return false;
    return impl_->rings[source_index].try_push(event);
}

void ProbeService::dispatch_once_for_test() noexcept {
    if (!impl_) return;
    impl_->process_requests_once();
    impl_->dispatch_rings_once();
    impl_->publish_health_if_due();
}

void ProbeService::test_handle_request(std::size_t session_index,
                                       const proto::ProbeRequest& request) {
    Impl& impl = *impl_;
    if (session_index >= impl.sessions.size()) return;
    PendingRequest pending{};
    pending.request = request;
    pending.request_id = request.request_id;
    pending.session = static_cast<std::uint16_t>(session_index);
    pending.decode_error = false;
    impl.handle_request(session_index, pending);
}

int ProbeService::test_add_client(const char* client_id) noexcept {
    Impl& impl = *impl_;
    const int slot = impl.open_session_slot();
    if (slot < 0) return -1;
    auto& s = impl.sessions[static_cast<std::size_t>(slot)];
    const std::uint64_t now = impl.platform != nullptr ? impl.now_mono() : 0;
    const int reg =
        impl.registry.register_session(client_id != nullptr ? client_id : "test-client", 1, 0, 0,
                                       now, static_cast<std::uint16_t>(s.queue.capacity()));
    if (reg < 0) {
        impl.reset_session(static_cast<std::size_t>(slot));
        return -1;
    }
    s.registry_index.store(reg, std::memory_order_release);
    s.has_registry.store(true, std::memory_order_release);
    s.ready.store(true, std::memory_order_release);
    if (client_id != nullptr) {
        for (std::size_t c = 0; c < sizeof(s.client_id) - 1 && client_id[c] != '\0'; ++c) {
            s.client_id[c] = client_id[c];
        }
        s.client_id[sizeof(s.client_id) - 1] = '\0';
    }
    if (impl.health != nullptr) {
        impl.health->set_connected_clients(impl.registry.connected_total());
    }
    return slot;
}

bool ProbeService::test_pop_frame(std::size_t session_index, proto::ProbeFrameHeader& header,
                                  std::vector<std::uint8_t>& payload) noexcept {
    Impl& impl = *impl_;
    if (session_index >= impl.sessions.size()) return false;
    auto& s = impl.sessions[session_index];
    std::size_t slot_size = 0;
    const std::uint8_t* slot = s.queue.peek_slot(slot_size);
    if (slot == nullptr) return false;
    const auto decoded = proto::decode_frame_header(std::span<const std::uint8_t>(slot, 32),
                                                    impl.config->ipc.max_payload_bytes);
    if (!decoded) return false;
    header = *decoded;
    payload.assign(slot + 32, slot + slot_size);
    s.queue.commit_pop(slot_size);
    return true;
}

} // namespace nexigen::tools::probe
