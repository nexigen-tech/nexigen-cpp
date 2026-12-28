// nexigen::logging — builders, cold-path JSON and diagnostics for
// LoggerPolicyConfig/LoggerOptions (spec logging/logger-options).
//
// Strictly non-throwing under `JSON_NOEXCEPTION=1`.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/json_field.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/logging/detail/config_json.hpp>
#include <nexigen/logging/logger_options.hpp>
#include <nexigen/logging/rotation_config.hpp>
#include <nexigen/logging/settings.hpp>

namespace nexigen::logging {

namespace detail {

LoggerPolicyConfig make_common_policy(const Settings& settings) noexcept {
    LoggerPolicyConfig::Builder builder;
    builder.set_initial_level(settings.options().initial_log_level());
    builder.set_worker_poll_interval_us(settings.options().worker_poll_interval_us());
    builder.set_spam_protection(settings.options().spam_protection());
    const auto built = builder.build();
    return built ? *built : LoggerPolicyConfig{};
}

} // namespace detail

LoggerPolicyConfig::Builder::Builder(const LoggerPolicyConfig& seed) noexcept
    : initial_level_(seed.initial_level_), worker_poll_interval_us_(seed.worker_poll_interval_us_),
      spam_protection_(seed.spam_protection_) {}

LoggerPolicyConfig::Builder&
LoggerPolicyConfig::Builder::set_initial_level(core::LogLevel value) noexcept {
    initial_level_ = value;
    return *this;
}

LoggerPolicyConfig::Builder&
LoggerPolicyConfig::Builder::set_worker_poll_interval_us(std::uint32_t value) noexcept {
    worker_poll_interval_us_ = value;
    return *this;
}

LoggerPolicyConfig::Builder&
LoggerPolicyConfig::Builder::set_spam_protection(SpamProtectionConfig value) noexcept {
    spam_protection_ = std::move(value);
    return *this;
}

core::Result<LoggerPolicyConfig>
LoggerPolicyConfig::Builder::build(std::string_view* failure_field) const noexcept {
    if (static_cast<std::uint8_t>(initial_level_) >
        static_cast<std::uint8_t>(core::LogLevel::Off)) {
        if (failure_field != nullptr) {
            *failure_field = "initial_level";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    LoggerPolicyConfig out;
    out.initial_level_ = initial_level_;
    out.worker_poll_interval_us_ = worker_poll_interval_us_;
    out.spam_protection_ = spam_protection_;
    return out;
}

core::Result<LoggerPolicyConfig>
LoggerPolicyConfig::from_json(const nlohmann::json& j, std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    core::LogLevel level = core::LogLevel::Info;
    if (!core::mandate::read_optional_enum(j, "initial_level", level)) {
        if (failure_field != nullptr) {
            *failure_field = "initial_level";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    builder.set_initial_level(level);
    std::uint32_t poll = nexigen::runtime::WorkerTuning::default_poll_interval_us;
    if (!core::json_field::read_optional_unsigned(j, "worker_poll_interval_us", poll)) {
        if (failure_field != nullptr) {
            *failure_field = "worker_poll_interval_us";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    builder.set_worker_poll_interval_us(poll);
    if (const auto it = j.find("spam_protection"); it != j.end()) {
        auto parsed = SpamProtectionConfig::from_json(*it, failure_field);
        if (!parsed) {
            if (failure_field != nullptr && failure_field->empty()) {
                *failure_field = "spam_protection";
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        builder.set_spam_protection(std::move(*parsed));
    }
    return builder.build(failure_field);
}

void to_json(nlohmann::json& j, const LoggerPolicyConfig& cfg) {
    j = nlohmann::json{
        {"initial_level", std::string(core::to_string(cfg.initial_level()))},
        {"worker_poll_interval_us", cfg.worker_poll_interval_us()},
        {"spam_protection", cfg.spam_protection()},
    };
}

std::string LoggerPolicyConfig::to_string() const {
    return "LoggerPolicyConfig(initial_level=" + std::string(core::to_string(initial_level_)) +
           ", worker_poll_interval_us=" + std::to_string(worker_poll_interval_us_) +
           ", spam_protection=" + spam_protection_.to_string() + ")";
}

LoggerOptions::Builder::Builder(const LoggerOptions& seed) noexcept
    : initial_log_level_(seed.initial_log_level_),
      spsc_ring_buffer_capacity_(seed.spsc_ring_buffer_capacity_),
      message_capacity_(seed.message_capacity_), max_producer_threads_(seed.max_producer_threads_),
      worker_poll_interval_us_(seed.worker_poll_interval_us_),
      spam_protection_(seed.spam_protection_) {}

LoggerOptions::Builder&
LoggerOptions::Builder::set_initial_log_level(core::LogLevel value) noexcept {
    initial_log_level_ = value;
    return *this;
}
LoggerOptions::Builder&
LoggerOptions::Builder::set_spsc_ring_buffer_capacity(std::uint32_t value) noexcept {
    spsc_ring_buffer_capacity_ = value;
    return *this;
}
LoggerOptions::Builder& LoggerOptions::Builder::set_message_capacity(std::uint32_t value) noexcept {
    message_capacity_ = value;
    return *this;
}
LoggerOptions::Builder&
LoggerOptions::Builder::set_max_producer_threads(std::uint32_t value) noexcept {
    max_producer_threads_ = value;
    return *this;
}
LoggerOptions::Builder&
LoggerOptions::Builder::set_worker_poll_interval_us(std::uint32_t value) noexcept {
    worker_poll_interval_us_ = value;
    return *this;
}
LoggerOptions::Builder&
LoggerOptions::Builder::set_spam_protection(SpamProtectionConfig value) noexcept {
    spam_protection_ = std::move(value);
    return *this;
}

core::Result<LoggerOptions>
LoggerOptions::Builder::build(std::string_view* failure_field) const noexcept {
    static_cast<void>(failure_field);
    LoggerOptions out;
    out.initial_log_level_ = initial_log_level_;
    out.spsc_ring_buffer_capacity_ = spsc_ring_buffer_capacity_;
    out.message_capacity_ = message_capacity_;
    out.max_producer_threads_ = max_producer_threads_;
    out.worker_poll_interval_us_ = worker_poll_interval_us_;
    out.spam_protection_ = spam_protection_;
    return out;
}

core::Result<LoggerOptions> LoggerOptions::from_json(const nlohmann::json& j,
                                                     std::string_view* failure_field) noexcept {
    static_cast<void>(failure_field);
    Builder builder;
    if (j.is_object()) {
        core::LogLevel level = core::LogLevel::Info;
        static_cast<void>(core::mandate::read_optional_enum(j, "initial_log_level", level));
        builder.set_initial_log_level(level);
        std::uint32_t capacity = 128U;
        static_cast<void>(
            core::json_field::read_optional_unsigned(j, "spsc_ring_buffer_capacity", capacity));
        builder.set_spsc_ring_buffer_capacity(capacity);
        std::uint32_t message = 128U;
        static_cast<void>(core::json_field::read_optional_unsigned(j, "message_capacity", message));
        builder.set_message_capacity(message);
        std::uint32_t threads = 32U;
        static_cast<void>(
            core::json_field::read_optional_unsigned(j, "max_producer_threads", threads));
        builder.set_max_producer_threads(threads);
        std::uint32_t poll = 1000U;
        static_cast<void>(
            core::json_field::read_optional_unsigned(j, "worker_poll_interval_us", poll));
        builder.set_worker_poll_interval_us(poll);
        if (const auto it = j.find("spam_protection"); it != j.end() && it->is_object()) {
            if (auto parsed = SpamProtectionConfig::from_json(*it); parsed) {
                builder.set_spam_protection(std::move(*parsed));
            }
        }
    }
    return builder.build();
}

void to_json(nlohmann::json& j, const LoggerOptions& opts) {
    j = nlohmann::json{
        {"initial_log_level", std::string(core::to_string(opts.initial_log_level()))},
        {"spsc_ring_buffer_capacity", opts.spsc_ring_buffer_capacity()},
        {"message_capacity", opts.message_capacity()},
        {"max_producer_threads", opts.max_producer_threads()},
        {"worker_poll_interval_us", opts.worker_poll_interval_us()},
        {"spam_protection", opts.spam_protection()},
    };
}

std::string LoggerOptions::to_string() const {
    return "LoggerOptions(initial_log_level=" +
           std::string(nexigen::core::to_string(initial_log_level_)) +
           ", spsc_ring_buffer_capacity=" + std::to_string(spsc_ring_buffer_capacity_) +
           ", message_capacity=" + std::to_string(message_capacity_) +
           ", max_producer_threads=" + std::to_string(max_producer_threads_) +
           ", worker_poll_interval_us=" + std::to_string(worker_poll_interval_us_) +
           ", spam_protection=" + spam_protection_.to_string() + ")";
}

namespace {

template <class Builder>
[[nodiscard]] core::Status parse_u64_field(const nlohmann::json& j, const char* key,
                                           std::uint64_t default_value,
                                           std::string_view* failure_field, Builder& builder,
                                           Builder& (Builder::*setter)(std::uint64_t) noexcept) {
    std::uint64_t value = default_value;
    if (!core::json_field::read_optional_unsigned(j, key, value)) {
        if (failure_field != nullptr) {
            *failure_field = key;
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    (builder.*setter)(value);
    return {};
}

} // namespace

ThrottleConfig::Builder::Builder(const ThrottleConfig& seed) noexcept
    : enabled_(seed.enabled_), max_records_per_window_(seed.max_records_per_window_),
      window_ns_(seed.window_ns_) {}

ThrottleConfig::Builder& ThrottleConfig::Builder::set_enabled(bool value) noexcept {
    enabled_ = value;
    return *this;
}
ThrottleConfig::Builder&
ThrottleConfig::Builder::set_max_records_per_window(std::uint64_t value) noexcept {
    max_records_per_window_ = value;
    return *this;
}
ThrottleConfig::Builder& ThrottleConfig::Builder::set_window_ns(std::uint64_t value) noexcept {
    window_ns_ = value;
    return *this;
}

core::Result<ThrottleConfig>
ThrottleConfig::Builder::build(std::string_view* failure_field) const noexcept {
    if (enabled_ && (max_records_per_window_ == 0ULL || window_ns_ == 0ULL)) {
        if (failure_field != nullptr) {
            *failure_field = "throttle";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    ThrottleConfig out;
    out.enabled_ = enabled_;
    out.max_records_per_window_ = max_records_per_window_;
    out.window_ns_ = window_ns_;
    return out;
}

core::Result<ThrottleConfig> ThrottleConfig::from_json(const nlohmann::json& j,
                                                       std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    bool enabled = false;
    if (!core::json_field::read_optional_bool(j, "enabled", enabled)) {
        if (failure_field != nullptr) {
            *failure_field = "enabled";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    builder.set_enabled(enabled);
    if (auto parsed = parse_u64_field(j, "max_records_per_window", 0ULL, failure_field, builder,
                                      &Builder::set_max_records_per_window);
        !parsed) {
        return std::unexpected(parsed.error());
    }
    if (auto parsed =
            parse_u64_field(j, "window_ns", 0ULL, failure_field, builder, &Builder::set_window_ns);
        !parsed) {
        return std::unexpected(parsed.error());
    }
    return builder.build(failure_field);
}

void to_json(nlohmann::json& j, const ThrottleConfig& cfg) {
    detail::write_throttle_json(j, cfg);
}

std::string ThrottleConfig::to_string() const {
    return "ThrottleConfig(enabled=" + std::string(enabled_ ? "true" : "false") +
           ", max_records_per_window=" + std::to_string(max_records_per_window_) +
           ", window_ns=" + std::to_string(window_ns_) + ")";
}

RotationConfig::Builder::Builder(const RotationConfig& seed) noexcept
    : kind_(seed.kind_), custom_ns_(seed.custom_ns_) {}

RotationConfig::Builder& RotationConfig::Builder::set_kind(RotationSchedule value) noexcept {
    kind_ = value;
    return *this;
}
RotationConfig::Builder& RotationConfig::Builder::set_custom_ns(std::uint64_t value) noexcept {
    custom_ns_ = value;
    return *this;
}

core::Result<RotationConfig>
RotationConfig::Builder::build(std::string_view* failure_field) const noexcept {
    if (static_cast<std::uint8_t>(kind_) > static_cast<std::uint8_t>(RotationSchedule::Custom) ||
        (kind_ == RotationSchedule::Custom && custom_ns_ == 0ULL)) {
        if (failure_field != nullptr) {
            *failure_field = "rotation";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    RotationConfig out;
    out.kind_ = kind_;
    out.custom_ns_ = custom_ns_;
    return out;
}

core::Result<RotationConfig> RotationConfig::from_json(const nlohmann::json& j,
                                                       std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    RotationSchedule kind = RotationSchedule::Hourly;
    if (!core::mandate::read_optional_enum(j, "kind", kind)) {
        if (failure_field != nullptr) {
            *failure_field = "kind";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    builder.set_kind(kind);
    if (auto parsed =
            parse_u64_field(j, "custom_ns", 0ULL, failure_field, builder, &Builder::set_custom_ns);
        !parsed) {
        return std::unexpected(parsed.error());
    }
    return builder.build(failure_field);
}

void to_json(nlohmann::json& j, const RotationConfig& cfg) {
    detail::write_rotation_json(j, cfg);
}

void to_json(nlohmann::json& j, const FileLogPolicy& cfg) {
    j = nlohmann::json{
        {"rotation", cfg.rotation()},
        {"max_file_size_bytes", cfg.max_file_size_bytes()},
        {"max_files", cfg.max_files()},
        {"max_total_bytes", cfg.max_total_bytes()},
    };
}

std::string RotationConfig::to_string() const {
    return "RotationConfig(kind=" + std::string(logging::to_string(kind_)) +
           ", custom_ns=" + std::to_string(custom_ns_) + ")";
}

FileLogPolicy::Builder::Builder(const FileLogPolicy& seed) noexcept
    : rotation_(seed.rotation_), max_file_size_bytes_(seed.max_file_size_bytes_),
      max_files_(seed.max_files_), max_total_bytes_(seed.max_total_bytes_) {}

FileLogPolicy::Builder& FileLogPolicy::Builder::set_rotation(RotationConfig value) noexcept {
    rotation_ = value;
    return *this;
}
FileLogPolicy::Builder&
FileLogPolicy::Builder::set_max_file_size_bytes(std::uint64_t value) noexcept {
    max_file_size_bytes_ = value;
    return *this;
}
FileLogPolicy::Builder& FileLogPolicy::Builder::set_max_files(std::uint32_t value) noexcept {
    max_files_ = value;
    return *this;
}
FileLogPolicy::Builder& FileLogPolicy::Builder::set_max_total_bytes(std::uint64_t value) noexcept {
    max_total_bytes_ = value;
    return *this;
}

core::Result<FileLogPolicy>
FileLogPolicy::Builder::build(std::string_view* failure_field) const noexcept {
    static_cast<void>(failure_field);
    FileLogPolicy out;
    out.rotation_ = rotation_;
    out.max_file_size_bytes_ = max_file_size_bytes_;
    out.max_files_ = max_files_;
    out.max_total_bytes_ = max_total_bytes_;
    return out;
}

core::Result<FileLogPolicy> FileLogPolicy::from_json(const nlohmann::json& j,
                                                     std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    if (const auto it = j.find("rotation"); it != j.end()) {
        auto parsed = RotationConfig::from_json(*it, failure_field);
        if (!parsed) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        builder.set_rotation(std::move(*parsed));
    }
    if (auto parsed = parse_u64_field(j, "max_file_size_bytes", 104857600ULL, failure_field,
                                      builder, &Builder::set_max_file_size_bytes);
        !parsed) {
        return std::unexpected(parsed.error());
    }
    std::uint64_t max_files = 0ULL;
    if (!core::json_field::read_optional_unsigned(j, "max_files", max_files) ||
        max_files > 0xFFFFFFFFULL) {
        if (failure_field != nullptr) {
            *failure_field = "max_files";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    builder.set_max_files(static_cast<std::uint32_t>(max_files));
    if (auto parsed = parse_u64_field(j, "max_total_bytes", 0ULL, failure_field, builder,
                                      &Builder::set_max_total_bytes);
        !parsed) {
        return std::unexpected(parsed.error());
    }
    return builder.build(failure_field);
}

} // namespace nexigen::logging
