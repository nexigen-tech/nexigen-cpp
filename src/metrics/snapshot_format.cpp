#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/detail/json_field.hpp>
// nexigen::metrics — cold-path snapshot/record serialization (design D2/D12;
// spec metrics/metric-provider "Record and batch snapshot serialization").
//
// Bodies for the to_string / to_json / from_json contract declared in
// include/nexigen/metrics/metric_snapshot.hpp. Everything here allocates
// (std::string, nlohmann::json) and is diagnostics-only: no recording or
// harvesting path calls into this unit.

#include <nexigen/metrics/metric_snapshot.hpp>
#include <nexigen/metrics/metric_provider.hpp>

#include <algorithm>
#include <format>
#include <limits>
#include <string>
#include <type_traits>

#include <nexigen/chrono/boot_identity.hpp>

namespace nexigen::metrics {

// --- member to_string (mandate 9).

std::string MetricIdentity::to_string() const {
    return "MetricIdentity(meter=" + std::string(detail::view_name(meter_name)) +
           ", version=" + std::string(detail::view_name(meter_version)) +
           ", metric=" + std::string(detail::view_name(metric_name)) + ")";
}

std::string ScalarValue::to_string() const {
    std::string out = "ScalarValue(";
    out += is_double ? ("double=" + std::to_string(gauge_double))
                     : ("int64=" + std::to_string(gauge_int));
    out += ", counter=" + std::to_string(counter);
    out += ")";
    return out;
}

std::string StatisticsSnapshot::to_string() const {
    return "StatisticsSnapshot(count=" + std::to_string(count) + ", min=" + std::to_string(min) +
           ", max=" + std::to_string(max) + ", mean=" + std::to_string(mean) +
           ", std=" + std::to_string(stddev) + ", ignored=" + std::to_string(ignored_samples) +
           ", dropped=" + std::to_string(dropped_samples) + ")";
}

std::string HistogramSnapshot::to_string() const {
    return "HistogramSnapshot(count=" + std::to_string(count) + ", sum=" + std::to_string(sum) +
           ", min=" + std::to_string(min) + ", max=" + std::to_string(max) +
           ", zeros=" + std::to_string(zero_count) + ", scale=" + std::to_string(effective_scale) +
           ", configured_scale=" + std::to_string(configured_scale) +
           ", p50=" + std::to_string(p50) + ", p90=" + std::to_string(p90) +
           ", p99=" + std::to_string(p99) + ", p999=" + std::to_string(p999) +
           ", buckets=" + std::to_string(bucket_count) + ")";
}

std::string StateValue::to_string() const {
    return "StateValue(value=" + std::string(detail::view_name(value)) + ")";
}

std::string MetricRecord::to_string() const {
    std::string out = "MetricRecord(";
    out += identity.to_string();
    out += ", kind=" + std::string(metrics::to_string(kind));
    out += ", concurrency=" + std::string(metrics::to_string(concurrency));
    out += ", access=" + std::string(metrics::to_string(access));
    out += ", reset=" + std::string(metrics::to_string(reset));
    out += ", values=";
    switch (kind) {
        case MetricKind::Counter:
        case MetricKind::Gauge:                 out += scalar.to_string(); break;
        case MetricKind::DescriptiveStatistics: out += statistics.to_string(); break;
        case MetricKind::State:                 out += state.to_string(); break;
        default:                                out += histogram.to_string(); break;
    }
    out += ")";
    return out;
}

std::string MetricBatchSnapshot::to_string() const {
    std::string out = "MetricBatchSnapshot(stamp_ns=" + std::to_string(stamp.nanoseconds()) +
                      ", utc_ns=" + std::to_string(utc_ns) +
                      ", utc_resolved=" + (utc_resolved ? "true" : "false") +
                      ", records=" + std::to_string(record_count) +
                      ", omitted=" + std::to_string(omitted_count) + ")";
    return out;
}

// --- free helpers (mandate 9): mirror the member functions.

std::string to_string(const MetricIdentity& identity) {
    return identity.to_string();
}
std::string to_string(const ScalarValue& value) {
    return value.to_string();
}
std::string to_string(const StatisticsSnapshot& snapshot) {
    return snapshot.to_string();
}
std::string to_string(const HistogramSnapshot& snapshot) {
    return snapshot.to_string();
}
std::string to_string(const StateValue& value) {
    return value.to_string();
}
std::string to_string(const MetricRecord& record) {
    return record.to_string();
}
std::string to_string(const MetricBatchSnapshot& batch) {
    return batch.to_string();
}

// --- nlohmann::json (cold path). Readers are strictly non-throwing under
// JSON_NOEXCEPTION=1: is_* checks guard every access, and a wrong shape
// leaves the target untouched instead of aborting.

void to_json(nlohmann::json& j, const MetricIdentity& identity) {
    j = nlohmann::json{
        {"meter_name", std::string(detail::view_name(identity.meter_name))},
        {"meter_version", std::string(detail::view_name(identity.meter_version))},
        {"metric_name", std::string(detail::view_name(identity.metric_name))},
        {"unit", std::string(detail::view_name(identity.unit))},
    };
}

void from_json(const nlohmann::json& j, MetricIdentity& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto read = [](const nlohmann::json& node, const char* key,
                         char (&dst)[max_name_length + 1]) {
        const auto it = node.find(key);
        if (it == node.end() || !it->is_string()) {
            return;
        }
        const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
        if (text != nullptr) {
            static_cast<void>(detail::copy_name(dst, std::string_view(*text)));
        }
    };
    read(j, "meter_name", out.meter_name);
    read(j, "meter_version", out.meter_version);
    read(j, "metric_name", out.metric_name);
    read(j, "unit", out.unit);
}

void to_json(nlohmann::json& j, const ScalarValue& value) {
    j = nlohmann::json{
        {"counter", value.counter},
        {"gauge_int", value.gauge_int},
        {"gauge_double", value.gauge_double},
        {"is_double", value.is_double},
    };
}

void from_json(const nlohmann::json& j, ScalarValue& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    core::detail::read_counter(j, "counter", out.counter);
    core::detail::read_signed(j, "gauge_int", out.gauge_int);
    core::detail::read_number(j, "gauge_double", out.gauge_double);
    core::detail::read_bool(j, "is_double", out.is_double);
}

void to_json(nlohmann::json& j, const StatisticsSnapshot& snapshot) {
    j = nlohmann::json{
        {"count", snapshot.count},
        {"min", snapshot.min},
        {"max", snapshot.max},
        {"mean", snapshot.mean},
        {"std", snapshot.stddev},
        {"ignored_samples", snapshot.ignored_samples},
        {"dropped_samples", snapshot.dropped_samples},
    };
}

void from_json(const nlohmann::json& j, StatisticsSnapshot& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    core::detail::read_unsigned(j, "count", out.count);
    core::detail::read_number(j, "min", out.min);
    core::detail::read_number(j, "max", out.max);
    core::detail::read_number(j, "mean", out.mean);
    core::detail::read_number(j, "std", out.stddev);
    core::detail::read_unsigned(j, "ignored_samples", out.ignored_samples);
    core::detail::read_unsigned(j, "dropped_samples", out.dropped_samples);
}

void to_json(nlohmann::json& j, const HistogramSnapshot& snapshot) {
    nlohmann::json buckets = nlohmann::json::array();
    nlohmann::json counts = nlohmann::json::array();
    for (std::uint32_t i = 0; i < snapshot.bucket_count && i < max_snapshot_buckets; ++i) {
        buckets.push_back(snapshot.buckets_lower[i]);
        counts.push_back(snapshot.buckets_count[i]);
    }
    j = nlohmann::json{
        {"count", snapshot.count},
        {"sum", snapshot.sum},
        {"min", snapshot.min},
        {"max", snapshot.max},
        {"ignored_samples", snapshot.ignored_samples},
        {"zero_count", snapshot.zero_count},
        {"effective_scale", snapshot.effective_scale},
        {"configured_scale", snapshot.configured_scale},
        {"p50", snapshot.p50},
        {"p90", snapshot.p90},
        {"p99", snapshot.p99},
        {"p99.9", snapshot.p999},
        {"bucket_count", snapshot.bucket_count},
        {"buckets_lower", buckets},
        {"buckets_count", counts},
    };
}

void read_histogram_fields(const nlohmann::json& j, HistogramSnapshot& out) noexcept {
    core::detail::read_unsigned(j, "count", out.count);
    core::detail::read_number(j, "sum", out.sum);
    core::detail::read_number(j, "min", out.min);
    core::detail::read_number(j, "max", out.max);
    core::detail::read_unsigned(j, "ignored_samples", out.ignored_samples);
    core::detail::read_unsigned(j, "zero_count", out.zero_count);
    core::detail::read_number(j, "p50", out.p50);
    core::detail::read_number(j, "p90", out.p90);
    core::detail::read_number(j, "p99", out.p99);
    core::detail::read_number(j, "p99.9", out.p999);
}

void read_histogram_scale(const nlohmann::json& j, HistogramSnapshot& out) noexcept {
    const auto scale_it = j.find("effective_scale");
    if (scale_it != j.end() && scale_it->is_number_integer()) {
        out.effective_scale = scale_it->get<std::int32_t>();
    }
    const auto configured_it = j.find("configured_scale");
    if (configured_it != j.end() && configured_it->is_number_integer()) {
        out.configured_scale = configured_it->get<std::int32_t>();
    }
}

void read_histogram_bucket_count(const nlohmann::json& j, HistogramSnapshot& out) noexcept {
    const auto count_it = j.find("bucket_count");
    if (count_it != j.end() && count_it->is_number_unsigned()) {
        out.bucket_count = std::min<std::uint32_t>(
            count_it->get<std::uint32_t>(), static_cast<std::uint32_t>(max_snapshot_buckets));
    }
}

void read_histogram_buckets(const nlohmann::json& j, HistogramSnapshot& out) noexcept {
    const auto lower_it = j.find("buckets_lower");
    if (lower_it != j.end() && lower_it->is_array()) {
        std::uint32_t i = 0;
        for (const auto& entry : *lower_it) {
            if (i >= out.bucket_count || i >= max_snapshot_buckets || !entry.is_number()) {
                break;
            }
            out.buckets_lower[i] = entry.get<double>();
            ++i;
        }
    }
    const auto counts_it = j.find("buckets_count");
    if (counts_it != j.end() && counts_it->is_array()) {
        std::uint32_t i = 0;
        for (const auto& entry : *counts_it) {
            if (i >= out.bucket_count || i >= max_snapshot_buckets || !entry.is_number_unsigned()) {
                break;
            }
            out.buckets_count[i] = entry.get<std::uint64_t>();
            ++i;
        }
    }
}

void from_json(const nlohmann::json& j, HistogramSnapshot& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    read_histogram_fields(j, out);
    read_histogram_scale(j, out);
    read_histogram_bucket_count(j, out);
    read_histogram_buckets(j, out);
}

namespace {

/// @brief Copy one flat sink identity field into a fixed name buffer.
void read_sink_name(const nlohmann::json& j, const char* key,
                    char (&dst)[max_name_length + 1]) noexcept {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_string()) {
        return;
    }
    const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
    if (text != nullptr) {
        static_cast<void>(detail::copy_name(dst, std::string_view(*text)));
    }
}

/// @brief Read the flat sink identity (`meter`/`version`/`metric`/`unit`).
void read_sink_identity(const nlohmann::json& j, MetricIdentity& out) noexcept {
    read_sink_name(j, "meter", out.meter_name);
    read_sink_name(j, "version", out.meter_version);
    read_sink_name(j, "metric", out.metric_name);
    read_sink_name(j, "unit", out.unit);
}

/// @brief Read the flat sink gauge payload, restoring `is_double`.
void read_sink_gauge(const nlohmann::json& j, ScalarValue& out) noexcept {
    const auto it = j.find("value");
    if (it == j.end()) {
        return;
    }
    if (it->is_number_integer()) {
        static_cast<void>(core::detail::to_signed(*it, out.gauge_int));
        out.is_double = false;
    } else if (it->is_number_float()) {
        out.gauge_double = it->get<double>();
        out.is_double = true;
    }
}

/// @brief Read the flat sink histogram payload (`p999`, not `p99.9`).
void read_sink_histogram(const nlohmann::json& j, HistogramSnapshot& out) noexcept {
    read_histogram_fields(j, out);
    static_cast<void>(core::detail::read_number(j, "p999", out.p999));
    read_histogram_scale(j, out);
    read_histogram_bucket_count(j, out);
    read_histogram_buckets(j, out);
}

} // namespace

void to_json(nlohmann::json& j, const StateValue& value) {
    j = nlohmann::json{{"value", std::string(detail::view_name(value.value))}};
}

void from_json(const nlohmann::json& j, StateValue& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto it = j.find("value");
    if (it == j.end() || !it->is_string()) {
        return;
    }
    const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
    if (text != nullptr) {
        static_cast<void>(detail::copy_name(out.value, std::string_view(*text)));
    }
}

std::string MetricValue::to_string() const {
    return std::visit(
        [](const auto& value) -> std::string {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, std::uint64_t>) {
                return "MetricValue(counter=" + std::to_string(value) + ")";
            } else if constexpr (std::is_same_v<T, std::int64_t>) {
                return "MetricValue(gauge_int=" + std::to_string(value) + ")";
            } else if constexpr (std::is_same_v<T, double>) {
                return "MetricValue(gauge_double=" + std::to_string(value) + ")";
            } else if constexpr (std::is_same_v<T, StatisticsSnapshot>) {
                return "MetricValue(statistics=" + value.to_string() + ")";
            } else if constexpr (std::is_same_v<T, HistogramSnapshot>) {
                return "MetricValue(histogram=" + value.to_string() + ")";
            } else {
                return "MetricValue(state=" + value.to_string() + ")";
            }
        },
        static_cast<const detail::MetricValueVariant&>(*this));
}

void to_json(nlohmann::json& j, const MetricValue& value) {
    std::visit(
        [&j](const auto& item) {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, std::uint64_t>) {
                j = nlohmann::json{{"type", "counter"}, {"value", item}};
            } else if constexpr (std::is_same_v<T, std::int64_t>) {
                j = nlohmann::json{{"type", "gauge_int"}, {"value", item}};
            } else if constexpr (std::is_same_v<T, double>) {
                j = nlohmann::json{{"type", "gauge_double"}, {"value", item}};
            } else if constexpr (std::is_same_v<T, StatisticsSnapshot>) {
                j = nlohmann::json{{"type", "statistics"}, {"value", item}};
            } else if constexpr (std::is_same_v<T, HistogramSnapshot>) {
                j = nlohmann::json{{"type", "histogram"}, {"value", item}};
            } else {
                j = nlohmann::json{{"type", "state"}, {"value", item}};
            }
        },
        static_cast<const detail::MetricValueVariant&>(value));
}

namespace {

using MetricValueParser = void (*)(const nlohmann::json&, MetricValue&) noexcept;

void parse_metric_value_counter(const nlohmann::json& value, MetricValue& out) noexcept {
    std::uint64_t parsed = 0;
    if (core::detail::to_unsigned(value, parsed)) {
        out = MetricValue{parsed};
    }
}

void parse_metric_value_gauge_int(const nlohmann::json& value, MetricValue& out) noexcept {
    std::int64_t parsed = 0;
    if (core::detail::to_signed(value, parsed)) {
        out = MetricValue{parsed};
    }
}

void parse_metric_value_gauge_double(const nlohmann::json& value, MetricValue& out) noexcept {
    if (value.is_number()) {
        out = MetricValue{value.get<double>()};
    }
}

void parse_metric_value_statistics(const nlohmann::json& value, MetricValue& out) noexcept {
    if (!value.is_object()) {
        return;
    }
    StatisticsSnapshot parsed{};
    from_json(value, parsed);
    out = MetricValue{parsed};
}

void parse_metric_value_histogram(const nlohmann::json& value, MetricValue& out) noexcept {
    if (!value.is_object()) {
        return;
    }
    HistogramSnapshot parsed{};
    from_json(value, parsed);
    out = MetricValue{parsed};
}

void parse_metric_value_state(const nlohmann::json& value, MetricValue& out) noexcept {
    if (!value.is_object()) {
        return;
    }
    StateValue parsed{};
    from_json(value, parsed);
    out = MetricValue{parsed};
}

struct MetricValueTagEntry {
    std::string_view name;
    MetricValueParser parse;
};

constexpr MetricValueTagEntry metric_value_tag_entries[] = {
    {"counter", &parse_metric_value_counter},
    {"gauge_int", &parse_metric_value_gauge_int},
    {"gauge_double", &parse_metric_value_gauge_double},
    {"statistics", &parse_metric_value_statistics},
    {"histogram", &parse_metric_value_histogram},
    {"state", &parse_metric_value_state},
};

} // namespace

void from_json(const nlohmann::json& j, MetricValue& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto type_it = j.find("type");
    const auto value_it = j.find("value");
    if (type_it == j.end() || !type_it->is_string() || value_it == j.end()) {
        return;
    }
    const auto* const type = type_it->get_ptr<const nlohmann::json::string_t*>();
    if (type == nullptr) {
        return;
    }
    const std::string_view tag(*type);
    for (const auto& entry : metric_value_tag_entries) {
        if (entry.name == tag) {
            entry.parse(*value_it, out);
            return;
        }
    }
}

void to_json(nlohmann::json& j, const MetricRecord& record) {
    j = nlohmann::json{
        {"identity", record.identity},
        {"kind", std::string(metrics::to_string(record.kind))},
        {"concurrency", std::string(metrics::to_string(record.concurrency))},
        {"access", std::string(metrics::to_string(record.access))},
        {"reset", std::string(metrics::to_string(record.reset))},
    };
    // The payload is a union: only the member selected by `kind` is active.
    switch (record.kind) {
        case MetricKind::Counter:
        case MetricKind::Gauge:                 j["scalar"] = record.scalar; break;
        case MetricKind::DescriptiveStatistics: j["statistics"] = record.statistics; break;
        case MetricKind::State:                 j["state"] = record.state; break;
        default:                                j["histogram"] = record.histogram; break;
    }
}

void from_json_record_header(const nlohmann::json& j, MetricRecord& out) noexcept {
    const auto it = j.find("identity");
    if (it != j.end()) {
        from_json(*it, out.identity);
    }
    core::mandate::read_enum(j, "kind", out.kind);
    core::mandate::read_enum(j, "concurrency", out.concurrency);
    core::mandate::read_enum(j, "access", out.access);
    core::mandate::read_enum(j, "reset", out.reset);
}

void from_json_payload_scalar(const nlohmann::json& j, MetricRecord& out) noexcept {
    const auto scalar_it = j.find("scalar");
    if (scalar_it != j.end()) {
        from_json(*scalar_it, out.scalar);
    }
}

void from_json_payload_statistics(const nlohmann::json& j, MetricRecord& out) noexcept {
    const auto stats_it = j.find("statistics");
    if (stats_it != j.end()) {
        from_json(*stats_it, out.statistics);
    }
}

void from_json_payload_state(const nlohmann::json& j, MetricRecord& out) noexcept {
    const auto state_it = j.find("state");
    if (state_it != j.end()) {
        from_json(*state_it, out.state);
    }
}

void from_json_payload_histogram(const nlohmann::json& j, MetricRecord& out) noexcept {
    const auto hist_it = j.find("histogram");
    if (hist_it != j.end()) {
        from_json(*hist_it, out.histogram);
    }
}

void from_json_payload(const nlohmann::json& j, MetricRecord& out) noexcept {
    // Deserialize into the union member selected by `kind`.
    switch (out.kind) {
        case MetricKind::Counter:
        case MetricKind::Gauge:                 from_json_payload_scalar(j, out); break;
        case MetricKind::DescriptiveStatistics: from_json_payload_statistics(j, out); break;
        case MetricKind::State:                 from_json_payload_state(j, out); break;
        default:                                from_json_payload_histogram(j, out); break;
    }
}

void from_json(const nlohmann::json& j, MetricRecord& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    from_json_record_header(j, out);
    from_json_payload(j, out);
}

void from_json_sink_record(const nlohmann::json& j, MetricRecord& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    read_sink_identity(j, out.identity);
    core::mandate::read_enum(j, "kind", out.kind);
    core::mandate::read_enum(j, "concurrency", out.concurrency);
    core::mandate::read_enum(j, "access", out.access);
    core::mandate::read_enum(j, "reset", out.reset);
    switch (out.kind) {
        case MetricKind::Counter:
            static_cast<void>(core::detail::read_counter(j, "value", out.scalar.counter));
            break;
        case MetricKind::Gauge:
            read_sink_gauge(j, out.scalar);
            break;
        case MetricKind::DescriptiveStatistics:
            from_json(j, out.statistics);
            break;
        case MetricKind::State:
            from_json(j, out.state);
            break;
        default:
            read_sink_histogram(j, out.histogram);
            break;
    }
}

void to_json(nlohmann::json& j, const MetricBatchSnapshot& batch) {
    nlohmann::json records = nlohmann::json::array();
    for (std::uint32_t i = 0; i < batch.record_count; ++i) {
        if (batch.records == nullptr) {
            break;
        }
        records.push_back(batch.records[i]);
    }
    char boot_text[chrono::boot_token_text_size + 1U]{};
    static_cast<void>(chrono::format_boot_token(chrono::current_boot_token(), boot_text));
    j = nlohmann::json{
        {"stamp_ns", batch.stamp.nanoseconds()},
        {"mono_ns", batch.stamp.nanoseconds()},
        {"boot", std::string(std::string_view(boot_text, chrono::boot_token_text_size))},
        {"utc_resolved", batch.utc_resolved},
        {"record_count", batch.record_count},
        {"omitted_count", batch.omitted_count},
        {"records", records},
    };
    if (batch.utc_resolved) {
        j["utc_ns"] = batch.utc_ns;
    }
}

void from_json_records_array(const nlohmann::json& j, MetricBatchSnapshot& out) noexcept {
    const auto records_it = j.find("records");
    if (records_it == j.end() || !records_it->is_array() || out.records == nullptr) {
        return;
    }
    std::uint32_t i = 0;
    for (const auto& entry : *records_it) {
        if (i >= out.record_capacity) {
            break;
        }
        from_json(entry, out.records[i]);
        ++i;
    }
    if (i < out.record_count) {
        out.record_count = i;
    }
}

void from_json(const nlohmann::json& j, MetricBatchSnapshot& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto stamp_it = j.find("stamp_ns");
    if (stamp_it != j.end() && stamp_it->is_number_unsigned()) {
        out.stamp = chrono::Timestamp{stamp_it->get<std::uint64_t>()};
    }
    core::detail::read_signed(j, "utc_ns", out.utc_ns);
    if (!core::detail::read_bool(j, "utc_resolved", out.utc_resolved)) {
        // Legacy lines predate the marker: their UTC value is authoritative.
        out.utc_resolved = j.contains("utc_ns");
    }
    core::detail::read_unsigned(j, "record_count", out.record_count);
    core::detail::read_unsigned(j, "omitted_count", out.omitted_count);
    from_json_records_array(j, out);
}

} // namespace nexigen::metrics

// --- MetricProviderConfig (design D2: record/batch/config serialization
// lives in this unit).

std::string nexigen::metrics::MetricProviderConfig::to_string() const {
    return std::format("MetricProviderConfig(collect_interval_ns={}, worker_thread={}, "
                       "max_meters={}, max_counters={}, max_gauges={}, max_states={}, "
                       "max_statistics={}, max_explicit_histograms={}, "
                       "max_exponential_histograms={}, publish_unchanged={})",
                       collect_interval.count(), worker_thread.to_string(), max_meters,
                       max_counters, max_gauges, max_states, max_statistics,
                       max_explicit_histograms, max_exponential_histograms, publish_unchanged);
}

namespace nexigen::metrics {

core::Status MetricProviderConfig::validate() const noexcept {
    const std::uint32_t capacities[metric_kind_count] = {
        max_counters, max_gauges, max_statistics, max_explicit_histograms,
        max_exponential_histograms, max_states};
    std::uint64_t total = 0U;
    for (const std::uint32_t capacity : capacities) {
        if (capacity > max_instruments_per_kind) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        total += capacity;
    }
    if (total > std::numeric_limits<std::uint32_t>::max()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (detail::registry_block_bytes(*this) > detail::max_registry_block_bytes) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

std::string to_string(const MetricProviderConfig& config) {
    return config.to_string();
}

void to_json(nlohmann::json& j, const MetricProviderConfig& config) {
    j = nlohmann::json{
        {"collect_interval_ns", config.collect_interval.count()},
        {"worker_thread", config.worker_thread},
        {"max_meters", config.max_meters},
        {"max_counters", config.max_counters},
        {"max_gauges", config.max_gauges},
        {"max_states", config.max_states},
        {"max_statistics", config.max_statistics},
        {"max_explicit_histograms", config.max_explicit_histograms},
        {"max_exponential_histograms", config.max_exponential_histograms},
        {"publish_unchanged", config.publish_unchanged},
    };
}

void from_json(const nlohmann::json& j, MetricProviderConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    std::int64_t interval = out.collect_interval.count();
    core::detail::read_signed(j, "collect_interval_ns", interval);
    out.collect_interval = std::chrono::nanoseconds{interval};
    const auto mask_it = j.find("core_mask");
    if (mask_it != j.end() && mask_it->is_number_unsigned()) {
        out.worker_thread.set_cpus(core::CpuSet::from_core_mask(mask_it->get<std::uint64_t>()));
    }
    const auto worker_it = j.find("worker_thread");
    if (worker_it != j.end()) {
        static_cast<void>(core::parse_thread_spec_json(*worker_it, out.worker_thread));
    }
    core::detail::read_unsigned(j, "max_meters", out.max_meters);
    core::detail::read_unsigned(j, "max_counters", out.max_counters);
    core::detail::read_unsigned(j, "max_gauges", out.max_gauges);
    core::detail::read_unsigned(j, "max_states", out.max_states);
    core::detail::read_unsigned(j, "max_statistics", out.max_statistics);
    core::detail::read_unsigned(j, "max_explicit_histograms", out.max_explicit_histograms);
    core::detail::read_unsigned(j, "max_exponential_histograms", out.max_exponential_histograms);
    static_cast<void>(core::detail::read_bool(j, "publish_unchanged", out.publish_unchanged));
}

} // namespace nexigen::metrics
