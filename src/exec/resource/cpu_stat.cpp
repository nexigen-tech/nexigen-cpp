// nexigen::exec — cgroup v2 `cpu.stat` reader
// (change execution-time-budgets; spec exec/execution-time-supervision).
#include <nexigen/exec/resource/detail/cpu_stat.hpp>

#include <charconv>
#include <fstream>
#include <iterator>
#include <system_error>

namespace nexigen::exec::detail {

namespace {

/// @brief Parse one complete unsigned decimal value.
///
/// @param text Value text without surrounding whitespace.
/// @param out Receives the parsed value only on success.
/// @return `true` when the whole view is one non-empty decimal number.
[[nodiscard]] bool parse_unsigned(std::string_view text, std::uint64_t& out) noexcept {
    if (text.empty()) {
        return false;
    }
    std::uint64_t value = 0;
    const char* const begin = text.data();
    const char* const end = begin + text.size();
    const std::from_chars_result parsed = std::from_chars(begin, end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end) {
        return false;
    }
    out = value;
    return true;
}

/// @brief Split one `cpu.stat` line into its key and value.
///
/// @param line Line without the trailing newline.
/// @param key Receives the key view.
/// @param value Receives the value view (leading padding removed).
/// @return `true` when the line carries both a key and a value.
[[nodiscard]] bool split_line(std::string_view line, std::string_view& key,
                              std::string_view& value) noexcept {
    if (!line.empty() && line.back() == '\r') {
        line.remove_suffix(1);
    }
    const std::size_t separator = line.find_first_of(" \t");
    if (separator == std::string_view::npos || separator == 0) {
        return false;
    }
    key = line.substr(0, separator);
    const std::size_t value_start = line.find_first_not_of(" \t", separator);
    if (value_start == std::string_view::npos) {
        return false;
    }
    value = line.substr(value_start);
    return true;
}

} // namespace

core::Status parse_cpu_stat(std::string_view text, CpuStat& out) noexcept {
    bool has_nr_throttled = false;
    bool has_throttled_usec = false;
    CpuStat parsed{};

    std::size_t position = 0;
    while (position < text.size()) {
        const std::size_t line_end = text.find('\n', position);
        const std::size_t end = line_end == std::string_view::npos ? text.size() : line_end;
        const std::string_view line = text.substr(position, end - position);
        position = line_end == std::string_view::npos ? text.size() : line_end + 1;

        std::string_view key;
        std::string_view value;
        if (!split_line(line, key, value)) {
            continue;
        }
        if (key == "nr_throttled") {
            if (!parse_unsigned(value, parsed.nr_throttled)) {
                return std::unexpected(core::ErrorCode::SystemError);
            }
            has_nr_throttled = true;
        } else if (key == "throttled_usec") {
            if (!parse_unsigned(value, parsed.throttled_usec)) {
                return std::unexpected(core::ErrorCode::SystemError);
            }
            has_throttled_usec = true;
        }
    }

    if (!has_nr_throttled || !has_throttled_usec) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    out = parsed;
    return {};
}

core::Status read_cpu_stat(std::string_view cgroup_path, CpuStat& out) noexcept {
    if (cgroup_path.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const std::string path = std::string(cgroup_path) + "/cpu.stat";
    std::ifstream input(path, std::ios::binary);
    if (!input.is_open()) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    const std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    if (!input.good() && !input.eof()) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return parse_cpu_stat(text, out);
}

} // namespace nexigen::exec::detail
