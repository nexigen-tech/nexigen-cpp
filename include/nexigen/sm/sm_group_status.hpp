// nexigen::sm — compatibility name for the SM group row vocabulary.
// The shared value type lives in contracts so every module that reads
// Function Group status can depend on it without a same-rank include.
#pragma once

#include <nexigen/contracts/sm_group_status.hpp>

namespace nexigen::sm {

using contracts::SmGroupStatus;
using contracts::to_string;
using contracts::to_json;
using contracts::from_json;
inline constexpr std::size_t kSmStatusNameBytes = contracts::kSmStatusNameBytes;
inline constexpr std::size_t kSmStatusStateBytes = contracts::kSmStatusStateBytes;
inline constexpr std::size_t kSmGroupStatusSize = contracts::kSmGroupStatusSize;

} // namespace nexigen::sm
