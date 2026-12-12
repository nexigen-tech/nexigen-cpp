#include <nexigen/canopen/decode/router_bindings.hpp>

#include <array>

#include <nexigen/canopen/decode/canopen_registry.hpp>

namespace nexigen::canopen::decode {

std::size_t collect_bindings(const CanOpenRegistry& registry,
                             std::span<canopen::CobIdBinding> out) noexcept {
    std::size_t count = 0U;
    for (std::uint16_t slot = 0U; slot < CanOpenRegistry::capacity; ++slot) {
        const NodeBinding* binding = registry.at(slot);
        if (binding == nullptr) {
            continue;
        }
        if (count >= out.size()) {
            break;
        }
        out[count].slot = binding->registry_slot;
        out[count].channel_id = binding->channel_id;
        out[count].node_id = binding->node_id;
        out[count].dictionary = binding->dictionary.get();
        ++count;
    }
    return count;
}

void rebuild_router(canopen::CobIdRouter& router, const CanOpenRegistry& registry) {
    std::array<canopen::CobIdBinding, CanOpenRegistry::capacity> bindings{};
    const std::size_t count = collect_bindings(
        registry, std::span<canopen::CobIdBinding>{bindings.data(), bindings.size()});
    router.rebuild(std::span<const canopen::CobIdBinding>{bindings.data(), count});
}

} // namespace nexigen::canopen::decode
