// nexigen::exec — cgroup v2 CPU/memory/I/O/PSI accounting readers.
#include <nexigen/exec/detail/cgroup_accounting.hpp>

#include <charconv>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/json_field.hpp>

namespace nexigen::exec::detail {

namespace {

[[nodiscard]] bool read_text_file(const std::string& path, std::string& out) {
    std::ifstream input(path, std::ios::binary);
    if (!input.is_open()) {
        return false;
    }
    out.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    return input.good() || input.eof();
}

[[nodiscard]] bool parse_u64(std::string_view text, std::uint64_t& out) noexcept {
    if (text.empty()) {
        return false;
    }
    std::uint64_t value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
        return false;
    }
    out = value;
    return true;
}

void parse_cpu_stat(const std::string& text, CgroupAccounting& out) noexcept {
    std::size_t position = 0;
    bool parsed_any = false;
    while (position < text.size()) {
        const std::size_t end = text.find('\n', position);
        const std::size_t line_end = end == std::string::npos ? text.size() : end;
        const std::string_view line(text.data() + position, line_end - position);
        position = end == std::string::npos ? text.size() : end + 1U;
        const std::size_t space = line.find(' ');
        if (space == std::string_view::npos) {
            continue;
        }
        const std::string_view key = line.substr(0, space);
        const std::string_view value = line.substr(space + 1U);
        std::uint64_t parsed = 0;
        if (!parse_u64(value, parsed)) {
            continue;
        }
        if (key == "usage_usec") {
            out.cpu_usage_usec = parsed;
        } else if (key == "user_usec") {
            out.cpu_user_usec = parsed;
        } else if (key == "system_usec") {
            out.cpu_system_usec = parsed;
        } else if (key == "nr_periods") {
            out.nr_periods = parsed;
        } else if (key == "nr_throttled") {
            out.nr_throttled = parsed;
        } else if (key == "throttled_usec") {
            out.throttled_usec = parsed;
        } else {
            continue;
        }
        parsed_any = true;
    }
    out.cpu_stat_available = parsed_any;
}

bool read_text_datum(const std::string& file, bool& flag, std::string& out) {
    if (!read_text_file(file, out)) {
        return false;
    }
    if (!out.empty() && out.back() == '\n') {
        out.pop_back();
    }
    flag = true;
    return true;
}

[[nodiscard]] bool read_accounting_cpu_fields(const nlohmann::json& j,
                                              CgroupAccounting& value) noexcept {
    return core::json_field::read_optional_bool(j, "cpu_stat_available",
                                                value.cpu_stat_available) &&
           core::json_field::read_optional_unsigned(j, "cpu_usage_usec", value.cpu_usage_usec) &&
           core::json_field::read_optional_unsigned(j, "cpu_user_usec", value.cpu_user_usec) &&
           core::json_field::read_optional_unsigned(j, "cpu_system_usec", value.cpu_system_usec) &&
           core::json_field::read_optional_unsigned(j, "nr_periods", value.nr_periods) &&
           core::json_field::read_optional_unsigned(j, "nr_throttled", value.nr_throttled) &&
           core::json_field::read_optional_unsigned(j, "throttled_usec", value.throttled_usec);
}

[[nodiscard]] bool read_accounting_memory_io_fields(const nlohmann::json& j,
                                                    CgroupAccounting& value) noexcept {
    return core::json_field::read_optional_bool(j, "memory_current_available",
                                                value.memory_current_available) &&
           core::json_field::read_optional_unsigned(j, "memory_current", value.memory_current) &&
           core::json_field::read_optional_bool(j, "memory_stat_available",
                                                value.memory_stat_available) &&
           core::json_field::read_optional_string(j, "memory_stat", value.memory_stat) &&
           core::json_field::read_optional_bool(j, "io_stat_available", value.io_stat_available) &&
           core::json_field::read_optional_string(j, "io_stat", value.io_stat);
}

[[nodiscard]] bool read_accounting_pressure_fields(const nlohmann::json& j,
                                                   CgroupAccounting& value) noexcept {
    return core::json_field::read_optional_bool(j, "cpu_pressure_available",
                                                value.cpu_pressure_available) &&
           core::json_field::read_optional_string(j, "cpu_pressure", value.cpu_pressure) &&
           core::json_field::read_optional_bool(j, "memory_pressure_available",
                                                value.memory_pressure_available) &&
           core::json_field::read_optional_string(j, "memory_pressure", value.memory_pressure) &&
           core::json_field::read_optional_bool(j, "io_pressure_available",
                                                value.io_pressure_available) &&
           core::json_field::read_optional_string(j, "io_pressure", value.io_pressure);
}

} // namespace

std::string CgroupAccounting::to_string() const {
    return std::format(
        "CgroupAccounting(cpu_stat={}, cpu_usage_usec={}, nr_throttled={}, throttled_usec={}, "
        "memory_current={}, memory_stat={}, io_stat={}, cpu_pressure={}, memory_pressure={}, "
        "io_pressure={})",
        cpu_stat_available, cpu_usage_usec, nr_throttled, throttled_usec, memory_current,
        memory_stat_available, io_stat_available, cpu_pressure_available, memory_pressure_available,
        io_pressure_available);
}

core::Result<CgroupAccounting> read_cgroup_accounting(std::string_view cgroup_path) noexcept {
    if (cgroup_path.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    CgroupAccounting sample{};
    const std::string base(cgroup_path);
    std::string text;
    if (read_text_file(base + "/cpu.stat", text)) {
        parse_cpu_stat(text, sample);
    }
    if (read_text_file(base + "/memory.current", text)) {
        std::uint64_t value = 0;
        const std::string_view view = text;
        const std::string_view trimmed =
            view.size() > 0U && view.back() == '\n' ? view.substr(0, view.size() - 1U) : view;
        if (parse_u64(trimmed, value)) {
            sample.memory_current = value;
            sample.memory_current_available = true;
        }
    }
    read_text_datum(base + "/memory.stat", sample.memory_stat_available, sample.memory_stat);
    read_text_datum(base + "/io.stat", sample.io_stat_available, sample.io_stat);
    read_text_datum(base + "/cpu.pressure", sample.cpu_pressure_available, sample.cpu_pressure);
    read_text_datum(base + "/memory.pressure", sample.memory_pressure_available,
                    sample.memory_pressure);
    read_text_datum(base + "/io.pressure", sample.io_pressure_available, sample.io_pressure);
    return sample;
}

void to_json(nlohmann::json& j, const CgroupAccounting& value) {
    j = nlohmann::json{{"cpu_stat_available", value.cpu_stat_available},
                       {"cpu_usage_usec", value.cpu_usage_usec},
                       {"cpu_user_usec", value.cpu_user_usec},
                       {"cpu_system_usec", value.cpu_system_usec},
                       {"nr_periods", value.nr_periods},
                       {"nr_throttled", value.nr_throttled},
                       {"throttled_usec", value.throttled_usec},
                       {"memory_current_available", value.memory_current_available},
                       {"memory_current", value.memory_current},
                       {"memory_stat_available", value.memory_stat_available},
                       {"memory_stat", value.memory_stat},
                       {"io_stat_available", value.io_stat_available},
                       {"io_stat", value.io_stat},
                       {"cpu_pressure_available", value.cpu_pressure_available},
                       {"cpu_pressure", value.cpu_pressure},
                       {"memory_pressure_available", value.memory_pressure_available},
                       {"memory_pressure", value.memory_pressure},
                       {"io_pressure_available", value.io_pressure_available},
                       {"io_pressure", value.io_pressure}};
}

void from_json(const nlohmann::json& j, CgroupAccounting& value) noexcept {
    if (!j.is_object()) {
        return;
    }
    CgroupAccounting parsed = value;
    if (!read_accounting_cpu_fields(j, parsed) || !read_accounting_memory_io_fields(j, parsed) ||
        !read_accounting_pressure_fields(j, parsed)) {
        return;
    }
    value = parsed;
}

} // namespace nexigen::exec::detail
