#include "decode_output.hpp"

#include <format>

#include <nlohmann/json.hpp>

namespace nexigen::tools::canmon {

namespace {

std::string render_signals(const nexigen::canopen::decode::CoDecoded& decoded) {
    std::string out;
    for (std::size_t index = 0U; index < decoded.signal_count; ++index) {
        const nexigen::canopen::decode::CoSignal& signal = decoded.signals[index];
        if (index != 0U) {
            out += ", ";
        }
        out += std::format("{}={}", signal.name != nullptr ? signal.name : "?", signal.text.data());
    }
    return out;
}

} // namespace

std::string render(const nexigen::canopen::decode::CoDecoded& decoded, std::string_view channel,
                   bool json) {
    if (json) {
        nlohmann::json object;
        nexigen::canopen::decode::to_json(object, decoded);
        object["channel"] = std::string(channel);
        return object.dump();
    }
    std::string text = std::format("[{}] {}", channel, decoded.to_string());
    if (decoded.signal_count > 0U) {
        text += std::format(" signals: {}", render_signals(decoded));
    }
    return text;
}

} // namespace nexigen::tools::canmon
