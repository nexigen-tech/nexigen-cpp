/// @file logview_ui_tests.cpp
/// @brief Scripted UI-test harness, input/menu/view/focus phases and result printers.
#include "logview_ui_state.hpp"

#include <cstdint>
#include <cstdio>
#include <format>
#include <optional>
#include <string>

#include <imgui.h>
#include <imgui_internal.h>

namespace nexigen::logview {

int run_ui_actions_test(LogViewModel& model, const UiOptions& options) {
    const std::size_t history = model.ring().size();
    const std::size_t visible = model.display_count();
    LogView* focused = model.focused_view();
    if (visible == 0U || focused == nullptr) {
        std::fprintf(stderr, "UI_ACTIONS failed: no visible record\n");
        return 1;
    }
    model.select_only(focused->display_at(0));
    const bool truncated = ui::selected_payload_truncated(model);
    const std::string clipboard = ui::copy_selected(model);
    const bool confirm = ui::open_requires_confirmation(true, history);
    const bool opened =
        !options.open_path.empty() && static_cast<bool>(ui::open_file(model, options.open_path));
    if (opened) {
        while (model.importing()) {
            model.step_import(100000U);
        }
    }
    const bool imported = opened && model.import_stats().imported > 0U;
    std::printf("UI_ACTIONS truncated=%d copy=%zu confirm=%d open=%d imported=%d\n", truncated,
                clipboard.size(), confirm, opened, imported);
    return (truncated && !clipboard.empty() && confirm && imported) ? 0 : 1;
}

nexigen::logging::LogFrame splash_test_frame(std::size_t index) {
    nexigen::logging::LogFrame frame{};
    frame.timestamp_ns = 2'000'000'000ULL + index * 1'000'000ULL;
    constexpr std::string_view app = "Splash";
    for (std::size_t i = 0; i < app.size() && i < sizeof(frame.app_id); ++i) {
        frame.app_id[i] = app[i];
    }
    frame.log_level = nexigen::core::LogLevel::Info;
    frame.thread_id = 7U;
    frame.pid = 7000U;
    const int written = std::snprintf(reinterpret_cast<char*>(frame.payload), sizeof(frame.payload),
                                      "splash record %zu", index);
    frame.payload_size = written > 0 ? static_cast<std::uint16_t>(written) : 0U;
    return frame;
}

ImVec2 rect_center(ImVec2 min, ImVec2 max) {
    return ImVec2((min.x + max.x) * 0.5F, (min.y + max.y) * 0.5F);
}

void inject_ui_input(UiState& state) {
    if (!state.input_test && !state.view_test) {
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    if (state.inject_mouse_pos) {
        io.AddMousePosEvent(state.inject_pos.x, state.inject_pos.y);
        state.inject_mouse_pos = false;
    }
    if (state.inject_mouse_down) {
        io.AddMouseButtonEvent(0, true);
        state.inject_mouse_down = false;
    }
    if (state.inject_mouse_up) {
        io.AddMouseButtonEvent(0, false);
        state.inject_mouse_up = false;
    }
    if (state.inject_right_down) {
        io.AddMouseButtonEvent(1, true);
        state.inject_right_down = false;
    }
    if (state.inject_right_up) {
        io.AddMouseButtonEvent(1, false);
        state.inject_right_up = false;
    }
    if (state.inject_wheel) {
        io.AddMouseWheelEvent(0.0F, state.inject_wheel_y);
        state.inject_wheel = false;
    }
}

bool drive_hover_phases(LogViewModel& model, UiState& state) {
    switch (state.input_phase) {
        case 0:
            if (model.display_count() > 0U && model.focused_view() != nullptr) {
                model.select_only(model.focused_view()->display_at(0));
                state.truncated = ui::selected_payload_truncated(model);
                state.capture_row_rects = true;
                state.input_phase = 1;
            }
            break;
        case 1:
            if (state.row_rect_count >= 3U) {
                state.inject_pos = rect_center(state.row_rect_min[0], state.row_rect_max[0]);
                state.inject_mouse_pos = true;
                state.input_phase = 2;
            }
            break;
        case 2:
            state.inject_pos = rect_center(state.row_rect_min[1], state.row_rect_max[1]);
            state.inject_mouse_pos = true;
            state.input_phase = 3;
            break;
        case 3:
            state.inject_pos = rect_center(state.row_rect_min[2], state.row_rect_max[2]);
            state.inject_mouse_pos = true;
            state.input_phase = 4;
            break;
        default: break;
    }
    return false;
}

bool drive_message_menu(UiState& state) {
    switch (state.input_phase) {
        case 4:
            if (state.id_conflict_detected) {
                std::printf("UI_INPUT conflict=1\n");
                return true;
            }
            state.menu_target_seq = state.row_seqs[0];
            state.menu_open_for_tests = true;
            state.input_phase = 5;
            break;
        case 5:
            state.capture_menu_rects = true;
            state.input_phase = 6;
            break;
        case 6:
            if (state.menu_message_rect_valid) {
                state.inject_pos =
                    rect_center(state.menu_message_rect_min, state.menu_message_rect_max);
                state.inject_mouse_pos = true;
                state.input_phase = 7;
            }
            break;
        case 7:
            state.inject_mouse_down = true;
            state.input_phase = 8;
            break;
        case 8:
            state.inject_mouse_up = true;
            state.input_phase = 9;
            break;
        case 9:
            if (state.menu_message_copied) {
                state.menu_message_rect_valid = false;
                state.menu_record_rect_valid = false;
                state.capture_menu_rects = false;
                state.menu_target_seq = state.row_seqs[0];
                state.menu_open_for_tests = true;
                state.input_phase = 10;
            }
            break;
        default: break;
    }
    return false;
}

bool drive_record_menu(UiState& state) {
    switch (state.input_phase) {
        case 10:
            state.capture_menu_rects = true;
            state.input_phase = 11;
            break;
        case 11:
            if (state.menu_record_rect_valid) {
                state.inject_pos =
                    rect_center(state.menu_record_rect_min, state.menu_record_rect_max);
                state.inject_mouse_pos = true;
                state.input_phase = 12;
            }
            break;
        case 12:
            state.inject_mouse_down = true;
            state.input_phase = 13;
            break;
        case 13:
            state.inject_mouse_up = true;
            state.input_phase = 14;
            break;
        case 14:
            std::printf(
                "UI_INPUT truncated=%d conflict=%d menu_message=%d menu_record=%d layout=%d\n",
                state.truncated, state.id_conflict_detected, state.menu_message_copied,
                state.menu_record_copied, state.layout_loaded);
            return true;
        default: return true;
    }
    return false;
}

bool drive_input_script(LogViewModel& model, UiState& state) {
    if (!state.input_test) {
        return false;
    }
    if (state.input_phase > 0 && ++state.input_phase_frames > 900) {
        std::printf("UI_INPUT stalled phase=%d conflict=%d rows=%zu menu_msg=%d menu_rec=%d\n",
                    state.input_phase, state.id_conflict_detected, state.row_rect_count,
                    state.menu_message_copied, state.menu_record_copied);
        return true;
    }
    if (state.input_phase <= 3) {
        return drive_hover_phases(model, state);
    }
    if (state.input_phase <= 9) {
        return drive_message_menu(state);
    }
    return drive_record_menu(state);
}

void drain_view_rebuilds(LogViewModel& model) {
    for (;;) {
        model.step_filter_rebuilds(1'000'000U);
        bool rebuilding = false;
        for (std::size_t i = 0; i < model.view_count(); ++i) {
            const LogView* view = model.view_at(i);
            rebuilding = rebuilding || (view != nullptr && view->rebuilding());
        }
        if (!rebuilding) {
            return;
        }
    }
}

/// @brief Aggregate of the scripted view-test observations.
struct ViewTestChecks {
    bool live_clone{false};
    bool paused_clone{false};
    bool live_tail{false};
    bool nav_default_on{false};
    bool nav_pause_preserved{false};
    bool levels_isolated{true};
    bool focus_ok{false};
    bool limit_rejected{false};
};

/// @brief Ensure the model has an All view and a free live slot.
///
/// @param model View model to prepare.
/// @return The view count observed before preparing.
std::size_t restore_view_test_layout(LogViewModel& model) {
    const std::size_t restored = model.view_count();
    if (model.view_count() == 0U) {
        static_cast<void>(model.create_view(ViewKind::All, {}));
    }
    if (model.live_view_count() >= kMaxLiveViews) {
        for (std::size_t i = model.view_count(); i > 0U; --i) {
            const LogView* candidate = model.view_at(i - 1U);
            if (candidate != nullptr && candidate->live()) {
                static_cast<void>(model.close_view(candidate->id()));
                break;
            }
        }
    }
    return restored;
}

/// @brief Pick the source name used by the scripted view test.
///
/// @param model View model supplying the application registry.
/// @return The first used application, or `Engine` when none exists.
std::string view_test_source_name(LogViewModel& model) {
    std::string source_name;
    for (std::size_t slot = 0; slot < AppRegistry::capacity; ++slot) {
        const AppSlot& app = model.ring().apps().at(slot);
        if (app.used) {
            source_name = std::string(app.text());
            break;
        }
    }
    if (source_name.empty()) {
        source_name = "Engine";
    }
    return source_name;
}

/// @brief Create the scripted test's source view.
///
/// @param model View model receiving the view.
/// @param source_name Source application name.
/// @return The created view id, or the focused id when creation failed.
ViewId create_view_test_source(LogViewModel& model, const std::string& source_name) {
    ViewId source_id = model.focused_id();
    if (const auto created = model.create_view(ViewKind::Source, source_name); created) {
        source_id = *created;
    }
    return source_id;
}

/// @brief Find the model's All view.
///
/// @param model View model to scan.
/// @return The All view, or `nullptr` when none is open.
LogView* find_all_view(LogViewModel& model) {
    for (std::size_t i = 0; i < model.view_count(); ++i) {
        LogView* candidate = model.view_at(i);
        if (candidate != nullptr && candidate->kind() == ViewKind::All) {
            return candidate;
        }
    }
    return nullptr;
}

/// @brief Free one live slot so the clone checks can create a clone.
///
/// @param model View model to adjust.
/// @param source_id Source view that must stay open.
void free_live_slot_for_clone(LogViewModel& model, ViewId source_id) {
    if (model.live_view_count() < kMaxLiveViews) {
        return;
    }
    for (std::size_t i = model.view_count(); i > 0U; --i) {
        const LogView* candidate = model.view_at(i - 1U);
        if (candidate != nullptr && candidate->live() && candidate->id() != source_id) {
            static_cast<void>(model.close_view(candidate->id()));
            break;
        }
    }
}

/// @brief Run the clone, isolation, focus and live-limit observations.
///
/// @param model View model under test.
/// @param state UI state observed through the per-view UI.
/// @param source_id Source view id.
/// @param source Source view pointer.
/// @param all_view All view used for the level-isolation check.
/// @param checks Receives the observations.
void run_view_test_clones(LogViewModel& model, UiState& state, ViewId source_id, LogView* source,
                          LogView* all_view, ViewTestChecks& checks) {
    free_live_slot_for_clone(model, source_id);
    checks.live_clone = model.clone_view(source_id, CloneMode::Live, CloneOptions{}).has_value();
    if (checks.live_clone) {
        LogView* clone = model.view(model.focused_id());
        checks.live_tail = clone != nullptr && clone->live() && !clone->paused() &&
                           ui_for(state, *clone).auto_scroll;
    }
    checks.paused_clone =
        model.clone_view(source_id, CloneMode::Paused, CloneOptions{}).has_value();
    if (all_view != nullptr) {
        const auto before = all_view->filter().criteria().levels;
        const auto error_level = static_cast<std::size_t>(nexigen::core::LogLevel::Error);
        source->filter().criteria().levels[error_level] =
            !source->filter().criteria().levels[error_level];
        checks.levels_isolated = all_view->filter().criteria().levels == before;
    }
    model.focus_view(source_id);
    checks.focus_ok = model.focused_id() == source_id && model.focused_view() == source;
    int extra = 0;
    while (model.live_view_count() < kMaxLiveViews) {
        const auto created = model.create_view(ViewKind::Source, std::format("UiLimit{}", extra++));
        if (!created) {
            break;
        }
    }
    checks.limit_rejected = !model.create_view(ViewKind::Source, "UiOverflow").has_value();
    model.focus_view(source_id);
}

/// @brief Run the auto-scroll default and pause-preservation observations.
///
/// @param state UI state holding the per-view UI.
/// @param source Source view under test.
/// @param checks Receives the observations.
void run_view_test_navigation(UiState& state, LogView& source, ViewTestChecks& checks) {
    ViewUiState& nav_ui = ui_for(state, source);
    checks.nav_default_on = nav_ui.auto_scroll;
    nav_ui.auto_scroll = false;
    source.set_paused(true);
    source.set_paused(false);
    checks.nav_pause_preserved = !nav_ui.auto_scroll;
    nav_ui.auto_scroll = true;
}

/// @brief Prepare the selection, pause and focus state used by the scripted run.
///
/// @param state UI state receiving the expected selection and focus id.
/// @param source Source view to pause and select in.
/// @param source_id Source view id.
void prepare_view_test_state(UiState& state, LogView& source, ViewId source_id) {
    source.select_only(source.display_at(0));
    state.expected_inspected_seq = source.last_selected();
    source.set_paused(true);
    state.view_test_focus_id = source_id;
}

/// @brief Print the view-test observation line and compute the verdict.
///
/// @param model View model supplying the view counts.
/// @param restored View count observed before preparation.
/// @param source_ok Whether the source view exists.
/// @param checks Collected observations.
/// @return `true` when every observation matched.
bool report_view_test(const LogViewModel& model, std::size_t restored, bool source_ok,
                      const ViewTestChecks& checks) {
    std::printf("UI_VIEWS restored=%zu live=%zu paused=%zu source=%d live_clone=%d "
                "paused_clone=%d live_tail=%d nav_default=%d nav_pause=%d levels_isolated=%d "
                "focus=%d limit_rejected=%d\n",
                restored, model.live_view_count(), model.paused_view_count(), source_ok,
                checks.live_clone, checks.paused_clone, checks.live_tail, checks.nav_default_on,
                checks.nav_pause_preserved, checks.levels_isolated, checks.focus_ok,
                checks.limit_rejected);
    return source_ok && checks.live_clone && checks.paused_clone && checks.live_tail &&
           checks.nav_default_on && checks.nav_pause_preserved && checks.levels_isolated &&
           checks.focus_ok && checks.limit_rejected;
}

bool run_ui_view_test(LogViewModel& model, UiState& state) {
    const std::size_t restored = restore_view_test_layout(model);
    const std::string source_name = view_test_source_name(model);
    const ViewId source_id = create_view_test_source(model, source_name);
    LogView* source = model.view(source_id);
    LogView* all_view = find_all_view(model);
    ViewTestChecks checks{};
    if (source != nullptr) {
        run_view_test_clones(model, state, source_id, source, all_view, checks);
    }
    drain_view_rebuilds(model);
    if (source != nullptr) {
        run_view_test_navigation(state, *source, checks);
    }
    if (source != nullptr && source->display_count() > 0U) {
        prepare_view_test_state(state, *source, source_id);
    }
    state.clone_open = true;
    state.clone_target = source_id;
    state.float_view = source_id;
    state.clone_mode = CloneMode::Paused;
    state.auto_open_sources_popup = true;
    state.force_eco = true;
    return report_view_test(model, restored, source != nullptr, checks);
}

// Drive the `--ui-view-test` navigation phases: click the auto-scroll toggle off
// and on, then wheel the table up and confirm auto-scroll turns off again.
/// @brief Close any popup that could cover the navigation controls.
void close_covering_popup() {
    if (ImGui::GetCurrentContext()->OpenPopupStack.Size > 0) {
        ImGui::ClosePopupToLevel(0, false);
    }
}

/// @brief Inject a mouse press onto the third navigation control.
///
/// @param state UI state receiving the injected press.
void press_navigation_control(UiState& state) {
    state.inject_pos = rect_center(state.nav_rect_min[2], state.nav_rect_max[2]);
    state.inject_mouse_pos = true;
    state.inject_mouse_down = true;
}

/// @brief Advance predicate that never waits for an observation.
///
/// @return Always `true`.
[[nodiscard]] bool always_advance(const UiState&) noexcept {
    return true;
}

/// @brief One phase of the scripted view test.
struct ViewTestStep {
    /// @brief Inject the phase's input.
    void (*drive)(UiState&, ViewUiState*) noexcept;
    /// @brief Whether the phase may advance to the next step.
    bool (*advance)(const UiState&) noexcept;
};

/// @brief The scripted `--ui-view-test` phases, indexed by `view_test_phase`.
constexpr ViewTestStep kViewTestSteps[] = {
    {[](UiState&, ViewUiState*) noexcept { close_covering_popup(); },
     [](const UiState& state) noexcept { return state.nav_rects_valid; }},
    {[](UiState&, ViewUiState*) noexcept { close_covering_popup(); }, always_advance},
    {[](UiState& state, ViewUiState*) noexcept { press_navigation_control(state); },
     always_advance},
    {[](UiState& state, ViewUiState*) noexcept { state.inject_mouse_up = true; }, always_advance},
    {[](UiState& state, ViewUiState* nav) noexcept {
         state.view_test_toggle_off = nav != nullptr && !nav->auto_scroll;
         press_navigation_control(state);
     },
     always_advance},
    {[](UiState& state, ViewUiState*) noexcept { state.inject_mouse_up = true; }, always_advance},
    {[](UiState& state, ViewUiState* nav) noexcept {
         state.view_test_toggle_on = nav != nullptr && nav->auto_scroll;
         state.row_rect_count = 0;
         state.capture_row_rects = true;
     },
     always_advance},
    {[](UiState& state, ViewUiState*) noexcept {
         if (state.row_rect_count > 0) {
             state.inject_pos = rect_center(state.row_rect_min[0], state.row_rect_max[0]);
             state.inject_mouse_pos = true;
         }
     },
     [](const UiState& state) noexcept { return state.row_rect_count > 0; }},
    {[](UiState& state, ViewUiState*) noexcept {
         // Inject the wheel on its own frame: ImGui trickles a wheel event queued
         // right after a mouse-move event to the following frame.
         state.inject_wheel = true;
         state.inject_wheel_y = 1.0F;
     },
     always_advance},
    {[](UiState& state, ViewUiState* nav) noexcept {
         state.view_test_wheel_off = nav != nullptr && !nav->auto_scroll;
         state.capture_row_rects = false;
     },
     always_advance},
};

void drive_view_test(LogViewModel& model, UiState& state) {
    if (!state.view_test) {
        return;
    }
    LogView* view = model.view(state.view_test_focus_id);
    ViewUiState* nav = view != nullptr ? &ui_for(state, *view) : nullptr;
    constexpr std::size_t phases = sizeof(kViewTestSteps) / sizeof(kViewTestSteps[0]);
    if (static_cast<std::size_t>(state.view_test_phase) >= phases) {
        return;
    }
    const ViewTestStep& step = kViewTestSteps[state.view_test_phase];
    step.drive(state, nav);
    if (step.advance(state)) {
        ++state.view_test_phase;
    }
}

bool setup_focus_test(LogViewModel& model, UiState& state) {
    if (model.view_count() == 0U) {
        static_cast<void>(model.create_view(ViewKind::All, {}));
    }
    LogView* view = model.view_at(0);
    if (view == nullptr || view->display_count() == 0U) {
        return false;
    }
    view->select_only(view->display_at(0));
    state.focus_test_active = true;
    state.focus_phase = 0;
    state.focus_view_id = view->id();
    state.focus_before = view->bookmarked_count();
    return true;
}

/// @brief Run the view and focus scripted tests before opening the window.
///
/// @param model View model under test.
/// @param state UI state used by the scripts.
/// @param options Parsed command line.
/// @return `false` when a scripted test failed.
bool run_pre_gui_tests(LogViewModel& model, UiState& state, const UiOptions& options) {
    if (options.view_test && !run_ui_view_test(model, state)) {
        std::fprintf(stderr, "UI_VIEWS failed\n");
        return false;
    }
    if (options.focus_test && !setup_focus_test(model, state)) {
        std::fprintf(stderr, "UI_FOCUS failed: no visible record\n");
        return false;
    }
    return true;
}

/// @brief Run the scripted `--actions-test` round and shut the GUI down.
///
/// @param model View model under test.
/// @param options Parsed command line.
/// @param window GUI window.
/// @param capture Capture thread; may be `nullptr`.
/// @return The actions-test verdict.
int run_actions_test(LogViewModel& model, const UiOptions& options, GLFWwindow* window,
                     CaptureThread* capture) {
    const int actions_result = run_ui_actions_test(model, options);
    if (capture != nullptr) {
        capture->stop();
    }
    shutdown_gui(window);
    return actions_result;
}

/// @brief Inject the focus script's key events for the current phase.
///
/// @param model View model supplying the focused view.
/// @param state UI state carrying the focus-script phase.
/// @brief Focus-script input for phase 0: press F2.
void focus_input_press_f2(LogViewModel&, UiState&) {
    ImGui::GetIO().AddKeyEvent(ImGuiKey_F2, true);
}

/// @brief Focus-script input for phase 2: release F2.
void focus_input_release_f2(LogViewModel&, UiState&) {
    ImGui::GetIO().AddKeyEvent(ImGuiKey_F2, false);
}

/// @brief Focus-script input for phase 4: bookmark with Ctrl+F2 and scroll to the end.
void focus_input_bookmark_end(LogViewModel&, UiState&) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiKey_F2, true);
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    io.AddKeyEvent(ImGuiKey_End, true);
}

/// @brief Focus-script input for phase 5: release the bookmark chord.
void focus_input_release_bookmark(LogViewModel&, UiState&) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiKey_F2, false);
    io.AddKeyEvent(ImGuiKey_End, false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
}

/// @brief Focus-script input for phase 7: press Ctrl+End.
void focus_input_press_ctrl_end(LogViewModel&, UiState&) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    io.AddKeyEvent(ImGuiKey_End, true);
}

/// @brief Focus-script input for phase 8: release Ctrl+End and record navigation.
///
/// @param model View model supplying the focused view.
/// @param state UI state receiving the observation.
void focus_input_check_end(LogViewModel& model, UiState& state) {
    LogView* view = model.view(state.focus_view_id);
    ViewUiState* nav = view != nullptr ? &ui_for(state, *view) : nullptr;
    state.focus_nav_last_ok = view != nullptr && nav != nullptr && state.log_view_focused &&
                              nav->scroll_to == ui::last_visible_sequence(*view) &&
                              !nav->auto_scroll;
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiKey_End, false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
}

/// @brief Focus-script input for phase 9: press Ctrl+Home.
void focus_input_press_ctrl_home(LogViewModel&, UiState&) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    io.AddKeyEvent(ImGuiKey_Home, true);
}

/// @brief Focus-script input for phase 10: release Ctrl+Home and record navigation.
///
/// @param model View model supplying the focused view.
/// @param state UI state receiving the observation.
void focus_input_check_home(LogViewModel& model, UiState& state) {
    LogView* view = model.view(state.focus_view_id);
    ViewUiState* nav = view != nullptr ? &ui_for(state, *view) : nullptr;
    state.focus_nav_first_ok = view != nullptr && nav != nullptr && state.log_view_focused &&
                               nav->scroll_to == ui::first_visible_sequence(*view) &&
                               !nav->auto_scroll;
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiKey_Home, false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
}

/// @brief Focus-script input per phase; `nullptr` means "no input this frame".
using FocusInputFn = void (*)(LogViewModel&, UiState&);

/// @brief Indexed by `focus_phase`.
constexpr FocusInputFn kFocusInput[] = {
    focus_input_press_f2,
    focus_input_release_f2,
    nullptr,
    nullptr,
    focus_input_bookmark_end,
    focus_input_release_bookmark,
    nullptr,
    focus_input_press_ctrl_end,
    focus_input_check_end,
    focus_input_press_ctrl_home,
    focus_input_check_home,
};

/// @brief Inject the focus script's key events for the current phase.
///
/// @param model View model supplying the focused view.
/// @param state UI state carrying the focus-script phase.
void update_focus_script_input(LogViewModel& model, UiState& state) {
    constexpr std::size_t phases = sizeof(kFocusInput) / sizeof(kFocusInput[0]);
    if (static_cast<std::size_t>(state.focus_phase) >= phases) {
        return;
    }
    const FocusInputFn input = kFocusInput[state.focus_phase];
    if (input != nullptr) {
        input(model, state);
    }
}

/// @brief Focus-script state for phase 0: request focus on the view.
void focus_phase_request(LogViewModel&, UiState& state, LogView*, ViewUiState*) {
    state.focus_next_view = state.focus_view_id;
    state.focus_phase = 1;
}

/// @brief Focus-script state for phase 1: verify the bookmark and request focus.
void focus_phase_bookmark(LogViewModel&, UiState& state, LogView* view, ViewUiState*) {
    state.focus_ok =
        view != nullptr && state.log_view_focused && view->bookmarked_count() > state.focus_before;
    state.focus_sources_next = true;
    state.focus_phase = 2;
}

/// @brief Focus-script state for phase 2: advance.
void focus_phase_advance(LogViewModel&, UiState& state, LogView*, ViewUiState*) {
    state.focus_phase = 3;
}

/// @brief Focus-script state for phase 3: verify the unfocused bookmark.
void focus_phase_unfocused(LogViewModel&, UiState& state, LogView* view, ViewUiState* nav_ui) {
    state.focus_unfocused_ok = view != nullptr && !state.log_view_focused &&
                               view->bookmarked_count() == state.focus_before + 1U;
    if (nav_ui != nullptr) {
        nav_ui->scroll_to.reset();
    }
    state.focus_phase = 4;
}

/// @brief Focus-script state for phase 4: verify scroll state while unfocused.
void focus_phase_nav_unfocused(LogViewModel&, UiState& state, LogView* view, ViewUiState* nav_ui) {
    state.focus_nav_unfocused_ok = view != nullptr && nav_ui != nullptr &&
                                   !state.log_view_focused && !nav_ui->scroll_to.has_value() &&
                                   nav_ui->auto_scroll;
    state.focus_phase = 5;
}

/// @brief Focus-script state for phase 5: switch auto-scroll off and refocus.
void focus_phase_auto_scroll_off(LogViewModel&, UiState& state, LogView*, ViewUiState* nav_ui) {
    if (nav_ui != nullptr) {
        nav_ui->auto_scroll = false;
        nav_ui->scroll_to.reset();
    }
    state.focus_next_view = state.focus_view_id;
    state.focus_phase = 6;
}

/// @brief Focus-script state for a pass-through phase.
void focus_phase_passthrough(LogViewModel&, UiState& state, LogView*, ViewUiState*) {
    ++state.focus_phase;
}

/// @brief Focus-script state handler.
using FocusStepFn = void (*)(LogViewModel&, UiState&, LogView*, ViewUiState*);

/// @brief Indexed by `focus_phase`; phases 6 to 10 advance one step each.
constexpr FocusStepFn kFocusSteps[] = {
    focus_phase_request,     focus_phase_bookmark,      focus_phase_advance,
    focus_phase_unfocused,   focus_phase_nav_unfocused, focus_phase_auto_scroll_off,
    focus_phase_passthrough, focus_phase_passthrough,   focus_phase_passthrough,
    focus_phase_passthrough, focus_phase_passthrough,
};

/// @brief Advance the focus script's state machine for the current frame.
///
/// @param model View model supplying the focused view.
/// @param state UI state carrying the focus-script phase and observations.
void update_focus_test_state(LogViewModel& model, UiState& state) {
    LogView* view = model.view(state.focus_view_id);
    ViewUiState* nav_ui = view != nullptr ? &ui_for(state, *view) : nullptr;
    constexpr std::size_t phases = sizeof(kFocusSteps) / sizeof(kFocusSteps[0]);
    if (static_cast<std::size_t>(state.focus_phase) >= phases) {
        return;
    }
    kFocusSteps[state.focus_phase](model, state, view, nav_ui);
}

/// @brief Print the view-test observation line.
///
/// @param state UI state holding the observations.
void print_view_test_checks(const UiState& state) {
    const bool inspector_ok = state.expected_inspected_seq.has_value() &&
                              state.inspected_seq == state.expected_inspected_seq;
    std::printf("UI_VIEWS_CHECKS pause=%d counters=%d eco=%d docked=%zu floating=%d "
                "inspector=%d inspector_meta=%d nav=%d nav_hit_areas=%zu auto_active=%d "
                "toggle_off=%d toggle_on=%d wheel_off=%d\n",
                state.seen_pause_badge, state.seen_view_counters, state.seen_eco_badge,
                state.docked_views, state.seen_floating_view, inspector_ok,
                state.seen_inspector_meta, state.seen_navigation_controls,
                state.navigation_hit_areas, state.seen_auto_scroll_active,
                state.view_test_toggle_off, state.view_test_toggle_on, state.view_test_wheel_off);
}

/// @brief Print the splash-workspace observation line.
///
/// @param model View model supplying the final counts.
/// @param state UI state holding the splash counters.
void print_splash_workspace(const LogViewModel& model, const UiState& state) {
    const bool stable = state.splash_expected_views == model.view_count();
    std::printf("UI_SPLASH_WORKSPACE frames=%d records=%zu views=%zu stable=%d\n",
                state.splash_workspace_frames, model.display_count(), model.view_count(),
                stable ? 1 : 0);
}

/// @brief Whether the focus script passed.
///
/// @param options Parsed command line.
/// @param state UI state holding the focus observations.
/// @return `true` when the focus script is not requested or passed.
bool focus_result_ok(const UiOptions& options, const UiState& state) {
    if (!options.focus_test) {
        return true;
    }
    return state.focus_ok && state.focus_unfocused_ok && state.focus_nav_unfocused_ok &&
           state.focus_nav_last_ok && state.focus_nav_first_ok;
}

/// @brief Whether the view script passed.
///
/// @param options Parsed command line.
/// @param state UI state holding the view observations.
/// @return `true` when the view script is not requested or passed.
bool view_result_ok(const UiOptions& options, const UiState& state) {
    if (!options.view_test) {
        return true;
    }
    return state.view_test_toggle_off && state.view_test_toggle_on && state.view_test_wheel_off;
}

/// @brief Print the focus observation line when the focus script ran.
///
/// @param options Parsed command line.
/// @param state UI state holding the focus observations.
void print_focus_result(const UiOptions& options, const UiState& state) {
    if (!options.focus_test) {
        return;
    }
    std::printf("UI_FOCUS focused=%d unfocused=%d nav_unfocused=%d nav_last=%d nav_first=%d\n",
                state.focus_ok, state.focus_unfocused_ok, state.focus_nav_unfocused_ok,
                state.focus_nav_last_ok, state.focus_nav_first_ok);
}

/// @brief Print the scripted-run observations, shut down and compute the exit code.
///
/// @param model View model supplying the final counts.
/// @param state UI state holding the observations.
/// @param options Parsed command line.
/// @param window GUI window to shut down.
/// @param capture Capture thread to stop; may be `nullptr`.
/// @return Process exit code.
int report_ui_result(LogViewModel& model, UiState& state, const UiOptions& options,
                     GLFWwindow* window, CaptureThread* capture) {
    if (options.view_test) {
        print_view_test_checks(state);
    }
    if (options.splash_test) {
        print_splash_workspace(model, state);
    }
    const bool focus_ok = focus_result_ok(options, state);
    const bool view_ok = view_result_ok(options, state);
    print_focus_result(options, state);
    if (capture != nullptr) {
        capture->stop();
    }
    shutdown_gui(window);
    return (focus_ok && view_ok) ? 0 : 1;
}

} // namespace nexigen::logview
