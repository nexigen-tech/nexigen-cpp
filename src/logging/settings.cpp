// nexigen::logging — cold-path implementation of the global/local settings
// loader (change add-logging-settings-loader; design D1–D5).
//
// Everything in this unit is initialization-time code: file I/O, JSON,
// std::string and diagnostics are explicitly allowed here and never reach a
// producer or writer hot path. nlohmann/json headers trigger
// -Wnull-dereference under -O3 (pre-existing upstream issue), so the pragma
// guards this cold unit only.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>

#include <nexigen/core/settings_io.hpp>
#include <nexigen/logging/settings.hpp>
#pragma GCC diagnostic pop

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace nexigen::logging {
namespace {

// Shared settings-io helpers (change fix-p2-observability-and-writers);
// Imports stay inside the TU's anonymous namespace.
using nexigen::core::settings_io::env_value;
using nexigen::core::settings_io::FileRead;
using nexigen::core::settings_io::parse_u64;
using nexigen::core::settings_io::read_text_file;

[[nodiscard]] const nlohmann::json::string_t* string_ptr(const nlohmann::json& value) noexcept {
    return value.get_ptr<const nlohmann::json::string_t*>();
}

[[nodiscard]] bool plain_string(const nlohmann::json& value, std::size_t max_size,
                                bool require_non_empty, std::string& out) noexcept {
    const auto* const text = string_ptr(value);
    if (text == nullptr) {
        return false;
    }
    if (text->empty() && require_non_empty) {
        return false;
    }
    if (text->size() > max_size || text->find('\0') != std::string::npos) {
        return false;
    }
    out = *text;
    return true;
}

[[nodiscard]] bool unsigned_value(const nlohmann::json& value, std::uint64_t& out) noexcept {
    if (!value.is_number_unsigned()) {
        return false;
    }
    out = value.get<std::uint64_t>();
    return true;
}

void add_diagnostic(Settings& settings, core::SettingsSource source, std::string field,
                    std::string message) {
    // Delegates to the shared vector helper (change
    // fix-p2-observability-and-writers): one implementation.
    nexigen::core::settings_io::add_diagnostic(settings.diagnostics, source, std::move(field),
                                               std::move(message));
}

void sanitize_string_field(const nlohmann::json& document, core::SettingsSource source,
                           const char* key, std::size_t max_size, bool require_non_empty,
                           const char* error_message, Settings& settings, nlohmann::json& clean) {
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    std::string value;
    if (plain_string(*it, max_size, require_non_empty, value)) {
        clean[key] = std::move(value);
    } else {
        add_diagnostic(settings, source, key, error_message);
    }
}

void sanitize_log_level_field(const nlohmann::json& document, core::SettingsSource source,
                              const char* key, core::LogLevel fallback, const char* error_message,
                              Settings& settings, nlohmann::json& clean) {
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    const auto* const text = string_ptr(*it);
    core::LogLevel level = fallback;
    if (text != nullptr && from_string(std::string_view(*text), level)) {
        clean[key] = *text;
    } else {
        add_diagnostic(settings, source, key, error_message);
    }
}

void sanitize_unsigned_field(const nlohmann::json& document, core::SettingsSource source,
                             const char* key, const char* error_message, Settings& settings,
                             nlohmann::json& clean, bool* set_flag = nullptr) {
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    std::uint64_t value = 0;
    if (unsigned_value(*it, value)) {
        clean[key] = value;
        if (set_flag != nullptr) {
            *set_flag = true; // accepted value only; a rejected one is not an explicit request
        }
    } else {
        add_diagnostic(settings, source, key, error_message);
    }
}

/// @brief Validate one positive u32 field and track an accepted presence.
///
/// `set_flag` is set only when the value is present and parses in range; a
/// rejected value records a diagnostic and leaves the flag unchanged, so the
/// default value never becomes an explicit capacity request.
void sanitize_positive_u32_field(const nlohmann::json& document, core::SettingsSource source,
                                 const char* key, bool& set_flag, const char* error_message,
                                 Settings& settings, nlohmann::json& clean) {
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    std::uint64_t value = 0;
    if (unsigned_value(*it, value) && value > 0ULL && value <= 0xFFFFFFFFULL) {
        clean[key] = static_cast<std::uint32_t>(value);
        set_flag = true; // accepted value only; a rejected one is not an explicit request
    } else {
        add_diagnostic(settings, source, key, error_message);
    }
}

void sanitize_spam_protection_unsigned_field(const nlohmann::json& parent,
                                             core::SettingsSource source, const char* key,
                                             std::uint64_t max_value, nlohmann::json& spam,
                                             Settings& settings) {
    const auto entry = parent.find(key);
    if (entry == parent.end()) {
        return;
    }
    std::uint64_t value = 0;
    if (unsigned_value(*entry, value) && value <= max_value) {
        spam[key] = value;
    } else {
        add_diagnostic(settings, source, std::string("spam_protection.") + key,
                       "expected a non-negative integer in range");
    }
}

void sanitize_spam_protection_bool_field(const nlohmann::json& parent, core::SettingsSource source,
                                         const char* key, nlohmann::json& spam,
                                         Settings& settings) {
    const auto entry = parent.find(key);
    if (entry == parent.end()) {
        return;
    }
    if (entry->is_boolean()) {
        spam[key] = entry->get<bool>();
    } else {
        add_diagnostic(settings, source, std::string("spam_protection.") + key,
                       "expected a boolean");
    }
}

void sanitize_spam_protection_level_field(const nlohmann::json& parent, core::SettingsSource source,
                                          nlohmann::json& spam, Settings& settings) {
    const char* key = "bypass_min_level";
    const auto entry = parent.find(key);
    if (entry == parent.end()) {
        return;
    }
    const auto* const text = string_ptr(*entry);
    core::LogLevel level = settings.options.spam_protection.bypass_min_level;
    if (text != nullptr && from_string(std::string_view(*text), level)) {
        spam[key] = *text;
    } else {
        add_diagnostic(settings, source, std::string("spam_protection.") + key,
                       "expected a known log level name");
    }
}

void sanitize_spam_protection_field(const nlohmann::json& document, core::SettingsSource source,
                                    Settings& settings, nlohmann::json& clean) {
    const char* key = "spam_protection";
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    if (!it->is_object()) {
        add_diagnostic(settings, source, key, "expected a JSON object");
        return;
    }
    nlohmann::json spam = nlohmann::json::object();
    sanitize_spam_protection_bool_field(*it, source, "enable_repeat_suppression", spam, settings);
    sanitize_spam_protection_unsigned_field(*it, source, "repeat_suppression_window_ms",
                                            0xFFFFFFFFULL, spam, settings);
    sanitize_spam_protection_unsigned_field(*it, source, "max_messages_per_sec_per_shard",
                                            0xFFFFFFFFULL, spam, settings);
    sanitize_spam_protection_level_field(*it, source, spam, settings);
    // Keep the accepted subfields even when a sibling was rejected, so one bad
    // field never discards a valid quota.
    clean[key] = std::move(spam);
}

/// Validate every known field of one document, keep only the valid ones in
/// `clean`, and leave the rest to the existing LoggerOptions from_json so the
/// field mapping stays in one place.
void sanitize_document(const nlohmann::json& document, core::SettingsSource source,
                       Settings& settings, nlohmann::json& clean) {
    clean = nlohmann::json::object();
    if (!document.is_object()) {
        add_diagnostic(settings, source, "", "document is not a JSON object");
        return;
    }

    sanitize_string_field(document, source, "log_root_directory", 511, true,
                          "expected a non-empty string of at most 511 bytes without NUL", settings,
                          clean);
    sanitize_log_level_field(
        document, source, "initial_log_level", settings.options.initial_log_level,
        "expected one of verbose/debug/info/warning/error/fatal/off", settings, clean);
    sanitize_unsigned_field(document, source, "max_file_size_bytes",
                            "expected a non-negative integer", settings, clean,
                            &settings.max_file_size_set);
    sanitize_positive_u32_field(document, source, "spsc_ring_buffer_capacity",
                                settings.ring_capacity_set, "expected a positive 32-bit integer",
                                settings, clean);
    sanitize_positive_u32_field(document, source, "max_producer_threads", settings.max_threads_set,
                                "expected a positive 32-bit integer", settings, clean);
    sanitize_positive_u32_field(document, source, "message_capacity", settings.message_capacity_set,
                                "expected a positive 32-bit integer", settings, clean);
    // Background placement is intentionally absent: `worker_thread`,
    // `core_mask`, and `flush_cpu_affinity` are ignored. The app-level
    // `background_cpus` pool is the only source.
    sanitize_unsigned_field(document, source, "worker_poll_interval_us",
                            "expected a 32-bit unsigned integer", settings, clean);
    sanitize_spam_protection_field(document, source, settings, clean);
}

[[nodiscard]] bool parse_u32(std::string_view text, std::uint32_t& out) noexcept {
    std::uint64_t wide = 0;
    if (!parse_u64(text, wide) || wide > 0xFFFFFFFFULL) {
        return false;
    }
    out = static_cast<std::uint32_t>(wide);
    return true;
}

void apply_log_level_env(std::string_view value, Settings& settings) noexcept {
    if (value.empty()) {
        return;
    }
    core::LogLevel level = settings.options.initial_log_level;
    if (from_string(value, level)) {
        settings.options.initial_log_level = level;
    } else {
        add_diagnostic(settings, core::SettingsSource::Environment, "initial_log_level",
                       "expected one of verbose/debug/info/warning/error/fatal/off");
    }
}

void apply_log_dir_env(std::string_view value, Settings& settings) noexcept {
    if (value.empty()) {
        return;
    }
    if (value.size() <= 511 && value.find('\0') == std::string_view::npos) {
        settings.options.log_root_directory = std::string(value);
    } else {
        add_diagnostic(settings, core::SettingsSource::Environment, "log_root_directory",
                       "expected a path of at most 511 bytes without NUL");
    }
}

void apply_u64_env(std::string_view value, const char* field, std::uint64_t& target,
                   Settings& settings, bool* set_flag = nullptr) noexcept {
    if (value.empty()) {
        return;
    }
    std::uint64_t parsed = 0;
    if (parse_u64(value, parsed)) {
        target = parsed;
        if (set_flag != nullptr) {
            *set_flag = true; // accepted value only; a rejected one is not an explicit request
        }
    } else {
        add_diagnostic(settings, core::SettingsSource::Environment, field,
                       "expected a non-negative integer");
    }
}

/// @brief Validate one positive u32 environment override and track presence.
///
/// The flag is set only for an accepted value; a malformed environment variable
/// records a diagnostic, keeps the previous value and leaves the flag unchanged.
void apply_positive_u32_env(std::string_view value, const char* field, bool& set_flag,
                            std::uint32_t& target, Settings& settings) noexcept {
    if (value.empty()) {
        return;
    }
    std::uint32_t parsed = 0;
    if (parse_u32(value, parsed) && parsed > 0U) {
        target = parsed;
        set_flag = true; // accepted value only; a rejected one is not an explicit request
    } else {
        add_diagnostic(settings, core::SettingsSource::Environment, field,
                       "expected a positive 32-bit integer");
    }
}

/// @brief Validate one settings document and merge the accepted fields.
///
/// Runs the sanitizers (which record diagnostics and presence flags) and then
/// applies only the validated fields to `settings.options`, so a rejected field
/// keeps the previous or default value.
///
/// @param document Parsed settings document.
/// @param source Source tag attached to diagnostics.
/// @param settings Destination carrying the flags and merged options.
void merge_document(const nlohmann::json& document, core::SettingsSource source,
                    Settings& settings) {
    nlohmann::json clean;
    sanitize_document(document, source, settings, clean);
    from_json(clean, settings.options);
}

void apply_environment(Settings& settings) noexcept {
    apply_log_level_env(env_value("NEXIGEN_LOG_LEVEL"), settings);
    apply_log_dir_env(env_value("NEXIGEN_LOG_DIR"), settings);
    apply_u64_env(env_value("NEXIGEN_LOG_MAX_FILE_SIZE_BYTES"), "max_file_size_bytes",
                  settings.options.max_file_size_bytes, settings, &settings.max_file_size_set);
    // NEXIGEN_LOG_CPU_AFFINITY is deliberately ignored: background placement is
    // app-level (`background_cpus`).
    apply_positive_u32_env(env_value("NEXIGEN_LOG_RING_CAPACITY"), "spsc_ring_buffer_capacity",
                           settings.ring_capacity_set, settings.options.spsc_ring_buffer_capacity,
                           settings);
    apply_positive_u32_env(env_value("NEXIGEN_LOG_MESSAGE_CAPACITY"), "message_capacity",
                           settings.message_capacity_set, settings.options.message_capacity,
                           settings);
    apply_positive_u32_env(env_value("NEXIGEN_LOG_MAX_PRODUCER_THREADS"), "max_producer_threads",
                           settings.max_threads_set, settings.options.max_producer_threads,
                           settings);
}

} // namespace

std::string Settings::to_string() const {
    std::string out =
        "Settings(loaded=" + std::string(loaded ? "true" : "false") +
        ", ring_capacity_set=" + std::string(ring_capacity_set ? "true" : "false") +
        ", max_threads_set=" + std::string(max_threads_set ? "true" : "false") +
        ", message_capacity_set=" + std::string(message_capacity_set ? "true" : "false") +
        ", max_file_size_set=" + std::string(max_file_size_set ? "true" : "false") +
        ", options=" + options.to_string() + ", diagnostics=[";
    for (std::size_t i = 0; i < diagnostics.size(); ++i) {
        if (i != 0) {
            out += "; ";
        }
        out += diagnostics[i].to_string();
    }
    out += "])";
    return out;
}

void to_json(nlohmann::json& j, const Settings& settings) {
    nlohmann::json options;
    to_json(options, settings.options);
    nlohmann::json diagnostics = nlohmann::json::array();
    for (const core::SettingsDiagnostic& diag : settings.diagnostics) {
        nlohmann::json entry;
        to_json(entry, diag);
        diagnostics.push_back(std::move(entry));
    }
    j = nlohmann::json{{"loaded", settings.loaded},
                       {"ring_capacity_set", settings.ring_capacity_set},
                       {"max_threads_set", settings.max_threads_set},
                       {"message_capacity_set", settings.message_capacity_set},
                       {"max_file_size_set", settings.max_file_size_set},
                       {"options", std::move(options)},
                       {"diagnostics", std::move(diagnostics)}};
}

core::Status load_logging_settings(const core::SettingsPath& path, Settings& out,
                                   bool apply_environment_flag) noexcept {
    return core::settings_io::load_settings_document(path, out, &merge_document, &apply_environment,
                                                     apply_environment_flag);
}

} // namespace nexigen::logging
