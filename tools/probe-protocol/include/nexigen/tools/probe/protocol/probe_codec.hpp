// nexigen::tools::probe::protocol — fixed little-endian framing and payload codecs.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include <nexigen/core/result.hpp>

#include "nexigen/tools/probe/protocol/probe_batch.hpp"
#include "nexigen/tools/probe/protocol/probe_client_list.hpp"
#include "nexigen/tools/probe/protocol/probe_frame_header.hpp"
#include "nexigen/tools/probe/protocol/probe_health_status.hpp"
#include "nexigen/tools/probe/protocol/probe_hello.hpp"
#include "nexigen/tools/probe/protocol/probe_hello_ack.hpp"
#include "nexigen/tools/probe/protocol/probe_message_kind.hpp"
#include "nexigen/tools/probe/protocol/probe_metric_catalog.hpp"
#include "nexigen/tools/probe/protocol/probe_offline_record_header.hpp"
#include "nexigen/tools/probe/protocol/probe_offline_snapshot_header.hpp"
#include "nexigen/tools/probe/protocol/probe_request.hpp"
#include "nexigen/tools/probe/protocol/probe_response.hpp"
#include "nexigen/tools/probe/protocol/probe_value_snapshot.hpp"

namespace nexigen::tools::probe::protocol {

/// @brief Frame magic bytes "NXP1" as little-endian u32.
inline constexpr std::uint32_t probe_frame_magic = 0x3150584EU;
/// @brief Offline snapshot magic bytes "NXPP" as little-endian u32.
inline constexpr std::uint32_t probe_offline_snapshot_magic = 0x5050584EU;
/// @brief Fixed frame header size in bytes.
inline constexpr std::size_t probe_frame_header_size = 32;
/// @brief Supported protocol schema version.
inline constexpr std::uint32_t probe_schema_version = 1;
/// @brief Hard upper bound for one frame payload.
inline constexpr std::uint32_t probe_hard_max_payload_bytes = 65536;
/// @brief Maximum points in one series envelope.
inline constexpr std::size_t probe_max_points_per_envelope = 64;
/// @brief Maximum series in one batch.
inline constexpr std::size_t probe_max_series_per_batch = 8;
/// @brief Frame header flag: resync required.
inline constexpr std::uint16_t probe_frame_flag_resync_required = 1U;
/// @brief Offline snapshot flags.
inline constexpr std::uint32_t probe_offline_flag_complete = 1U;
inline constexpr std::uint32_t probe_offline_flag_limit_truncated = 2U;
inline constexpr std::uint32_t probe_offline_flag_utc_valid = 4U;
/// @brief Encoded size of `ProbeProtocolVersion` in bytes.
inline constexpr std::size_t probe_protocol_version_encoded_size = 4;
/// @brief Encoded size of `ProbeHello` in bytes.
inline constexpr std::size_t probe_hello_encoded_size = 76;
/// @brief Encoded size of `ProbeHelloAck` in bytes.
inline constexpr std::size_t probe_hello_ack_encoded_size = 36;
/// @brief Encoded size of `ProbeRequest` in bytes.
inline constexpr std::size_t probe_request_encoded_size = 329;
/// @brief Encoded size of `ProbeResponse` in bytes.
inline constexpr std::size_t probe_response_encoded_size = 17;
/// @brief Encoded size of `ProbeSourceHealth` in bytes.
inline constexpr std::size_t probe_source_health_encoded_size = 43;
/// @brief Encoded size of `ProbePlacementStatus` in bytes.
inline constexpr std::size_t probe_placement_status_encoded_size = 4;
/// @brief Encoded size of `ProbeResourceLimitsStatus` in bytes.
inline constexpr std::size_t probe_resource_limits_status_encoded_size = 56;
/// @brief Encoded size of `ProbeHealthStatus` in bytes.
inline constexpr std::size_t probe_health_status_encoded_size = 321;
/// @brief Encoded size of `ProbeSeriesLabels` in bytes.
inline constexpr std::size_t probe_series_labels_encoded_size = 328;
/// @brief Encoded size of `ProbeGapMarker` in bytes.
inline constexpr std::size_t probe_gap_marker_encoded_size = 32;
/// @brief Encoded size of `ProbeSeriesEnvelope` in bytes.
inline constexpr std::size_t probe_series_envelope_encoded_size = 2136;
/// @brief Encoded size of `ProbeBatch` in bytes.
inline constexpr std::size_t probe_batch_encoded_size = 17104;
/// @brief Encoded size of `ProbeMetricCatalogEntry` in bytes.
inline constexpr std::size_t probe_metric_catalog_entry_encoded_size = 72;
/// @brief Encoded size of `ProbeMetricCatalog` in bytes.
inline constexpr std::size_t probe_metric_catalog_encoded_size = 4632;
/// @brief Encoded size of `ProbeClientStatus` in bytes.
inline constexpr std::size_t probe_client_status_encoded_size = 176;
/// @brief Encoded size of `ProbeClientList` in bytes.
inline constexpr std::size_t probe_client_list_encoded_size = 2832;
/// @brief Encoded size of `ProbeMetricValue` in bytes.
inline constexpr std::size_t probe_metric_value_encoded_size = 360;
/// @brief Encoded size of `ProbeValueSnapshot` in bytes.
inline constexpr std::size_t probe_value_snapshot_encoded_size = 23064;
/// @brief Encoded size of `ProbeFrameHeader` in bytes.
inline constexpr std::size_t probe_frame_header_encoded_size = 32;
/// @brief Encoded size of `ProbeOfflineSnapshotHeader` in bytes.
inline constexpr std::size_t probe_offline_snapshot_header_encoded_size = 64;
/// @brief Encoded size of `ProbeOfflineRecordHeader` in bytes.
inline constexpr std::size_t probe_offline_record_header_encoded_size = 16;

/// @brief Encode a frame header into `out` (32 bytes).
/// @param out Destination span, at least `probe_frame_header_size` bytes.
/// @param header Header to encode.
/// @param max_payload_bytes Configured payload bound.
/// @return `Ok`, or `InvalidPayload`/`UnsupportedFormat` for invalid fields.
core::Status encode_frame_header(std::span<std::uint8_t> out, const ProbeFrameHeader& header,
                                 std::uint32_t max_payload_bytes) noexcept;

/// @brief Decode a frame header from exact 32 bytes.
/// @param bytes Input bytes.
/// @param max_payload_bytes Configured payload bound.
/// @return Header or typed error.
core::Result<ProbeFrameHeader, ProbeErrorCode>
decode_frame_header(std::span<const std::uint8_t> bytes, std::uint32_t max_payload_bytes) noexcept;

/// @brief Encode a complete frame (header + payload) into `out`.
/// @param out Destination span.
/// @param header Header; `payload_size` is taken from `payload.size()`.
/// @param payload Payload bytes.
/// @param max_payload_bytes Configured payload bound.
/// @return `Ok` or typed error.
core::Status encode_frame(std::span<std::uint8_t> out, const ProbeFrameHeader& header,
                          std::span<const std::uint8_t> payload,
                          std::uint32_t max_payload_bytes) noexcept;

/// @brief Decode one complete frame, bounded by `payload_out`.
/// @param bytes Input bytes (exactly header + payload_size).
/// @param max_payload_bytes Configured payload bound.
/// @param header Destination header.
/// @param payload_out Destination payload buffer.
/// @param payload_size Receives payload size.
/// @return `Ok` or typed error.
core::Status decode_frame(std::span<const std::uint8_t> bytes, std::uint32_t max_payload_bytes,
                          ProbeFrameHeader& header, std::span<std::uint8_t> payload_out,
                          std::size_t& payload_size) noexcept;

/// @brief Encode `ProbeProtocolVersion` into little-endian bytes.
/// @param out Destination span of at least `probe_protocol_version_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_protocol_version(std::span<std::uint8_t> out,
                                           const ProbeProtocolVersion& value) noexcept;

/// @brief Decode `ProbeProtocolVersion` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_protocol_version_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_protocol_version(std::span<const std::uint8_t> bytes,
                                           ProbeProtocolVersion& value) noexcept;

/// @brief Encode `ProbeHello` into little-endian bytes.
/// @param out Destination span of at least `probe_hello_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_hello(std::span<std::uint8_t> out, const ProbeHello& value) noexcept;

/// @brief Decode `ProbeHello` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_hello_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_hello(std::span<const std::uint8_t> bytes, ProbeHello& value) noexcept;

/// @brief Encode `ProbeHelloAck` into little-endian bytes.
/// @param out Destination span of at least `probe_hello_ack_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_hello_ack(std::span<std::uint8_t> out,
                                    const ProbeHelloAck& value) noexcept;

/// @brief Decode `ProbeHelloAck` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_hello_ack_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_hello_ack(std::span<const std::uint8_t> bytes,
                                    ProbeHelloAck& value) noexcept;

/// @brief Encode `ProbeRequest` into little-endian bytes.
/// @param out Destination span of at least `probe_request_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_request(std::span<std::uint8_t> out, const ProbeRequest& value) noexcept;

/// @brief Decode `ProbeRequest` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_request_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_request(std::span<const std::uint8_t> bytes,
                                  ProbeRequest& value) noexcept;

/// @brief Encode `ProbeResponse` into little-endian bytes.
/// @param out Destination span of at least `probe_response_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_response(std::span<std::uint8_t> out,
                                   const ProbeResponse& value) noexcept;

/// @brief Decode `ProbeResponse` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_response_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_response(std::span<const std::uint8_t> bytes,
                                   ProbeResponse& value) noexcept;

/// @brief Encode `ProbeSourceHealth` into little-endian bytes.
/// @param out Destination span of at least `probe_source_health_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_source_health(std::span<std::uint8_t> out,
                                        const ProbeSourceHealth& value) noexcept;

/// @brief Decode `ProbeSourceHealth` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_source_health_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_source_health(std::span<const std::uint8_t> bytes,
                                        ProbeSourceHealth& value) noexcept;

/// @brief Encode `ProbePlacementStatus` into little-endian bytes.
/// @param out Destination span of at least `probe_placement_status_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_placement_status(std::span<std::uint8_t> out,
                                           const ProbePlacementStatus& value) noexcept;

/// @brief Decode `ProbePlacementStatus` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_placement_status_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_placement_status(std::span<const std::uint8_t> bytes,
                                           ProbePlacementStatus& value) noexcept;

/// @brief Encode `ProbeResourceLimitsStatus` into little-endian bytes.
/// @param out Destination span of at least `probe_resource_limits_status_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_resource_limits_status(std::span<std::uint8_t> out,
                                                 const ProbeResourceLimitsStatus& value) noexcept;

/// @brief Decode `ProbeResourceLimitsStatus` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_resource_limits_status_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_resource_limits_status(std::span<const std::uint8_t> bytes,
                                                 ProbeResourceLimitsStatus& value) noexcept;

/// @brief Encode `ProbeHealthStatus` into little-endian bytes.
/// @param out Destination span of at least `probe_health_status_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_health_status(std::span<std::uint8_t> out,
                                        const ProbeHealthStatus& value) noexcept;

/// @brief Decode `ProbeHealthStatus` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_health_status_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_health_status(std::span<const std::uint8_t> bytes,
                                        ProbeHealthStatus& value) noexcept;

/// @brief Encode `ProbeSeriesLabels` into little-endian bytes.
/// @param out Destination span of at least `probe_series_labels_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_series_labels(std::span<std::uint8_t> out,
                                        const ProbeSeriesLabels& value) noexcept;

/// @brief Decode `ProbeSeriesLabels` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_series_labels_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_series_labels(std::span<const std::uint8_t> bytes,
                                        ProbeSeriesLabels& value) noexcept;

/// @brief Encode `ProbeGapMarker` into little-endian bytes.
/// @param out Destination span of at least `probe_gap_marker_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_gap_marker(std::span<std::uint8_t> out,
                                     const ProbeGapMarker& value) noexcept;

/// @brief Decode `ProbeGapMarker` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_gap_marker_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_gap_marker(std::span<const std::uint8_t> bytes,
                                     ProbeGapMarker& value) noexcept;

/// @brief Encode `ProbeSeriesEnvelope` into little-endian bytes.
/// @param out Destination span of at least `probe_series_envelope_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_series_envelope(std::span<std::uint8_t> out,
                                          const ProbeSeriesEnvelope& value) noexcept;

/// @brief Decode `ProbeSeriesEnvelope` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_series_envelope_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_series_envelope(std::span<const std::uint8_t> bytes,
                                          ProbeSeriesEnvelope& value) noexcept;

/// @brief Encode `ProbeBatch` into little-endian bytes.
/// @param out Destination span of at least `probe_batch_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_batch(std::span<std::uint8_t> out, const ProbeBatch& value) noexcept;

/// @brief Decode `ProbeBatch` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_batch_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_batch(std::span<const std::uint8_t> bytes, ProbeBatch& value) noexcept;

/// @brief Encode `ProbeMetricCatalogEntry` into little-endian bytes.
/// @param out Destination span of at least `probe_metric_catalog_entry_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_metric_catalog_entry(std::span<std::uint8_t> out,
                                               const ProbeMetricCatalogEntry& value) noexcept;

/// @brief Decode `ProbeMetricCatalogEntry` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_metric_catalog_entry_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_metric_catalog_entry(std::span<const std::uint8_t> bytes,
                                               ProbeMetricCatalogEntry& value) noexcept;

/// @brief Encode `ProbeMetricCatalog` into little-endian bytes.
/// @param out Destination span of at least `probe_metric_catalog_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_metric_catalog(std::span<std::uint8_t> out,
                                         const ProbeMetricCatalog& value) noexcept;

/// @brief Decode `ProbeMetricCatalog` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_metric_catalog_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_metric_catalog(std::span<const std::uint8_t> bytes,
                                         ProbeMetricCatalog& value) noexcept;

/// @brief Encode `ProbeClientStatus` into little-endian bytes.
/// @param out Destination span of at least `probe_client_status_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_client_status(std::span<std::uint8_t> out,
                                        const ProbeClientStatus& value) noexcept;

/// @brief Decode `ProbeClientStatus` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_client_status_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_client_status(std::span<const std::uint8_t> bytes,
                                        ProbeClientStatus& value) noexcept;

/// @brief Encode `ProbeClientList` into little-endian bytes.
/// @param out Destination span of at least `probe_client_list_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_client_list(std::span<std::uint8_t> out,
                                      const ProbeClientList& value) noexcept;

/// @brief Decode `ProbeClientList` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_client_list_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_client_list(std::span<const std::uint8_t> bytes,
                                      ProbeClientList& value) noexcept;

/// @brief Encode `ProbeMetricValue` into little-endian bytes.
/// @param out Destination span of at least `probe_metric_value_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_metric_value(std::span<std::uint8_t> out,
                                       const ProbeMetricValue& value) noexcept;

/// @brief Decode `ProbeMetricValue` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_metric_value_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_metric_value(std::span<const std::uint8_t> bytes,
                                       ProbeMetricValue& value) noexcept;

/// @brief Encode `ProbeValueSnapshot` into little-endian bytes.
/// @param out Destination span of at least `probe_value_snapshot_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_value_snapshot(std::span<std::uint8_t> out,
                                         const ProbeValueSnapshot& value) noexcept;

/// @brief Decode `ProbeValueSnapshot` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_value_snapshot_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_value_snapshot(std::span<const std::uint8_t> bytes,
                                         ProbeValueSnapshot& value) noexcept;

/// @brief Encode `ProbeFrameHeader` into little-endian bytes.
/// @param out Destination span of at least `probe_frame_header_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_frame_header(std::span<std::uint8_t> out,
                                       const ProbeFrameHeader& value) noexcept;

/// @brief Decode `ProbeFrameHeader` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_frame_header_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_frame_header(std::span<const std::uint8_t> bytes,
                                       ProbeFrameHeader& value) noexcept;

/// @brief Encode `ProbeOfflineSnapshotHeader` into little-endian bytes.
/// @param out Destination span of at least `probe_offline_snapshot_header_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_offline_snapshot_header(std::span<std::uint8_t> out,
                                                  const ProbeOfflineSnapshotHeader& value) noexcept;

/// @brief Decode `ProbeOfflineSnapshotHeader` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_offline_snapshot_header_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_offline_snapshot_header(std::span<const std::uint8_t> bytes,
                                                  ProbeOfflineSnapshotHeader& value) noexcept;

/// @brief Encode `ProbeOfflineRecordHeader` into little-endian bytes.
/// @param out Destination span of at least `probe_offline_record_header_encoded_size` bytes.
/// @param value Value to encode.
/// @return `Ok` or `InvalidArgument`/`InvalidPayload`.
core::Status encode_probe_offline_record_header(std::span<std::uint8_t> out,
                                                const ProbeOfflineRecordHeader& value) noexcept;

/// @brief Decode `ProbeOfflineRecordHeader` from little-endian bytes.
/// @param bytes Input bytes of exactly `probe_offline_record_header_encoded_size` bytes.
/// @param value Destination replaced only on success.
/// @return `Ok` or `InvalidPayload`.
core::Status decode_probe_offline_record_header(std::span<const std::uint8_t> bytes,
                                                ProbeOfflineRecordHeader& value) noexcept;

} // namespace nexigen::tools::probe::protocol
