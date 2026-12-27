#include <nexigen/canopen/decode/canopen_decoder.hpp>

#include <cstdio>
#include <format>
#include <span>

#include <nexigen/canopen/co_service.hpp>
#include <nexigen/canopen/emcy_event.hpp>
#include <nexigen/canopen/heartbeat_event.hpp>
#include <nexigen/canopen/nmt_command_event.hpp>
#include <nexigen/canopen/sdo_event.hpp>

#include <nexigen/canopen/decode/canopen_decoder.hpp>
#include <nexigen/canopen/decode/canopen_decoder.hpp>
#include <nexigen/canopen/decode/canopen_decoder.hpp>
#include <nexigen/canopen/decode/router_bindings.hpp>
#include <nexigen/canopen/decode/sdo_decoder.hpp>

namespace nexigen::canopen::decode {

std::string CanOpenDecoder::CompletedWrite::to_string() const {
    return std::format("CompletedWrite(index=0x{:04x}, sub={}, size={})", index, subindex, size);
}

CanOpenDecoder::CanOpenDecoder(CanOpenRegistry& registry) : registry_(&registry) {
    rebuild();
}

void CanOpenDecoder::rebuild() {
    std::array<canopen::CobIdBinding, CanOpenRegistry::capacity> bindings{};
    const std::size_t count = collect_bindings(
        *registry_, std::span<canopen::CobIdBinding>{bindings.data(), bindings.size()});
    monitor_.rebuild(std::span<const canopen::CobIdBinding>{bindings.data(), count});
    for (std::uint16_t slot = 0U; slot < CanOpenRegistry::capacity; ++slot) {
        const NodeBinding* binding = registry_->at(slot);
        if (binding == nullptr || binding->dictionary == nullptr) {
            runtimes_[slot].reset();
            dictionaries_[slot] = nullptr;
            continue;
        }
        auto& runtime = runtimes_[slot];
        if (!runtime.has_value() || dictionaries_[slot] != binding->dictionary.get()) {
            const canopen::PdoConfig* config = monitor_.config(slot);
            if (config == nullptr) {
                runtime.reset();
                dictionaries_[slot] = nullptr;
                continue;
            }
            auto& seeded = runtime.emplace();
            seeded.seed(*config);
            dictionaries_[slot] = binding->dictionary.get();
        }
    }
}

CoNodeRuntime* CanOpenDecoder::ensure_runtime(std::uint16_t slot) {
    if (slot >= CanOpenRegistry::capacity) {
        return nullptr;
    }
    const NodeBinding* binding = registry_->at(slot);
    if (binding == nullptr || binding->dictionary == nullptr) {
        return nullptr;
    }
    auto& runtime = runtimes_[slot];
    if (!runtime.has_value() || dictionaries_[slot] != binding->dictionary.get()) {
        const canopen::PdoConfig* config = monitor_.config(slot);
        if (config == nullptr) {
            return nullptr;
        }
        auto& seeded = runtime.emplace();
        seeded.seed(*config);
        dictionaries_[slot] = binding->dictionary.get();
        return &seeded;
    }
    return &*runtime;
}

void CanOpenDecoder::append_config(std::uint16_t slot) {
    CoNodeRuntime* runtime = ensure_runtime(slot);
    const canopen::PdoConfig* config = monitor_.config(slot);
    if (runtime != nullptr && config != nullptr) {
        runtime->append(*config);
    }
}

const CoNodeRuntime* CanOpenDecoder::runtime(std::uint16_t slot) const noexcept {
    if (slot >= CanOpenRegistry::capacity) {
        return nullptr;
    }
    const auto& runtime = runtimes_[slot];
    if (!runtime.has_value()) {
        return nullptr;
    }
    return &*runtime;
}

std::uint32_t CanOpenDecoder::colour(const CoDecoded& decoded) const noexcept {
    const NodeBinding* binding =
        decoded.slot < CanOpenRegistry::capacity ? registry_->at(decoded.slot) : nullptr;
    return co_colour(decoded, binding, colour_mode_);
}

void CanOpenDecoder::apply_nmt(const nexigen::wire::can::CanMessage& message,
                               const canopen::MonitorFrameResult& result) noexcept {
    if (!result.nmt.has_value()) {
        return;
    }
    if (result.nmt->target != 0U) {
        const NodeBinding* binding = registry_->find(message.channel_id, result.nmt->target);
        if (binding != nullptr) {
            registry_->set_nmt_state(binding->registry_slot, result.nmt->resulting_state);
        }
        return;
    }
    for (std::uint16_t slot = 0U; slot < CanOpenRegistry::capacity; ++slot) {
        const NodeBinding* binding = registry_->at(slot);
        if (binding != nullptr && binding->channel_id == message.channel_id) {
            registry_->set_nmt_state(slot, result.nmt->resulting_state);
        }
    }
}

void CanOpenDecoder::apply_heartbeat(const nexigen::wire::can::CanMessage& message,
                                     const canopen::MonitorFrameResult& result,
                                     std::uint64_t now_ns) noexcept {
    if (!result.heartbeat.has_value()) {
        return;
    }
    const NodeBinding* binding = registry_->find(message.channel_id, result.heartbeat->node_id);
    if (binding != nullptr) {
        registry_->observe_heartbeat(binding->registry_slot, result.heartbeat->state, now_ns);
    }
}

canopen::MonitorFrameResult
CanOpenDecoder::feed_frame(const nexigen::wire::can::CanMessage& message, std::uint64_t now_ns) {
    const canopen::MonitorFrameResult result = monitor_.feed(message, now_ns);
    if (!result.routed) {
        return result;
    }
    apply_nmt(message, result);
    apply_heartbeat(message, result, now_ns);
    if (result.config_changed) {
        append_config(result.slot);
    }
    return result;
}

void CanOpenDecoder::expire(std::uint64_t now_ns) noexcept {
    monitor_.expire(now_ns);
}

void CanOpenDecoder::decode_pdo_record(const nexigen::wire::can::CanMessage& message,
                                       CoService service, std::uint8_t pdo, std::uint16_t slot,
                                       std::uint8_t epoch, CoDecoded& out) {
    CoNodeRuntime* node = ensure_runtime(slot);
    if (node == nullptr || pdo == 0U || pdo > canopen::PdoConfig::pdos_per_direction) {
        out.status = CoDecodeStatus::Unavailable;
        out.set_text("PDO without binding");
        return;
    }
    bool stale = false;
    const canopen::PdoConfig* snapshot = node->snapshot(epoch, stale);
    if (snapshot == nullptr) {
        out.status = CoDecodeStatus::Unavailable;
        out.set_text("PDO without mapping");
        return;
    }
    const EdsPdoMapping& mapping =
        service == CoService::Tpdo ? snapshot->tpdo[pdo - 1U] : snapshot->rpdo[pdo - 1U];
    const NodeBinding* binding = registry_->at(slot);
    static_cast<void>(decode_pdo(message, mapping,
                                 binding != nullptr ? binding->dictionary.get() : nullptr, out));
    out.mapping_stale = stale;
    if (stale && out.status == CoDecodeStatus::Ok) {
        out.status = CoDecodeStatus::StaleMapping;
    }
    char text[96]{};
    std::snprintf(text, sizeof(text), "%s%u node %u epoch %u",
                  service == CoService::Tpdo ? "TPDO" : "RPDO", pdo, out.node_id, epoch);
    out.set_text(text);
}

namespace {

bool render_control_marker(CoService service, CoDecoded& out) {
    if (service == CoService::Sync) {
        out.status = CoDecodeStatus::Ok;
        out.set_text("SYNC");
        return true;
    }
    if (service == CoService::Time) {
        out.status = CoDecodeStatus::Ok;
        out.set_text("TIME");
        return true;
    }
    return false;
}

bool render_stateless_event(const nexigen::wire::can::CanMessage& message,
                            const canopen::MonitorFrameResult& result, CoDecoded& out) {
    switch (result.service) {
        case CoService::Nmt:
            if (result.nmt.has_value()) {
                render_nmt_event(*result.nmt, out);
            }
            return true;
        case CoService::Heartbeat:
            if (result.heartbeat.has_value()) {
                render_heartbeat_event(*result.heartbeat, out);
            }
            return true;
        case CoService::Emcy: static_cast<void>(decode_emcy(message, out)); return true;
        default:              return false;
    }
}

bool render_presented_event(const nexigen::wire::can::CanMessage& message, CoService service,
                            CoDecoded& out) {
    switch (service) {
        case CoService::Nmt:
            if (const auto event = canopen::decode_nmt_command(message); event.has_value()) {
                render_nmt_event(*event, out);
            }
            return true;
        case CoService::Heartbeat:
            if (const auto event = canopen::decode_heartbeat(message); event.has_value()) {
                render_heartbeat_event(*event, out);
            }
            return true;
        case CoService::Emcy: static_cast<void>(decode_emcy(message, out)); return true;
        default:              return false;
    }
}

} // namespace

bool CanOpenDecoder::render_result_stateless(const nexigen::wire::can::CanMessage& message,
                                             const canopen::MonitorFrameResult& result,
                                             CoDecoded& out) {
    if (render_control_marker(result.service, out)) {
        return true;
    }
    return render_stateless_event(message, result, out);
}

void CanOpenDecoder::render_result_data(const nexigen::wire::can::CanMessage& message,
                                        const canopen::MonitorFrameResult& result, CoDecoded& out) {
    if (result.service == CoService::SdoRequest || result.service == CoService::SdoResponse) {
        const NodeBinding* binding =
            result.slot < CanOpenRegistry::capacity ? registry_->at(result.slot) : nullptr;
        const EdsDictionary* dictionary = binding != nullptr ? binding->dictionary.get() : nullptr;
        if (result.sdo.has_value()) {
            render_sdo_event(*result.sdo, dictionary, out);
        }
        return;
    }
    if (result.service == CoService::Tpdo || result.service == CoService::Rpdo) {
        decode_pdo_record(message, result.service, result.pdo, result.slot, result.epoch, out);
        return;
    }
    out.status = CoDecodeStatus::Unavailable;
}

void CanOpenDecoder::render_result(const nexigen::wire::can::CanMessage& message,
                                   const canopen::MonitorFrameResult& result, CoDecoded& out) {
    if (render_result_stateless(message, result, out)) {
        return;
    }
    render_result_data(message, result, out);
}

CoDecoded CanOpenDecoder::decode(const nexigen::wire::can::CanMessage& message,
                                 std::uint8_t map_epoch, std::uint64_t now_ns) {
    CoDecoded out{};
    const canopen::MonitorFrameResult result = feed_frame(message, now_ns);
    out.service = result.service;
    out.slot = result.slot;
    out.node_id = result.node_id;
    out.map_epoch = map_epoch;
    if (!result.routed) {
        out.status = CoDecodeStatus::Unavailable;
        out.set_text("no CANopen route");
        return out;
    }
    render_result(message, result, out);
    return out;
}

void CanOpenDecoder::render_presented_sdo(const canopen::CobIdRoute& route,
                                          const nexigen::wire::can::CanMessage& message,
                                          const CompletedWrite* write, CoDecoded& out) {
    const NodeBinding* binding =
        route.slot < CanOpenRegistry::capacity ? registry_->at(route.slot) : nullptr;
    const EdsDictionary* dictionary = binding != nullptr ? binding->dictionary.get() : nullptr;
    auto event = canopen::decode_sdo_frame(message, route.service == CoService::SdoResponse);
    if (!event.has_value()) {
        return;
    }
    if (write != nullptr) {
        event->kind = canopen::SdoEventKind::CompletedWrite;
        event->size = write->size;
    }
    render_sdo_event(*event, dictionary, out);
}

void CanOpenDecoder::render_presented(const canopen::CobIdRoute& route,
                                      const nexigen::wire::can::CanMessage& message,
                                      std::uint8_t map_epoch, const CompletedWrite* write,
                                      CoDecoded& out) {
    if (render_control_marker(route.service, out)) {
        return;
    }
    if (render_presented_event(message, route.service, out)) {
        return;
    }
    if (route.service == CoService::SdoRequest || route.service == CoService::SdoResponse) {
        render_presented_sdo(route, message, write, out);
        return;
    }
    if (route.service == CoService::Tpdo || route.service == CoService::Rpdo) {
        decode_pdo_record(message, route.service, route.pdo, route.slot, map_epoch, out);
        return;
    }
    out.status = CoDecodeStatus::Unavailable;
}

CoDecoded CanOpenDecoder::present(const nexigen::wire::can::CanMessage& message,
                                  std::uint8_t map_epoch, const CompletedWrite* write) {
    CoDecoded out{};
    const auto route =
        monitor_.router().lookup(message.channel_id, message.can_id, message.extended);
    if (!route.has_value()) {
        out.status = CoDecodeStatus::Unavailable;
        out.set_text("no CANopen route");
        return out;
    }
    out.service = route->service;
    out.slot = route->slot;
    out.node_id = route->node_id;
    out.map_epoch = map_epoch;
    render_presented(*route, message, map_epoch, write, out);
    return out;
}

} // namespace nexigen::canopen::decode
