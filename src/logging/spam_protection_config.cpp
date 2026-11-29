// nexigen::logging — cold-path JSON serialization for SpamProtectionConfig
// (change harden-logging-config-and-console, design D4; spec
// logging/config-json).
//
// Strictly non-throwing under `JSON_NOEXCEPTION=1`: a malformed known field
// rejects the whole document and leaves the target untouched. The parser body
// lives in `detail/config_json.hpp` so every sink config shares one dialect.
// nlohmann/json headers trigger -Wnull-dereference under -O3 (pre-existing
// upstream issue). Suppress for this TU only — the JSON code is cold-path.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/detail/json_field.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <string_view>

#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/detail/config_json.hpp>
#include <nexigen/logging/spam_protection_config.hpp>

namespace nexigen::logging {

void to_json(nlohmann::json& j, const SpamProtectionConfig& cfg) {
    detail::write_spam_json(j, cfg);
}

void from_json(const nlohmann::json& j, SpamProtectionConfig& out) noexcept {
    static_cast<void>(detail::parse_spam_json(j, out));
}

std::string SpamProtectionConfig::to_string() const {
    return "SpamProtectionConfig(enable_repeat_suppression=" +
           std::string(enable_repeat_suppression ? "true" : "false") +
           ", repeat_suppression_window_ms=" + std::to_string(repeat_suppression_window_ms) +
           ", max_messages_per_sec_per_shard=" + std::to_string(max_messages_per_sec_per_shard) +
           ", bypass_min_level=" + std::string(nexigen::core::to_string(bypass_min_level)) + ")";
}

} // namespace nexigen::logging
