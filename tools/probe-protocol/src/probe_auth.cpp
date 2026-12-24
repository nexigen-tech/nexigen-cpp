// nexigen::tools::probe::protocol — handshake token comparison and redaction.
#include "nexigen/tools/probe/protocol/probe_auth.hpp"

#include <span>

namespace nexigen::tools::probe::protocol {

bool constant_time_token_equal(std::string_view left, std::string_view right) noexcept {
    constexpr std::size_t kMaxTokenBytes = 4096;
    volatile unsigned char difference =
        static_cast<unsigned char>((left.size() != right.size()) ? 1 : 0);
    for (std::size_t i = 0; i < kMaxTokenBytes; ++i) {
        const unsigned char left_byte = i < left.size() ? static_cast<unsigned char>(left[i]) : 0U;
        const unsigned char right_byte =
            i < right.size() ? static_cast<unsigned char>(right[i]) : 0U;
        difference = static_cast<unsigned char>(difference | (left_byte ^ right_byte));
    }
    return difference == 0;
}

std::string_view redact_probe_secret(std::string_view /*secret*/) noexcept {
    return "<redacted>";
}

void zeroize_token(std::span<char> data) noexcept {
    volatile char* bytes = data.data();
    for (std::size_t i = 0; i < data.size(); ++i) {
        bytes[i] = 0;
    }
}

} // namespace nexigen::tools::probe::protocol
