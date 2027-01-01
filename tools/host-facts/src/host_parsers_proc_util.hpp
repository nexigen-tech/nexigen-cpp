// nexigen::tools::host — private shared proc parser text helpers.
#pragma once

#include <cctype>
#include <cstddef>
#include <initializer_list>
#include <string_view>

#include "host_facts_internal.hpp"

namespace nexigen::tools::host::detail {

inline bool is_digits(std::string_view text) noexcept {
    if (text.empty()) {
        return false;
    }
    for (const char character : text) {
        if (character < '0' || character > '9') {
            return false;
        }
    }
    return true;
}

inline bool is_space_char(char character) noexcept {
    return std::isspace(static_cast<unsigned char>(character)) != 0;
}

inline bool next_token(std::string_view& rest, std::string_view& token) noexcept {
    while (!rest.empty() && is_space_char(rest.front())) {
        rest.remove_prefix(1U);
    }
    if (rest.empty()) {
        return false;
    }
    std::size_t length = 0U;
    while (length < rest.size() && !is_space_char(rest[length])) {
        ++length;
    }
    token = rest.substr(0U, length);
    rest.remove_prefix(length);
    return true;
}

template <typename List>
inline void read_attr_list(const PathBuf& base, std::initializer_list<const char*> attrs, List& out,
                           std::size_t max_bytes = 4096U) noexcept {
    for (const char* attr : attrs) {
        FixedText<256> value{};
        if (read_trimmed_file(join_path(base, attr), value, max_bytes)) {
            out.add(attr, value.view());
        }
    }
}

} // namespace nexigen::tools::host::detail
