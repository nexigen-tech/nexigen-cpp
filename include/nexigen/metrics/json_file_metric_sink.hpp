// nexigen::metrics — JSON-lines file sink (design D13; spec metrics/metric-sinks
// "JSON-lines file sink").
//
// Writes one JSON object per batch per line. The timestamp is the UTC
// ISO-8601 instant rendered through nexigen::chrono ("YYYY-MM-DDTHH:MM:SS
// .nnnnnnnnnZ"), the records are escaped and written with a raw ::write.
//
// The file is opened during construction (the sink owns the descriptor); the
// write path is allocation-free (fixed scratch + bounds-checked writer) and
// flush() pushes the data to the file with fsync.
#pragma once

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <string_view>
#include <unistd.h>

#include <cerrno>
#include <optional>

#include <nexigen/core/result.hpp>
#include <nexigen/core/sink_io.hpp>
#include <nexigen/chrono/boot_identity.hpp>
#include <nexigen/chrono/civil_time.hpp>
#include <nexigen/chrono/time_base_clock.hpp>
#include <nexigen/metrics/concepts/metric_sink_concept.hpp>
#include <nexigen/core/fixed_writer.hpp>
#include <nexigen/metrics/json_file_metric_sink_config.hpp>
#include <nexigen/metrics/metric_snapshot.hpp>

namespace nexigen::metrics {

/// @brief Sink that appends one JSON object per harvested batch to a file.
///
/// The descriptor is opened at construction (the sink owns it) and closed by the
/// destructor or by move-assignment. One line per batch carries the UTC
/// ISO-8601 timestamp, the configured application name and the record array;
/// the write path is allocation-free (fixed scratch plus the bounds-checked
/// `core::FixedWriter`) and `flush` pushes the data with `fsync`. Not
/// copyable; movable so a configured sink can be injected into a composite.
///
/// @note Spec `metrics/metric-sinks`, requirement "JSON-lines file sink".
class JsonFileMetricSink {
public:
    /// @brief Open the configured path and copy the application name.
    ///
    /// An unopenable path leaves the sink without a descriptor (`is_open()` is
    /// `false`) instead of failing construction; `on_event` then reports
    /// `SystemError`, so the error stays visible through the sink contract.
    ///
    /// @param config Sink configuration: file path, append flag and application
    ///        name (truncated to 63 bytes in a fixed buffer).
    /// @note Spec `metrics/metric-sinks`, requirement "Metric batches carry the
    ///       application name".
    explicit JsonFileMetricSink(const JsonFileMetricSinkConfig& config) noexcept
        : fd_(core::sink_io::open_output(config.path, config.append)) {
        const std::size_t take = config.app_name.size() < 63 ? config.app_name.size() : 63;
        for (std::size_t i = 0; i < take; ++i) {
            app_[i] = config.app_name[i];
        }
        app_len_ = take;
        boot_token_ = chrono::current_boot_token();
        static_cast<void>(chrono::format_boot_token(boot_token_, boot_text_));
    }

    /// @brief Copy construction is deleted: the sink owns a descriptor.
    JsonFileMetricSink(const JsonFileMetricSink&) = delete;
    /// @brief Copy assignment is deleted: the sink owns a descriptor.
    JsonFileMetricSink& operator=(const JsonFileMetricSink&) = delete;

    /// @brief Move-construct, transferring the descriptor and disarming the source.
    ///
    /// The source is left with `fd == -1` so neither destructor can double-close
    /// (design D3).
    ///
    /// @param other Sink to move from; left disarmed but otherwise intact.
    JsonFileMetricSink(JsonFileMetricSink&& other) noexcept
        : fd_(other.fd_), app_len_(other.app_len_), boot_token_(other.boot_token_) {
        std::memcpy(app_, other.app_, sizeof(app_));
        std::memcpy(boot_text_, other.boot_text_, sizeof(boot_text_));
        other.fd_ = -1;
    }

    /// @brief Move-assign, closing this sink's descriptor before taking the other's.
    ///
    /// @param other Sink to move from; left closed so it cannot close the
    ///        transferred descriptor.
    /// @return Reference to this sink.
    JsonFileMetricSink& operator=(JsonFileMetricSink&& other) noexcept {
        if (this != &other) {
            if (fd_ >= 0) {
                ::close(fd_);
            }
            app_len_ = other.app_len_;
            std::memcpy(app_, other.app_, sizeof(app_));
            boot_token_ = other.boot_token_;
            std::memcpy(boot_text_, other.boot_text_, sizeof(boot_text_));
            fd_ = other.fd_;
            other.fd_ = -1;
        }
        return *this;
    }

    /// @brief Close the owned descriptor when it is still open.
    ~JsonFileMetricSink() {
        if (fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
        }
    }

    /// @brief Write one batch as a single JSON line.
    ///
    /// Renders `timestamp`, `app` and the `records` array into the fixed
    /// scratch buffer and writes it with one `write_all`; a rendering that does
    /// not fit is discarded whole (no partial line) and counted.
    ///
    /// @param batch Snapshot harvested by the provider; `records` may be null.
    /// @return Success, `core::ErrorCode::SystemError` when the descriptor is
    ///         closed or the write fails, or `core::ErrorCode::BufferFull` when
    ///         the rendered line exceeds `json_scratch_capacity`.
    /// @note Spec `metrics/metric-sinks`, requirement "JSON-lines file sink"
    ///       and scenario "Scratch overflow discards the batch and counts
    ///       it"; the callback stays allocation-free.
    [[nodiscard]] core::Status on_event(const MetricBatchSnapshot& batch) noexcept {
        if (fd_ < 0) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        // The canonical instant is authoritative; UTC comes from the published
        // time base and is never sampled by the sink.
        const std::uint64_t mono = batch.stamp.nanoseconds();
        const std::optional<std::int64_t> utc =
            chrono::TimeBaseClock::utc_from_canonical(static_cast<std::int64_t>(mono));
        core::FixedWriter writer{scratch_, json_scratch_capacity};
        static_cast<void>(writer.append_sv("{\"timestamp\":"));
        if (utc.has_value()) {
            // UTC ISO-8601 stamp of this collection window.
            char stamp[31];
            chrono::format_utc_iso8601_ns(*utc, stamp);
            static_cast<void>(writer.append_char('"'));
            static_cast<void>(writer.append_sv(std::string_view(stamp, 30U)));
            static_cast<void>(writer.append_char('"'));
        } else {
            static_cast<void>(writer.append_sv("null"));
        }
        static_cast<void>(writer.append_sv(",\"mono_ns\":"));
        static_cast<void>(writer.append_u64(mono));
        static_cast<void>(writer.append_sv(",\"boot\":\""));
        static_cast<void>(
            writer.append_sv(std::string_view(boot_text_, chrono::boot_token_text_size)));
        static_cast<void>(writer.append_sv("\",\"app\":\""));
        static_cast<void>(writer.append_escaped(std::string_view(app_, app_len_)));
        static_cast<void>(writer.append_sv("\",\"omitted_count\":"));
        static_cast<void>(writer.append_u64(batch.omitted_count));
        static_cast<void>(writer.append_sv(",\"records\":["));
        for (std::uint32_t i = 0; i < batch.record_count; ++i) {
            if (batch.records == nullptr) {
                break;
            }
            if (i > 0U) {
                static_cast<void>(writer.append_char(','));
            }
            render_record(writer, batch.records[i]);
        }
        static_cast<void>(writer.append_sv("]}\n"));
        if (!writer.ok()) {
            // The batch does not fit the scratch: nothing partial is
            // written, and the loss is visible (spec metric-sinks
            // "Scratch overflow discards the batch and counts it" —
            // analysis #17).
            ++discarded_batches_;
            return std::unexpected(core::ErrorCode::BufferFull);
        }
        if (!core::sink_io::write_all(fd_, scratch_, writer.size()).has_value()) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        return {};
    }

    /// @brief Push buffered data to stable storage with `fsync`.
    ///
    /// @return Success, or `core::ErrorCode::SystemError` when the descriptor is
    ///         closed or `fsync` fails.
    /// @note Spec `metrics/metric-sinks`, requirement "JSON-lines file sink".
    [[nodiscard]] core::Status flush() noexcept {
        if (fd_ < 0) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        if (!core::sink_io::fsync_fd(fd_).has_value()) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        return {};
    }

    /// @brief Render the diagnostic string, including descriptor and discard count.
    ///
    /// @return `"JsonFileMetricSink(fd=<n>, discarded_batches=<n>)"`; allocates,
    ///         cold path only.
    /// @note Spec `metrics/metric-sinks`, scenario "Scratch overflow discards
    ///       the batch and counts it"; project mandate 9 (`to_string`).
    [[nodiscard]] std::string to_string() const {
        return "JsonFileMetricSink(fd=" + std::to_string(fd_) +
               ", discarded_batches=" + std::to_string(discarded_batches_) + ")";
    }

    /// @brief Report whether construction succeeded in opening the file.
    ///
    /// @return `true` when the descriptor is valid.
    [[nodiscard]] bool is_open() const noexcept { return fd_ >= 0; }

private:
    /// @brief Append a gauge double, keeping its type visible in the JSON text.
    ///
    /// `std::to_chars` writes the shortest round-trip form, so a whole-number
    /// double (`5.0`) would render as `5` and read back as an integer. Appending
    /// `.0` when the text has no `.`, `e` or `E` keeps the JSON number a float
    /// while every other value stays shortest. Histogram and statistics doubles
    /// keep `append_double`: their field names already imply `double`.
    ///
    /// @param writer Bounds-checked scratch writer.
    /// @param value Gauge value to render.
    /// @note Spec `metrics/metric-sinks`, scenario "Double gauge preserves its
    ///       type".
    static void append_gauge_double(core::FixedWriter& writer, double value) noexcept {
        char digits[40];
        const auto result = std::to_chars(digits, digits + sizeof(digits), value);
        if (result.ec != std::errc{}) {
            static_cast<void>(writer.append_double(value));
            return;
        }
        const std::string_view text(digits, static_cast<std::size_t>(result.ptr - digits));
        static_cast<void>(writer.append_sv(text));
        if (text.find_first_of(".eE") == std::string_view::npos) {
            static_cast<void>(writer.append_sv(".0"));
        }
    }

    /// @brief Render one record as a JSON object (no surrounding comma).
    ///
    /// Keeps the record schema in one place so every kind carries the same
    /// identity, policy, and payload fields.
    ///
    /// @param writer Bounds-checked scratch writer.
    /// @param record Record to render.
    /// @note Spec `metrics/metric-sinks`, requirement "JSON-file records carry
    ///       the complete metric payload".
    static void render_labels(core::FixedWriter& writer,
                              const contracts::MetricLabels& labels) noexcept {
        static_cast<void>(writer.append_sv("["));
        for (std::size_t i = 0U; i < labels.count && i < contracts::max_metric_labels; ++i) {
            if (i > 0U) {
                static_cast<void>(writer.append_char(','));
            }
            static_cast<void>(writer.append_sv("{\"key\":\""));
            static_cast<void>(writer.append_escaped(labels.key(i)));
            static_cast<void>(writer.append_sv("\",\"value\":\""));
            static_cast<void>(writer.append_escaped(labels.value(i)));
            static_cast<void>(writer.append_sv("\"}"));
        }
        static_cast<void>(writer.append_sv("]"));
    }

    static void render_record(core::FixedWriter& writer, const MetricRecord& record) noexcept {
        static_cast<void>(writer.append_sv("{\"meter\":\""));
        static_cast<void>(writer.append_escaped(detail::view_name(record.identity.meter_name)));
        static_cast<void>(writer.append_sv("\",\"version\":\""));
        static_cast<void>(writer.append_escaped(detail::view_name(record.identity.meter_version)));
        static_cast<void>(writer.append_sv("\",\"metric\":\""));
        static_cast<void>(writer.append_escaped(detail::view_name(record.identity.metric_name)));
        const std::string_view unit = detail::view_name(record.identity.unit);
        if (!unit.empty()) {
            static_cast<void>(writer.append_sv("\",\"unit\":\""));
            static_cast<void>(writer.append_escaped(unit));
        }
        static_cast<void>(writer.append_sv("\",\"labels\":"));
        render_labels(writer, record.identity.labels);
        static_cast<void>(writer.append_sv(",\"kind\":\""));
        static_cast<void>(writer.append_escaped(metrics::to_string(record.kind)));
        static_cast<void>(writer.append_sv("\",\"concurrency\":\""));
        static_cast<void>(writer.append_escaped(metrics::to_string(record.concurrency)));
        static_cast<void>(writer.append_sv("\",\"access\":\""));
        static_cast<void>(writer.append_escaped(metrics::to_string(record.access)));
        static_cast<void>(writer.append_sv("\",\"reset\":\""));
        static_cast<void>(writer.append_escaped(metrics::to_string(record.reset)));
        static_cast<void>(writer.append_sv("\",\"validity\":\""));
        static_cast<void>(writer.append_escaped(metrics::to_string(record.validity)));
        static_cast<void>(writer.append_sv("\",\"gap_reason\":\""));
        static_cast<void>(writer.append_escaped(metrics::to_string(record.gap_reason)));
        static_cast<void>(writer.append_sv("\",\"gap_start_ns\":"));
        static_cast<void>(writer.append_u64(record.gap_start_ns));
        static_cast<void>(writer.append_sv(",\"gap_end_ns\":"));
        static_cast<void>(writer.append_u64(record.gap_end_ns));
        static_cast<void>(writer.append_sv(",\"lost_count\":"));
        static_cast<void>(writer.append_u64(record.lost_count));
        switch (record.kind) {
            case MetricKind::Counter:
                static_cast<void>(writer.append_sv(",\"value\":"));
                static_cast<void>(writer.append_u64(record.scalar.counter));
                break;
            case MetricKind::Gauge:
                static_cast<void>(writer.append_sv(",\"value\":"));
                if (record.scalar.is_double) {
                    append_gauge_double(writer, record.scalar.gauge_double);
                } else {
                    static_cast<void>(writer.append_i64(record.scalar.gauge_int));
                }
                break;
            case MetricKind::ObservableCounter:
                static_cast<void>(writer.append_sv(",\"is_double\":"));
                static_cast<void>(writer.append_sv(record.scalar.is_double ? "true" : "false"));
                static_cast<void>(writer.append_sv(",\"value\":"));
                if (record.scalar.is_double) {
                    append_gauge_double(writer, record.scalar.gauge_double);
                } else {
                    static_cast<void>(writer.append_u64(record.scalar.counter));
                }
                break;
            case MetricKind::DescriptiveStatistics:
                static_cast<void>(writer.append_sv(",\"count\":"));
                static_cast<void>(writer.append_u64(record.statistics.count));
                static_cast<void>(writer.append_sv(",\"min\":"));
                static_cast<void>(writer.append_double(record.statistics.min));
                static_cast<void>(writer.append_sv(",\"max\":"));
                static_cast<void>(writer.append_double(record.statistics.max));
                static_cast<void>(writer.append_sv(",\"mean\":"));
                static_cast<void>(writer.append_double(record.statistics.mean));
                static_cast<void>(writer.append_sv(",\"std\":"));
                static_cast<void>(writer.append_double(record.statistics.stddev));
                static_cast<void>(writer.append_sv(",\"ignored_samples\":"));
                static_cast<void>(writer.append_u64(record.statistics.ignored_samples));
                static_cast<void>(writer.append_sv(",\"dropped_samples\":"));
                static_cast<void>(writer.append_u64(record.statistics.dropped_samples));
                static_cast<void>(writer.append_sv(",\"last_value\":"));
                static_cast<void>(writer.append_double(record.statistics.last_value));
                break;
            case MetricKind::State:
                static_cast<void>(writer.append_sv(",\"value\":\""));
                static_cast<void>(writer.append_escaped(detail::view_name(record.state.value)));
                static_cast<void>(writer.append_sv("\""));
                break;
            default:
                // A caller-supplied record could claim more buckets than the
                // snapshot arrays hold; clamp before indexing, exactly like the
                // canonical `to_json` reader.
                {
                    const std::uint32_t bucket_count = std::min<std::uint32_t>(
                        record.histogram.bucket_count,
                        static_cast<std::uint32_t>(metrics::max_snapshot_buckets));
                    static_cast<void>(writer.append_sv(",\"count\":"));
                    static_cast<void>(writer.append_u64(record.histogram.count));
                    static_cast<void>(writer.append_sv(",\"sum\":"));
                    static_cast<void>(writer.append_double(record.histogram.sum));
                    static_cast<void>(writer.append_sv(",\"min\":"));
                    static_cast<void>(writer.append_double(record.histogram.min));
                    static_cast<void>(writer.append_sv(",\"max\":"));
                    static_cast<void>(writer.append_double(record.histogram.max));
                    static_cast<void>(writer.append_sv(",\"p50\":"));
                    static_cast<void>(writer.append_double(record.histogram.p50));
                    static_cast<void>(writer.append_sv(",\"p90\":"));
                    static_cast<void>(writer.append_double(record.histogram.p90));
                    static_cast<void>(writer.append_sv(",\"p99\":"));
                    static_cast<void>(writer.append_double(record.histogram.p99));
                    static_cast<void>(writer.append_sv(",\"p999\":"));
                    static_cast<void>(writer.append_double(record.histogram.p999));
                    static_cast<void>(writer.append_sv(",\"ignored_samples\":"));
                    static_cast<void>(writer.append_u64(record.histogram.ignored_samples));
                    static_cast<void>(writer.append_sv(",\"zero_count\":"));
                    static_cast<void>(writer.append_u64(record.histogram.zero_count));
                    static_cast<void>(writer.append_sv(",\"effective_scale\":"));
                    static_cast<void>(writer.append_i64(record.histogram.effective_scale));
                    static_cast<void>(writer.append_sv(",\"configured_scale\":"));
                    static_cast<void>(writer.append_i64(record.histogram.configured_scale));
                    static_cast<void>(writer.append_sv(",\"bucket_count\":"));
                    static_cast<void>(writer.append_u64(bucket_count));
                    static_cast<void>(writer.append_sv(",\"buckets_lower\":["));
                    for (std::uint32_t bucket = 0; bucket < bucket_count; ++bucket) {
                        if (bucket > 0U) {
                            static_cast<void>(writer.append_char(','));
                        }
                        static_cast<void>(
                            writer.append_double(record.histogram.buckets_lower[bucket]));
                    }
                    static_cast<void>(writer.append_sv("],\"buckets_count\":["));
                    for (std::uint32_t bucket = 0; bucket < bucket_count; ++bucket) {
                        if (bucket > 0U) {
                            static_cast<void>(writer.append_char(','));
                        }
                        static_cast<void>(
                            writer.append_u64(record.histogram.buckets_count[bucket]));
                    }
                    static_cast<void>(writer.append_char(']'));
                }
                break;
        }
        static_cast<void>(writer.append_char('}'));
    }

    /// @brief Scratch size for one metric batch line — 64 KiB (design D13).
    ///
    /// A batch can carry every counter, gauge and histogram of one harvest
    /// window. A complete histogram record carries its 256 edges and 256
    /// counts. A rendering that does not fit is a counted, whole-batch loss.
    static constexpr std::size_t json_scratch_capacity = 65536;

    int fd_{-1};
    std::size_t discarded_batches_{0}; ///< batches over the JSON scratch (P2-18)
    char app_[64]{};
    std::size_t app_len_{0};
    std::uint64_t boot_token_{0};                         ///< kernel boot token of this process
    char boot_text_[chrono::boot_token_text_size + 1U]{}; ///< 16-hex boot token
    char scratch_[json_scratch_capacity]{};
};

/// @brief Free `to_string` helper mirroring the member function.
///
/// @param sink Sink to describe.
/// @return The same text as `JsonFileMetricSink::to_string`.
/// @note Spec `metrics/metric-sinks`, requirement "JSON-lines file sink";
///       project mandate 9.
[[nodiscard]] inline std::string to_string(const JsonFileMetricSink& sink) {
    return sink.to_string();
}

/// @brief Serialize the file-sink configuration.
///
/// Declarations only: bodies live in `json_file_metric_sink.cpp`.
///
/// @param j Destination JSON value.
/// @param config Configuration to serialize (path, append flag, app name).
/// @note Spec `metrics/metric-sinks`, requirement "File sink configuration
///       serialization"; project mandate 10 (JSON).
void to_json(nlohmann::json& j, const JsonFileMetricSinkConfig& config);

/// @brief Restore the file-sink configuration from JSON; never throws.
///
/// Declarations only: bodies live in `json_file_metric_sink.cpp`.
///
/// @param j Source JSON value.
/// @param out Configuration to update; malformed fields are left unchanged.
/// @note Spec `metrics/metric-sinks`, requirement "File sink configuration
///       serialization"; must stay non-throwing under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, JsonFileMetricSinkConfig& out) noexcept;

/// @brief Serialize the sink itself as diagnostic JSON.
///
/// The sink is deliberately not deserializable: rebinding it opens a file, which
/// is a construction-time action, not a deserialization.
///
/// @param j Destination JSON value.
/// @param sink Sink to describe.
/// @note Spec `metrics/metric-sinks`, requirement "File sink configuration
///       serialization"; project mandate 10 (JSON).
void to_json(nlohmann::json& j, const JsonFileMetricSink& sink);

static_assert(concepts::MetricSink<JsonFileMetricSink>,
              "JsonFileMetricSink must satisfy the sink contract");

} // namespace nexigen::metrics

/// @brief `std::formatter` for the file sink; renders its diagnostic string.
///
/// @note Spec `metrics/metric-sinks`, requirement "JSON-lines file sink";
///       project mandate 11 (`std::formatter`).
template <>
struct std::formatter<nexigen::metrics::JsonFileMetricSink> : std::formatter<std::string_view> {
    /// @brief Write the sink's `to_string` text through the string formatter.
    ///
    /// @tparam Ctx Formatting context type supplied by `std::format`.
    /// @param sink Sink being formatted.
    /// @param ctx Destination formatting context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::metrics::JsonFileMetricSink& sink, Ctx& ctx) const {
        const std::string text = sink.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
