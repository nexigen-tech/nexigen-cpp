// nexigen::recorder — unit tests (entry point and split-TU support).
#include "recorder_test_support.hpp"

std::atomic<bool> g_count_allocations{false};
std::atomic<std::size_t> g_allocation_count{0};

void* operator new(std::size_t size) {
    void* pointer = std::malloc(size == 0U ? 1U : size);
    if (pointer == nullptr) {
        std::abort();
    }
    if (g_count_allocations.load(std::memory_order_relaxed)) {
        g_allocation_count.fetch_add(1U, std::memory_order_relaxed);
    }
    return pointer;
}

void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete(void* pointer) noexcept {
    std::free(pointer);
}

void operator delete(void* pointer, std::size_t) noexcept {
    std::free(pointer);
}

void operator delete[](void* pointer) noexcept {
    std::free(pointer);
}

void operator delete[](void* pointer, std::size_t) noexcept {
    std::free(pointer);
}

int g_checks = 0;
int g_failures = 0;

[[nodiscard]] std::string temp_root() {
    return "/tmp/nexigen-recorder-tests";
}

[[nodiscard]] std::vector<std::uint8_t> json_bytes(const std::string& text) {
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

int main() {
    test_wire_layout();
    test_settings_roundtrip();
    test_write_read_roundtrip();
    test_retention_and_truncation();
    test_verify_footer_diagnostics();
    test_video_gap();
    test_video_rotation_bytes();
    test_video_refs_survive_retention();
    test_crc32c_hardware_matches_table();
    test_index_channel_mask();
    test_low_disk_rotation();
    test_out_of_order_events();
    test_large_video_frame();
    test_encoder_restart_not_gap();
    test_multi_segment_video_refs();
    test_video_declarations_and_epochs();
    test_video_reference_metadata_and_default_off();
    test_video_name_roundtrip_and_hostile_json();
    test_video_gap_payload_contract();
    test_video_every_codec_tag_records();
    test_builtins_and_config();
    test_builtin_frame_descriptors();
    test_torn_every_byte();
    test_shard();
    test_payload_decoder();
    test_opaque_channel_decode();
    test_publisher_epochs();
    test_segment_only_open();
    test_shard_overflow_gap();
    test_export_selection_roundtrip();
    test_time_sync_record();
    test_time_base_history();
    test_recorder_serialization_extended();
    test_schema_codegen_contracts();
    test_config_loader_errors();
    test_session_writer_error_paths();
    test_session_reader_error_paths();
    test_time_base_resolver_edges();
    test_declaration_validation_errors();
    test_payload_decoder_edges();
    test_settings_and_payload_hostile_json();
    test_open_segment_declaration_errors();
    test_reader_video_and_manifest_errors();
    test_payload_decoder_extended();
    test_time_base_session_bridge();
    test_recorder_daemon_config();
    test_recorder_placement_config();
    test_recorder_status_and_session_helpers();
    test_event_gap_tracker();
    test_telemetry_capture_contracts();
    test_telemetry_capture_collector_contracts();
    test_recorder_v4_contract();
    test_steady_state_no_allocation();
    test_record_never_spans_segments();
    test_recorder_storage_boundary();
    std::printf("recorder tests: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
