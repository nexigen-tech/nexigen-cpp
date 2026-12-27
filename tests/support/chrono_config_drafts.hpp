#pragma once
#include <chrono>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/chrono/provider_config.hpp>
#include <nexigen/chrono/settings.hpp>
#include <nexigen/chrono/time_base_daemon_config.hpp>

namespace nexigen::chrono {
struct ChronoProviderDraft;
struct ChronoDaemonDraft;
} // namespace nexigen::chrono

namespace nexigen::test_support {
inline void copy_chrono_provider(const chrono::ValidatedProviderConfig&,
                                 chrono::ChronoProviderDraft&) noexcept;
inline void copy_chrono_daemon(const chrono::ValidatedTimeBaseDaemonConfig&,
                               chrono::ChronoDaemonDraft&) noexcept;
} // namespace nexigen::test_support
namespace nexigen::chrono {
struct ChronoProviderDraft {
    std::chrono::nanoseconds collect_interval{0};
    nexigen::runtime::ThreadSpec worker_thread{};
    ProviderKind kind{ProviderKind::daemon};
    [[nodiscard]] core::Result<ValidatedProviderConfig>
    build(std::string_view* f = nullptr) const noexcept {
        ValidatedProviderConfig::Builder b;
        b.set_collect_interval(collect_interval).set_worker_thread(worker_thread).set_kind(kind);
        return b.build(f);
    }
    [[nodiscard]] core::Status validate(std::string_view* f = nullptr) const noexcept {
        auto r = build(f);
        return r ? core::Status{} : core::Status{std::unexpected(r.error())};
    }
    [[nodiscard]] std::string to_string() const {
        auto v = build();
        return v ? v->to_string() : std::string{"invalid"};
    }
    operator ValidatedProviderConfig() const {
        auto v = build();
        return *v;
    }
};
inline std::string to_string(const ChronoProviderDraft& c) {
    return c.to_string();
}
inline void to_json(nlohmann::json& j, const ChronoProviderDraft& c) {
    auto v = c.build();
    if (v)
        nexigen::chrono::to_json(j, *v);
    else
        j = nlohmann::json::object();
}
inline void from_json(const nlohmann::json& j, ChronoProviderDraft& o) noexcept {
    if (!j.is_object()) {
        return;
    }
    nlohmann::json merged = nlohmann::json::object();
    to_json(merged, o);
    for (auto it = j.begin(); it != j.end(); ++it) {
        merged[it.key()] = *it;
    }
    if (j.contains("core_mask") && !j.contains("worker_thread")) {
        merged.erase("worker_thread");
    }
    auto v = ValidatedProviderConfig::from_json(merged);
    if (!v) {
        return;
    }
    test_support::copy_chrono_provider(*v, o);
}
inline core::Result<ValidatedProviderConfig>
make_validated_provider_config(const ChronoProviderDraft& c,
                               std::string_view* f = nullptr) noexcept {
    return c.build(f);
}
inline core::Status apply_to(const Settings& s, ChronoProviderDraft& o) noexcept {
    auto v = make_validated_provider_config(s);
    if (!v) return std::unexpected(v.error());
    test_support::copy_chrono_provider(*v, o);
    return {};
}

struct ChronoDaemonDraft {
    std::string segment_name{"/nexigen-timebase"};
    std::chrono::nanoseconds publish_interval{std::chrono::milliseconds{100}};
    std::uint64_t max_residual_ns{50000};
    bool publish_tsc{true};
    SyncMode sync_mode{SyncMode::Standalone};
    TimeSyncPolicy time_sync{};
    std::chrono::nanoseconds holdover_window{std::chrono::seconds{10}};
    std::string record_session_path{};
    std::string history_path{"chrono.jsonl"};
    std::string telemetry_spool_path{};
    std::uint64_t telemetry_spool_max_bytes{16ULL * 1024ULL * 1024ULL};
    std::vector<HardwareDomainConfig> domains{};
    nexigen::runtime::ThreadSpec main_thread{};
    nexigen::runtime::ThreadSpec bg_thread{};
    bool lock_memory{true};
    [[nodiscard]] core::Result<ValidatedTimeBaseDaemonConfig>
    build(std::string_view* f = nullptr) const noexcept {
        ValidatedTimeBaseDaemonConfig::Builder b;
        b.set_segment_name(segment_name)
            .set_publish_interval(publish_interval)
            .set_max_residual_ns(max_residual_ns)
            .set_publish_tsc(publish_tsc)
            .set_sync_mode(sync_mode)
            .set_time_sync(time_sync)
            .set_holdover_window(holdover_window)
            .set_record_session_path(record_session_path)
            .set_history_path(history_path)
            .set_telemetry_spool_path(telemetry_spool_path)
            .set_telemetry_spool_max_bytes(telemetry_spool_max_bytes)
            .set_domains(domains)
            .set_main_thread(main_thread)
            .set_bg_thread(bg_thread)
            .set_lock_memory(lock_memory);
        return b.build(f);
    }
    [[nodiscard]] core::Status validate(std::string_view* f = nullptr) const noexcept {
        auto r = build(f);
        return r ? core::Status{} : core::Status{std::unexpected(r.error())};
    }
    [[nodiscard]] std::string to_string() const {
        auto v = build();
        return v ? v->to_string() : std::string{"invalid"};
    }
    operator ValidatedTimeBaseDaemonConfig() const {
        auto v = build();
        return *v;
    }
};
inline std::string to_string(const ChronoDaemonDraft& c) {
    return c.to_string();
}
inline void to_json(nlohmann::json& j, const ChronoDaemonDraft& c) {
    auto v = c.build();
    if (v)
        nexigen::chrono::to_json(j, *v);
    else
        j = nlohmann::json::object();
}
inline void from_json(const nlohmann::json& j, ChronoDaemonDraft& o) noexcept {
    if (!j.is_object()) {
        return;
    }
    nlohmann::json merged = nlohmann::json::object();
    to_json(merged, o);
    for (auto it = j.begin(); it != j.end(); ++it) {
        merged[it.key()] = *it;
    }
    auto v = ValidatedTimeBaseDaemonConfig::from_json(merged);
    if (!v) {
        return;
    }
    test_support::copy_chrono_daemon(*v, o);
}
inline core::Result<ValidatedTimeBaseDaemonConfig>
make_validated_time_base_daemon_config(const ChronoDaemonDraft& c,
                                       std::string_view* f = nullptr) noexcept {
    return c.build(f);
}
inline core::Status load_time_base_daemon_config(std::string_view path,
                                                 ChronoDaemonDraft& o) noexcept {
    auto v = nexigen::chrono::load_validated_time_base_daemon_config(path);
    if (!v) return std::unexpected(v.error());
    test_support::copy_chrono_daemon(*v, o);
    return {};
}
} // namespace nexigen::chrono
namespace nexigen::test_support {
inline void copy_chrono_provider(const chrono::ValidatedProviderConfig& v,
                                 chrono::ChronoProviderDraft& d) noexcept {
    d.collect_interval = v.collect_interval();
    d.worker_thread = v.worker_thread();
    d.kind = v.kind();
}
inline void copy_chrono_daemon(const chrono::ValidatedTimeBaseDaemonConfig& v,
                               chrono::ChronoDaemonDraft& d) noexcept {
    d.segment_name = v.segment_name();
    d.publish_interval = v.publish_interval();
    d.max_residual_ns = v.max_residual_ns();
    d.publish_tsc = v.publish_tsc();
    d.sync_mode = v.sync_mode();
    d.time_sync = v.time_sync();
    d.holdover_window = v.holdover_window();
    d.record_session_path = v.record_session_path();
    d.history_path = v.history_path();
    d.telemetry_spool_path = v.telemetry_spool_path();
    d.telemetry_spool_max_bytes = v.telemetry_spool_max_bytes();
    d.domains = v.domains();
    d.main_thread = v.main_thread();
    d.bg_thread = v.bg_thread();
    d.lock_memory = v.lock_memory();
}
} // namespace nexigen::test_support
