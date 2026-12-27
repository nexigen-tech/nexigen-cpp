#pragma once
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <nlohmann/json.hpp>
#include <nexigen/com/telemetry_spool_config.hpp>
#include <nexigen/core/result.hpp>

namespace nexigen::com {
struct SpoolDraft;
}

namespace nexigen::test_support {
inline void copy_spool(const com::ValidatedTelemetrySpoolConfig&, com::SpoolDraft&) noexcept;
}
namespace nexigen::com {
struct SpoolDraft {
    std::string path{};
    std::uint64_t max_bytes{kDefaultTelemetrySpoolMaxBytes};
    nexigen::runtime::ThreadSpec worker_thread{};
    [[nodiscard]] core::Result<ValidatedTelemetrySpoolConfig>
    build(std::string_view* f = nullptr) const noexcept {
        ValidatedTelemetrySpoolConfig::Builder b;
        b.set_path(path).set_max_bytes(max_bytes).set_worker_thread(worker_thread);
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
    operator ValidatedTelemetrySpoolConfig() const {
        auto v = build();
        return *v;
    }
};
inline std::string to_string(const SpoolDraft& c) {
    return c.to_string();
}
inline void to_json(nlohmann::json& j, const SpoolDraft& c) {
    auto v = c.build();
    if (v)
        nexigen::com::to_json(j, *v);
    else
        j = nlohmann::json::object();
}
inline void from_json(const nlohmann::json& j, SpoolDraft& o) noexcept {
    if (!j.is_object()) {
        return;
    }
    nlohmann::json merged = nlohmann::json::object();
    to_json(merged, o);
    for (auto it = j.begin(); it != j.end(); ++it) {
        merged[it.key()] = *it;
    }
    auto v = ValidatedTelemetrySpoolConfig::from_json(merged);
    if (!v) {
        return;
    }
    test_support::copy_spool(*v, o);
}
inline core::Result<ValidatedTelemetrySpoolConfig>
make_validated_telemetry_spool_config(const SpoolDraft& c, std::string_view* f = nullptr) noexcept {
    return c.build(f);
}
} // namespace nexigen::com
namespace nexigen::test_support {
inline void copy_spool(const com::ValidatedTelemetrySpoolConfig& v, com::SpoolDraft& d) noexcept {
    d.path = std::string(v.path());
    d.max_bytes = v.max_bytes();
    d.worker_thread = v.worker_thread();
}
} // namespace nexigen::test_support
