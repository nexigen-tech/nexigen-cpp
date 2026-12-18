/// @file canview_ui_state.hpp
/// @brief Private shared state and cross-TU declarations for the canview GUI.
///
/// This header is private to `tools/nexigen-canview/ui/` and is never installed.
/// It holds the complete `UiState` layout shared by the decomposed UI
/// translation units and declares only the helpers that cross a module seam.
/// The public `canview_window.hpp` surface (`run_gui`) is unchanged.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <nexigen/viewer/resource_guard.hpp>

#include "can_view.hpp"
#include "can_view_model.hpp"
#include "can_record_ring.hpp"
#include "canview_config.hpp"
#include "cli.hpp"
#include "record_source.hpp"

#include "backend/capture_thread.hpp"
#include "bit_activity.hpp"
#include "budget.hpp"
#include "can_open_stats.hpp"
#include "canopen/canopen_reindex.hpp"
#include "co_summary_ring.hpp"
#include "heatmap.hpp"
#include "overwrite_key.hpp"
#include "overwrite_table.hpp"
#include "session_export.hpp"
#include "session_import.hpp"
#include "session_replay.hpp"
#include "time_presenter.hpp"
#include "view_channel.hpp"

#include <nexigen/canopen/decode/canopen_decoder.hpp>
#include <nexigen/canopen/decode/canopen_registry.hpp>
#include <nexigen/canopen/decode/eds_library.hpp>
#include <nexigen/canopen/decode/router_bindings.hpp>

#include <nexigen/chrono/time_base_clock.hpp>

namespace nexigen::canview {

using canopen::decode::CanOpenDecoder;
using canopen::decode::CanOpenRegistry;
using canopen::decode::CoDecoded;
using canopen::decode::CoDecodeStatus;
using canopen::decode::CoService;
using canopen::decode::CobIdRouter;
using canopen::decode::collect_bindings;
using canopen::decode::EdsDictionary;
using canopen::decode::EdsLibrary;
using canopen::decode::EdsLoadResult;
using canopen::decode::NmtState;
using canopen::decode::NodeColourMode;
using canopen::decode::NodeBinding;
using canopen::decode::rebuild_router;

struct UiState {
    struct LiveStatus {
        bool seen{false};                              ///< Whether a status sample arrived.
        nexigen::wire::can::CanChannelStatus status{}; ///< Latest driver snapshot.
    };

    std::unique_ptr<CanRecordRing> ring{};
    std::unique_ptr<RingRecordSource> source{};
    std::unique_ptr<CanViewModel> model{};
    std::unique_ptr<CaptureThread> capture{};
    OverwriteTable overwrite{};
    HeatmapWindow heatmap{};
    BitActivity bit_activity{};
    TimeContext time{};
    std::string status{"ready"};
    std::uint64_t last_heatmap_ns{0};
    std::uint16_t heatmap_channel{1};
    bool dock_built{false};
    bool layout_needs_build{false};
    bool splash_done{false};
    bool clone_modal{false};
    bool clone_paused{false};
    char clone_title[96]{};
    bool rename_modal{false};
    char rename_title[96]{};
    CloneOptions clone_options{};
    std::optional<std::uint32_t> focus_request{};
    bool show_configure{false};
    viewer::ResourceGuard guard{};
    std::uint64_t last_cpu_ns{0};
    std::uint64_t last_rate_count{0};
    std::uint64_t last_rate_time{0};
    MemoryPlan plan{};
    std::uint64_t rejected{0};
    std::unique_ptr<EdsLibrary> eds_library{};
    std::unique_ptr<CanOpenRegistry> registry{};
    const CobIdRouter* router{nullptr};
    std::unique_ptr<CanOpenDecoder> decoder{};
    std::unique_ptr<CoSummaryRing> summary{};
    CanOpenStats canopen_stats{};
    std::uint32_t filter_synced_id{0};
    char filter_text[96]{};
    char filter_id[24]{};
    char filter_mask[24]{"7ff"};
    bool filter_errors{false};
    bool filter_idle{false};
    bool filter_gaps{true};
    std::uint8_t filter_origin_mask{0x07};
    char find_text[96]{};
    std::vector<OverwriteKey> overwrite_matches{};
    std::size_t overwrite_cursor{0};
    std::optional<OverwriteKey> overwrite_anchor{};
    std::unique_ptr<AsyncExportWriter> export_writer{};
    std::vector<std::uint64_t> export_seqs{};
    std::size_t export_cursor{0};
    std::uint64_t export_skipped{0};
    std::uint64_t export_total{0};
    std::uint64_t export_previous_hw{0};
    std::uint64_t export_local_seq{0};
    std::uint16_t export_previous_channel{0};
    bool export_has_previous{false};
    std::unique_ptr<CanOpenRegistry> export_registry{};
    const CobIdRouter* export_router{nullptr};
    std::unique_ptr<CanOpenDecoder> export_decoder{};
    char export_path[256]{"/tmp/canview-export.jsonl"};
    int export_format{0};
    std::uint64_t boot_token{1};
    std::unique_ptr<CanOpenReindexer> reindexer{};
    char eds_channel[16]{};
    char eds_node[16]{};
    char eds_path[256]{};
    bool focus_find{false};
    std::optional<std::uint64_t> hovered_seq{};
    std::optional<std::size_t> scroll_request{};
    std::optional<std::uint32_t> close_view{};
    std::unique_ptr<OfflineCanopen> offline{};
    std::optional<ImportResult> import_result{};
    std::unordered_map<std::uint64_t, std::size_t> offline_index{};
    char import_path[256]{};
    std::future<ImportResult> import_future{};
    std::atomic<bool> import_cancel{false};
    bool import_running{false};
    bool show_import{false};
    std::string import_banner{};
    bool import_banner_warning{false};
    std::vector<std::string> eds_diagnostics{};
    std::vector<CanViewChannel> channels{};
    std::array<LiveStatus, 32> live_status{};
    bool bind_confirm{false};
    std::uint16_t bind_channel{0};
    std::uint8_t bind_node{0};
    std::string bind_path{};
    bool shared_time_warning{false};
    std::string clone_summary{};
};

/// @brief Shared stop flag set by termination signals and read by the loop.
extern std::atomic<bool> g_stop;

/// @brief Signal handler that requests a graceful workspace shutdown.
void on_signal(int signal);

/// @brief Process CPU time in nanoseconds (cold status sampling).
[[nodiscard]] std::uint64_t process_cpu_ns();

/// @brief Monotonic steady-clock time in nanoseconds.
[[nodiscard]] std::uint64_t monotonic_ns();

/// @brief Configured channel name, or `"?"` when the id is unknown.
[[nodiscard]] const char* channel_name(const std::vector<CanViewChannel>& channels,
                                       std::uint16_t channel_id);

/// @brief Render packed record flags for the trace table.
[[nodiscard]] std::string flags_text(std::uint8_t meta);

// --- canview_core.cpp seams ---
void ingest_ingress(UiState& state, std::uint64_t now_ns);
void refresh_registry_views(UiState& state);
bool initialize(UiState& state, const CliOptions& options, const CanViewConfig& config);
int run_model_script(const CliOptions& options, UiState& state);

// --- canview_session.cpp seams ---
void merge_import_channels(UiState& state, const ImportResult& imported);
void observe_time(UiState& state);
void rebuild_overwrite(UiState& state);
void start_import(UiState& state);
void pump_import(UiState& state);
void pump_export(UiState& state);
void export_selected_keys(UiState& state, bool all_frames);
void export_trace_selection(UiState& state, const CanView& view);

// --- canview_config_ui.cpp seams ---
[[nodiscard]] std::string view_window_label(const CanView& view);
void open_clone_modal(UiState& state, const CanView& view, bool paused);
void open_rename_modal(UiState& state, const CanView& view);
void draw_toolbar(UiState& state, const CanViewConfig& config, const CliOptions& options);
void pump_find(CanView& view);
void draw_channels(UiState& state, const CanViewConfig& config);

// --- canview_trace_ui.cpp seams ---
void check_shared_timebase(UiState& state);
[[nodiscard]] std::string trace_record_text(const UiState& state, const CanRecordView& record);
void request_scroll(UiState& state, CanView& view, std::size_t order);
void draw_trace(UiState& state, CanView& view, const CanViewConfig& config);
[[nodiscard]] bool overwrite_row_visible(const UiState& state, const CanView& view,
                                         const OverwriteRow& row);
void draw_overwrite(UiState& state, CanView& view);

// --- canview_views_ui.cpp seams ---
void draw_view(UiState& state, CanView& view, const CanViewConfig& config);
void draw_inspector(UiState& state);
void draw_status(UiState& state, const CanViewConfig& config);
void draw_heatmap(UiState& state, const CanViewConfig& config);

// --- canview_modals_ui.cpp seams ---
void draw_clone_modal(UiState& state);
void draw_rename_modal(UiState& state);
void handle_hotkeys(UiState& state);

} // namespace nexigen::canview
