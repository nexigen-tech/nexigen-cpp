// nexigen::logging — cold-path JSON serialization for LoggerOptions (change
// rework-logging-hot-path-engine, design D7; spec logging/logger-options).
//
// Strictly non-throwing under `JSON_NOEXCEPTION=1`: every access is guarded by
// `is_*` checks, and a wrong shape leaves the target untouched.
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

#include <nexigen/core/thread_management.hpp>
#include <nexigen/logging/logger_options.hpp>

namespace nexigen::logging {

void to_json(nlohmann::json& j, const LoggerOptions& opts) {
    j = nlohmann::json{
        {"log_root_directory", opts.log_root_directory},
        {"initial_log_level", std::string(to_string(opts.initial_log_level))},
        {"max_file_size_bytes", opts.max_file_size_bytes},
        {"spsc_ring_buffer_capacity", opts.spsc_ring_buffer_capacity},
        {"message_capacity", opts.message_capacity},
        {"max_producer_threads", opts.max_producer_threads},
        {"worker_poll_interval_us", opts.worker_poll_interval_us},
        {"spam_protection", opts.spam_protection},
    };
}

void from_json(const nlohmann::json& j, LoggerOptions& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    core::detail::read_string(j, "log_root_directory", out.log_root_directory);
    core::mandate::read_enum(j, "initial_log_level", out.initial_log_level);
    core::detail::read_unsigned(j, "max_file_size_bytes", out.max_file_size_bytes);
    core::detail::read_unsigned(j, "spsc_ring_buffer_capacity", out.spsc_ring_buffer_capacity);
    core::detail::read_unsigned(j, "message_capacity", out.message_capacity);
    core::detail::read_unsigned(j, "max_producer_threads", out.max_producer_threads);
    // Background placement is intentionally absent: it comes from the
    // application-level `background_cpus` pool, never from logging options.
    // Legacy `core_mask`, `flush_cpu_affinity`, and `worker_thread` keys are
    // ignored, as is an unknown key.
    core::detail::read_unsigned(j, "worker_poll_interval_us", out.worker_poll_interval_us);
    const auto it = j.find("spam_protection");
    if (it != j.end() && it->is_object()) {
        from_json(*it, out.spam_protection);
    }
}

std::string LoggerOptions::to_string() const {
    return "LoggerOptions(log_root_directory=" + log_root_directory +
           ", initial_log_level=" + std::string(nexigen::core::to_string(initial_log_level)) +
           ", max_file_size_bytes=" + std::to_string(max_file_size_bytes) +
           ", spsc_ring_buffer_capacity=" + std::to_string(spsc_ring_buffer_capacity) +
           ", message_capacity=" + std::to_string(message_capacity) +
           ", max_producer_threads=" + std::to_string(max_producer_threads) +
           ", worker_poll_interval_us=" + std::to_string(worker_poll_interval_us) +
           ", spam_protection=" + spam_protection.to_string() + ")";
}

} // namespace nexigen::logging
