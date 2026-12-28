// nexigen::logging — cold-path implementation of the single-file settings
// loader (change add-logging-settings-loader; design D1–D5;
// suite-platform-orchestration adds nested sink sections;
// retire-legacy-sink-aliases rejects the retired flat aliases; ADR 0121 adds
// module-private immutable staging).
//
// Everything in this unit is initialization-time code: file I/O, JSON,
// std::string and diagnostics are explicitly allowed here and never reach a
// producer or writer hot path.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>

#include <nexigen/core/settings_io.hpp>
#include <nexigen/logging/settings.hpp>
#pragma GCC diagnostic pop

#include "generated/json_schema_validation.hpp"
#include "settings_staging.hpp"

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

using nexigen::core::settings_io::env_value;
using nexigen::core::settings_io::FileRead;
using nexigen::core::settings_io::parse_u64;
using nexigen::core::settings_io::read_text_file;
using Staging = detail::LoggingSettingsStaging;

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

void add_diagnostic(Staging& settings, core::SettingsSource source, std::string field,
                    std::string message) {
    nexigen::core::settings_io::add_diagnostic(settings.diagnostics, source, std::move(field),
                                               std::move(message));
}

void sanitize_log_level_field(const nlohmann::json& document, core::SettingsSource source,
                              const char* key, core::LogLevel fallback, const char* error_message,
                              Staging& settings, nlohmann::json& clean) {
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
                             const char* key, const char* error_message, Staging& settings,
                             nlohmann::json& clean, bool* set_flag = nullptr) {
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    std::uint64_t value = 0;
    if (unsigned_value(*it, value)) {
        clean[key] = value;
        if (set_flag != nullptr) {
            *set_flag = true;
        }
    } else {
        add_diagnostic(settings, source, key, error_message);
    }
}

void sanitize_positive_u32_field(const nlohmann::json& document, core::SettingsSource source,
                                 const char* key, bool& set_flag, const char* error_message,
                                 Staging& settings, nlohmann::json& clean) {
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    std::uint64_t value = 0;
    if (unsigned_value(*it, value) && value > 0ULL && value <= 0xFFFFFFFFULL) {
        clean[key] = static_cast<std::uint32_t>(value);
        set_flag = true;
    } else {
        add_diagnostic(settings, source, key, error_message);
    }
}

void sanitize_spam_protection_unsigned_field(const nlohmann::json& parent,
                                             core::SettingsSource source, const char* key,
                                             std::uint64_t max_value, nlohmann::json& spam,
                                             Staging& settings) {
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
                                         const char* key, nlohmann::json& spam, Staging& settings) {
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
                                          nlohmann::json& spam, Staging& settings) {
    const char* key = "bypass_min_level";
    const auto entry = parent.find(key);
    if (entry == parent.end()) {
        return;
    }
    const auto* const text = string_ptr(*entry);
    core::LogLevel level = settings.bypass_min_level();
    if (text != nullptr && from_string(std::string_view(*text), level)) {
        spam[key] = *text;
    } else {
        add_diagnostic(settings, source, std::string("spam_protection.") + key,
                       "expected a known log level name");
    }
}

void sanitize_spam_protection_field(const nlohmann::json& document, core::SettingsSource source,
                                    Staging& settings, nlohmann::json& clean) {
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
    clean[key] = std::move(spam);
}

void sanitize_document(const nlohmann::json& document, core::SettingsSource source,
                       Staging& settings, nlohmann::json& clean) {
    clean = nlohmann::json::object();
    sanitize_log_level_field(document, source, "initial_log_level", settings.initial_log_level(),
                             "expected one of verbose/debug/info/warning/error/fatal/off", settings,
                             clean);
    bool ring_set = settings.ring_capacity_set();
    sanitize_positive_u32_field(document, source, "spsc_ring_buffer_capacity", ring_set,
                                "expected a positive 32-bit integer", settings, clean);
    settings.set_ring_capacity_set(ring_set);
    bool threads_set = settings.max_threads_set();
    sanitize_positive_u32_field(document, source, "max_producer_threads", threads_set,
                                "expected a positive 32-bit integer", settings, clean);
    settings.set_max_threads_set(threads_set);
    bool message_set = settings.message_capacity_set();
    sanitize_positive_u32_field(document, source, "message_capacity", message_set,
                                "expected a positive 32-bit integer", settings, clean);
    settings.set_message_capacity_set(message_set);
    sanitize_unsigned_field(document, source, "worker_poll_interval_us",
                            "expected a 32-bit unsigned integer", settings, clean);
    sanitize_spam_protection_field(document, source, settings, clean);
}

[[nodiscard]] FileSinkSettings& ensure_file_sink(Staging& settings) {
    if (!settings.file().has_value()) {
        settings.file().emplace();
    }
    return *settings.file();
}

void parse_iceoryx2_throttle(const nlohmann::json& parent, core::SettingsSource source,
                             Staging& settings) {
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
            settings.set_iceoryx2_throttle_enabled(field->get<bool>());
        } else {
            add_diagnostic(settings, source, "sinks.iceoryx2.throttle.enabled",
                           "expected a boolean");
        }
    }
    if (const auto field = it->find("max_records_per_window"); field != it->end()) {
        std::uint64_t value = 0;
        if (unsigned_value(*field, value)) {
            settings.set_iceoryx2_throttle_max_records_per_window(value);
        } else {
            add_diagnostic(settings, source, "sinks.iceoryx2.throttle.max_records_per_window",
                           "expected a non-negative integer");
        }
    }
    if (const auto field = it->find("window_ns"); field != it->end()) {
        std::uint64_t value = 0;
        if (unsigned_value(*field, value)) {
            settings.set_iceoryx2_throttle_window_ns(value);
        } else {
            add_diagnostic(settings, source, "sinks.iceoryx2.throttle.window_ns",
                           "expected a non-negative integer");
        }
    }
}

void parse_iceoryx2_sink(const nlohmann::json& document, core::SettingsSource source,
                         Staging& settings) {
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
            settings.iceoryx2().service_name = std::move(value);
        } else {
            add_diagnostic(settings, source, "sinks.iceoryx2.service_name",
                           "expected a string of at most 511 bytes without NUL");
        }
    }
    parse_iceoryx2_throttle(*it, source, settings);
}

void parse_file_sink(const nlohmann::json& file, core::SettingsSource source, Staging& settings) {
    if (!file.is_object()) {
        add_diagnostic(settings, source, "sinks.file", "expected a JSON object");
        return;
    }
    FileSinkSettings& target = ensure_file_sink(settings);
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
            settings.set_max_file_size_set(true);
        } else {
            add_diagnostic(settings, source, "sinks.file.max_file_size_bytes",
                           "expected a non-negative integer");
        }
    }
}

void reject_retired_flat_file_fields(const nlohmann::json& document, core::SettingsSource source,
                                     Staging& settings) {
    if (document.contains("log_root_directory")) {
        add_diagnostic(settings, source, "log_root_directory",
                       "retired alias for sinks.file.log_root_directory");
    }
    if (document.contains("max_file_size_bytes")) {
        add_diagnostic(settings, source, "max_file_size_bytes",
                       "retired alias for sinks.file.max_file_size_bytes");
    }
    if (const auto sink = document.find("sink"); sink != document.end()) {
        if (sink->is_object()) {
            add_diagnostic(settings, source, "sink", "retired alias for sinks.file");
        } else {
            add_diagnostic(settings, source, "sink",
                           "retired alias for sinks.file; expected a JSON object");
        }
    }
}

void merge_sinks(const nlohmann::json& document, core::SettingsSource source, Staging& settings) {
    const auto sinks = document.find("sinks");
    if (sinks != document.end()) {
        if (!sinks->is_object()) {
            add_diagnostic(settings, source, "sinks", "expected a JSON object");
        } else {
            parse_iceoryx2_sink(*sinks, source, settings);
            if (const auto file = sinks->find("file"); file != sinks->end()) {
                parse_file_sink(*file, source, settings);
            }
        }
    }
    reject_retired_flat_file_fields(document, source, settings);
}

[[nodiscard]] bool parse_u32(std::string_view text, std::uint32_t& out) noexcept {
    std::uint64_t wide = 0;
    if (!parse_u64(text, wide) || wide > 0xFFFFFFFFULL) {
        return false;
    }
    out = static_cast<std::uint32_t>(wide);
    return true;
}

void apply_log_level_env(std::string_view value, Staging& settings) noexcept {
    if (value.empty()) {
        return;
    }
    core::LogLevel level = settings.initial_log_level();
    if (from_string(value, level)) {
        settings.set_initial_log_level(level);
    } else {
        add_diagnostic(settings, core::SettingsSource::Environment, "initial_log_level",
                       "expected one of verbose/debug/info/warning/error/fatal/off");
    }
}

void apply_log_dir_env(std::string_view value, Staging& settings) noexcept {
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

void apply_u64_env(std::string_view value, const char* field, FileSinkSettings& target,
                   Staging& settings) noexcept {
    if (value.empty()) {
        return;
    }
    std::uint64_t parsed = 0;
    if (parse_u64(value, parsed)) {
        target.max_file_size_bytes = parsed;
        settings.set_max_file_size_set(true);
    } else {
        add_diagnostic(settings, core::SettingsSource::Environment, field,
                       "expected a non-negative integer");
    }
}

void merge_document(const nlohmann::json& document, core::SettingsSource source,
                    Staging& settings) {
    if (!document.is_object()) {
        add_diagnostic(settings, source, "", "document is not a JSON object");
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok =
        generated_json_schema::validate_logging_config_partial(document, failure);
    nlohmann::json clean;
    sanitize_document(document, source, settings, clean);
    if (auto parsed = LoggerOptions::from_json(clean); parsed) {
        settings.set_options(std::move(*parsed));
    }
    merge_sinks(document, source, settings);
    if (!schema_ok) {
        const std::string field(failure.path);
        const std::string message = std::string("schema: ") + failure.keyword;
        bool duplicate = false;
        for (const core::SettingsDiagnostic& diag : settings.diagnostics) {
            if (diag.source == source && diag.field == field) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            add_diagnostic(settings, source, field, message);
        }
    }
}

void apply_environment(Staging& settings) noexcept {
    apply_log_level_env(env_value("NEXIGEN_LOG_LEVEL"), settings);
    apply_log_dir_env(env_value("NEXIGEN_LOG_DIR"), settings);
    const std::string_view size_value = env_value("NEXIGEN_LOG_MAX_FILE_SIZE_BYTES");
    if (!size_value.empty()) {
        apply_u64_env(size_value, "max_file_size_bytes", ensure_file_sink(settings), settings);
    }
    const auto apply_positive = [&settings](std::string_view value, const char* field,
                                            std::uint32_t current, bool already_set, auto&& apply,
                                            auto&& used) {
        static_cast<void>(current);
        static_cast<void>(already_set);
        if (value.empty()) {
            return;
        }
        std::uint32_t parsed = 0;
        if (parse_u32(value, parsed) && parsed > 0U) {
            apply(settings, parsed);
        } else {
            static_cast<void>(used);
            add_diagnostic(settings, core::SettingsSource::Environment, field,
                           "expected a positive 32-bit integer");
        }
    };
    apply_positive(
        env_value("NEXIGEN_LOG_RING_CAPACITY"), "spsc_ring_buffer_capacity",
        settings.spsc_ring_buffer_capacity(), settings.ring_capacity_set(),
        [](Staging& s, std::uint32_t v) {
            s.set_spsc_ring_buffer_capacity(v);
            s.set_ring_capacity_set(true);
        },
        nullptr);
    apply_positive(
        env_value("NEXIGEN_LOG_MESSAGE_CAPACITY"), "message_capacity", settings.message_capacity(),
        settings.message_capacity_set(),
        [](Staging& s, std::uint32_t v) {
            s.set_message_capacity(v);
            s.set_message_capacity_set(true);
        },
        nullptr);
    apply_positive(
        env_value("NEXIGEN_LOG_MAX_PRODUCER_THREADS"), "max_producer_threads",
        settings.max_producer_threads(), settings.max_threads_set(),
        [](Staging& s, std::uint32_t v) {
            s.set_max_producer_threads(v);
            s.set_max_threads_set(true);
        },
        nullptr);
}

} // namespace

Sinks::Builder::Builder(const Sinks& seed) noexcept
    : iceoryx2_(seed.iceoryx2_), file_(seed.file_) {}

Sinks::Builder& Sinks::Builder::set_iceoryx2(Iceoryx2SinkSettings value) noexcept {
    iceoryx2_ = std::move(value);
    return *this;
}
Sinks::Builder& Sinks::Builder::set_file(std::optional<FileSinkSettings> value) noexcept {
    file_ = std::move(value);
    return *this;
}
core::Result<Sinks> Sinks::Builder::build(std::string_view* failure_field) const noexcept {
    static_cast<void>(failure_field);
    Sinks out;
    out.iceoryx2_ = iceoryx2_;
    out.file_ = file_;
    return out;
}

std::string Sinks::to_string() const {
    std::string out = "Sinks(iceoryx2=" + iceoryx2_.to_string() + ", file=";
    if (file_.has_value()) {
        out += file_->to_string();
    } else {
        out += "absent";
    }
    out += ")";
    return out;
}

Settings::Builder::Builder(const Settings& seed) noexcept
    : options_(seed.options_), sinks_(seed.sinks_), loaded_(seed.loaded_),
      ring_capacity_set_(seed.ring_capacity_set_), max_threads_set_(seed.max_threads_set_),
      message_capacity_set_(seed.message_capacity_set_),
      max_file_size_set_(seed.max_file_size_set_), diagnostics_(seed.diagnostics_) {}

Settings::Builder& Settings::Builder::set_options(LoggerOptions value) noexcept {
    options_ = std::move(value);
    return *this;
}
Settings::Builder& Settings::Builder::set_sinks(Sinks value) noexcept {
    sinks_ = std::move(value);
    return *this;
}
Settings::Builder& Settings::Builder::set_loaded(bool value) noexcept {
    loaded_ = value;
    return *this;
}
Settings::Builder& Settings::Builder::set_ring_capacity_set(bool value) noexcept {
    ring_capacity_set_ = value;
    return *this;
}
Settings::Builder& Settings::Builder::set_max_threads_set(bool value) noexcept {
    max_threads_set_ = value;
    return *this;
}
Settings::Builder& Settings::Builder::set_message_capacity_set(bool value) noexcept {
    message_capacity_set_ = value;
    return *this;
}
Settings::Builder& Settings::Builder::set_max_file_size_set(bool value) noexcept {
    max_file_size_set_ = value;
    return *this;
}
Settings::Builder&
Settings::Builder::set_diagnostics(std::vector<core::SettingsDiagnostic> value) noexcept {
    diagnostics_ = std::move(value);
    return *this;
}
core::Result<Settings> Settings::Builder::build(std::string_view* failure_field) const noexcept {
    static_cast<void>(failure_field);
    Settings out;
    out.options_ = options_;
    out.sinks_ = sinks_;
    out.loaded_ = loaded_;
    out.ring_capacity_set_ = ring_capacity_set_;
    out.max_threads_set_ = max_threads_set_;
    out.message_capacity_set_ = message_capacity_set_;
    out.max_file_size_set_ = max_file_size_set_;
    out.diagnostics_ = diagnostics_;
    return out;
}

std::string Settings::to_string() const {
    std::string out =
        "Settings(loaded=" + std::string(loaded_ ? "true" : "false") +
        ", ring_capacity_set=" + std::string(ring_capacity_set_ ? "true" : "false") +
        ", max_threads_set=" + std::string(max_threads_set_ ? "true" : "false") +
        ", message_capacity_set=" + std::string(message_capacity_set_ ? "true" : "false") +
        ", max_file_size_set=" + std::string(max_file_size_set_ ? "true" : "false") +
        ", options=" + options_.to_string() + ", sinks=" + sinks_.to_string() + ", diagnostics=[";
    for (std::size_t i = 0; i < diagnostics_.size(); ++i) {
        if (i != 0) {
            out += "; ";
        }
        out += diagnostics_[i].to_string();
    }
    out += "])";
    return out;
}

void to_json(nlohmann::json& j, const Settings& settings) {
    nlohmann::json object;
    to_json(object, settings.options());
    nlohmann::json sinks_json = nlohmann::json::object();
    nlohmann::json iceoryx2;
    to_json(iceoryx2, settings.sinks().iceoryx2());
    sinks_json["iceoryx2"] = std::move(iceoryx2);
    if (settings.sinks().file().has_value()) {
        nlohmann::json file;
        to_json(file, *settings.sinks().file());
        sinks_json["file"] = std::move(file);
    }
    nlohmann::json diagnostics = nlohmann::json::array();
    for (const core::SettingsDiagnostic& diag : settings.diagnostics()) {
        nlohmann::json entry;
        to_json(entry, diag);
        diagnostics.push_back(std::move(entry));
    }
    object["loaded"] = settings.loaded();
    object["ring_capacity_set"] = settings.ring_capacity_set();
    object["max_threads_set"] = settings.max_threads_set();
    object["message_capacity_set"] = settings.message_capacity_set();
    object["max_file_size_set"] = settings.max_file_size_set();
    object["sinks"] = std::move(sinks_json);
    object["diagnostics"] = std::move(diagnostics);
    j = std::move(object);
}

core::Status load_logging_settings(const core::SettingsPath& path, Settings& out,
                                   bool apply_environment_flag) noexcept {
    Staging staging;
    const core::Status status = core::settings_io::load_settings_document(
        path, staging, &merge_document, &apply_environment, apply_environment_flag);
    out = staging.commit();
    return status;
}

namespace detail {

core::Status check_capacity_runtime(const Settings& settings, std::size_t shard_capacity,
                                    std::size_t max_threads, std::size_t message_capacity,
                                    std::vector<core::SettingsDiagnostic>* diagnostics) noexcept {
    bool ok = true;
    if (settings.ring_capacity_set() &&
        settings.options().spsc_ring_buffer_capacity() > shard_capacity) {
        ok = false;
        if (diagnostics != nullptr) {
            diagnostics->push_back(core::SettingsDiagnostic{
                core::SettingsSource::Computed, "spsc_ring_buffer_capacity",
                "configured " + std::to_string(settings.options().spsc_ring_buffer_capacity()) +
                    " exceeds logger shard capacity " + std::to_string(shard_capacity)});
        }
    }
    if (settings.max_threads_set() && settings.options().max_producer_threads() > max_threads) {
        ok = false;
        if (diagnostics != nullptr) {
            diagnostics->push_back(core::SettingsDiagnostic{
                core::SettingsSource::Computed, "max_producer_threads",
                "configured " + std::to_string(settings.options().max_producer_threads()) +
                    " exceeds logger producer slots " + std::to_string(max_threads)});
        }
    }
    if (settings.message_capacity_set() &&
        settings.options().message_capacity() > message_capacity) {
        ok = false;
        if (diagnostics != nullptr) {
            diagnostics->push_back(core::SettingsDiagnostic{
                core::SettingsSource::Computed, "message_capacity",
                "configured " + std::to_string(settings.options().message_capacity()) +
                    " exceeds logger message capacity " + std::to_string(message_capacity)});
        }
    }
    if (!ok) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

} // namespace detail

} // namespace nexigen::logging
