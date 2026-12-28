// nexigen::logging — anti-spam policy builder, JSON and diagnostics
// (spec logging/config-json; spec logging/logger-options).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/json_field.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/spam_protection_config.hpp>

namespace nexigen::logging {

SpamProtectionConfig::Builder::Builder(const SpamProtectionConfig& seed) noexcept
    : enable_repeat_suppression_(seed.enable_repeat_suppression_),
      repeat_suppression_window_ms_(seed.repeat_suppression_window_ms_),
      max_messages_per_sec_per_shard_(seed.max_messages_per_sec_per_shard_),
      bypass_min_level_(seed.bypass_min_level_) {}

SpamProtectionConfig::Builder&
SpamProtectionConfig::Builder::set_enable_repeat_suppression(bool value) noexcept {
    enable_repeat_suppression_ = value;
    return *this;
}

SpamProtectionConfig::Builder&
SpamProtectionConfig::Builder::set_repeat_suppression_window_ms(std::uint32_t value) noexcept {
    repeat_suppression_window_ms_ = value;
    return *this;
}

SpamProtectionConfig::Builder&
SpamProtectionConfig::Builder::set_max_messages_per_sec_per_shard(std::uint32_t value) noexcept {
    max_messages_per_sec_per_shard_ = value;
    return *this;
}

SpamProtectionConfig::Builder&
SpamProtectionConfig::Builder::set_bypass_min_level(core::LogLevel value) noexcept {
    bypass_min_level_ = value;
    return *this;
}

core::Result<SpamProtectionConfig>
SpamProtectionConfig::Builder::build(std::string_view* failure_field) const noexcept {
    if (static_cast<std::uint8_t>(bypass_min_level_) >
        static_cast<std::uint8_t>(core::LogLevel::Off)) {
        if (failure_field != nullptr) {
            *failure_field = "bypass_min_level";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    SpamProtectionConfig out;
    out.enable_repeat_suppression_ = enable_repeat_suppression_;
    out.repeat_suppression_window_ms_ = repeat_suppression_window_ms_;
    out.max_messages_per_sec_per_shard_ = max_messages_per_sec_per_shard_;
    out.bypass_min_level_ = bypass_min_level_;
    return out;
}

core::Result<SpamProtectionConfig>
SpamProtectionConfig::from_json(const nlohmann::json& j, std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    bool enable = false;
    if (!core::json_field::read_optional_bool(j, "enable_repeat_suppression", enable)) {
        if (failure_field != nullptr) {
            *failure_field = "enable_repeat_suppression";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    builder.set_enable_repeat_suppression(enable);
    std::uint32_t window_ms = 1000U;
    if (!core::json_field::read_optional_unsigned(j, "repeat_suppression_window_ms", window_ms)) {
        if (failure_field != nullptr) {
            *failure_field = "repeat_suppression_window_ms";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    builder.set_repeat_suppression_window_ms(window_ms);
    std::uint32_t max_messages = 100000U;
    if (!core::json_field::read_optional_unsigned(j, "max_messages_per_sec_per_shard",
                                                  max_messages)) {
        if (failure_field != nullptr) {
            *failure_field = "max_messages_per_sec_per_shard";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    builder.set_max_messages_per_sec_per_shard(max_messages);
    core::LogLevel bypass = core::LogLevel::Fatal;
    if (!core::mandate::read_optional_enum(j, "bypass_min_level", bypass)) {
        if (failure_field != nullptr) {
            *failure_field = "bypass_min_level";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    builder.set_bypass_min_level(bypass);
    return builder.build(failure_field);
}

void to_json(nlohmann::json& j, const SpamProtectionConfig& cfg) {
    j = nlohmann::json{
        {"enable_repeat_suppression", cfg.enable_repeat_suppression()},
        {"repeat_suppression_window_ms", cfg.repeat_suppression_window_ms()},
        {"max_messages_per_sec_per_shard", cfg.max_messages_per_sec_per_shard()},
        {"bypass_min_level", std::string(core::to_string(cfg.bypass_min_level()))},
    };
}

std::string SpamProtectionConfig::to_string() const {
    return "SpamProtectionConfig(enable_repeat_suppression=" +
           std::string(enable_repeat_suppression_ ? "true" : "false") +
           ", repeat_suppression_window_ms=" + std::to_string(repeat_suppression_window_ms_) +
           ", max_messages_per_sec_per_shard=" + std::to_string(max_messages_per_sec_per_shard_) +
           ", bypass_min_level=" + std::string(core::to_string(bypass_min_level_)) + ")";
}

} // namespace nexigen::logging
