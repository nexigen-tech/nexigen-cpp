// nexigen::com — compiled diagnostic rendering for the event identifier
// (change com-compiled-units, design D3). The header stores the numeric tag;
// the transport value is built in the transport headers.
#include <nexigen/com/event/event_id.hpp>

#include <string>

namespace nexigen::com {

std::string EventId::to_string() const {
    return "EventId(" + std::to_string(as_value()) + ")";
}

std::string to_string(const EventId& id) {
    return id.to_string();
}

} // namespace nexigen::com
