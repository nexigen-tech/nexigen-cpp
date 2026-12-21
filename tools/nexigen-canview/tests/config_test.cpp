// CLI, configuration and status snapshot tests.
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "can_record_ring.hpp"
#include "can_view_model.hpp"
#include "canview_config.hpp"
#include "cli.hpp"
#include <nexigen/canopen/decode/eds_library.hpp>
#include "overwrite_table.hpp"
#include "record_meta.hpp"
#include "session_import.hpp"
#include "status_snapshot.hpp"
#include "suite.hpp"
#include "support/check.hpp"

namespace {

namespace canview = nexigen::canview;
namespace cod = nexigen::canopen::decode;
namespace hwcan = nexigen::wire::can;

canview::CanViewChannel make_channel(std::string name, std::uint16_t id, bool enabled = true) {
    canview::CanViewChannel channel{};
    channel.name = std::move(name);
    channel.channel_id = id;
    channel.enabled = enabled;
    return channel;
}

void test_cli_parser() {
    const char* argv[] = {"canview",
                          "--channel",
                          "powertrain:1",
                          "--eds",
                          "1:2:/tmp/drive.eds",
                          "--views",
                          "2",
                          "--memory-mb",
                          "64",
                          "--shared-timebase",
                          "--time-columns",
                          "both",
                          "--timestamp-mode",
                          "since-session",
                          "--delta-mode",
                          "per-id",
                          "--filter-id",
                          "0x180",
                          "--filter-mask",
                          "0x780",
                          "--filter-text",
                          "abc",
                          "--errors-only",
                          "--show-bus-idle"};
    auto parsed = canview::parse_cli(static_cast<int>(std::size(argv)), const_cast<char**>(argv));
    NX_CHECK(parsed.has_value());
    if (!parsed) {
        return;
    }
    NX_CHECK(parsed->channels.size() == 1U);
    if (!parsed->channels.empty()) {
        NX_CHECK(parsed->channels[0].name == "powertrain");
        NX_CHECK(parsed->channels[0].channel_id == 1U);
        NX_CHECK(parsed->channels[0].enabled);
    }
    NX_CHECK(parsed->eds.size() == 1U);
    if (!parsed->eds.empty()) {
        NX_CHECK(parsed->eds[0].channel_id == 1U);
        NX_CHECK(parsed->eds[0].node_id == 2U);
        NX_CHECK(parsed->eds[0].path == "/tmp/drive.eds");
    }
    NX_CHECK(parsed->view_count == 2U);
    NX_CHECK(parsed->memory_mb == 64U);
    NX_CHECK(parsed->shared_timebase);
    NX_CHECK(parsed->time_columns == canview::TimeColumnMode::Both);
    NX_CHECK(parsed->timestamp_mode == canview::TimestampMode::SinceSessionStart);
    NX_CHECK(parsed->delta_mode == canview::DeltaMode::PerCanId);
    NX_CHECK(parsed->filter_id_given);
    NX_CHECK(parsed->filter_id == 0x180U);
    NX_CHECK(parsed->filter_mask == 0x780U);
    NX_CHECK(parsed->filter_text == "abc");
    NX_CHECK(parsed->errors_only);
    NX_CHECK(parsed->show_bus_idle);

    const char* headless[] = {"canview",    "--offline",  "/tmp/s.jsonl",
                              "--headless", "--json",     "--max-records",
                              "5",          "--mock",     "10",
                              "--soak",     "1",          "--rate",
                              "1000",       "--ui-scale", "2"};
    parsed =
        canview::parse_cli(static_cast<int>(std::size(headless)), const_cast<char**>(headless));
    NX_CHECK(parsed.has_value());
    if (parsed) {
        NX_CHECK(parsed->offline);
        NX_CHECK(parsed->headless);
        NX_CHECK(parsed->json);
        NX_CHECK(parsed->max_records == 5U);
        NX_CHECK(parsed->mock_records == 10U);
        NX_CHECK(parsed->soak_seconds == 1U);
        NX_CHECK(parsed->mock_rate == 1000U);
        NX_CHECK(parsed->ui_scale == 2.0F);
    }

    const char* bad[] = {"canview", "--memory-mb", "8"};
    NX_CHECK(!canview::parse_cli(2, const_cast<char**>(bad)).has_value());
    const char* bad_views[] = {"canview", "--views", "9"};
    NX_CHECK(!canview::parse_cli(3, const_cast<char**>(bad_views)).has_value());
    const char* bad_rate[] = {"canview", "--rate", "0"};
    NX_CHECK(!canview::parse_cli(3, const_cast<char**>(bad_rate)).has_value());
    const char* bad_channel[] = {"canview", "--channel", ":1"};
    NX_CHECK(!canview::parse_cli(3, const_cast<char**>(bad_channel)).has_value());
    const char* bad_option[] = {"canview", "--nope"};
    NX_CHECK(!canview::parse_cli(2, const_cast<char**>(bad_option)).has_value());
}

void test_config_roundtrip() {
    canview::CanViewConfig config{};
    config.channels.push_back(make_channel("powertrain", 1U));
    config.channels.push_back(make_channel("chassis", 2U, false));
    config.memory_mb = 384U;
    config.view_count = 2U;
    config.shared_timebase = true;
    config.filter.set_text("needle");
    config.views =
        nlohmann::json{{"views", nlohmann::json::array({{{"kind", "All"}, {"title", "Saved"}}})}};
    config.defaults.time_columns = canview::TimeColumnMode::Both;
    NX_CHECK(config.validate().has_value());

    const std::string path = "/tmp/opencode/canview-config-test.json";
    NX_CHECK(canview::save_config(path, config).has_value());
    bool corrupted = false;
    const auto loaded = canview::load_config(path, &corrupted);
    NX_CHECK(!corrupted);
    NX_CHECK(loaded.channels.size() == 2U);
    NX_CHECK(loaded.memory_mb == 384U);
    NX_CHECK(loaded.view_count == 2U);
    NX_CHECK(loaded.shared_timebase);
    NX_CHECK(loaded.filter.text == "needle");
    NX_CHECK(loaded.defaults.time_columns == canview::TimeColumnMode::Both);
    NX_CHECK(loaded.views.is_object());
    NX_CHECK(loaded.views["views"].size() == 1U);
    NX_CHECK(!std::ifstream(path + ".tmp").good());

    const nlohmann::json with_unknown = nlohmann::json{
        {"memory_mb", 128},
        {"unknown_field", 42},
        {"channels",
         nlohmann::json::array({{{"name", "one"}, {"channel_id", 1}, {"enabled", true}}})}};
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file << with_unknown.dump();
    }
    const auto tolerant = canview::load_config(path, &corrupted);
    NX_CHECK(!corrupted);
    NX_CHECK(tolerant.memory_mb == 128U);
    NX_CHECK(tolerant.channels.size() == 1U);

    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file << "{not json";
    }
    {
        std::ifstream before(path, std::ios::binary);
        const std::string original((std::istreambuf_iterator<char>(before)),
                                   std::istreambuf_iterator<char>());
        const auto broken = canview::load_config(path, &corrupted);
        NX_CHECK(corrupted);
        NX_CHECK(broken.memory_mb == 256U);
        std::ifstream after(path, std::ios::binary);
        const std::string unchanged((std::istreambuf_iterator<char>(after)),
                                    std::istreambuf_iterator<char>());
        NX_CHECK(original == unchanged);
    }

    static_cast<void>(::setenv("XDG_CONFIG_HOME", "/tmp/opencode/xdg-config", 1));
    NX_CHECK(canview::default_config_path() == "/tmp/opencode/xdg-config/nexigen/canview.json");
    static_cast<void>(::unsetenv("XDG_CONFIG_HOME"));

    canview::CanViewConfig too_many{};
    for (std::uint16_t index = 0U; index < 9U; ++index) {
        too_many.channels.push_back(make_channel("ch" + std::to_string(index), index));
    }
    NX_CHECK(!too_many.validate().has_value());
    canview::CanViewConfig too_many_profiles{};
    for (std::uint16_t index = 0U; index < 33U; ++index) {
        too_many_profiles.channels.push_back(
            make_channel("ch" + std::to_string(index), index, index < 8U));
    }
    NX_CHECK(!too_many_profiles.validate().has_value());
    canview::CanViewConfig duplicate{};
    duplicate.channels.push_back(make_channel("dup", 1U));
    duplicate.channels.push_back(make_channel("dup", 2U));
    NX_CHECK(!duplicate.validate().has_value());

    canview::CliOptions options{};
    options.channels = {make_channel("override", 9U)};
    options.memory_given = true;
    options.memory_mb = 64U;
    options.filter_text = "cli";
    options.filter_id = 0x180U;
    options.filter_id_given = true;
    options.filter_mask = 0x780U;
    options.errors_only = true;
    canview::apply_cli_overrides(config, options);
    NX_CHECK(config.memory_mb == 64U);
    NX_CHECK(config.channels.size() == 1U);
    NX_CHECK(config.channels[0].name == "override");
    NX_CHECK(config.filter.text == "cli");
    NX_CHECK(config.filter.id_filter_active);
    NX_CHECK(config.filter.errors_only);
}

void test_config_paths_and_edges() {
    const char* old_home_raw = std::getenv("HOME");
    const std::string old_home = old_home_raw != nullptr ? old_home_raw : "";
    const bool had_home = old_home_raw != nullptr;
    static_cast<void>(::unsetenv("XDG_CONFIG_HOME"));
    static_cast<void>(::setenv("HOME", "/tmp/opencode/home", 1));
    NX_CHECK(canview::default_config_path() == "/tmp/opencode/home/.config/nexigen/canview.json");
    static_cast<void>(::unsetenv("HOME"));
    NX_CHECK(canview::default_config_path() == "nexigen-canview.json");
    if (had_home) {
        static_cast<void>(::setenv("HOME", old_home.c_str(), 1));
    } else {
        static_cast<void>(::unsetenv("HOME"));
    }

    bool corrupted = true;
    const auto missing =
        canview::load_config("/tmp/opencode/canview-does-not-exist.json", &corrupted);
    NX_CHECK(!corrupted);
    NX_CHECK(missing.memory_mb == 256U);
    const std::string path = "/tmp/opencode/canview-config-edge.json";
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file << "[]";
    }
    const auto array_config = canview::load_config(path, &corrupted);
    NX_CHECK(corrupted);
    NX_CHECK(array_config.memory_mb == 256U);
    static_cast<void>(std::remove(path.c_str()));

    canview::CanViewConfig base{};
    const auto default_views = base.views;
    canview::from_json(nlohmann::json::array(), base);
    canview::from_json(
        nlohmann::json{
            {"memory_mb", "x"}, {"channels", 4}, {"eds", 4}, {"defaults", 4}, {"filter", 4}},
        base);
    NX_CHECK(base.memory_mb == 256U);
    NX_CHECK(base.views == default_views);

    const auto failed_save = canview::save_config("/dev/null/canview.json", base);
    NX_CHECK(!failed_save.has_value());
    NX_CHECK(failed_save.error() == nexigen::core::ErrorCode::SystemError);
    const std::string dir = "/tmp/opencode/canview-save-dir";
    std::error_code error;
    std::filesystem::remove_all(dir, error);
    NX_CHECK(std::filesystem::create_directories(dir, error));
    const auto failed_rename = canview::save_config(dir, base);
    NX_CHECK(!failed_rename.has_value());
    NX_CHECK(failed_rename.error() == nexigen::core::ErrorCode::SystemError);
    std::filesystem::remove_all(dir, error);

    canview::CanViewConfig invalid_name{};
    invalid_name.channels.push_back(make_channel("Bad/Name", 1U));
    NX_CHECK(!invalid_name.validate().has_value());
    canview::CanViewConfig duplicate_id{};
    duplicate_id.channels.push_back(make_channel("ch0", 1U));
    duplicate_id.channels.push_back(make_channel("ch1", 1U));
    NX_CHECK(!duplicate_id.validate().has_value());
    canview::CanViewConfig disabled_duplicate{};
    disabled_duplicate.channels.push_back(make_channel("ch0", 1U, false));
    disabled_duplicate.channels.push_back(make_channel("ch1", 1U, true));
    NX_CHECK(disabled_duplicate.validate().has_value());

    canview::CliOptions options{};
    options.views_given = true;
    options.view_count = 3U;
    options.memory_given = true;
    options.memory_mb = 128U;
    options.shared_given = true;
    options.shared_timebase = true;
    options.columns_given = true;
    options.time_columns = canview::TimeColumnMode::Both;
    options.timestamp_given = true;
    options.timestamp_mode = canview::TimestampMode::SinceSessionStart;
    options.delta_given = true;
    options.delta_mode = canview::DeltaMode::PerCanId;
    options.eds.push_back(canview::SessionEdsBinding{1U, 2U, "Drive", "drive.eds", 7U, 3U});
    canview::apply_cli_overrides(base, options);
    NX_CHECK(base.view_count == 3U && base.memory_mb == 128U);
    NX_CHECK(base.shared_timebase && base.eds.size() == 1U);
    NX_CHECK(base.defaults.time_columns == canview::TimeColumnMode::Both);
    NX_CHECK(base.defaults.timestamp_mode == canview::TimestampMode::SinceSessionStart);
    NX_CHECK(base.defaults.delta_mode == canview::DeltaMode::PerCanId);
    NX_CHECK(!canview::to_string(canview::SessionFormat::Csv).empty());
}

void test_default_workspace() {
    canview::CanViewConfig config{};
    auto ring = canview::CanRecordRing::create(64U);
    NX_CHECK(ring.has_value());
    if (!ring) {
        return;
    }
    canview::CanViewModel model{*ring};
    const auto id =
        model.create_view(canview::ViewKind::All, 0U, 0U, "All channels", config.defaults);
    NX_CHECK(id.has_value());
    if (!id) {
        return;
    }
    canview::CanView* view = model.view(*id);
    NX_CHECK(view != nullptr);
    if (view == nullptr) {
        return;
    }
    // @scenario hw/can/viewer#Default workspace
    NX_CHECK(config.view_count == 1U);
    NX_CHECK(model.live_count() == 1U);
    NX_CHECK(view->live());
    NX_CHECK(!view->paused());
    NX_CHECK(view->kind() == canview::ViewKind::All);
    NX_CHECK(view->title() == "All channels");
}

void test_status_snapshot() {
    auto ring = canview::CanRecordRing::create(1024U);
    NX_CHECK(ring.has_value());
    if (!ring) {
        return;
    }
    hwcan::CanMessage status_frame{};
    status_frame.channel_id = 1U;
    status_frame.can_id = 0x100U;
    status_frame.hardware_timestamp_ns = 100U;
    status_frame.dlc = 1U;
    static_cast<void>(ring->push(status_frame, 0, canview::CanRecordView::no_node,
                                 canview::pack_frame_meta(canview::CanRecordKind::Frame), 0U, 0U));
    hwcan::CanMessage overflow_marker{};
    overflow_marker.channel_id = 1U;
    overflow_marker.hardware_timestamp_ns = 200U;
    const auto overflow_seq =
        ring->push(overflow_marker, 3, canview::CanRecordView::no_node,
                   canview::pack_gap_meta(canview::CanRecordKind::IngressOverflow,
                                          canview::GapReason::IngressOverflow, false),
                   0U, 0U);
    canview::OverwriteTable overwrite;
    overwrite.init(16U);
    cod::EdsLibrary eds;
    canview::CanOpenReindexer reindex;
    cod::CobIdRouter router;
    reindex.begin(*ring, router);
    canview::ImportResult imported{};
    imported.records.resize(3U);
    imported.malformed = 1U;

    canview::CaptureStats capture{};
    capture.active_channels = 2U;
    capture.failed_channels = 1U;
    capture.ingress_size = 4U;
    capture.received = 10U;
    capture.bus_idle = 2U;
    capture.synthetic = 1U;
    capture.overflow = 3U;
    capture.mismatched = 1U;
    capture.duplicates = 2U;
    capture.resets = 1U;
    capture.hardware_gaps = 4U;
    capture.transport_losses = 5U;
    capture.ingress_losses = 6U;
    capture.driver_drops = 7U;
    canview::AsyncExportWriter export_writer;
    std::uint64_t rejected = 9U;

    canview::StatusSources sources{};
    sources.capture = &capture;
    sources.ring = &*ring;
    sources.overwrite = &overwrite;
    sources.eds = &eds;
    sources.reindex = &reindex;
    sources.export_writer = &export_writer;
    sources.import = &imported;
    sources.rejected = &rejected;
    const auto status = canview::collect_status(sources);
    NX_CHECK(status.active_channels == 2U);
    NX_CHECK(status.failed_channels == 1U);
    NX_CHECK(status.ingress_size == 4U);
    NX_CHECK(status.received == 10U);
    NX_CHECK(status.bus_idle == 2U);
    // @scenario hw/can/viewer#Overload is visible
    NX_CHECK(status.synthetic == 1U);
    NX_CHECK(status.overflow == 3U);
    const auto overload_record = ring->find(overflow_seq);
    NX_CHECK(overload_record.has_value());
    if (overload_record.has_value()) {
        NX_CHECK(overload_record->kind() == canview::CanRecordKind::IngressOverflow);
        NX_CHECK(canview::meta_gap_reason(overload_record->meta) ==
                 canview::GapReason::IngressOverflow);
        NX_CHECK(!overload_record->is_frame());
        NX_CHECK(overload_record->gap_count() == 3U);
    }
    NX_CHECK(status.mismatched == 1U);
    NX_CHECK(status.duplicates == 2U);
    NX_CHECK(status.resets == 1U);
    NX_CHECK(status.hardware_gaps == 4U);
    NX_CHECK(status.transport_losses == 5U);
    NX_CHECK(status.ingress_losses == 6U);
    NX_CHECK(status.driver_drops == 7U);
    NX_CHECK(status.export_written == 0U);
    NX_CHECK(status.export_skipped == 0U);
    NX_CHECK(!status.export_active);
    NX_CHECK(status.rejected == 9U);
    // @scenario hw/can/viewer#Rebuild is visible
    NX_CHECK(status.reindex_total == 2U);
    NX_CHECK(status.reindex_scanned == 0U);
    NX_CHECK(status.reindex_active);
    NX_CHECK(status.to_string().find("reindex=0/2 active=true") != std::string::npos);
    NX_CHECK(status.history_capacity == 1024U);
    // @scenario hw/can/viewer#Memory is visible
    NX_CHECK(status.memory_bytes > 0U);
    NX_CHECK(status.memory_bytes == 1024U * canview::CanRecordRing::bytes_per_slot);
    NX_CHECK(status.eds_files == eds.file_count());
    NX_CHECK(status.eds_bytes == eds.total_bytes());
    NX_CHECK(status.to_string().find("memory=") != std::string::npos);
    NX_CHECK(status.to_string().find("eds=0/0 B") != std::string::npos);
    NX_CHECK(status.import_records == 3U);
    NX_CHECK(status.import_malformed == 1U);
    NX_CHECK(!status.to_string().empty());
}

} // namespace

namespace canview_test {

void run_config_tests() {
    test_cli_parser();
    test_config_roundtrip();
    test_config_paths_and_edges();
    test_default_workspace();
    test_status_snapshot();
}

} // namespace canview_test
