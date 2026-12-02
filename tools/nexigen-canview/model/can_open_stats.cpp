#include "can_open_stats.hpp"

#include <format>

namespace nexigen::canview {

std::string CanOpenStats::to_string() const {
    return std::format("CanOpenStats(frames={}, config_changes={}, completed_writes={})", frames(),
                       config_changes(), completed_writes());
}

} // namespace nexigen::canview
