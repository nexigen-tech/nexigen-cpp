// nexigen::tools::probe — cache-line aligned ring slot.
#pragma once

#include <cstdint>

#include "nexigen/tools/probe/probe_sample_event.hpp"

namespace nexigen::tools::probe {

/// @brief One 384-byte cache-line-multiple ring slot.
struct alignas(64) ProbeRingSlot {
    ProbeSampleEvent event{}; ///< Slot payload.
};

static_assert(sizeof(ProbeRingSlot) == 384, "ProbeRingSlot must stay 384 bytes");
static_assert(alignof(ProbeRingSlot) == 64, "ProbeRingSlot must be cache-line aligned");

} // namespace nexigen::tools::probe
