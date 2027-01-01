// nexigen::tools::probe::protocol — cold-path diagnostics and JSON.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/json_field.hpp>

#include "nexigen/tools/probe/protocol/probe_codec.hpp"

#include "nexigen/tools/probe/protocol/probe_health_status.hpp"
#include "nexigen/tools/probe/protocol/probe_series_labels.hpp"
#include "nexigen/tools/probe/protocol/probe_gap_marker.hpp"
#include "nexigen/tools/probe/protocol/probe_series_envelope.hpp"
#include "nexigen/tools/probe/protocol/probe_batch.hpp"
#include "nexigen/tools/probe/protocol/probe_metric_catalog_entry.hpp"
#include "nexigen/tools/probe/protocol/probe_metric_catalog.hpp"
#include "nexigen/tools/probe/protocol/probe_client_status.hpp"
#include "nexigen/tools/probe/protocol/probe_client_list.hpp"
#include "nexigen/tools/probe/protocol/probe_metric_value.hpp"
#include "nexigen/tools/probe/protocol/probe_value_snapshot.hpp"
#include "nexigen/tools/probe/protocol/probe_source_kind.hpp"
#include "nexigen/tools/probe/protocol/probe_source_state.hpp"
#include "nexigen/tools/probe/protocol/probe_lifecycle_state.hpp"
#include "nexigen/tools/probe/protocol/probe_degradation_reason.hpp"
#include "nexigen/tools/probe/protocol/probe_gap_reason.hpp"
#include "probe_types_util.hpp"

namespace nexigen::tools::probe::protocol {

using namespace detail;

std::string ProbeHealthStatus::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeHealthStatus& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeHealthStatus& v) {
    j = nlohmann::json::object();
    j["lifecycle"] = std::string(to_string(v.lifecycle));
    j["privileges_dropped"] = v.privileges_dropped;
    {
        nlohmann::json item;
        to_json(item, v.placement);
        j["placement"] = std::move(item);
    }
    {
        nlohmann::json item;
        to_json(item, v.resources);
        j["resources"] = std::move(item);
    }
    {
        nlohmann::json arr = nlohmann::json::array();
        for (std::size_t i = 0; i < 5; ++i) {
            nlohmann::json item;
            to_json(item, v.sources[i]);
            arr.push_back(std::move(item));
        }
        j["sources"] = std::move(arr);
    }
    j["connected_clients"] = v.connected_clients;
    j["client_batches_enqueued"] = v.client_batches_enqueued;
    j["client_batches_sent"] = v.client_batches_sent;
    j["client_batches_dropped"] = v.client_batches_dropped;
    j["client_bytes_sent"] = v.client_bytes_sent;
    j["client_bytes_dropped"] = v.client_bytes_dropped;
}
namespace {
bool parse_ProbeHealthStatus_part0(const json& j, ProbeHealthStatus& tmp) noexcept {
    if (!json_enum(j, "lifecycle", tmp.lifecycle)) return false;
    if (!json_u8(j, "privileges_dropped", tmp.privileges_dropped)) return false;
    if (const auto it = j.find("placement"); it != j.end()) {
        if (!parse_ProbePlacementStatus(*it, tmp.placement)) return false;
    }
    if (const auto it = j.find("resources"); it != j.end()) {
        if (!parse_ProbeResourceLimitsStatus(*it, tmp.resources)) return false;
    }
    if (!json_struct_array(j, "sources", tmp.sources, [](const json& item, ProbeSourceHealth& out) {
            return parse_ProbeSourceHealth(item, out);
        }))
        return false;
    if (!json_u32(j, "connected_clients", tmp.connected_clients)) return false;
    if (!json_u64(j, "client_batches_enqueued", tmp.client_batches_enqueued)) return false;
    if (!json_u64(j, "client_batches_sent", tmp.client_batches_sent)) return false;
    return true;
}
} // namespace
namespace {
bool parse_ProbeHealthStatus_part1(const json& j, ProbeHealthStatus& tmp) noexcept {
    if (!json_u64(j, "client_batches_dropped", tmp.client_batches_dropped)) return false;
    if (!json_u64(j, "client_bytes_sent", tmp.client_bytes_sent)) return false;
    if (!json_u64(j, "client_bytes_dropped", tmp.client_bytes_dropped)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeHealthStatus& v) noexcept {
    if (!j.is_object()) return;
    ProbeHealthStatus tmp = v;
    if (!parse_ProbeHealthStatus_part0(j, tmp)) return;
    if (!parse_ProbeHealthStatus_part1(j, tmp)) return;
    v = tmp;
}

std::string ProbeSeriesLabels::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeSeriesLabels& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeSeriesLabels& v) {
    j = nlohmann::json::object();
    j["source"] = std::string(to_string(v.source));
    j["entity"] = std::string(v.entity);
    j["cgroup"] = std::string(v.cgroup);
    j["device"] = std::string(v.device);
    j["metric"] = std::string(v.metric);
    j["unit"] = std::string(v.unit);
}
namespace {
bool parse_ProbeSeriesLabels_part0(const json& j, ProbeSeriesLabels& tmp) noexcept {
    if (!json_enum(j, "source", tmp.source)) return false;
    if (!json_fixed(j, "entity", tmp.entity)) return false;
    if (!json_fixed(j, "cgroup", tmp.cgroup)) return false;
    if (!json_fixed(j, "device", tmp.device)) return false;
    if (!json_fixed(j, "metric", tmp.metric)) return false;
    if (!json_fixed(j, "unit", tmp.unit)) return false;
    return true;
}
} // namespace
namespace {
bool parse_ProbeSeriesLabels(const json& j, ProbeSeriesLabels& v) noexcept {
    if (!j.is_object()) return false;
    ProbeSeriesLabels tmp = v;
    if (!parse_ProbeSeriesLabels_part0(j, tmp)) return false;
    v = tmp;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeSeriesLabels& v) noexcept {
    (void)parse_ProbeSeriesLabels(j, v);
}

std::string ProbeGapMarker::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeGapMarker& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeGapMarker& v) {
    j = nlohmann::json::object();
    j["start_mono_ns"] = v.start_mono_ns;
    j["end_mono_ns"] = v.end_mono_ns;
    j["lost_count"] = v.lost_count;
    j["reason"] = std::string(to_string(v.reason));
}
namespace {
bool parse_ProbeGapMarker_part0(const json& j, ProbeGapMarker& tmp) noexcept {
    if (!json_i64(j, "start_mono_ns", tmp.start_mono_ns)) return false;
    if (!json_i64(j, "end_mono_ns", tmp.end_mono_ns)) return false;
    if (!json_u64(j, "lost_count", tmp.lost_count)) return false;
    if (!json_enum(j, "reason", tmp.reason)) return false;
    return true;
}
} // namespace
namespace {
bool parse_ProbeGapMarker(const json& j, ProbeGapMarker& v) noexcept {
    if (!j.is_object()) return false;
    ProbeGapMarker tmp = v;
    if (!parse_ProbeGapMarker_part0(j, tmp)) return false;
    v = tmp;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeGapMarker& v) noexcept {
    (void)parse_ProbeGapMarker(j, v);
}

std::string ProbeSeriesEnvelope::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeSeriesEnvelope& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeSeriesEnvelope& v) {
    j = nlohmann::json::object();
    j["schema_version"] = v.schema_version;
    j["point_count"] = v.point_count;
    j["gap_count"] = v.gap_count;
    {
        nlohmann::json item;
        to_json(item, v.labels);
        j["labels"] = std::move(item);
    }
    write_json_array_nums(j["t_mono_ns"], v.t_mono_ns, std::min<std::size_t>(v.point_count, 64));
    write_json_array_nums(j["t_utc_ns"], v.t_utc_ns, std::min<std::size_t>(v.point_count, 64));
    j["utc_valid_bits"] = v.utc_valid_bits;
    write_json_array_nums(j["values"], v.values, std::min<std::size_t>(v.point_count, 64));
    {
        nlohmann::json arr = nlohmann::json::array();
        for (std::size_t i = 0; i < std::min<std::size_t>(v.gap_count, 8); ++i) {
            nlohmann::json item;
            to_json(item, v.gaps[i]);
            arr.push_back(std::move(item));
        }
        j["gaps"] = std::move(arr);
    }
}
namespace {
bool parse_ProbeSeriesEnvelope_part0(const json& j, ProbeSeriesEnvelope& tmp) noexcept {
    if (!json_u32(j, "schema_version", tmp.schema_version)) return false;
    if (!json_u16(j, "point_count", tmp.point_count)) return false;
    if (!json_u16(j, "gap_count", tmp.gap_count)) return false;
    if (const auto it = j.find("labels"); it != j.end()) {
        if (!parse_ProbeSeriesLabels(*it, tmp.labels)) return false;
    }
    if (!json_array_nums(j, "t_mono_ns", tmp.t_mono_ns)) return false;
    if (!json_array_nums(j, "t_utc_ns", tmp.t_utc_ns)) return false;
    if (!json_u64(j, "utc_valid_bits", tmp.utc_valid_bits)) return false;
    if (!json_array_nums(j, "values", tmp.values)) return false;
    return true;
}
} // namespace
namespace {
bool parse_ProbeSeriesEnvelope_part1(const json& j, ProbeSeriesEnvelope& tmp) noexcept {
    if (!json_struct_array(j, "gaps", tmp.gaps, [](const json& item, ProbeGapMarker& out) {
            return parse_ProbeGapMarker(item, out);
        }))
        return false;
    return true;
}
} // namespace
namespace {
bool parse_ProbeSeriesEnvelope(const json& j, ProbeSeriesEnvelope& v) noexcept {
    if (!j.is_object()) return false;
    ProbeSeriesEnvelope tmp = v;
    if (!parse_ProbeSeriesEnvelope_part0(j, tmp)) return false;
    if (!parse_ProbeSeriesEnvelope_part1(j, tmp)) return false;
    if (tmp.point_count > 64U) return false;
    if (tmp.gap_count > 8U) return false;
    v = tmp;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeSeriesEnvelope& v) noexcept {
    (void)parse_ProbeSeriesEnvelope(j, v);
}

std::string ProbeBatch::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeBatch& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeBatch& v) {
    j = nlohmann::json::object();
    j["schema_version"] = v.schema_version;
    j["series_count"] = v.series_count;
    j["flags"] = v.flags;
    j["batch_seq"] = v.batch_seq;
    {
        nlohmann::json arr = nlohmann::json::array();
        for (std::size_t i = 0; i < std::min<std::size_t>(v.series_count, 8); ++i) {
            nlohmann::json item;
            to_json(item, v.series[i]);
            arr.push_back(std::move(item));
        }
        j["series"] = std::move(arr);
    }
}
namespace {
bool parse_ProbeBatch_part0(const json& j, ProbeBatch& tmp) noexcept {
    if (!json_u32(j, "schema_version", tmp.schema_version)) return false;
    if (!json_u16(j, "series_count", tmp.series_count)) return false;
    if (!json_u16(j, "flags", tmp.flags)) return false;
    if (!json_u64(j, "batch_seq", tmp.batch_seq)) return false;
    if (!json_struct_array(j, "series", tmp.series, [](const json& item, ProbeSeriesEnvelope& out) {
            return parse_ProbeSeriesEnvelope(item, out);
        }))
        return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeBatch& v) noexcept {
    if (!j.is_object()) return;
    ProbeBatch tmp = v;
    if (!parse_ProbeBatch_part0(j, tmp)) return;
    if (tmp.series_count > 8U) return;
    v = tmp;
}

std::string ProbeMetricCatalogEntry::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeMetricCatalogEntry& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeMetricCatalogEntry& v) {
    j = nlohmann::json::object();
    j["source"] = std::string(to_string(v.source));
    j["flags"] = v.flags;
    j["scope_bits"] = v.scope_bits;
    j["metric"] = std::string(v.metric);
    j["unit"] = std::string(v.unit);
}
namespace {
bool parse_ProbeMetricCatalogEntry_part0(const json& j, ProbeMetricCatalogEntry& tmp) noexcept {
    if (!json_enum(j, "source", tmp.source)) return false;
    if (!json_u8(j, "flags", tmp.flags)) return false;
    if (!json_u16(j, "scope_bits", tmp.scope_bits)) return false;
    if (!json_fixed(j, "metric", tmp.metric)) return false;
    if (!json_fixed(j, "unit", tmp.unit)) return false;
    return true;
}
} // namespace
namespace {
bool parse_ProbeMetricCatalogEntry(const json& j, ProbeMetricCatalogEntry& v) noexcept {
    if (!j.is_object()) return false;
    ProbeMetricCatalogEntry tmp = v;
    if (!parse_ProbeMetricCatalogEntry_part0(j, tmp)) return false;
    v = tmp;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeMetricCatalogEntry& v) noexcept {
    (void)parse_ProbeMetricCatalogEntry(j, v);
}

std::string ProbeMetricCatalog::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeMetricCatalog& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeMetricCatalog& v) {
    j = nlohmann::json::object();
    j["schema_version"] = v.schema_version;
    j["total"] = v.total;
    j["count"] = v.count;
    write_json_array_enums(j["source_states"], v.source_states, 5);
    write_json_array_enums(j["source_reasons"], v.source_reasons, 5);
    {
        nlohmann::json arr = nlohmann::json::array();
        for (std::size_t i = 0; i < std::min<std::size_t>(v.count, 64); ++i) {
            nlohmann::json item;
            to_json(item, v.entries[i]);
            arr.push_back(std::move(item));
        }
        j["entries"] = std::move(arr);
    }
}
namespace {
bool parse_ProbeMetricCatalog_part0(const json& j, ProbeMetricCatalog& tmp) noexcept {
    if (!json_u32(j, "schema_version", tmp.schema_version)) return false;
    if (!json_u16(j, "total", tmp.total)) return false;
    if (!json_u16(j, "count", tmp.count)) return false;
    if (!json_array_enums(j, "source_states", tmp.source_states)) return false;
    if (!json_array_enums(j, "source_reasons", tmp.source_reasons)) return false;
    if (!json_struct_array(j, "entries", tmp.entries,
                           [](const json& item, ProbeMetricCatalogEntry& out) {
                               return parse_ProbeMetricCatalogEntry(item, out);
                           }))
        return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeMetricCatalog& v) noexcept {
    if (!j.is_object()) return;
    ProbeMetricCatalog tmp = v;
    if (!parse_ProbeMetricCatalog_part0(j, tmp)) return;
    if (tmp.count > 64U) return;
    if (tmp.total > 64U) return;
    v = tmp;
}

std::string ProbeClientStatus::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeClientStatus& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeClientStatus& v) {
    j = nlohmann::json::object();
    j["client_id"] = std::string(v.client_id);
    j["peer_pid"] = v.peer_pid;
    j["peer_uid"] = v.peer_uid;
    j["peer_gid"] = v.peer_gid;
    j["flags"] = v.flags;
    j["source_mask"] = v.source_mask;
    j["queue_depth"] = v.queue_depth;
    j["queue_capacity"] = v.queue_capacity;
    j["connected_since_ns"] = v.connected_since_ns;
    j["last_activity_ns"] = v.last_activity_ns;
    j["last_send_ns"] = v.last_send_ns;
    j["batches_enqueued"] = v.batches_enqueued;
    j["batches_sent"] = v.batches_sent;
    j["batches_dropped"] = v.batches_dropped;
    j["bytes_enqueued"] = v.bytes_enqueued;
    j["bytes_sent"] = v.bytes_sent;
    j["bytes_dropped"] = v.bytes_dropped;
    j["gaps_sent"] = v.gaps_sent;
    j["resyncs"] = v.resyncs;
}
namespace {
bool parse_ProbeClientStatus_part0(const json& j, ProbeClientStatus& tmp) noexcept {
    if (!json_fixed(j, "client_id", tmp.client_id)) return false;
    if (!json_u32(j, "peer_pid", tmp.peer_pid)) return false;
    if (!json_u32(j, "peer_uid", tmp.peer_uid)) return false;
    if (!json_u32(j, "peer_gid", tmp.peer_gid)) return false;
    if (!json_u32(j, "flags", tmp.flags)) return false;
    if (!json_u16(j, "source_mask", tmp.source_mask)) return false;
    if (!json_u16(j, "queue_depth", tmp.queue_depth)) return false;
    if (!json_u16(j, "queue_capacity", tmp.queue_capacity)) return false;
    return true;
}
} // namespace
namespace {
bool parse_ProbeClientStatus_part1(const json& j, ProbeClientStatus& tmp) noexcept {
    if (!json_u64(j, "connected_since_ns", tmp.connected_since_ns)) return false;
    if (!json_u64(j, "last_activity_ns", tmp.last_activity_ns)) return false;
    if (!json_u64(j, "last_send_ns", tmp.last_send_ns)) return false;
    if (!json_u64(j, "batches_enqueued", tmp.batches_enqueued)) return false;
    if (!json_u64(j, "batches_sent", tmp.batches_sent)) return false;
    if (!json_u64(j, "batches_dropped", tmp.batches_dropped)) return false;
    if (!json_u64(j, "bytes_enqueued", tmp.bytes_enqueued)) return false;
    if (!json_u64(j, "bytes_sent", tmp.bytes_sent)) return false;
    return true;
}
} // namespace
namespace {
bool parse_ProbeClientStatus_part2(const json& j, ProbeClientStatus& tmp) noexcept {
    if (!json_u64(j, "bytes_dropped", tmp.bytes_dropped)) return false;
    if (!json_u64(j, "gaps_sent", tmp.gaps_sent)) return false;
    if (!json_u64(j, "resyncs", tmp.resyncs)) return false;
    return true;
}
} // namespace
namespace {
bool parse_ProbeClientStatus(const json& j, ProbeClientStatus& v) noexcept {
    if (!j.is_object()) return false;
    ProbeClientStatus tmp = v;
    if (!parse_ProbeClientStatus_part0(j, tmp)) return false;
    if (!parse_ProbeClientStatus_part1(j, tmp)) return false;
    if (!parse_ProbeClientStatus_part2(j, tmp)) return false;
    v = tmp;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeClientStatus& v) noexcept {
    (void)parse_ProbeClientStatus(j, v);
}

std::string ProbeClientList::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeClientList& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeClientList& v) {
    j = nlohmann::json::object();
    j["schema_version"] = v.schema_version;
    j["count"] = v.count;
    j["self_index"] = v.self_index;
    j["connected_total"] = v.connected_total;
    {
        nlohmann::json arr = nlohmann::json::array();
        for (std::size_t i = 0; i < std::min<std::size_t>(v.count, 16); ++i) {
            nlohmann::json item;
            to_json(item, v.clients[i]);
            arr.push_back(std::move(item));
        }
        j["clients"] = std::move(arr);
    }
}
namespace {
bool parse_ProbeClientList_part0(const json& j, ProbeClientList& tmp) noexcept {
    if (!json_u32(j, "schema_version", tmp.schema_version)) return false;
    if (!json_u16(j, "count", tmp.count)) return false;
    if (!json_u16(j, "self_index", tmp.self_index)) return false;
    if (!json_u32(j, "connected_total", tmp.connected_total)) return false;
    if (!json_struct_array(j, "clients", tmp.clients, [](const json& item, ProbeClientStatus& out) {
            return parse_ProbeClientStatus(item, out);
        }))
        return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeClientList& v) noexcept {
    if (!j.is_object()) return;
    ProbeClientList tmp = v;
    if (!parse_ProbeClientList_part0(j, tmp)) return;
    if (tmp.count > 16U) return;
    v = tmp;
}

std::string ProbeMetricValue::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeMetricValue& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeMetricValue& v) {
    j = nlohmann::json::object();
    {
        nlohmann::json item;
        to_json(item, v.labels);
        j["labels"] = std::move(item);
    }
    j["t_mono_ns"] = v.t_mono_ns;
    j["t_utc_ns"] = v.t_utc_ns;
    j["value"] = v.value;
    j["flags"] = v.flags;
    j["gap_reason"] = std::string(to_string(v.gap_reason));
}
namespace {
bool parse_ProbeMetricValue_part0(const json& j, ProbeMetricValue& tmp) noexcept {
    if (const auto it = j.find("labels"); it != j.end()) {
        if (!parse_ProbeSeriesLabels(*it, tmp.labels)) return false;
    }
    if (!json_i64(j, "t_mono_ns", tmp.t_mono_ns)) return false;
    if (!json_u64(j, "t_utc_ns", tmp.t_utc_ns)) return false;
    if (!json_f64(j, "value", tmp.value)) return false;
    if (!json_u8(j, "flags", tmp.flags)) return false;
    if (!json_enum(j, "gap_reason", tmp.gap_reason)) return false;
    return true;
}
} // namespace
namespace {
bool parse_ProbeMetricValue(const json& j, ProbeMetricValue& v) noexcept {
    if (!j.is_object()) return false;
    ProbeMetricValue tmp = v;
    if (!parse_ProbeMetricValue_part0(j, tmp)) return false;
    v = tmp;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeMetricValue& v) noexcept {
    (void)parse_ProbeMetricValue(j, v);
}

std::string ProbeValueSnapshot::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeValueSnapshot& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeValueSnapshot& v) {
    j = nlohmann::json::object();
    j["schema_version"] = v.schema_version;
    j["count"] = v.count;
    j["flags"] = v.flags;
    j["next_cursor"] = v.next_cursor;
    j["total_matched"] = v.total_matched;
    {
        nlohmann::json arr = nlohmann::json::array();
        for (std::size_t i = 0; i < std::min<std::size_t>(v.count, 64); ++i) {
            nlohmann::json item;
            to_json(item, v.entries[i]);
            arr.push_back(std::move(item));
        }
        j["entries"] = std::move(arr);
    }
}
namespace {
bool parse_ProbeValueSnapshot_part0(const json& j, ProbeValueSnapshot& tmp) noexcept {
    if (!json_u32(j, "schema_version", tmp.schema_version)) return false;
    if (!json_u16(j, "count", tmp.count)) return false;
    if (!json_u16(j, "flags", tmp.flags)) return false;
    if (!json_u64(j, "next_cursor", tmp.next_cursor)) return false;
    if (!json_u64(j, "total_matched", tmp.total_matched)) return false;
    if (!json_struct_array(j, "entries", tmp.entries, [](const json& item, ProbeMetricValue& out) {
            return parse_ProbeMetricValue(item, out);
        }))
        return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeValueSnapshot& v) noexcept {
    if (!j.is_object()) return;
    ProbeValueSnapshot tmp = v;
    if (!parse_ProbeValueSnapshot_part0(j, tmp)) return;
    if (tmp.count > 64U) return;
    v = tmp;
}

} // namespace nexigen::tools::probe::protocol
