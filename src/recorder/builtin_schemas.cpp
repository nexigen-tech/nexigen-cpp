// nexigen::recorder — built-in schema descriptors.
#include <nexigen/recorder/builtin_schemas.hpp>

#include <array>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/chrono/time_snapshot.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/wire/schema/schema_layout.hpp>
#include <nexigen/recorder/wire_types.hpp>
#include <nexigen/tracing/span_frame.hpp>

#include "crc32c_fast.hpp"

namespace nexigen::recorder {

namespace {

[[nodiscard]] SchemaDeclare make_schema(std::uint32_t id, std::string name, std::string fields,
                                        std::uint16_t version = 1U) {
    SchemaDeclare schema{};
    schema.id = id;
    schema.name = std::move(name);
    schema.version = version;
    schema.encoding = "jsonschema";
    schema.endianness = "little";
    const std::string text = "{\"type\":\"object\",\"fields\":" + std::move(fields) + "}";
    schema.data.assign(text.begin(), text.end());
    schema.data_crc32c = detail::crc32c(schema.data.data(), schema.data.size());
    return schema;
}

/// @brief Build a descriptor whose field list is generated from the type layout.
[[nodiscard]] SchemaDeclare
make_schema(std::uint32_t id, std::string name,
            std::span<const nexigen::wire::schema::FieldDescriptor> fields) {
    return make_schema(id, std::move(name), nexigen::wire::schema::fields_to_json(fields));
}

} // namespace

std::vector<SchemaDeclare> builtin_schemas() {
    std::vector<SchemaDeclare> schemas;

    // LogFrame and SpanFrame are generated from their layout — compile-time
    // `offsetof` needs only the headers, not linking. MetricFrame stays
    // hand-written: its descriptor is a computed union flattening (renamed
    // members, computed percentiles) that `offsetof` cannot express.
    {
        constexpr std::array<nexigen::wire::schema::FieldDescriptor, 10> log_fields{{
            NEXIGEN_SCHEMA_FIELD(logging::LogFrame, timestamp_ns, "timestamp_ns", "u64"),
            NEXIGEN_SCHEMA_FIELD(logging::LogFrame, app_id, "app_id", "char[16]"),
            NEXIGEN_SCHEMA_FIELD(logging::LogFrame, context_id, "context_id", "u32"),
            NEXIGEN_SCHEMA_FIELD(logging::LogFrame, thread_id, "thread_id", "u32"),
            NEXIGEN_SCHEMA_FIELD(logging::LogFrame, pid, "pid", "u32"),
            NEXIGEN_SCHEMA_FIELD(logging::LogFrame, dropped_counter, "dropped_counter", "u32"),
            NEXIGEN_SCHEMA_FIELD(logging::LogFrame, payload_size, "payload_size", "u16"),
            NEXIGEN_SCHEMA_FIELD(logging::LogFrame, version, "format_version", "u16"),
            NEXIGEN_SCHEMA_FIELD(logging::LogFrame, log_level, "log_level", "u8"),
            NEXIGEN_SCHEMA_FIELD(logging::LogFrame, payload, "payload", "u8[211]"),
        }};
        schemas.push_back(make_schema(1, "nexigen.log.LogFrame", log_fields));
    }
    schemas.push_back(make_schema(
        2, "nexigen.metrics.MetricFrame",
        R"([{"name":"app_id","type":"char[16]","offset":0,"element_size":1,"count":16,"stride":1},)"
        R"({"name":"pid","type":"u32","offset":16,"element_size":4,"count":1,"stride":4},)"
        R"({"name":"timestamp_ns","type":"i64","offset":24,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"meter_name","type":"char[64]","offset":32,"element_size":1,"count":64,"stride":1},)"
        R"({"name":"meter_version","type":"char[64]","offset":96,"element_size":1,"count":64,"stride":1},)"
        R"({"name":"metric_name","type":"char[64]","offset":160,"element_size":1,"count":64,"stride":1},)"
        R"({"name":"unit","type":"char[64]","offset":224,"element_size":1,"count":64,"stride":1},)"
        R"({"name":"labels_count","type":"u8","offset":288,"element_size":1,"count":1,"stride":1},)"
        R"({"name":"labels_keys","type":"char[128]","offset":289,"element_size":1,"count":128,"stride":1},)"
        R"({"name":"labels_values","type":"char[1024]","offset":417,"element_size":1,"count":1024,"stride":1},)"
        R"({"name":"kind","type":"u8","offset":1441,"element_size":1,"count":1,"stride":1},)"
        R"({"name":"concurrency","type":"u8","offset":1442,"element_size":1,"count":1,"stride":1},)"
        R"({"name":"access","type":"u8","offset":1443,"element_size":1,"count":1,"stride":1},)"
        R"({"name":"reset","type":"u8","offset":1444,"element_size":1,"count":1,"stride":1},)"
        R"({"name":"validity","type":"u8","offset":1445,"element_size":1,"count":1,"stride":1},)"
        R"({"name":"gap_reason","type":"u8","offset":1446,"element_size":1,"count":1,"stride":1},)"
        R"({"name":"gap_start_ns","type":"u64","offset":1448,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"gap_end_ns","type":"u64","offset":1456,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"lost_count","type":"u64","offset":1464,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"scalar_counter","type":"u64","offset":1472,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"scalar_gauge_int","type":"i64","offset":1480,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"scalar_gauge_double","type":"f64","offset":1488,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"scalar_is_double","type":"u8","offset":1496,"element_size":1,"count":1,"stride":1},)"
        R"({"name":"statistics_count","type":"u64","offset":1472,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"statistics_min","type":"f64","offset":1480,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"statistics_max","type":"f64","offset":1488,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"statistics_mean","type":"f64","offset":1496,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"statistics_stddev","type":"f64","offset":1504,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"statistics_ignored","type":"u64","offset":1512,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"statistics_dropped","type":"u64","offset":1520,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"statistics_last_value","type":"f64","offset":1528,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"histogram_count","type":"u64","offset":1472,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"histogram_sum","type":"f64","offset":1480,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"histogram_min","type":"f64","offset":1488,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"histogram_max","type":"f64","offset":1496,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"histogram_ignored","type":"u64","offset":1504,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"histogram_zero","type":"u64","offset":1512,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"histogram_scale","type":"i32","offset":1520,"element_size":4,"count":1,"stride":4},)"
        R"({"name":"histogram_p50","type":"f64","offset":1528,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"histogram_p90","type":"f64","offset":1536,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"histogram_p99","type":"f64","offset":1544,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"histogram_p999","type":"f64","offset":1552,"element_size":8,"count":1,"stride":8},)"
        R"({"name":"histogram_bucket_count","type":"u32","offset":1560,"element_size":4,"count":1,"stride":4},)"
        R"({"name":"histogram_buckets_lower","type":"f64[256]","offset":1568,"element_size":8,"count":256,"stride":8},)"
        R"({"name":"histogram_buckets_count","type":"u64[256]","offset":3616,"element_size":8,"count":256,"stride":8},)"
        R"({"name":"state_value","type":"char[64]","offset":1472,"element_size":1,"count":64,"stride":1}])",
        2U));
    {
        constexpr std::array<nexigen::wire::schema::FieldDescriptor, 7> span_fields{{
            NEXIGEN_SCHEMA_FIELD(tracing::SpanFrame, trace_id, "trace_id", "u64"),
            NEXIGEN_SCHEMA_FIELD(tracing::SpanFrame, span_id, "span_id", "u64"),
            NEXIGEN_SCHEMA_FIELD(tracing::SpanFrame, parent_span_id, "parent_span_id", "u64"),
            NEXIGEN_SCHEMA_FIELD(tracing::SpanFrame, start_ns, "start_ns", "u64"),
            NEXIGEN_SCHEMA_FIELD(tracing::SpanFrame, end_ns, "end_ns", "u64"),
            NEXIGEN_SCHEMA_FIELD(tracing::SpanFrame, name, "name", "char[48]"),
            NEXIGEN_SCHEMA_FIELD(tracing::SpanFrame, app_id, "app_id", "char[16]"),
        }};
        schemas.push_back(make_schema(3, "nexigen.tracing.SpanFrame", span_fields));
    }

    // Generated descriptors (offsets/sizes derived from the type layout).
    {
        constexpr std::array<nexigen::wire::schema::FieldDescriptor, 3> gap_fields{{
            NEXIGEN_SCHEMA_FIELD(GapMarkerPayload, first_lost_sequence, "first_lost_sequence",
                                 "u64"),
            NEXIGEN_SCHEMA_FIELD(GapMarkerPayload, lost_count, "lost_count", "u64"),
            NEXIGEN_SCHEMA_FIELD(GapMarkerPayload, reason, "reason", "u16"),
        }};
        schemas.push_back(make_schema(4, "nexigen.recorder.GapMarker", gap_fields));
    }
    {
        constexpr std::array<nexigen::wire::schema::FieldDescriptor, 2> sync_fields{{
            NEXIGEN_SCHEMA_FIELD(TimeSyncPayload, mono_ns, "mono_ns", "u64"),
            NEXIGEN_SCHEMA_FIELD(TimeSyncPayload, utc_offset_ns, "utc_offset_ns", "i64"),
        }};
        schemas.push_back(make_schema(5, "nexigen.recorder.TimeSync", sync_fields));
    }
    {
        constexpr std::array<nexigen::wire::schema::FieldDescriptor, 12> ref_fields{{
            NEXIGEN_SCHEMA_FIELD(VideoFrameRef, stream_name, "stream_name", "char[64]"),
            NEXIGEN_SCHEMA_FIELD(VideoFrameRef, vid_offset, "vid_offset", "u64"),
            NEXIGEN_SCHEMA_FIELD(VideoFrameRef, capture_mono_ns, "capture_mono_ns", "u64"),
            NEXIGEN_SCHEMA_FIELD(VideoFrameRef, source_sequence, "source_sequence", "u64"),
            NEXIGEN_SCHEMA_FIELD(VideoFrameRef, config_epoch, "config_epoch", "u64"),
            NEXIGEN_SCHEMA_FIELD(VideoFrameRef, vid_size, "vid_size", "u32"),
            NEXIGEN_SCHEMA_FIELD(VideoFrameRef, vid_crc32c, "vid_crc32c", "u32"),
            NEXIGEN_SCHEMA_FIELD(VideoFrameRef, width, "width", "u32"),
            NEXIGEN_SCHEMA_FIELD(VideoFrameRef, height, "height", "u32"),
            NEXIGEN_SCHEMA_FIELD(VideoFrameRef, codec, "codec", "u16"),
            NEXIGEN_SCHEMA_FIELD(VideoFrameRef, bitstream, "bitstream", "u16"),
            NEXIGEN_SCHEMA_FIELD(VideoFrameRef, vid_segment_seq, "vid_segment_seq", "u32"),
        }};
        schemas.push_back(make_schema(6, "nexigen.recorder.VideoFrameRef", ref_fields));
    }
    {
        constexpr std::array<nexigen::wire::schema::FieldDescriptor, 9> vs_config_fields{{
            NEXIGEN_SCHEMA_FIELD(VideoStreamConfig, stream_name, "stream_name", "char[64]"),
            NEXIGEN_SCHEMA_FIELD(VideoStreamConfig, stream_name_size, "stream_name_size", "u16"),
            NEXIGEN_SCHEMA_FIELD(VideoStreamConfig, codec, "codec", "u16"),
            NEXIGEN_SCHEMA_FIELD(VideoStreamConfig, bitstream, "bitstream", "u16"),
            NEXIGEN_SCHEMA_FIELD(VideoStreamConfig, width, "width", "u32"),
            NEXIGEN_SCHEMA_FIELD(VideoStreamConfig, height, "height", "u32"),
            NEXIGEN_SCHEMA_FIELD(VideoStreamConfig, config_epoch, "config_epoch", "u64"),
            NEXIGEN_SCHEMA_FIELD(VideoStreamConfig, extradata_size, "extradata_size", "u16"),
            NEXIGEN_SCHEMA_FIELD(VideoStreamConfig, extradata, "extradata", "u8[1024]"),
        }};
        schemas.push_back(make_schema(7, "nexigen.recorder.VideoStreamConfig", vs_config_fields));
    }
    {
        constexpr std::array<nexigen::wire::schema::FieldDescriptor, 14> time_base_fields{{
            NEXIGEN_SCHEMA_FIELD(TimeBasePayload, generation, "generation", "u64"),
            NEXIGEN_SCHEMA_FIELD(TimeBasePayload, time_base_epoch, "time_base_epoch", "u64"),
            NEXIGEN_SCHEMA_FIELD(TimeBasePayload, boot_token, "boot_token", "u64"),
            NEXIGEN_SCHEMA_FIELD(TimeBasePayload, layout, "layout", "u32"),
            NEXIGEN_SCHEMA_FIELD(TimeBasePayload, status, "status", "u8"),
            NEXIGEN_SCHEMA_FIELD(TimeBasePayload, sync_mode, "sync_mode", "u8"),
            NEXIGEN_SCHEMA_FIELD(TimeBasePayload, gap, "gap", "u8"),
            NEXIGEN_SCHEMA_FIELD(TimeBasePayload, service_flags, "service_flags", "u32"),
            NEXIGEN_SCHEMA_FIELD(TimeBasePayload, tai_offset_ns, "tai_offset_ns", "i64"),
            NEXIGEN_SCHEMA_FIELD(TimeBasePayload, utc_offset_ns, "utc_offset_ns", "i64"),
            NEXIGEN_SCHEMA_FIELD(TimeBasePayload, utc_unc_ns, "utc_unc_ns", "u64"),
            NEXIGEN_SCHEMA_FIELD(TimeBasePayload, domain_count, "domain_count", "u16"),
            NEXIGEN_SCHEMA_FIELD(TimeBasePayload, boot_uuid, "boot_uuid", "char[37]"),
            NEXIGEN_SCHEMA_BLOB(TimeBasePayload, rows, "rows", "u8[4096]"),
        }};
        schemas.push_back(make_schema(8, "nexigen.recorder.TimeBase", time_base_fields));
    }
    {
        constexpr std::array<nexigen::wire::schema::FieldDescriptor, 15> snapshot_fields{{
            NEXIGEN_SCHEMA_FIELD(chrono::TimeSnapshot, generation, "generation", "u64"),
            NEXIGEN_SCHEMA_FIELD(chrono::TimeSnapshot, boot_token, "boot_token", "u64"),
            NEXIGEN_SCHEMA_FIELD(chrono::TimeSnapshot, status, "status", "u8"),
            NEXIGEN_SCHEMA_FIELD(chrono::TimeSnapshot, sync_mode, "sync_mode", "u8"),
            NEXIGEN_SCHEMA_FIELD(chrono::TimeSnapshot, service_flags, "service_flags", "u32"),
            NEXIGEN_SCHEMA_FIELD(chrono::TimeSnapshot, monotonic_raw_ns, "monotonic_raw_ns", "u64"),
            NEXIGEN_SCHEMA_FIELD(chrono::TimeSnapshot, monotonic_ns, "monotonic_ns", "u64"),
            NEXIGEN_SCHEMA_FIELD(chrono::TimeSnapshot, tai_ns, "tai_ns", "u64"),
            NEXIGEN_SCHEMA_FIELD(chrono::TimeSnapshot, realtime_ns, "realtime_ns", "u64"),
            NEXIGEN_SCHEMA_FIELD(chrono::TimeSnapshot, tai_offset_ns, "tai_offset_ns", "i64"),
            NEXIGEN_SCHEMA_FIELD(chrono::TimeSnapshot, utc_offset_ns, "utc_offset_ns", "i64"),
            NEXIGEN_SCHEMA_FIELD(chrono::TimeSnapshot, unc_ns, "unc_ns", "u64"),
            NEXIGEN_SCHEMA_FIELD(chrono::TimeSnapshot, domain_count, "domain_count", "u32"),
            NEXIGEN_SCHEMA_BLOB(chrono::TimeSnapshot, domains, "domains", "u8[768]"),
            NEXIGEN_SCHEMA_FIELD(chrono::TimeSnapshot, reserved2, "reserved2", "u8[40]"),
        }};
        schemas.push_back(make_schema(9, "nexigen.recorder.TimeSnapshot", snapshot_fields));
    }
    return schemas;
}

} // namespace nexigen::recorder
