// nexigen-phmd — private CLI options and argument parsing declarations.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <nexigen/core/app_id.hpp>

namespace nexigen::tools::phmd {

struct Options {
    std::string manifest_path{};
    std::string manifest_sha256{};
    std::string verify_fault_log{};
    std::optional<std::uint64_t> core_mask{};
    std::optional<std::int32_t> priority{};
    bool numeric_invalid{false};
    std::string fault_log{};
    std::string app_name{};
    std::string app_id{"PHMD"};
    std::string telemetry_settings{};
    core::AppId app_id_value{core::AppId::from_literal("PHMD")};
};

void print_usage();
[[nodiscard]] std::optional<int> parse_args(int argc, char* argv[], Options& options);

} // namespace nexigen::tools::phmd
