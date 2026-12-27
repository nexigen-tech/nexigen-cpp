// Shared harness and helpers for the split logview model test translation units.
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <format>
#include <fstream>
#include <limits>
#include <malloc.h>
#include <string>
#include <string_view>
#include <vector>

#include <sched.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/chrono/civil_time.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/logging/log_frame.hpp>

#include "backend/capture_thread.hpp"
#include "export_writer.hpp"
#include "filter.hpp"
#include "find_state.hpp"
#include "importer.hpp"
#include "json_escape.hpp"
#include "log_view_model.hpp"
#include "logview_config.hpp"
#include "minimap.hpp"
#include "pane_list_test.hpp"
#include "record_ring.hpp"
#include <nexigen/viewer/resource_guard.hpp>
#include "time_formatter.hpp"
#include "ui/logview_window.hpp"
#include "cli.hpp"
#include "ui_actions.hpp"
#include "support/test_time_base.hpp"

using namespace nexigen::core;
using namespace nexigen::logview;
namespace core = nexigen::core;
namespace runtime = nexigen::runtime;
namespace logging = nexigen::logging;

inline int g_checks = 0;
inline int g_failures = 0;

inline void check(bool condition, const char* expression, int line) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL line %d: %s\n", line, expression);
    }
}

#define NX_CHECK(condition) check((condition), #condition, __LINE__)

inline std::string temp_path(std::string_view suffix) {
    return std::string("/tmp/opencode/logview-") + std::to_string(::getpid()) + "-" +
           std::string(suffix);
}

inline logging::LogFrame make_frame(std::uint64_t stamp, std::string_view app, core::LogLevel level,
                                    std::string_view text, std::uint32_t dropped = 0) {
    logging::LogFrame frame{};
    frame.timestamp_ns = stamp;
    frame.log_level = level;
    frame.dropped_counter = dropped;
    frame.thread_id = 7;
    frame.pid = 42;
    const std::size_t app_size = std::min(app.size(), sizeof(frame.app_id));
    std::memcpy(frame.app_id, app.data(), app_size);
    const std::size_t text_size = std::min(text.size(), sizeof(frame.payload));
    std::memcpy(frame.payload, text.data(), text_size);
    frame.payload_size = static_cast<std::uint16_t>(text_size);
    return frame;
}

template <class T> void check_enum(T value) {
    T parsed{};
    NX_CHECK(from_string(to_string(value), parsed));
    NX_CHECK(parsed == value);
    nlohmann::json json = value;
    T from_json_value{};
    from_json(json, from_json_value);
    NX_CHECK(from_json_value == value);
    NX_CHECK(std::format("{}", value) == to_string(value));
}

void suite_cli_options();
void suite_vocabulary();
void suite_app_registry();
void suite_record_ring();
void suite_filter();
void suite_find();
void suite_time();
void suite_time_base();
void suite_colors();
void suite_minimap();
void suite_export_import();
void suite_config();
void suite_resource_guard();
void suite_model();
void suite_scale();
void suite_allocation();
void suite_memory_budget();
void suite_import_session();
void suite_thread_spec();
void suite_views();
void suite_paused_views();
void suite_view_config_defaults();
void suite_snapshot_budget();
void suite_all_reopen();
void suite_clone_options();
void suite_navigation_queries();
void suite_navigation_actions();
void suite_cli_parser();
void suite_creation_and_views();
void suite_no_focus_and_tick();
void suite_filter_find_export_gaps();
