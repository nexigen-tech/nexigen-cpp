// nexigen::canopen::decode — COB-ID bindings and route rebuilding from the viewer registry.
#pragma once

#include <cstddef>
#include <span>

#include <nexigen/canopen/cob_id_binding.hpp>
#include <nexigen/canopen/cob_id_router.hpp>

namespace nexigen::canopen::decode {

class CanOpenRegistry;

/// @brief Shared core router used by the viewer.
using CobIdRouter = canopen::CobIdRouter;

/// @brief Copy registry bindings into a neutral binding list.
/// @param registry Current bindings.
/// @param out Destination span; entries beyond its size are ignored.
/// @return Number of bindings written.
std::size_t collect_bindings(const CanOpenRegistry& registry,
                             std::span<canopen::CobIdBinding> out) noexcept;

/// @brief Rebuild every route from the viewer registry.
/// @param router Router to rebuild.
/// @param registry Current bindings.
void rebuild_router(canopen::CobIdRouter& router, const CanOpenRegistry& registry);

} // namespace nexigen::canopen::decode
