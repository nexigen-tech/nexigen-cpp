// Test-only convenience constructors returning immutable policy/config values.
// Production builders remain the only construction API; these helpers keep
// test fixtures terse without exposing mutable fields.
#pragma once

#include <chrono>
#include <cstdint>
#include <string>

#include <nexigen/chrono/device_access_mode.hpp>
#include <nexigen/chrono/time_base_daemon_config.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/rotation_config.hpp>
#include <nexigen/logging/spam_protection_config.hpp>
#include <nexigen/logging/throttle_config.hpp>

namespace nexigen::test_support {

inline logging::ThrottleConfig throttle_config(bool enabled, std::uint64_t max_records,
                                               std::uint64_t window_ns) noexcept {
    auto built = logging::ThrottleConfig::Builder{}
                     .set_enabled(enabled)
                     .set_max_records_per_window(max_records)
                     .set_window_ns(window_ns)
                     .build();
    return built ? *built : logging::ThrottleConfig{};
}

inline logging::RotationConfig rotation_config(logging::RotationSchedule kind,
                                               std::uint64_t custom_ns) noexcept {
    auto built = logging::RotationConfig::Builder{}.set_kind(kind).set_custom_ns(custom_ns).build();
    return built ? *built : logging::RotationConfig{};
}

inline logging::SpamProtectionConfig spam_config(bool enable_repeat, std::uint32_t repeat_window_ms,
                                                 std::uint32_t max_messages,
                                                 core::LogLevel bypass) noexcept {
    auto built = logging::SpamProtectionConfig::Builder{}
                     .set_enable_repeat_suppression(enable_repeat)
                     .set_repeat_suppression_window_ms(repeat_window_ms)
                     .set_max_messages_per_sec_per_shard(max_messages)
                     .set_bypass_min_level(bypass)
                     .build();
    return built ? *built : logging::SpamProtectionConfig{};
}

inline chrono::HardwareDomainConfig
domain_config(std::string name, std::string uuid, std::string access, std::uint64_t nominal_hz,
              chrono::DeviceAccessMode mode = chrono::DeviceAccessMode::RegisterPair,
              bool simulate = false) noexcept {
    auto built = chrono::HardwareDomainConfig::Builder{}
                     .set_name(std::move(name))
                     .set_uuid(std::move(uuid))
                     .set_access(std::move(access))
                     .set_nominal_hz(nominal_hz)
                     .set_mode(mode)
                     .set_simulate(simulate)
                     .build();
    return built ? *built : chrono::HardwareDomainConfig{};
}

} // namespace nexigen::test_support
