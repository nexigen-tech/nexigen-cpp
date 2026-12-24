// nexigen::sm — compatibility name for the SM status snapshot vocabulary.
// The shared value type lives in contracts so every module that reads
// Function Group status can depend on it without a same-rank include.
#pragma once

#include <nexigen/contracts/sm_status_snapshot.hpp>

namespace nexigen::sm {

using contracts::SmStatusSnapshot;
using contracts::to_string;
using contracts::to_json;
using contracts::from_json;
inline constexpr std::uint16_t kSmStatusVersion = contracts::kSmStatusVersion;
inline constexpr std::size_t kSmStatusMaxGroups = contracts::kSmStatusMaxGroups;
inline constexpr std::size_t kSmStatusSnapshotSize = contracts::kSmStatusSnapshotSize;
inline constexpr std::uint64_t kSmStatusTtlNs = contracts::kSmStatusTtlNs;
using contracts::is_fresh;

} // namespace nexigen::sm
