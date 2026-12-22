// nexigen::logging — cold-path implementation of the single-file settings
// loader (change add-logging-settings-loader; design D1–D5; suite-platform-
// orchestration adds nested sink sections and deprecated file aliases).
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
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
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

constexpr std::size_t k_max_root_bytes = 511;
constexpr std::size_t k_max_service_bytes = 511;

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

[[nodiscard]] bool valid_root_text(std::string_view text) noexcept {
    return !text.empty() && text.size() <= k_max_root_bytes &&
           text.find('\0') == std::string_view::npos;
}

void add_diagnostic(Settings& settings, core::SettingsSource source, std::string field,
                    std::string message) {
    // Delegates to the shared vector helper (change
    // fix-p2-observability-and-writers): one implementation.
    nexigen::core::settings_io::add_diagnostic(settings.diagnostics, source, std::move(field),
                                               std::move(message));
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

/// Validate every known provider field of one document, keep only the valid
/// ones in `clean`, and leave the rest to `LoggerOptions::from_json` so field
/// mapping stays in one place. File-sink fields are handled by
/// `merge_sinks` and the legacy alias path.
void sanitize_document(const nlohmann::json& document, core::SettingsSource source,
                       Settings& settings, nlohmann::json& clean) {
    clean = nlohmann::json::object();
    sanitize_log_level_field(
        document, source, "initial_log_level", settings.options.initial_log_level,
        "expected one of verbose/debug/info/warning/error/fatal/off", settings, clean);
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

[[nodiscard]] FileSinkSettings& ensure_file_sink(Settings& settings) {
    if (!settings.sinks.file.has_value()) {
        settings.sinks.file.emplace();
    }
    return *settings.sinks.file;
}

void parse_iceoryx2_throttle(const nlohmann::json& parent, core::SettingsSource source,
                             ThrottleConfig& target, Settings& settings) {
    const auto it = parent.find("throttle");
    if (it == parent.end()) {
        return;
    }
    if (!it->is_object()) {
        add_diagnostic(settings, source, "sinks.iceoryx2.throttle", "expected a JSON object");
        return;
    }
    if (const auto field = it->find("enabled"); field != it->end()) {
        if (field->is_boolean()) {
            target.enabled = field->get<bool>();
        } else {
            add_diagnostic(settings, source, "sinks.iceoryx2.throttle.enabled",
                           "expected a boolean");
        }
    }
    if (const auto field = it->find("max_records_per_window"); field != it->end()) {
        std::uint64_t value = 0;
        if (unsigned_value(*field, value)) {
            target.max_records_per_window = value;
        } else {
            add_diagnostic(settings, source, "sinks.iceoryx2.throttle.max_records_per_window",
                           "expected a non-negative integer");
        }
    }
    if (const auto field = it->find("window_ns"); field != it->end()) {
        std::uint64_t value = 0;
        if (unsigned_value(*field, value)) {
            target.window_ns = value;
        } else {
            add_diagnostic(settings, source, "sinks.iceoryx2.throttle.window_ns",
                           "expected a non-negative integer");
        }
    }
}

void parse_iceoryx2_sink(const nlohmann::json& document, core::SettingsSource source,
                         Settings& settings) {
    const auto it = document.find("iceoryx2");
    if (it == document.end()) {
        return;
    }
    if (!it->is_object()) {
        add_diagnostic(settings, source, "sinks.iceoryx2", "expected a JSON object");
        return;
    }
    if (const auto name = it->find("service_name"); name != it->end()) {
        std::string value;
        if (plain_string(*name, k_max_service_bytes, false, value)) {
            settings.sinks.iceoryx2.service_name = std::move(value);
        } else {
            add_diagnostic(settings, source, "sinks.iceoryx2.service_name",
                           "expected a string of at most 511 bytes without NUL");
        }
    }
    parse_iceoryx2_throttle(*it, source, settings.sinks.iceoryx2.throttle, settings);
    // Identity and shared log-service capacities are not sink settings:
    // unknown keys (app_id, max_subscribers, history_size, ...) are ignored.
}

void parse_file_sink(const nlohmann::json& file, core::SettingsSource source, Settings& settings) {
    if (!file.is_object()) {
        add_diagnostic(settings, source, "sinks.file", "expected a JSON object");
        return;
    }
    if (!settings.sinks.file.has_value()) {
        settings.sinks.file.emplace();
    }
    FileSinkSettings& target = *settings.sinks.file;
    if (const auto field = file.find("log_root_directory"); field != file.end()) {
        std::string value;
        if (plain_string(*field, k_max_root_bytes, true, value)) {
            target.log_root_directory = std::move(value);
        } else {
            add_diagnostic(settings, source, "sinks.file.log_root_directory",
                           "expected a non-empty string of at most 511 bytes without NUL");
        }
    }
    if (const auto field = file.find("max_file_size_bytes"); field != file.end()) {
        std::uint64_t value = 0;
        if (unsigned_value(*field, value)) {
            target.max_file_size_bytes = value;
            settings.max_file_size_set = true;
        } else {
            add_diagnostic(settings, source, "sinks.file.max_file_size_bytes",
                           "expected a non-negative integer");
        }
    }
}

void merge_legacy_flat_file_fields(const nlohmann::json& document,
                                   const nlohmann::json* nested_file, core::SettingsSource source,
                                   Settings& settings) {
    if (const auto it = document.find("log_root_directory"); it != document.end()) {
        const bool nested_wins =
            nested_file != nullptr && nested_file->find("log_root_directory") != nested_file->end();
        std::string value;
        const bool valid = plain_string(*it, k_max_root_bytes, true, value);
        if (nested_wins) {
            add_diagnostic(settings, source, "log_root_directory",
                           "deprecated alias ignored; sinks.file.log_root_directory is set");
        } else if (valid) {
            add_diagnostic(settings, source, "log_root_directory",
                           "deprecated alias for sinks.file.log_root_directory");
            ensure_file_sink(settings).log_root_directory = std::move(value);
        } else {
            add_diagnostic(settings, source, "log_root_directory",
                           "deprecated alias for sinks.file.log_root_directory; expected a "
                           "non-empty string of at most 511 bytes without NUL");
        }
    }
    if (const auto it = document.find("max_file_size_bytes"); it != document.end()) {
        const bool nested_wins = nested_file != nullptr &&
                                 nested_file->find("max_file_size_bytes") != nested_file->end();
        std::uint64_t value = 0;
        const bool valid = unsigned_value(*it, value);
        if (nested_wins) {
            add_diagnostic(settings, source, "max_file_size_bytes",
                           "deprecated alias ignored; sinks.file.max_file_size_bytes is set");
        } else if (valid) {
            add_diagnostic(settings, source, "max_file_size_bytes",
                           "deprecated alias for sinks.file.max_file_size_bytes");
            ensure_file_sink(settings).max_file_size_bytes = value;
            settings.max_file_size_set = true;
        } else {
            add_diagnostic(settings, source, "max_file_size_bytes",
                           "deprecated alias for sinks.file.max_file_size_bytes; expected a "
                           "non-negative integer");
        }
    }
}

void merge_sinks(const nlohmann::json& document, core::SettingsSource source, Settings& settings) {
    const auto sinks = document.find("sinks");
    const nlohmann::json* nested_file = nullptr;
    if (sinks != document.end()) {
        if (!sinks->is_object()) {
            add_diagnostic(settings, source, "sinks", "expected a JSON object");
        } else {
            parse_iceoryx2_sink(*sinks, source, settings);
            if (const auto file = sinks->find("file"); file != sinks->end()) {
                parse_file_sink(*file, source, settings);
                if (file->is_object()) {
                    nested_file = &*file;
                }
            }
            // Unknown sink kinds are ignored by the legacy unknown-field policy.
        }
    }
    merge_legacy_flat_file_fields(document, nested_file, source, settings);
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
    if (valid_root_text(value)) {
        ensure_file_sink(settings).log_root_directory = std::string(value);
    } else {
        add_diagnostic(settings, core::SettingsSource::Environment, "log_root_directory",
                       "expected a path of at most 511 bytes without NUL");
    }
}

void apply_u64_env(std::string_view value, const char* field, bool& set_flag,
                   FileSinkSettings& target, Settings& settings) noexcept {
    if (value.empty()) {
        return;
    }
    std::uint64_t parsed = 0;
    if (parse_u64(value, parsed)) {
        target.max_file_size_bytes = parsed;
        set_flag = true; // accepted value only; a rejected one is not an explicit request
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
/// Runs the provider sanitizers (which record diagnostics and presence flags),
/// applies only validated provider fields to `settings.options`, and then
/// merges nested/legacy sink settings so a rejected provider field keeps its
/// previous/default value without discarding the sink sections.
void merge_document(const nlohmann::json& document, core::SettingsSource source,
                    Settings& settings) {
    if (!document.is_object()) {
        add_diagnostic(settings, source, "", "document is not a JSON object");
        return;
    }
    nlohmann::json clean;
    sanitize_document(document, source, settings, clean);
    from_json(clean, settings.options);
    merge_sinks(document, source, settings);
}

void apply_environment(Settings& settings) noexcept {
    apply_log_level_env(env_value("NEXIGEN_LOG_LEVEL"), settings);
    apply_log_dir_env(env_value("NEXIGEN_LOG_DIR"), settings);
    const std::string_view size_value = env_value("NEXIGEN_LOG_MAX_FILE_SIZE_BYTES");
    if (!size_value.empty()) {
        apply_u64_env(size_value, "max_file_size_bytes", settings.max_file_size_set,
                      ensure_file_sink(settings), settings);
    }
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

std::string Sinks::to_string() const {
    std::string out = "Sinks(iceoryx2=" + iceoryx2.to_string() + ", file=";
    if (file.has_value()) {
        out += file->to_string();
    } else {
        out += "absent";
    }
    out += ")";
    return out;
}

std::string Settings::to_string() const {
    std::string out =
        "Settings(loaded=" + std::string(loaded ? "true" : "false") +
        ", ring_capacity_set=" + std::string(ring_capacity_set ? "true" : "false") +
        ", max_threads_set=" + std::string(max_threads_set ? "true" : "false") +
        ", message_capacity_set=" + std::string(message_capacity_set ? "true" : "false") +
        ", max_file_size_set=" + std::string(max_file_size_set ? "true" : "false") +
        ", options=" + options.to_string() + ", sinks=" + sinks.to_string() + ", diagnostics=[";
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
    nlohmann::json object;
    to_json(object, settings.options);
    nlohmann::json sinks_json = nlohmann::json::object();
    nlohmann::json iceoryx2;
    to_json(iceoryx2, settings.sinks.iceoryx2);
    sinks_json["iceoryx2"] = std::move(iceoryx2);
    if (settings.sinks.file.has_value()) {
        nlohmann::json file;
        to_json(file, *settings.sinks.file);
        sinks_json["file"] = std::move(file);
    }
    nlohmann::json diagnostics = nlohmann::json::array();
    for (const core::SettingsDiagnostic& diag : settings.diagnostics) {
        nlohmann::json entry;
        to_json(entry, diag);
        diagnostics.push_back(std::move(entry));
    }
    object["loaded"] = settings.loaded;
    object["ring_capacity_set"] = settings.ring_capacity_set;
    object["max_threads_set"] = settings.max_threads_set;
    object["message_capacity_set"] = settings.message_capacity_set;
    object["max_file_size_set"] = settings.max_file_size_set;
    object["sinks"] = std::move(sinks_json);
    object["diagnostics"] = std::move(diagnostics);
    j = std::move(object);
}

core::Status load_logging_settings(const core::SettingsPath& path, Settings& out,
                                   bool apply_environment_flag) noexcept {
    return core::settings_io::load_settings_document(path, out, &merge_document, &apply_environment,
                                                     apply_environment_flag);
}

} // namespace nexigen::logging
