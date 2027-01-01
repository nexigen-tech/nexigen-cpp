// Shared declarations and helpers for the split recorder test translation units.
#pragma once

#include <type_traits>
#include <bit>
#include <atomic>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <span>
#include <string>
#include <system_error>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/recorder/dataset_info.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/recorder/schema_declare.hpp>
#include <nexigen/recorder/config_loader.hpp>
#include <nexigen/recorder/export_selection.hpp>
#include <nexigen/recorder/payload_decoder.hpp>
#include <nexigen/core/integrity/sha256.hpp>
#include <nexigen/core/integrity/crc32c.hpp>
#include <nexigen/recorder/event_gap_tracker.hpp>
#include <nexigen/recorder/recorder_daemon_config.hpp>
#include <nexigen/recorder/recorder_state.hpp>
#include <nexigen/recorder/recorder_status.hpp>
#include <nexigen/recorder/session_manifest.hpp>
#include <nexigen/recorder/session_reader.hpp>
#include <nexigen/recorder/session_writer.hpp>
#include <nexigen/recorder/time_base_resolver.hpp>
#include <nexigen/recorder/time_base_session_bridge.hpp>
#include <nexigen/tracing/span_frame.hpp>
#include <nexigen/recorder/wire_types.hpp>

extern std::atomic<bool> g_count_allocations;
extern std::atomic<std::size_t> g_allocation_count;
extern int g_checks;
extern int g_failures;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

[[nodiscard]] std::string temp_root();
[[nodiscard]] std::vector<std::uint8_t> json_bytes(const std::string& text);

template <class E> void check_recorder_enum_vocabulary() {
    for (const auto& entry : nexigen::core::EnumTraits<E>::entries) {
        NX_CHECK(nexigen::recorder::to_string(entry.value) == entry.name);
        E parsed{};
        NX_CHECK(nexigen::recorder::from_string(entry.name, parsed));
        NX_CHECK(parsed == entry.value);
        NX_CHECK(std::format("{}", entry.value) == entry.name);
        const nlohmann::json encoded = entry.value;
        E decoded{};
        nexigen::recorder::from_json(encoded, decoded);
        NX_CHECK(decoded == entry.value);
    }
}

void test_wire_layout();
void test_settings_roundtrip();
void verify_manifest_surfaces(const std::string& root,
                              const nexigen::recorder::SessionManifest& live,
                              const nexigen::recorder::SchemaDeclare& log_schema,
                              const nexigen::recorder::SessionManifest& decoded);
void verify_capture_times(const std::vector<nexigen::recorder::VideoFrameRef>& references);
void verify_copied_session(const nexigen::recorder::SessionReader& reader);
void test_write_read_roundtrip();
void test_retention_and_truncation();
void test_verify_footer_diagnostics();
void test_video_gap();
void test_video_rotation_bytes();
void test_video_refs_survive_retention();
void test_crc32c_hardware_matches_table();
void test_index_channel_mask();
void test_low_disk_rotation();
void test_out_of_order_events();
void test_large_video_frame();
void test_encoder_restart_not_gap();
void test_multi_segment_video_refs();
void test_video_declarations_and_epochs();
void test_video_reference_metadata_and_default_off();
void test_video_name_roundtrip_and_hostile_json();
void test_video_gap_payload_contract();
void test_video_every_codec_tag_records();
void test_schema_codegen_contracts();
void test_builtin_frame_descriptors();
void test_builtins_and_config();
void test_torn_every_byte();
void test_shard();
void test_payload_decoder();
void test_payload_decoder_extended();
void test_opaque_channel_decode();
void test_time_sync_record();
void test_publisher_epochs();
void test_segment_only_open();
void test_shard_overflow_gap();
void test_time_base_history();
void test_time_base_session_bridge();
void check_wire_struct_serialization();
void check_declaration_and_manifest_serialization();
void check_dataset_serialization();
void test_recorder_serialization_extended();
void test_config_loader_errors();
void run_writer_video_paths(const nexigen::recorder::StorageSettings& settings,
                            const nexigen::recorder::SchemaDeclare& schema,
                            const nexigen::recorder::ChannelDeclare& channel);
void run_writer_move_and_retention_paths(const std::string& root,
                                         const nexigen::recorder::StorageSettings& settings,
                                         const nexigen::recorder::SchemaDeclare& schema,
                                         const nexigen::recorder::ChannelDeclare& channel,
                                         const std::vector<std::byte>& payload);
void test_session_writer_error_paths();
void test_session_reader_error_paths();
void test_time_base_resolver_edges();
void test_declaration_validation_errors();
void test_payload_decoder_edges();
void test_settings_and_payload_hostile_json();
void test_open_segment_declaration_errors();
void test_reader_video_and_manifest_errors();
void test_export_selection_roundtrip();
[[nodiscard]] std::filesystem::path repository_root();
[[nodiscard]] std::string read_text_file(const std::filesystem::path& path);
void test_steady_state_no_allocation();
void test_record_never_spans_segments();
void test_recorder_storage_boundary();
void test_recorder_daemon_config();
void test_recorder_placement_config();
void test_recorder_status_and_session_helpers();
void test_event_gap_tracker();
void verify_telemetry_log_and_span(const nexigen::recorder::SessionReader& reader,
                                   std::uint32_t log_channel, std::uint32_t trace_channel,
                                   const nexigen::logging::LogFrame& log,
                                   const nexigen::tracing::SpanFrame& span,
                                   const std::string& root);
void verify_telemetry_metric_records(const nexigen::recorder::SessionReader& reader,
                                     std::uint32_t metric_channel);
void verify_telemetry_metric_epochs(const nexigen::recorder::SessionReader& reader,
                                    std::uint32_t metric_channel);
void verify_telemetry_gap_recovery(const std::vector<nexigen::recorder::SchemaDeclare>& builtins,
                                   const std::string& gap_root);
void test_telemetry_capture_contracts();
void test_telemetry_capture_collector_contracts();
void test_recorder_v4_contract();
