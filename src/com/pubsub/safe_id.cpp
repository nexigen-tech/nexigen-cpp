// nexigen::com — compiled identifier validator (change com-compiled-units,
// design D2). The header declares only; the value is allocation-free.
#include <nexigen/com/pubsub/service_naming.hpp>

namespace nexigen::com {

bool is_safe_id_char(char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
           c == '_' || c == '-';
}

bool is_safe_id(std::string_view id) noexcept {
    if (id.empty() || id.size() > kSafeIdMaxBytes) {
        return false;
    }
    if (id == "." || id == ".." || id.find("..") != std::string_view::npos) {
        return false;
    }
    for (const char c : id) {
        if (!is_safe_id_char(c)) {
            return false;
        }
    }
    return true;
}

bool is_safe_stream_name(std::string_view name) noexcept {
    return is_safe_id(name);
}

} // namespace nexigen::com
