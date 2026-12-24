// nexigen::tools::probe — common L2 sampling loop implementation.
#include "nexigen/tools/probe/probe_l2_source.hpp"

#include <format>

namespace nexigen::tools::probe {

std::string ProbeSampleEvent::to_string() const {
    return std::format(
        "ProbeSampleEvent(sequence={}, t_mono_ns={}, t_utc_ns={}, value={}, metric={}, "
        "entity={}, flags=0x{:x}, metric_class={})",
        sequence, t_mono_ns, t_utc_ns, value, labels.metric, labels.entity, flags,
        static_cast<unsigned>(metric_class));
}

std::string to_string(const ProbeSampleEvent& value) {
    return value.to_string();
}

void probe_emit_to_ring(void* context, const ProbeSampleEvent& event) noexcept {
    if (context == nullptr) {
        return;
    }
    auto* emitter = static_cast<ProbeRingEmitterContext*>(context);
    if (emitter->ring == nullptr) {
        return;
    }
    if (!emitter->ring->try_push(event)) {
        if (emitter->health != nullptr) {
            emitter->health->add_source_counter(emitter->source, ProbeSourceCounter::Drops);
            emitter->health->add_source_counter(emitter->source, ProbeSourceCounter::Gaps);
        }
        return;
    }
    if (emitter->health != nullptr && (event.flags & probe_sample_flag_gap) != 0) {
        emitter->health->add_source_counter(emitter->source, ProbeSourceCounter::Gaps);
    }
}

core::Status run_probe_source_loop(ProbeSourceLoopContext& context, void* state,
                                   ProbeSourceTickFn tick) noexcept {
    if (context.platform == nullptr || context.stop == nullptr || tick == nullptr) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    protocol::ProbePlacementStatus placement = context.placement_status;
    const core::Status applied = apply_role_placement(*context.platform, context.placement,
                                                      context.role, context.thread_name, placement);
    context.placement_status = placement;
    if (context.health != nullptr) {
        const bool role_ok = (placement.failed_roles_mask & probe_role_bit(context.role)) == 0;
        context.health->mark_placement_role(probe_role_bit(context.role), role_ok);
    }
    if (!applied) {
        if (context.startup_result != nullptr) {
            context.startup_result->store(2, std::memory_order_release);
        }
        return applied;
    }
    if (context.startup_result != nullptr) {
        context.startup_result->store(1, std::memory_order_release);
    }
    ProbeRingEmitterContext emit_context{context.ring, context.health, context.source};
    const auto interval_ns = static_cast<std::int64_t>(context.sampling_interval_ms) * 1000000LL;
    std::int64_t deadline = context.platform->monotonic_raw_ns();
    std::uint64_t sequence = 1;
    while (!context.stop->load(std::memory_order_acquire)) {
        const std::int64_t now = context.platform->monotonic_raw_ns();
        std::uint64_t utc = 0;
        const bool utc_valid = context.platform->read_utc_ns(utc);
        const core::Status tick_status = tick(state, *context.platform, now, utc, utc_valid,
                                              sequence, &probe_emit_to_ring, &emit_context);
        if (context.health != nullptr) {
            if (tick_status) {
                context.health->add_source_counter(context.source, ProbeSourceCounter::Samples);
            } else {
                context.health->add_source_counter(context.source,
                                                   ProbeSourceCounter::CollectionErrors);
            }
        }
        deadline += interval_ns;
        const std::int64_t after = context.platform->monotonic_raw_ns();
        if (deadline <= after) {
            deadline = after + interval_ns;
        }
        context.platform->sleep_until(deadline, *context.stop);
    }
    return {};
}

} // namespace nexigen::tools::probe
