// nexigen::tools::sm — private nexigen-sm CLI options and parser.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace nexigen::tools::sm {

struct Options {
    std::string config_path{};
    std::string config_sha256{};
    std::optional<std::uint64_t> rt_core_mask{};
    std::optional<std::int32_t> priority{};
    bool numeric_invalid{false};
    std::string audit_log{};
    std::string app_id{};
    std::string telemetry_settings{};
    std::string app_name{};
};

[[nodiscard]] bool parse_u64(std::string_view text, std::uint64_t& out) noexcept;
std::optional<int> parse_args(int argc, char* argv[], Options& options);

} // namespace nexigen::tools::sm
