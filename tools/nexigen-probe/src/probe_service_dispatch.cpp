// nexigen::tools::probe — request dispatch, payload builders and collector threads.
#include "probe_service_impl.hpp"

namespace nexigen::tools::probe {

namespace {

constexpr proto::ProbeSourceKind kPmu = proto::ProbeSourceKind::Pmu;
constexpr proto::ProbeSourceKind kResctrl = proto::ProbeSourceKind::Resctrl;
constexpr proto::ProbeSourceKind kEbpf = proto::ProbeSourceKind::Ebpf;
constexpr proto::ProbeSourceKind kNvme = proto::ProbeSourceKind::Nvme;
constexpr proto::ProbeSourceKind kGpu = proto::ProbeSourceKind::Gpu;

constexpr CatalogDef kCatalog[] = {
    {kPmu, "pmu.l1d_references", "count", 0x0FU},
    {kPmu, "pmu.l1d_misses", "count", 0x0FU},
    {kPmu, "pmu.llc_references", "count", 0x0FU},
    {kPmu, "pmu.llc_misses", "count", 0x0FU},
    {kPmu, "pmu.branch_instructions", "count", 0x0FU},
    {kPmu, "pmu.branch_misses", "count", 0x0FU},
    {kPmu, "pmu.cycles", "count", 0x0FU},
    {kPmu, "pmu.instructions", "count", 0x0FU},
    {kResctrl, "resctrl.llc_occupancy_bytes", "bytes", 0x09U},
    {kResctrl, "resctrl.mbm_total_bytes", "bytes", 0x09U},
    {kResctrl, "resctrl.mbm_local_bytes", "bytes", 0x09U},
    {kEbpf, "ebpf.network_rx_bytes", "bytes", 0x03U},
    {kEbpf, "ebpf.network_tx_bytes", "bytes", 0x03U},
    {kEbpf, "ebpf.block_read_bytes", "bytes", 0x03U},
    {kEbpf, "ebpf.block_write_bytes", "bytes", 0x03U},
    {kEbpf, "ebpf.off_cpu_ns", "ns", 0x03U},
    {kNvme, "nvme.data_units_read", "units", 0x05U},
    {kNvme, "nvme.data_units_written", "units", 0x05U},
    {kNvme, "nvme.host_read_commands", "count", 0x05U},
    {kNvme, "nvme.host_write_commands", "count", 0x05U},
    {kNvme, "nvme.temperature_celsius", "celsius", 0x05U},
    {kNvme, "nvme.percentage_used", "percent", 0x05U},
    {kNvme, "nvme.media_errors", "count", 0x05U},
    {kNvme, "nvme.critical_warning", "bitmask", 0x05U},
    {kGpu, "gpu.utilization_percent", "percent", 0x05U},
    {kGpu, "gpu.memory_used_bytes", "bytes", 0x05U},
    {kGpu, "gpu.memory_total_bytes", "bytes", 0x05U},
    {kGpu, "gpu.temperature_celsius", "celsius", 0x05U},
    {kGpu, "gpu.power_watts", "watts", 0x05U},
};
static_assert(sizeof(kCatalog) / sizeof(kCatalog[0]) <= 64U, "catalog must fit fixed 64 entries");

bool valid_source_mask(std::uint16_t mask) noexcept {
    return (mask & ~0x001FU) == 0U;
}

} // namespace

proto::ProbeErrorCode
ProbeService::Impl::build_catalog_payload(const proto::ProbeRequest& request,
                                          std::span<std::uint8_t>& out) noexcept {
    if (request.cursor != 0U || request.limit > 64U || !valid_source_mask(request.source_mask)) {
        return proto::ProbeErrorCode::InvalidRequest;
    }
    health_scratch = health != nullptr ? health->snapshot() : proto::ProbeHealthStatus{};
    catalog_scratch = proto::ProbeMetricCatalog{};
    catalog_scratch.schema_version = 1;
    for (std::size_t i = 0; i < 5U; ++i) {
        catalog_scratch.source_states[i] = health_scratch.sources[i].state;
        catalog_scratch.source_reasons[i] = health_scratch.sources[i].reason;
    }
    std::uint16_t total = 0;
    for (const auto& def : kCatalog) {
        if (!catalog_def_matches(def, request)) continue;
        ++total;
        if (catalog_scratch.count >= 64U) continue;
        const std::uint16_t bit =
            static_cast<std::uint16_t>(1U << static_cast<unsigned>(def.source));
        auto& entry = catalog_scratch.entries[catalog_scratch.count];
        fill_catalog_entry(def, bit, entry);
        ++catalog_scratch.count;
    }
    catalog_scratch.total = total;
    if (proto::probe_metric_catalog_encoded_size > config->ipc.max_payload_bytes) {
        return proto::ProbeErrorCode::Overloaded;
    }
    out = std::span<std::uint8_t>(cold_scratch.data(), proto::probe_metric_catalog_encoded_size);
    if (!proto::encode_probe_metric_catalog(out, catalog_scratch)) {
        return proto::ProbeErrorCode::InternalError;
    }
    return proto::ProbeErrorCode::Ok;
}

proto::ProbeErrorCode
ProbeService::Impl::build_clients_payload(std::size_t session_index,
                                          const proto::ProbeRequest& request,
                                          std::span<std::uint8_t>& out) noexcept {
    if (request.cursor != 0U || request.limit > 16U || !valid_source_mask(request.source_mask)) {
        return proto::ProbeErrorCode::InvalidRequest;
    }
    if (request.entity[0] != '\0' || request.cgroup[0] != '\0' || request.device[0] != '\0' ||
        request.metric[0] != '\0') {
        return proto::ProbeErrorCode::InvalidRequest;
    }
    const int self = sessions[session_index].registry_index.load(std::memory_order_acquire);
    registry.snapshot(self, client_list_scratch);
    if (proto::probe_client_list_encoded_size > config->ipc.max_payload_bytes) {
        return proto::ProbeErrorCode::Overloaded;
    }
    out = std::span<std::uint8_t>(cold_scratch.data(), proto::probe_client_list_encoded_size);
    if (!proto::encode_probe_client_list(out, client_list_scratch)) {
        return proto::ProbeErrorCode::InternalError;
    }
    return proto::ProbeErrorCode::Ok;
}

proto::ProbeErrorCode
ProbeService::Impl::build_values_payload(const proto::ProbeRequest& request,
                                         std::span<std::uint8_t>& out) noexcept {
    if (!valid_source_mask(request.source_mask)) {
        return proto::ProbeErrorCode::InvalidRequest;
    }
    ProbeLatestValuesFilter filter{};
    filter.source_mask = request.source_mask;
    filter.entity = request.entity;
    filter.cgroup = request.cgroup;
    filter.device = request.device;
    filter.metric = request.metric;
    if (!latest.query(request.cursor, request.limit, filter, snapshot_scratch)) {
        return proto::ProbeErrorCode::InvalidRequest;
    }
    if (proto::probe_value_snapshot_encoded_size > config->ipc.max_payload_bytes) {
        return proto::ProbeErrorCode::Overloaded;
    }
    out = std::span<std::uint8_t>(cold_scratch.data(), proto::probe_value_snapshot_encoded_size);
    if (!proto::encode_probe_value_snapshot(out, snapshot_scratch)) {
        return proto::ProbeErrorCode::InternalError;
    }
    return proto::ProbeErrorCode::Ok;
}

void ProbeService::Impl::handle_subscribe(std::size_t session_index,
                                          const proto::ProbeRequest& request) noexcept {
    if (!valid_source_mask(request.source_mask)) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::InvalidRequest, {}));
        return;
    }
    auto& s = sessions[session_index];
    const std::uint16_t effective_mask =
        request.source_mask != 0U ? request.source_mask : enabled_mask;
    s.source_mask.store(effective_mask, std::memory_order_release);
    std::memcpy(s.filter_entity, request.entity, sizeof(s.filter_entity));
    std::memcpy(s.filter_cgroup, request.cgroup, sizeof(s.filter_cgroup));
    std::memcpy(s.filter_device, request.device, sizeof(s.filter_device));
    std::memcpy(s.filter_metric, request.metric, sizeof(s.filter_metric));
    const int reg = s.registry_index.load(std::memory_order_acquire);
    registry.set_source_mask(reg, effective_mask);
    registry.set_flag(reg, probe_client_flag_subscribed, effective_mask != 0U);
    static_cast<void>(
        send_response(session_index, request.request_id, proto::ProbeErrorCode::Ok, {}));
}

void ProbeService::Impl::handle_bye(std::size_t session_index,
                                    const proto::ProbeRequest& request) noexcept {
    static_cast<void>(
        send_response(session_index, request.request_id, proto::ProbeErrorCode::Ok, {}));
    sessions[session_index].close_after_drain.store(true, std::memory_order_release);
    const int reg = sessions[session_index].registry_index.load(std::memory_order_acquire);
    registry.set_flag(reg, probe_client_flag_closing, true);
}

void ProbeService::Impl::handle_status(std::size_t session_index,
                                       const proto::ProbeRequest& request) noexcept {
    health_scratch = health != nullptr ? health->snapshot() : proto::ProbeHealthStatus{};
    const std::size_t size = proto::probe_health_status_encoded_size;
    if (size > config->ipc.max_payload_bytes) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::Overloaded, {}));
        return;
    }
    std::span<std::uint8_t> payload(cold_scratch.data(), size);
    if (!proto::encode_probe_health_status(payload, health_scratch)) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::InternalError, {}));
        return;
    }
    static_cast<void>(
        send_response(session_index, request.request_id, proto::ProbeErrorCode::Ok, payload));
}

void ProbeService::Impl::handle_list_metrics(std::size_t session_index,
                                             const proto::ProbeRequest& request) noexcept {
    std::span<std::uint8_t> payload;
    const auto error = build_catalog_payload(request, payload);
    static_cast<void>(
        send_response(session_index, request.request_id, error,
                      error == proto::ProbeErrorCode::Ok ? payload : std::span<std::uint8_t>{}));
}

void ProbeService::Impl::handle_list_clients(std::size_t session_index,
                                             const proto::ProbeRequest& request) noexcept {
    std::span<std::uint8_t> payload;
    const auto error = build_clients_payload(session_index, request, payload);
    static_cast<void>(
        send_response(session_index, request.request_id, error,
                      error == proto::ProbeErrorCode::Ok ? payload : std::span<std::uint8_t>{}));
}

void ProbeService::Impl::handle_values(std::size_t session_index,
                                       const proto::ProbeRequest& request) noexcept {
    std::span<std::uint8_t> payload;
    const auto error = build_values_payload(request, payload);
    static_cast<void>(
        send_response(session_index, request.request_id, error,
                      error == proto::ProbeErrorCode::Ok ? payload : std::span<std::uint8_t>{}));
}

void ProbeService::Impl::handle_resync(std::size_t session_index,
                                       const proto::ProbeRequest& request) noexcept {
    if (!valid_source_mask(request.source_mask)) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::InvalidRequest, {}));
        return;
    }
    ProbeLatestValuesFilter filter{};
    filter.source_mask = request.source_mask;
    filter.entity = request.entity;
    filter.cgroup = request.cgroup;
    filter.device = request.device;
    filter.metric = request.metric;
    if (!latest.query(0, 64, filter, snapshot_scratch)) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::InvalidRequest, {}));
        return;
    }
    health_scratch = health != nullptr ? health->snapshot() : proto::ProbeHealthStatus{};
    const std::size_t health_size = proto::probe_health_status_encoded_size;
    const std::size_t snapshot_size = proto::probe_value_snapshot_encoded_size;
    if (health_size + snapshot_size > config->ipc.max_payload_bytes) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::Overloaded, {}));
        return;
    }
    std::span<std::uint8_t> payload(cold_scratch.data(), health_size + snapshot_size);
    if (!proto::encode_probe_health_status(payload.first(health_size), health_scratch) ||
        !proto::encode_probe_value_snapshot(payload.subspan(health_size), snapshot_scratch)) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::InternalError, {}));
        return;
    }
    registry.record_resync(sessions[session_index].registry_index.load(std::memory_order_acquire));
    static_cast<void>(
        send_response(session_index, request.request_id, proto::ProbeErrorCode::Ok, payload));
}

void ProbeService::Impl::handle_request(std::size_t session_index,
                                        const PendingRequest& pending) noexcept {
    if (pending.decode_error) {
        static_cast<void>(send_response(session_index, pending.request_id,
                                        proto::ProbeErrorCode::InvalidPayload, {}));
        return;
    }
    const auto& request = pending.request;
    if (request.schema_version != proto::probe_schema_version) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::Unsupported, {}));
        return;
    }
    if (request.kind == proto::ProbeRequestKind::Subscribe) {
        handle_subscribe(session_index, request);
    } else if (request.kind == proto::ProbeRequestKind::Bye) {
        handle_bye(session_index, request);
    } else if (request.kind == proto::ProbeRequestKind::Status) {
        handle_status(session_index, request);
    } else if (request.kind == proto::ProbeRequestKind::ListMetrics) {
        handle_list_metrics(session_index, request);
    } else if (request.kind == proto::ProbeRequestKind::ListClients) {
        handle_list_clients(session_index, request);
    } else if (request.kind == proto::ProbeRequestKind::QueryValues) {
        handle_values(session_index, request);
    } else if (request.kind == proto::ProbeRequestKind::Resync) {
        handle_resync(session_index, request);
    } else {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::Unsupported, {}));
    }
}

core::Status ProbeService::Impl::source_tick(void* state, ProbePlatform& platform,
                                             std::int64_t t_mono_ns, std::uint64_t t_utc_ns,
                                             bool utc_valid, std::uint64_t& sequence,
                                             ProbeSampleEmitter emit, void* emit_context) noexcept {
    auto* ctx = static_cast<SourceTickState*>(state);
    auto* impl = ctx->impl;
    core::Status status{};
    switch (ctx->source_index) {
        case 0:
            status = pmu_collector_sample(impl->pmu, platform, t_mono_ns, t_utc_ns, utc_valid,
                                          sequence, emit, emit_context);
            impl->sync_source_state(0, impl->pmu.state, impl->pmu.reason);
            break;
        case 1:
            status = resctrl_collector_sample(impl->resctrl, platform, t_mono_ns, t_utc_ns,
                                              utc_valid, sequence, emit, emit_context);
            impl->sync_source_state(1, impl->resctrl.state, impl->resctrl.reason);
            break;
        case 2:
            status = ebpf_collector_sample(impl->ebpf, platform, t_mono_ns, t_utc_ns, utc_valid,
                                           sequence, emit, emit_context);
            impl->sync_source_state(2, impl->ebpf.state, impl->ebpf.reason);
            break;
        case 3:
            status = nvme_collector_sample(impl->nvme, platform, t_mono_ns, t_utc_ns, utc_valid,
                                           sequence, emit, emit_context);
            impl->sync_source_state(3, impl->nvme.state, impl->nvme.reason);
            break;
        case 4:
            status = gpu_collector_sample(impl->gpu, platform, t_mono_ns, t_utc_ns, utc_valid,
                                          sequence, emit, emit_context);
            impl->sync_source_state(4, impl->gpu.state, impl->gpu.reason);
            break;
        default: break;
    }
    return status;
}

void* ProbeService::Impl::source_thread_entry(void* arg) {
    auto* thread_arg = static_cast<ThreadArg*>(arg);
    auto* impl = thread_arg->impl;
    const int index = thread_arg->index;
    auto status = run_probe_source_loop(impl->loops[static_cast<std::size_t>(index)],
                                        &impl->tick_states[static_cast<std::size_t>(index)],
                                        &ProbeService::Impl::source_tick);
    if (!status) {
        impl->source_startup[static_cast<std::size_t>(index)].store(2, std::memory_order_release);
    }
    return nullptr;
}

void ProbeService::Impl::dispatcher_loop() noexcept {
    proto::ProbePlacementStatus placement{};
    const core::Status applied = apply_role_placement(
        *platform, config->placement, ProbeThreadRole::Dispatcher, "probe-dispatch", placement);
    if (health != nullptr) {
        health->mark_placement_role(
            probe_role_bit(ProbeThreadRole::Dispatcher),
            applied.has_value() &&
                (placement.failed_roles_mask & probe_role_bit(ProbeThreadRole::Dispatcher)) == 0);
    }
    if (!applied) {
        dispatcher_startup.store(2, std::memory_order_release);
        return;
    }
    dispatcher_startup.store(1, std::memory_order_release);
    while (!stop->load(std::memory_order_acquire)) {
        process_requests_once();
        dispatch_rings_once();
        publish_health_if_due();
        if (health != nullptr) {
            health->set_connected_clients(registry.connected_total());
        }
        platform->sleep_until(platform->monotonic_raw_ns() + 5'000'000LL, *stop);
    }
}

void* ProbeService::Impl::dispatcher_thread_entry(void* arg) {
    auto* thread_arg = static_cast<ThreadArg*>(arg);
    thread_arg->impl->dispatcher_loop();
    return nullptr;
}

} // namespace nexigen::tools::probe
