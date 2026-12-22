// nexigen::logging — cold-path JSON and diagnostic rendering for file-sink
// settings (spec logging/logger-options "File sink options live in a dedicated
// file-sink configuration").
//
// Strictly non-throwing under `JSON_NOEXCEPTION=1`: a malformed known field
// leaves the destination unchanged. Cold path only; nlohmann/json headers
// trigger -Wnull-dereference under -O3, suppressed for this TU only.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <nexigen/logging/file_sink_settings.hpp>

namespace nexigen::logging {

namespace {

constexpr std::size_t k_max_root_bytes = 511;

[[nodiscard]] bool valid_root_directory(const std::string& value) noexcept {
    return !value.empty() && value.size() <= k_max_root_bytes &&
           value.find('\0') == std::string::npos;
}

} // namespace

std::string FileSinkSettings::to_string() const {
    return "FileSinkSettings(log_root_directory=" + log_root_directory +
           ", max_file_size_bytes=" + std::to_string(max_file_size_bytes) + ")";
}

void to_json(nlohmann::json& j, const FileSinkSettings& settings) {
    j = nlohmann::json{
        {"log_root_directory", settings.log_root_directory},
        {"max_file_size_bytes", settings.max_file_size_bytes},
    };
}

void from_json(const nlohmann::json& j, FileSinkSettings& settings) noexcept {
    if (!j.is_object()) {
        return;
    }
    FileSinkSettings parsed = settings;
    if (const auto root = j.find("log_root_directory"); root != j.end()) {
        if (!root->is_string()) {
            return;
        }
        const std::string value = root->get<std::string>();
        if (!valid_root_directory(value)) {
            return;
        }
        parsed.log_root_directory = value;
    }
    if (const auto size = j.find("max_file_size_bytes"); size != j.end()) {
        if (!size->is_number_unsigned()) {
            return;
        }
        parsed.max_file_size_bytes = size->get<std::uint64_t>();
    }
    settings = std::move(parsed);
}

} // namespace nexigen::logging
