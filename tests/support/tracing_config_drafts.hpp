#pragma once
#include <chrono>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <nlohmann/json.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/tracing/iceoryx2_trace_sink_config.hpp>
#include <nexigen/tracing/trace_daemon_config.hpp>
#include <nexigen/tracing/tracer_provider_config.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

namespace nexigen::tracing {
struct TraceProviderDraft;
struct TraceDaemonDraft;
struct TraceSinkDraft;
} // namespace nexigen::tracing

namespace nexigen::test_support {
inline void copy_trace_provider(const tracing::ValidatedTracerProviderConfig&,
                                tracing::TraceProviderDraft&) noexcept;
inline void copy_trace_daemon(const tracing::ValidatedTraceDaemonConfig&,
                              tracing::TraceDaemonDraft&) noexcept;
inline void copy_trace_sink(const tracing::ValidatedIceoryx2TraceSinkConfig&,
                            tracing::TraceSinkDraft&) noexcept;
} // namespace nexigen::test_support
namespace nexigen::tracing {
struct TraceProviderDraft {
    nexigen::runtime::CpuSet background_cpus{};
    std::uint32_t max_tracers{16};
    std::uint64_t max_spans_per_window{0};
    std::uint64_t window_ns{0};
    std::uint32_t worker_poll_interval_us{nexigen::runtime::WorkerTuning::default_poll_interval_us};
    [[nodiscard]] core::Result<ValidatedTracerProviderConfig>
    build(std::string_view* f = nullptr) const noexcept {
        ValidatedTracerProviderConfig::Builder b;
        b.set_background_cpus(background_cpus)
            .set_max_tracers(max_tracers)
            .set_max_spans_per_window(max_spans_per_window)
            .set_window_ns(window_ns)
            .set_worker_poll_interval_us(worker_poll_interval_us);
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
    operator ValidatedTracerProviderConfig() const {
        auto v = build();
        return *v;
    }
};
inline std::string to_string(const TraceProviderDraft& c) {
    return c.to_string();
}
inline void to_json(nlohmann::json& j, const TraceProviderDraft& c) {
    auto v = c.build();
    if (v)
        nexigen::tracing::to_json(j, *v);
    else
        j = nlohmann::json::object();
}
inline void from_json(const nlohmann::json& j, TraceProviderDraft& o) noexcept {
    if (!j.is_object()) {
        return;
    }
    nlohmann::json merged = nlohmann::json::object();
    to_json(merged, o);
    for (auto it = j.begin(); it != j.end(); ++it) {
        merged[it.key()] = *it;
    }
    auto v = ValidatedTracerProviderConfig::from_json(merged);
    if (!v) {
        return;
    }
    test_support::copy_trace_provider(*v, o);
}
inline core::Result<ValidatedTracerProviderConfig>
make_validated_tracer_provider_config(const TraceProviderDraft& c,
                                      std::string_view* f = nullptr) noexcept {
    return c.build(f);
}

struct TraceDaemonDraft {
    std::string service_name{com::run_scoped_service("Tracing", "Nexigen/Tracing/nexigen")};
    std::string recovery_service_name{"Nexigen/SM/Recovery"};
    std::string recovery_event_name{"Nexigen/SM/RecoveryEvent"};
    std::uint64_t subscriber_max_buffer_depth{4096};
    std::uint32_t drain_interval_ms{20};
    std::uint64_t ring_capacity_records{65536};
    std::string dump_directory{"/var/log/nexigen/traces"};
    std::uint32_t max_dump_files{8};
    bool trigger_on_recovery{true};
    std::string app_name{"TRCD"};
    std::string time_base_segment_name{"/nexigen-timebase"};
    nexigen::runtime::ThreadSpec bg_cpu_affinity{};
    [[nodiscard]] core::Result<ValidatedTraceDaemonConfig>
    build(std::string_view* f = nullptr) const noexcept {
        ValidatedTraceDaemonConfig::Builder b;
        b.set_service_name(service_name)
            .set_recovery_service_name(recovery_service_name)
            .set_recovery_event_name(recovery_event_name)
            .set_subscriber_max_buffer_depth(subscriber_max_buffer_depth)
            .set_drain_interval_ms(drain_interval_ms)
            .set_ring_capacity_records(ring_capacity_records)
            .set_dump_directory(dump_directory)
            .set_max_dump_files(max_dump_files)
            .set_trigger_on_recovery(trigger_on_recovery)
            .set_app_name(app_name)
            .set_time_base_segment_name(time_base_segment_name)
            .set_bg_cpu_affinity(bg_cpu_affinity);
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
    operator ValidatedTraceDaemonConfig() const {
        auto v = build();
        return *v;
    }
};
inline std::string to_string(const TraceDaemonDraft& c) {
    return c.to_string();
}
inline void to_json(nlohmann::json& j, const TraceDaemonDraft& c) {
    auto v = c.build();
    if (v)
        nexigen::tracing::to_json(j, *v);
    else
        j = nlohmann::json::object();
}
inline void from_json(const nlohmann::json& j, TraceDaemonDraft& o) noexcept {
    if (!j.is_object()) {
        return;
    }
    nlohmann::json merged = nlohmann::json::object();
    to_json(merged, o);
    for (auto it = j.begin(); it != j.end(); ++it) {
        merged[it.key()] = *it;
    }
    auto v = ValidatedTraceDaemonConfig::from_json(merged);
    if (!v) {
        return;
    }
    test_support::copy_trace_daemon(*v, o);
}
inline core::Result<ValidatedTraceDaemonConfig>
make_validated_trace_daemon_config(const TraceDaemonDraft& c,
                                   std::string_view* f = nullptr) noexcept {
    return c.build(f);
}

struct TraceSinkDraft {
    std::string service_name{com::run_scoped_service("Tracing", "Nexigen/Tracing/nexigen")};
    core::AppId app_id{core::AppId::from_literal("TRCE")};
    std::uint64_t subscriber_max_buffer_depth{1024};
    [[nodiscard]] core::Result<ValidatedIceoryx2TraceSinkConfig>
    build(std::string_view* f = nullptr) const noexcept {
        ValidatedIceoryx2TraceSinkConfig::Builder b;
        b.set_service_name(service_name)
            .set_app_id(app_id)
            .set_subscriber_max_buffer_depth(subscriber_max_buffer_depth);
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
    operator ValidatedIceoryx2TraceSinkConfig() const {
        auto v = build();
        return *v;
    }
};
inline std::string to_string(const TraceSinkDraft& c) {
    return c.to_string();
}
inline void to_json(nlohmann::json& j, const TraceSinkDraft& c) {
    auto v = c.build();
    if (v)
        nexigen::tracing::to_json(j, *v);
    else
        j = nlohmann::json::object();
}
inline void from_json(const nlohmann::json& j, TraceSinkDraft& o) noexcept {
    if (!j.is_object()) {
        return;
    }
    nlohmann::json merged = nlohmann::json::object();
    to_json(merged, o);
    for (auto it = j.begin(); it != j.end(); ++it) {
        merged[it.key()] = *it;
    }
    auto v = ValidatedIceoryx2TraceSinkConfig::from_json(merged);
    if (!v) {
        return;
    }
    test_support::copy_trace_sink(*v, o);
}
inline core::Result<ValidatedIceoryx2TraceSinkConfig>
make_validated_iceoryx2_trace_sink_config(const TraceSinkDraft& c,
                                          std::string_view* f = nullptr) noexcept {
    return c.build(f);
}
} // namespace nexigen::tracing
namespace nexigen::test_support {
inline void copy_trace_provider(const tracing::ValidatedTracerProviderConfig& v,
                                tracing::TraceProviderDraft& d) noexcept {
    d.background_cpus = v.background_cpus();
    d.max_tracers = v.max_tracers();
    d.max_spans_per_window = v.max_spans_per_window();
    d.window_ns = v.window_ns();
    d.worker_poll_interval_us = v.worker_poll_interval_us();
}
inline void copy_trace_daemon(const tracing::ValidatedTraceDaemonConfig& v,
                              tracing::TraceDaemonDraft& d) noexcept {
    d.service_name = v.service_name();
    d.recovery_service_name = v.recovery_service_name();
    d.recovery_event_name = v.recovery_event_name();
    d.subscriber_max_buffer_depth = v.subscriber_max_buffer_depth();
    d.drain_interval_ms = v.drain_interval_ms();
    d.ring_capacity_records = v.ring_capacity_records();
    d.dump_directory = v.dump_directory();
    d.max_dump_files = v.max_dump_files();
    d.trigger_on_recovery = v.trigger_on_recovery();
    d.app_name = v.app_name();
    d.time_base_segment_name = v.time_base_segment_name();
    d.bg_cpu_affinity = v.bg_cpu_affinity();
}
inline void copy_trace_sink(const tracing::ValidatedIceoryx2TraceSinkConfig& v,
                            tracing::TraceSinkDraft& d) noexcept {
    d.service_name = v.service_name();
    d.app_id = v.app_id();
    d.subscriber_max_buffer_depth = v.subscriber_max_buffer_depth();
}
} // namespace nexigen::test_support
