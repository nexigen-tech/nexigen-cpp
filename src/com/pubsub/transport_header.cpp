// nexigen::com — compiled transport-header diagnostics and JSON pair (change
// com-compiled-units, design D2). Cold path only; the header declares the ADL
// surface and keeps the trivially-copyable layout.
#include <nexigen/com/pubsub/transport_header.hpp>

#include <cstring>
#include <string>

#include <nlohmann/json.hpp>

namespace nexigen::com {

std::string TransportHeader::to_string() const {
    return "TransportHeader(app=" + std::string(app_id_text()) + ", pid=" + std::to_string(pid) +
           ", publisher=" + std::to_string(publisher_id) +
           ", sequence=" + std::to_string(sequence) + ")";
}

std::string to_string(const TransportHeader& header) {
    return header.to_string();
}

void to_json(nlohmann::json& j, const TransportHeader& header) {
    j = nlohmann::json{{"app_id", std::string(header.app_id_text())},
                       {"pid", header.pid},
                       {"publisher_id", header.publisher_id},
                       {"sequence", header.sequence}};
}

void from_json(const nlohmann::json& j, TransportHeader& header) noexcept {
    if (!j.is_object()) {
        return;
    }
    if (const auto it = j.find("app_id"); it != j.end() && it->is_string()) {
        const std::string text = it->get<std::string>();
        const std::size_t n =
            text.size() < sizeof(header.app_id) ? text.size() : sizeof(header.app_id);
        std::memset(header.app_id, 0, sizeof(header.app_id));
        std::memcpy(header.app_id, text.data(), n);
    }
    const auto read_u32 = [&j](const char* key, std::uint32_t& out) {
        if (const auto it = j.find(key); it != j.end() && it->is_number_unsigned()) {
            out = it->get<std::uint32_t>();
        }
    };
    const auto read_u64 = [&j](const char* key, std::uint64_t& out) {
        if (const auto it = j.find(key); it != j.end() && it->is_number_unsigned()) {
            out = it->get<std::uint64_t>();
        }
    };
    read_u32("pid", header.pid);
    read_u64("publisher_id", header.publisher_id);
    read_u64("sequence", header.sequence);
}

} // namespace nexigen::com
